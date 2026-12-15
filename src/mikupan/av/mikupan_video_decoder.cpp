#include "mikupan_video_decoder.h"
#include "mikupan/debug/mikupan_logging.h"
#include "mikupan/io/mikupan_file_c.h"
#include <cstdio>
#include <string>
#include <cstring>
#include <cerrno>
#ifdef __ANDROID__
#include <SDL3/SDL_cpuinfo.h>
#include <algorithm>
#endif

#define VDBG(fmt, ...) info_log("[VIDEO] " fmt, ##__VA_ARGS__)

static std::string ff_err2str(int err)
{
    char buf[AV_ERROR_MAX_STRING_SIZE] = {0};
    av_strerror(err, buf, sizeof(buf));
    return std::string(buf);
}

static double ts_to_sec(int64_t ts, AVRational tb, double fallback)
{
    if (ts == AV_NOPTS_VALUE)
    {
        return fallback;
    }

    return ts * av_q2d(tb);
}

static int sdl_avio_read(void *opaque, uint8_t *buffer, int buffer_size)
{
    SDL_IOStream *input = static_cast<SDL_IOStream *>(opaque);
    size_t n = SDL_ReadIO(input, buffer, static_cast<size_t>(buffer_size));
    if (n == 0)
    {
        return SDL_GetIOStatus(input) == SDL_IO_STATUS_EOF
                   ? AVERROR_EOF
                   : AVERROR(EIO);
    }
    return static_cast<int>(n);
}

static int64_t sdl_avio_seek(void *opaque, int64_t offset, int whence)
{
    SDL_IOStream *input = static_cast<SDL_IOStream *>(opaque);
    if (whence == AVSEEK_SIZE)
    {
        Sint64 current = SDL_TellIO(input);
        Sint64 end = SDL_SeekIO(input, 0, SDL_IO_SEEK_END);
        if (end < 0 || current < 0 || SDL_SeekIO(input, current, SDL_IO_SEEK_SET) < 0)
            return AVERROR(EIO);
        return end;
    }

    whence &= ~AVSEEK_FORCE;
    SDL_IOWhence sdl_whence;
    switch (whence)
    {
        case SEEK_SET: sdl_whence = SDL_IO_SEEK_SET; break;
        case SEEK_CUR: sdl_whence = SDL_IO_SEEK_CUR; break;
        case SEEK_END: sdl_whence = SDL_IO_SEEK_END; break;
        default: return AVERROR(EINVAL);
    }
    Sint64 result = SDL_SeekIO(input, offset, sdl_whence);
    return result < 0 ? AVERROR(EIO) : result;
}

bool VideoDecoder::open(const char* path, const char** outErr)
{
    if (outErr)
    {
        *outErr = nullptr;
    }

    VDBG("Opening file: %s", path ? path : "(null)");

    const bool use_sdl_io = path != nullptr
        && (std::strncmp(path, "content://", 10) == 0
            || std::strncmp(path, "assets://", 9) == 0
            || std::strncmp(path, "assets:/", 8) == 0);
    int ret;
    if (use_sdl_io)
    {
        input = SDL_IOFromFile(MikuPan_GetSdlPath(path), "rb");
        if (!input)
        {
            VDBG("SDL_IOFromFile failed: %s", SDL_GetError());
            if (outErr) *outErr = SDL_GetError();
            close();
            return false;
        }
        avioBuffer = static_cast<uint8_t *>(av_malloc(32 * 1024));
        if (!avioBuffer)
        {
            if (outErr) *outErr = "AVIO buffer allocation failed";
            close();
            return false;
        }
        avio = avio_alloc_context(avioBuffer, 32 * 1024, 0, input,
                                  sdl_avio_read, nullptr, sdl_avio_seek);
        if (!avio)
        {
            if (outErr) *outErr = "AVIO context allocation failed";
            close();
            return false;
        }
        avio->seekable = AVIO_SEEKABLE_NORMAL;
        fmt = avformat_alloc_context();
        if (!fmt)
        {
            if (outErr) *outErr = "AVFormat context allocation failed";
            close();
            return false;
        }
        fmt->pb = avio;
        fmt->flags |= AVFMT_FLAG_CUSTOM_IO;
        AVFormatContext *opened = fmt;
        ret = avformat_open_input(&opened, nullptr, nullptr, nullptr);
        fmt = opened;
    }
    else
    {
        ret = avformat_open_input(&fmt, path, nullptr, nullptr);
    }
    if (ret < 0)
    {
        VDBG("avformat_open_input failed: %s", ff_err2str(ret).c_str());
        if (outErr) *outErr = "avformat_open_input failed";
        close();
        return false;
    }

    ret = avformat_find_stream_info(fmt, nullptr);
    if (ret < 0)
    {
        VDBG("avformat_find_stream_info failed: %s", ff_err2str(ret).c_str());
        if (outErr) *outErr = "avformat_find_stream_info failed";
        close();
        return false;
    }

    VDBG("Stream dump:");

    for (unsigned i = 0; i < fmt->nb_streams; i++)
    {
        AVCodecParameters* cp = fmt->streams[i]->codecpar;

        VDBG("stream %u type=%d codec=%d", i, cp->codec_type, cp->codec_id);
    }

    streamIndex =
        av_find_best_stream(fmt, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);

    if (streamIndex < 0)
    {
        VDBG("No video stream found");
        if (outErr) *outErr = "No video stream found";
        close();
        return false;
    }

    stream = fmt->streams[streamIndex];
    timeBase = stream->time_base;

    VDBG("Video stream index: %d", streamIndex);

    const AVCodec* codec = avcodec_find_decoder(stream->codecpar->codec_id);
    if (!codec)
    {
        if (outErr) *outErr = "No decoder for video stream";
        close();
        return false;
    }

    dec = avcodec_alloc_context3(codec);

    if (!dec || avcodec_parameters_to_context(dec, stream->codecpar) < 0)
    {
        if (outErr) *outErr = "Failed to configure video decoder";
        close();
        return false;
    }

#ifdef __ANDROID__
    dec->thread_count = std::clamp(SDL_GetNumLogicalCPUCores(), 1, 4);
    dec->thread_type = FF_THREAD_FRAME | FF_THREAD_SLICE;
    VDBG("CPU cores=%d, video decoder threads=%d, NEON=%d",
         SDL_GetNumLogicalCPUCores(), dec->thread_count, SDL_HasNEON());
#endif
    if (avcodec_open2(dec, codec, nullptr) < 0)
    {
        VDBG("Failed to open video decoder");
        if (outErr) *outErr = "Failed to open video decoder";
        close();
        return false;
    }

    w = dec->width;
    h = dec->height;

    VDBG("Video size: %dx%d", w, h);

    sws = sws_getContext(w, h, dec->pix_fmt, w, h, AV_PIX_FMT_RGBA,
                         SWS_BILINEAR, nullptr, nullptr, nullptr);

    if (!sws)
    {
        if (outErr) *outErr = "Failed to create pixel converter";
        close();
        return false;
    }

    pkt = av_packet_alloc();
    frame = av_frame_alloc();
    rgba = av_frame_alloc();

    int bufSize = av_image_get_buffer_size(AV_PIX_FMT_RGBA, w, h, 1);

    rgbaBuf = (uint8_t*) av_malloc(bufSize);

    if (!pkt || !frame || !rgba || bufSize < 0 || !rgbaBuf)
    {
        if (outErr) *outErr = "Failed to allocate video frame buffers";
        close();
        return false;
    }

    av_image_fill_arrays(rgba->data, rgba->linesize, rgbaBuf, AV_PIX_FMT_RGBA,
                         w, h, 1);

    lastPtsSec = 0.0;
    sentFlush = false;
    return true;
}

