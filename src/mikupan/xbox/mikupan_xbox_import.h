#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>

namespace MikuPan::Xbox {

enum class GalleryImportResult {
    NoSource,
    Cached,
    Imported,
    InvalidSource,
    WriteFailed,
};

inline constexpr std::string_view GalleryCacheRelativePath = ".mikupan-xbox/gallery-v2";

GalleryImportResult PrepareGalleryAssets(const std::filesystem::path& binary,
                                          const std::filesystem::path& cache_directory);
#if defined(_WIN32) || defined(__ANDROID__)
bool FatalStoryAssetsReady();
#else
inline bool FatalStoryAssetsReady() { return false; }
#endif

#if defined(_WIN32) || defined(__ANDROID__)
bool GalleryAssetsReady();
bool GalleryScrollReady();
std::string GalleryAssetFileName(std::size_t index);
bool IsGalleryAssetFileName(std::string_view name);
#else
// Xbox asset importing is currently implemented only on Windows.
inline bool GalleryAssetsReady() { return false; }
inline bool GalleryScrollReady() { return false; }
inline std::string GalleryAssetFileName(std::size_t) { return {}; }
inline bool IsGalleryAssetFileName(std::string_view) { return false; }
#endif

} // namespace MikuPan::Xbox
