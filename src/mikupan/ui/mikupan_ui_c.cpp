#include "mikupan_ui_saves.h"
#include "mikupan/mikupan_i18n.h"
#include "typedefs.h"

#define CIMGUI_DEFINE_ENUMS_AND_STRUCTS
#include "cimgui.h"
#include "main/glob.h"
#include "mikupan/io/mikupan_controller.h"
#include "mikupan/ui/mikupan_android_touch.h"
#include "mikupan/io/mikupan_file_c.h"
#include "mikupan/mikupan_screenshot.h"
#include "mikupan/rendering/mikupan_baked_texture.h"
#include "mikupan/rendering/mikupan_gpu.h"
#include "mikupan/ui/mikupan_rmlui.h"
#include "mikupan/ui/mikupan_ui.h"
#include "mikupan_ui_cheats.h"
#include "mikupan_ui_debug.h"
#include "mikupan_ui_settings.h"
#include "mikupan_ui_theme.h"
#include "mikupan_rml_options.h"
#include "mikupan_version.h"
#include "mikupan/debug/mikupan_logging.h"
#include <stdio.h>
#include <string.h>
#include <string>
#include <fstream>
#ifdef __ANDROID__
#include <algorithm>
#include <SDL3/SDL_cpuinfo.h>
#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_system.h>
#include <jni.h>
#endif

// -- Backend wrappers (defined in mikupan_ui.cpp) ----------------------------
#ifdef __cplusplus
extern "C" {
#endif
void MikuPan_ImGui_ImplInit(SDL_Window* window);
void MikuPan_ImGui_ImplShutdown(void);
void MikuPan_ImGui_ImplNewFrame(void);
void MikuPan_ImGui_ImplProcessEvent(SDL_Event* event);
void MikuPan_ImGui_ImplRenderDrawData(void);
void MikuPan_ImPlot_CreateContext(void);
void MikuPan_ImPlot_DestroyContext(void);
#ifdef __cplusplus
}
#endif

int show_menu_bar = 0;
static SDL_Window* ui_window = NULL;
static bool show_log_window = false;
static bool log_auto_scroll = true;

const int no_navigation_window =
    ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoDecoration
    | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_AlwaysAutoResize
    | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs;

SDL_Window* MikuPan_GetUiWindow(void)
{
    return ui_window;
}

int MikuPan_UiIsMenuOpen(void)
{
    return show_menu_bar != 0 || show_log_window || MikuPanUiSaves::IsOpen();
}

int MikuPan_UiIsMenuBarOpen(void)
{
    return show_menu_bar != 0;
}

void MikuPan_UiCloseMenu(void)
{
    show_menu_bar = 0;
    MikuPan_ClearGameplayInput();
}

void MikuPan_UiToggleMenu(void)
{
    show_menu_bar = !show_menu_bar;
    MikuPan_ClearGameplayInput();
}

void MikuPan_InitUi(SDL_Window* window)
{
    ui_window = window;
    igCreateContext(NULL);
    MikuPan_ImPlot_CreateContext();
    ImGuiIO* io = igGetIO_Nil();
    io->ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    io->ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;

    MikuPan_UiThemeInit(window);
    MikuPan_UiSettingsInit();

    MikuPan_ImGui_ImplInit(window);
    MikuPan_RmlUiInit(window);
}

void MikuPan_RenderUi(void)
{
#ifdef __ANDROID__
    MikuPan_AndroidPadRender();
#endif
    igRender();
    ImGuiIO* io = igGetIO_Nil();
    MikuPan_GPUSetViewport(0, 0, (int) io->DisplaySize.x,
                           (int) io->DisplaySize.y);
    MikuPan_RmlUiRender();
    MikuPan_GPUSetViewport(0, 0, (int) io->DisplaySize.x,
                           (int) io->DisplaySize.y);
    MikuPan_ImGui_ImplRenderDrawData();
}

void MikuPan_StartFrameUi(void)
{
    MikuPan_ImGui_ImplNewFrame();
    MikuPan_UiThemeUpdateScale(ui_window);
    igNewFrame();
    MikuPan_RmlUiStartFrame();
}