bool VideoDecoder::decodeOneFrame(double& outPtsSec, const char** outErr)
{
    if (outErr)
    {
        *outErr = nullptr;
    }

    for (;;)
    {
        int r = avcodec_receive_frame(dec, frame);

        if (r == 0)
        {
            // The delayed final frame can lack a PTS in the PSS stream.
            double fallback = lastPtsSec;
            if (sentFlush && frame->best_effort_timestamp == AV_NOPTS_VALUE)
            {
                if (frame->duration > 0)
                    fallback += frame->duration * av_q2d(timeBase);
                else
                {
                    const AVRational rate = av_guess_frame_rate(fmt, stream, frame);
                    if (rate.num > 0 && rate.den > 0)
                        fallback += static_cast<double>(rate.den) / rate.num;
                }
            }
            outPtsSec = ts_to_sec(frame->best_effort_timestamp, timeBase, fallback);

            lastPtsSec = outPtsSec;

            sws_scale(sws, frame->data, frame->linesize, 0, h, rgba->data,
                      rgba->linesize);

            av_frame_unref(frame);

            return true;
        }

        if (r == AVERROR_EOF)
        {
            VDBG("End of stream");
            return false;
        }
        if (r != AVERROR(EAGAIN) || sentFlush)
        {
            VDBG("Decoder receive failed: %s", ff_err2str(r).c_str());
            return false;
        }

        int ret = av_read_frame(fmt, pkt);
        if (ret == AVERROR_EOF)
        {
            sentFlush = true;
            ret = avcodec_send_packet(dec, nullptr);
            if (ret >= 0 || ret == AVERROR_EOF)
                continue;
            VDBG("Decoder flush failed: %s", ff_err2str(ret).c_str());
            return false;
        }

        if (ret < 0)
        {
            VDBG("Movie read failed: %s", ff_err2str(ret).c_str());
            return false;
        }

        if (pkt->stream_index == streamIndex)
        {
            avcodec_send_packet(dec, pkt);
        }

        av_packet_unref(pkt);
    }
}

void VideoDecoder::close()
{
    VDBG("Closing decoder");

    if (pkt)
    {
        av_packet_free(&pkt);
    }

    if (frame)
    {
        av_frame_free(&frame);
    }

    if (rgba)
    {
        av_frame_free(&rgba);
    }

    if (rgbaBuf)
    {
        av_free(rgbaBuf);
        rgbaBuf = nullptr;
    }

    if (sws)
    {
        sws_freeContext(sws);
    }

    if (dec)
    {
        avcodec_free_context(&dec);
    }

    if (fmt)
    {
        avformat_close_input(&fmt);
    }

    if (avio)
    {
        av_freep(&avio->buffer);
        avio_context_free(&avio);
        avioBuffer = nullptr;
    }
    else if (avioBuffer)
    {
        av_freep(&avioBuffer);
    }
    if (input)
    {
        SDL_CloseIO(input);
        input = nullptr;
    }

    fmt = nullptr;
    dec = nullptr;
    sws = nullptr;
}