void MikuPan_DrawUi(void)
{
    MikuPan_UiHandleShortcuts();
    MikuPan_UiMenuBar();
    MikuPan_UiLogWindowRender();

    MikuPan_UiDebugWindowsRender();
    MikuPanUiSaves::Draw(ui_window);
}

void MikuPan_UiLogWindowToggle(void)
{
    show_log_window = !show_log_window;
}

int MikuPan_UiLogWindowIsOpen(void)
{
    return show_log_window ? 1 : 0;
}

static void MikuPan_CopyLogToClipboard(void)
{
    const int count = MikuPan_LogHistoryCount();
    std::string all;
    char line[1200];
    for (int i = 0; i < count; ++i)
    {
        if (MikuPan_LogHistoryLine(i, line, sizeof(line)) > 0)
        {
            all += line;
            all += '\n';
        }
    }
    if (!all.empty())
    {
        igSetClipboardText(all.c_str());
    }
}

static void MikuPan_ExportLogToFile(void)
{
    const int count = MikuPan_LogHistoryCount();
    std::string all;
    char line[1200];
    for (int i = 0; i < count; ++i)
    {
        if (MikuPan_LogHistoryLine(i, line, sizeof(line)) > 0)
        {
            all += line;
            all += '\n';
        }
    }
    if (all.empty()) return;
#ifdef __ANDROID__
    JNIEnv *env = static_cast<JNIEnv *>(SDL_GetAndroidJNIEnv());
    jobject activity = static_cast<jobject>(SDL_GetAndroidActivity());
    if (!env || !activity) return;
    jclass type = env->GetObjectClass(activity);
    if (!type) return;
    jmethodID method = env->GetMethodID(type, "exportLog",
                                        "(Ljava/lang/String;Ljava/lang/String;)V");
    if (method)
    {
        jstring text = env->NewStringUTF(all.c_str());
        jstring name = env->NewStringUTF("mikupan-log.txt");
        if (text && name)
        {
            env->CallVoidMethod(activity, method, text, name);
        }
        if (text) env->DeleteLocalRef(text);
        if (name) env->DeleteLocalRef(name);
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
    env->DeleteLocalRef(type);
    env->DeleteLocalRef(activity);
#else
    char *pref = SDL_GetPrefPath("MikuPan", "MikuPan");
    if (pref)
    {
        std::string path = std::string(pref) + "mikupan-log.txt";
        std::ofstream out(path.c_str(), std::ios::binary);
        if (out) out << all;
        SDL_free(pref);
    }
#endif
}

void MikuPan_UiLogWindowRender(void)
{
    if (!show_log_window) return;

    const float ui_scale = MikuPan_UiThemeGetDisplayScale();
    const float scale = ui_scale > 0.0f ? ui_scale : 1.0f;
    ImGuiIO *io = igGetIO_Nil();
    igSetNextWindowSize(
        ImVec2{io->DisplaySize.x * 0.72f, io->DisplaySize.y * 0.62f},
        ImGuiCond_FirstUseEver);
    if (!igBegin(MikuPan_Translate("Log"), &show_log_window,
                 ImGuiWindowFlags_NoCollapse))
    {
        igEnd();
        return;
    }

    if (igButton(MikuPan_Translate("Copy Log"), ImVec2{0.0f, 0.0f}))
    {
        MikuPan_CopyLogToClipboard();
    }
    igSameLine(0.0f, 8.0f * scale);
    if (igButton(MikuPan_Translate("Clear Log"), ImVec2{0.0f, 0.0f}))
    {
        MikuPan_LogHistoryClear();
    }
    igSameLine(0.0f, 8.0f * scale);
    if (igButton(MikuPan_Translate("Export Log"), ImVec2{0.0f, 0.0f}))
    {
        MikuPan_ExportLogToFile();
    }
    igSameLine(0.0f, 8.0f * scale);
    igCheckbox(MikuPan_Translate("Auto-scroll"), &log_auto_scroll);
    igSeparator();

    if (igBeginChild_Str("##log_lines", ImVec2{0.0f, 0.0f}, 0,
                         ImGuiWindowFlags_HorizontalScrollbar))
    {
        char line[1200];
        const int count = MikuPan_LogHistoryCount();
        for (int i = 0; i < count; ++i)
        {
            if (MikuPan_LogHistoryLine(i, line, sizeof(line)) > 0)
            {
                igTextUnformatted(line, NULL);
            }
        }
        if (log_auto_scroll && igGetScrollMaxY() > 0.0f)
        {
            igSetScrollHereY(1.0f);
        }
    }
    igEndChild();
    igEnd();
}

void MikuPan_DrawMissingDataUi(const char *missing_file)
{
    ImGuiIO* io = igGetIO_Nil();
    const float ui_scale = MikuPan_UiThemeGetDisplayScale();
    const float scale = ui_scale > 0.0f ? ui_scale : 1.0f;
    const float width = 520.0f * scale;
    const float height = 0.0f;
    const char *file = (missing_file != NULL && missing_file[0] != '\0')
                           ? missing_file
                           : "IMG_HD.BIN";

    igSetNextWindowPos(
        ImVec2{io->DisplaySize.x * 0.5f, io->DisplaySize.y * 0.5f},
        ImGuiCond_Always,
        ImVec2{0.5f, 0.5f});
    igSetNextWindowSize(ImVec2{width, height}, ImGuiCond_Always);
    if (!igBegin(MikuPan_Translate("Game Data Required"), NULL,
                 ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize
                 | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings))
    {
        igEnd();
        return;
    }

    igTextWrapped("%s", MikuPan_Translate("MikuPan needs the Fatal Frame disc data before it can start."));
    igSpacing();
    igText(MikuPan_Translate("Missing: %s"), file);
    igSpacing();
#ifdef _WIN32
    igTextWrapped("%s", MikuPan_Translate(
        "Place the extracted Japanese SLPS-25074 game files in the binary folder next to MikuPan.exe."));
#else
    igTextWrapped("%s", MikuPan_Translate("Select the folder that contains IMG_HD.BIN and IMG_BD.BIN."));
    const char *choose_data = MikuPan_Translate("Select Folder");
    igSpacing();

    if (igButton(choose_data, ImVec2{160.0f * scale, 0.0f}))
    {
        MikuPan_RequestDataFolderSelection(file);
    }
#endif

    igEnd();
}

static int MikuPan_BeginCenteredUiWindow(const char *title, float scale)
{
    ImGuiIO* io = igGetIO_Nil();
    const float available_width = io->DisplaySize.x - 16.0f * scale;
    const float width = available_width > 0.0f && available_width < 520.0f * scale
        ? available_width : 520.0f * scale;
    igSetNextWindowPos(
        ImVec2{io->DisplaySize.x * 0.5f, io->DisplaySize.y * 0.5f},
        ImGuiCond_Always,
        ImVec2{0.5f, 0.5f});
    igSetNextWindowSize(ImVec2{width, 0.0f}, ImGuiCond_Always);
    return igBegin(title, NULL,
                   ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize
                   | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
}

void MikuPan_DrawTextureBakeUi(void)
{
    const float ui_scale = MikuPan_UiThemeGetDisplayScale();
    const float scale = ui_scale > 0.0f ? ui_scale : 1.0f;
    const int failed = MikuPan_BakedTexture_GetState() == MIKUPAN_BAKE_FAILED;
    const char *stage = "";
    const float progress = MikuPan_BakedTexture_GetProgress(&stage);

    if (!MikuPan_BeginCenteredUiWindow(
            MikuPan_Translate(failed ? "Texture Preparation Failed" : "Preparing Textures"),
            scale))
    {
        igEnd();
        return;
    }

    if (failed)
    {
        igTextWrapped("%s", MikuPan_Translate("MikuPan could not prepare the textures from the game data."));
        igSpacing();
        igTextWrapped("%s", MikuPan_BakedTexture_GetError());
        igSpacing();

        if (igButton(MikuPan_Translate("Retry"), ImVec2{160.0f * scale, 0.0f}))
        {
            MikuPan_BakedTexture_Retry();
        }
    }
    else
    {
        igTextWrapped("%s", MikuPan_Translate("MikuPan is preparing textures for the first launch."));
        igSpacing();
        igText("%s", MikuPan_Translate(strcmp(stage, "verify") == 0 ? "Checking" : "Converting"));
        igProgressBar(progress, ImVec2{-1.0f, 0.0f}, NULL);
    }

    igEnd();
}

void MikuPan_DrawXboxPreparationUi(const char *stage, float progress)
{
    const float ui_scale = MikuPan_UiThemeGetDisplayScale();
    const float scale = ui_scale > 0.0f ? ui_scale : 1.0f;

    if (!MikuPan_BeginCenteredUiWindow(
            MikuPan_Translate("Preparing Xbox Game Data"), scale))
    {
        igEnd();
        return;
    }

    igTextWrapped("%s", MikuPan_Translate("MikuPan is preparing the Japanese Xbox game files."));
    igSpacing();
    igText("%s", MikuPan_Translate(stage));
    igProgressBar(progress, ImVec2{-1.0f, 0.0f}, NULL);

    igEnd();
}

void MikuPan_DrawGameDataProgressUi(const char *title, const char *message)
{
    const float ui_scale = MikuPan_UiThemeGetDisplayScale();
    const float scale = ui_scale > 0.0f ? ui_scale : 1.0f;
    if (MikuPan_BeginCenteredUiWindow(MikuPan_Translate(title), scale))
    {
        igTextWrapped("%s", MikuPan_Translate(message));
        igSpacing();
        igProgressBar(-static_cast<float>(igGetTime()), ImVec2{-1.0f, 0.0f}, " ");
    }
    igEnd();
}

int MikuPan_DrawGameDataStatusUi(const char *title, const char *message,
                                 const char *detail, int retry)
{
    const float ui_scale = MikuPan_UiThemeGetDisplayScale();
    const float scale = ui_scale > 0.0f ? ui_scale : 1.0f;
    int retry_requested = 0;
    if (MikuPan_BeginCenteredUiWindow(MikuPan_Translate(title), scale))
    {
        igTextWrapped("%s", MikuPan_Translate(message));
        if (detail != nullptr && detail[0] != '\0')
        {
            igSpacing();
            igTextWrapped("%s", detail);
        }
        if (retry)
        {
            igSpacing();
            retry_requested = igButton(MikuPan_Translate("Retry"), ImVec2{160.0f * scale, 0.0f});
        }
    }
    igEnd();
    return retry_requested;
}

void MikuPan_ShutDownUi(void)
{
    MikuPan_RmlUiShutdown();
    MikuPan_ImGui_ImplShutdown();
    MikuPan_ImPlot_DestroyContext();
    igDestroyContext(NULL);
}

void MikuPan_ProcessEventUi(SDL_Event* event)
{
    MikuPan_ImGui_ImplProcessEvent(event);
    MikuPan_RmlUiProcessEvent(event);
}

void MikuPan_RequestQuit(void)
{
    SDL_Event quit_event;
    SDL_zero(quit_event);
    quit_event.type = SDL_EVENT_QUIT;
    SDL_PushEvent(&quit_event);
}

static int MikuPan_UiGamepadMenuShortcutPressed(void)
{
    static int was_down = 0;
    int down = 0;

    SDL_Gamepad *gamepad = MikuPan_GetController();
    if (gamepad != NULL)
    {
        down = SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_LEFT_STICK)
            && SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_START);
    }
    else
    {
        int gamepad_count = 0;
        SDL_JoystickID *gamepad_ids = SDL_GetGamepads(&gamepad_count);
        if (gamepad_ids != NULL)
        {
            for (int i = 0; i < gamepad_count && !down; i++)
            {
                SDL_Gamepad *opened_gamepad =
                    SDL_GetGamepadFromID(gamepad_ids[i]);
                if (opened_gamepad != NULL)
                {
                    down = SDL_GetGamepadButton(
                               opened_gamepad,
                               SDL_GAMEPAD_BUTTON_LEFT_STICK)
                        && SDL_GetGamepadButton(
                               opened_gamepad,
                               SDL_GAMEPAD_BUTTON_START);
                }
            }
            SDL_free(gamepad_ids);
        }
    }

    const int pressed = down && !was_down;
    was_down = down;
    return pressed;
}

void MikuPan_UiHandleShortcuts(void)
{
    if (igIsKeyPressed_Bool(ImGuiKey_F1, 0)
#ifndef __ANDROID__
        || MikuPan_UiGamepadMenuShortcutPressed()
#endif
        )
    {
        show_menu_bar = !show_menu_bar;
        MikuPan_ClearGameplayInput();
    }

    if (igIsKeyPressed_Bool(ImGuiKey_F2, 0))
    {
        dbg_wrk.mode_on = !dbg_wrk.mode_on;
    }

    if (igIsKeyPressed_Bool(ImGuiKey_F3, 0))
    {
        MikuPan_RmlUiToggleHiWindow();
    }

    MikuPan_UiDebugHandleShortcuts();

    if (igIsKeyPressed_Bool(ImGuiKey_F12, 0))
    {
        MikuPan_ScreenshotRequest();
    }
}

void MikuPan_UiMenuBar(void)
{
    MikuPan_CheatSyncPhotoMode();

    if (!show_menu_bar)
    {
        return;
    }
#ifdef __ANDROID__
    /* Larger touch targets for the menu bar and every popup menu opened
     * from it; the desktop-sized padding is too small for a finger. */
    {
        const float fs = igGetFontSize();
        const ImGuiStyle *st = igGetStyle();
        igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding,
            ImVec2{std::max(st->FramePadding.x, fs * 0.75f),
                   std::max(st->FramePadding.y, fs * 0.55f)});
        igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,
            ImVec2{st->ItemSpacing.x, std::max(st->ItemSpacing.y, fs * 0.35f)});
        igPushStyleVar_Float(ImGuiStyleVar_GrabMinSize,
            std::max(st->GrabMinSize, fs * 1.4f));
    }
#endif
    if (!igBeginMainMenuBar())
    {
#ifdef __ANDROID__
        igPopStyleVar(3);
#endif
        return;
    }

    MikuPan_UiSettingsRender();
    MikuPan_UiDebugMenuRender();
    MikuPan_UiCheatsRender();

    if (igBeginMenu(MikuPan_Translate("Info"), 1))
    {
#ifdef __ANDROID__
        igText("CPU 逻辑核心 %d / NEON %s", SDL_GetNumLogicalCPUCores(),
               SDL_HasNEON() ? "支持" : "未启用");
        igText("系统内存 %d MB", SDL_GetSystemRAM());
#endif
        igTextUnformatted(MIKUPAN_PROJECT_NAME, NULL);
        igSeparator();
        igText(MikuPan_Translate("Version: %s"), MIKUPAN_DISPLAY_VERSION);
        igText(MikuPan_Translate("Author: %s"), MIKUPAN_AUTHOR);
        igText("%s", MikuPan_Translate("Android port & build: Karune"));
        igTextLinkOpenURL(MikuPan_Translate("GitHub repository"), MIKUPAN_REPOSITORY_URL);
        if (igButton(MikuPan_Translate("Copy version to clipboard"), ImVec2{0.0f, 0.0f}))
        {
            igSetClipboardText(MIKUPAN_DISPLAY_VERSION);
        }

        igEndMenu();
    }

#ifdef __ANDROID__
    igSameLine(0.0f, 16.0f);
    if (igButton(MikuPan_Translate("Close"), ImVec2{0.0f, 0.0f}))
    {
        MikuPan_UiCloseMenu();
    }
#endif

    igEndMainMenuBar();
#ifdef __ANDROID__
    igPopStyleVar(3);
#endif
}
