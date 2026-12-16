#include "mikupan_android_touch.h"

#ifdef __ANDROID__

#define CIMGUI_DEFINE_ENUMS_AND_STRUCTS
#include "cimgui.h"

#ifndef IM_COL32
#define IM_COL32(R, G, B, A) \
    (((ImU32)(A) << 24) | ((ImU32)(B) << 16) | ((ImU32)(G) << 8) | (ImU32)(R))
#endif

#include "typedefs.h"
#include "enums.h"
#include "main/glob.h"
#include "graphics/mov/movie.h"
#include "outgame/title.h"
#include "ingame/menu/item.h"
#include "mikupan/io/mikupan_controller.h"
#include "mikupan/mikupan_i18n.h"
#include "mikupan/ui/mikupan_rml_options.h"
#include "mikupan/ui/mikupan_rml_save_load.h"
#include "mikupan/ui/mikupan_rml_save_point.h"
#include "mikupan/ui/mikupan_ui.h"
#include "mikupan/ui/mikupan_ui_saves.h"
#include "mikupan/ui/mikupan_ui_theme.h"
#include "os/key_cnf.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace
{

/* ------------------------------------------------------------------ */
/* Layout, transcribed from "零 红蝶 0.1.1" (virtual 2560x1440 canvas) */
/* ------------------------------------------------------------------ */

constexpr float kCanvasW = 2560.0f;
constexpr float kCanvasH = 1440.0f;

enum TouchPage
{
    PAGE_COMMON = 0,
    PAGE_EXPLORE = 1,
    PAGE_FIRST_PERSON = 2,
    PAGE_CAMERA = 3,
    PAGE_MOVIE = 4,
    PAGE_PAUSE = 5,
    PAGE_COUNT = 6,
};

enum Behavior
{
    B_MOVE,
    B_DPAD,
    B_AIM,
    B_RUN,
    B_TURN,
    B_INSPECT,
    B_RAISE,
    B_MAP,
    B_MENU,
    B_PAUSE_GAME,
    B_SETTINGS,
    B_SHOOT,
    B_POWER,
    B_FILM,
    B_LENS,
    B_LOWER,
    B_CONFIRM,
    B_BACK,
    B_START,
    B_SKIP,
    B_PREV,
    B_NEXT,
    B_NEAR,
    B_FAR,
};

struct TouchItem
{
    const char *label;
    Behavior behavior;
    float x, y, w, h;       /* rect on the 2560x1440 canvas */
    float w2, h2;           /* expanded touch area */
    unsigned page_mask;     /* bit per TouchPage */
    float font_size;        /* 0: no label */
    bool hidden;            /* deleted in the layout editor (restorable) */
};

/* Pages: 0 通用 1 探索 2 第一人称 3 射影机 4 影片 5 暂停 */
const TouchItem kDefaultItems[] = {
    /*  0 */ {"",         B_MOVE,       240,  824, 264, 264, 276, 276, 14,  0},
    /*  1 */ {"",         B_DPAD,       240,  824, 320, 320, 336, 336, 33,  0},
    /*  2 */ {"奔跑",     B_RUN,        284,  526, 152, 152, 160, 160,  6, 48},
    /*  3 */ {"180°",     B_TURN,       128,  296, 112, 112, 132, 132,  8, 52},
    /*  4 */ {"调查",     B_INSPECT,   2160,  824, 194, 194, 200, 200,  6, 58},
    /*  5 */ {"举机",     B_RAISE,     2200,  530, 164, 164, 172, 172,  6, 50},
    /*  6 */ {"地图",     B_MAP,       2048,  228, 168,  84, 172, 124,  6, 32},
    /*  7 */ {"菜单",     B_MENU,      2288,  228, 168,  84, 172, 124,  6, 32},
    /*  8 */ {"暂停",     B_PAUSE_GAME,2048,   66, 168,  84, 172, 124, 14, 32},
    /*  9 */ {"设置",     B_SETTINGS,  2288,   66, 168,  84, 172, 124, 63, 32},
    /* 10 */ {"拍摄",     B_SHOOT,     2160,  886, 196, 196, 202, 202,  8, 64},
    /* 11 */ {"强力镜头", B_POWER,     2036,  592, 118, 118, 132, 132,  8, 54},
    /* 12 */ {"胶卷",     B_FILM,      2048,  372, 108, 108, 124, 124,  8, 50},
    /* 13 */ {"镜头",     B_LENS,      2288,  372, 108, 108, 124, 124,  8, 50},
    /* 14 */ {"拉近",     B_NEAR,      2254,  216, 168,  84, 168, 124,  8, 32},
    /* 15 */ {"拉远",     B_FAR,       2082,  216, 168,  84, 168, 124,  8, 32},
    /* 16 */ {"收机",     B_LOWER,     2284,  592, 118, 118, 132, 132,  8, 54},
    /* 17 */ {"",         B_AIM,       1280,    0,1280,1440,1280,1440, 14,  0},
    /* 18 */ {"确定",     B_CONFIRM,   2160,  824, 194, 194, 200, 200, 33, 58},
    /* 19 */ {"返回",     B_BACK,      2200,  530, 164, 164, 172, 172,  1, 50},
    /* 20 */ {"开始",     B_START,     2048,   66, 168,  84, 172, 124,  1, 32},
    /* 21 */ {"跳过",     B_SKIP,      2048,   66, 168,  84, 172, 124, 16, 32},
    /* 22 */ {"返回",     B_BACK,      2200,  530, 164, 164, 172, 172, 32, 50},
    /* 23 */ {"上页",     B_PREV,      2048,  228, 168,  84, 172, 124,  1, 32},
    /* 24 */ {"下页",     B_NEXT,      2288,  228, 168,  84, 172, 124,  1, 32},
};
constexpr int kItemCount = static_cast<int>(sizeof(kDefaultItems) / sizeof(kDefaultItems[0]));

/* Runtime copy of the layout; geometry may be edited and saved by the user. */
TouchItem g_items[kItemCount];
bool g_layout_ready = false;
bool g_disable_left_half = false;
float g_aim_sensitivity = 1.0f;

std::string LayoutPath()
{
    char *base = SDL_GetPrefPath("Pachisot", "Zero");
    std::string path = "touch_layout.txt";
    if (base != nullptr && base[0] != '\0')
    {
        path = std::string(base) + "touch_layout.txt";
    }
    if (base != nullptr) SDL_free(base);
    return path;
}

void ResetLayoutToDefault()
{
    for (int i = 0; i < kItemCount; ++i) g_items[i] = kDefaultItems[i];
}

void RestoreGeometry(int index)
{
    if (index < 0 || index >= kItemCount) return;
    TouchItem &it = g_items[index];
    const TouchItem &def = kDefaultItems[index];
    it.x = def.x;
    it.y = def.y;
    it.w = def.w;
    it.h = def.h;
    it.w2 = def.w2;
    it.h2 = def.h2;
    it.font_size = def.font_size;
}

void SaveLayout()
{
    FILE *fp = std::fopen(LayoutPath().c_str(), "w");
    if (fp == nullptr) return;
    std::fprintf(fp, "MikuPanTouchLayout 1\n");
    std::fprintf(fp, "option disable_left_half %d\n",
                 g_disable_left_half ? 1 : 0);
    std::fprintf(fp, "option aim_sensitivity %.3f\n", g_aim_sensitivity);
    for (int i = 0; i < kItemCount; ++i)
    {
        const TouchItem &it = g_items[i];
        std::fprintf(fp, "%d %.2f %.2f %.2f %.2f %.2f %.2f %.2f %d\n",
                     i, it.x, it.y, it.w, it.h, it.w2, it.h2, it.font_size,
                     it.hidden ? 1 : 0);
    }
    std::fclose(fp);
}

void LoadLayout()
{
    ResetLayoutToDefault();
    g_disable_left_half = false;
    g_aim_sensitivity = 1.0f;
    FILE *fp = std::fopen(LayoutPath().c_str(), "r");
    if (fp == nullptr) return;
    char header[256] = {};
    if (std::fgets(header, sizeof(header), fp) == nullptr)
    {
        std::fclose(fp);
        return;
    }
    int idx;
    float x, y, w, h, w2, h2, font;
    while (std::fgets(header, sizeof(header), fp) != nullptr)
    {
        int option_value = 0;
        if (std::sscanf(header, "option disable_left_half %d",
                        &option_value) == 1)
        {
            g_disable_left_half = option_value != 0;
            continue;
        }
        float option_float = 0.0f;
        if (std::sscanf(header, "option aim_sensitivity %f",
                        &option_float) == 1)
        {
            if (option_float >= 0.1f && option_float <= 5.0f)
                g_aim_sensitivity = option_float;
            continue;
        }
        int hidden = 0;
        const int fields = std::sscanf(header, "%d %f %f %f %f %f %f %f %d",
                                       &idx, &x, &y, &w, &h, &w2, &h2, &font,
                                       &hidden);
        if (fields != 8 && fields != 9)
        {
            continue;
        }
        if (idx < 0 || idx >= kItemCount) continue;
        if (std::isnan(x) || std::isnan(y) || std::isnan(w) || std::isnan(h)
            || std::isnan(w2) || std::isnan(h2) || std::isnan(font))
        {
            continue;
        }
        if (w < 24.0f || h < 24.0f || w2 < 24.0f || h2 < 24.0f) continue;
        if (w > 2600.0f || h > 1500.0f || w2 > 2600.0f || h2 > 1500.0f) continue;
        if (x < -1300.0f || x > 3900.0f || y < -1300.0f || y > 2900.0f) continue;
        TouchItem &it = g_items[idx];
        it.x = x;
        it.y = y;
        it.w = w;
        it.h = h;
        it.w2 = w2;
        it.h2 = h2;
        if (font >= 0.0f && font <= 200.0f) it.font_size = font;
        it.hidden = fields == 9 && hidden != 0;
    }
    std::fclose(fp);
}

void EnsureLayout()
{
    if (g_layout_ready) return;
    g_layout_ready = true;
    LoadLayout();
}

constexpr int kMaxFingers = 10;

struct TouchFinger
{
    SDL_FingerID id;
    bool active;
    int item;
    float start_x, start_y;
    float x, y;
};

struct EditFinger
{
    SDL_FingerID id;
    bool active;
    float x, y;
};

TouchFinger g_fingers[kMaxFingers];
EditFinger g_edit_fingers[kMaxFingers];
bool g_pad_used = false;
int g_page = PAGE_EXPLORE;
bool g_synth_consumed = false;

bool g_item_active[kItemCount];
bool g_dpad_dirs[4];               /* up, down, left, right */
int g_item_owner[kItemCount];      /* finger index or -1 */

/* Layout editor state. */
bool g_edit_mode = false;
int g_edit_page = PAGE_EXPLORE;
int g_edit_selected = -1;
int g_edit_drag = -1;              /* index into g_edit_fingers */
int g_edit_pinch = -1;             /* index into g_edit_fingers */
float g_edit_drag_off_x = 0.0f;
float g_edit_drag_off_y = 0.0f;
float g_edit_pinch_dist = 0.0f;
float g_edit_pinch_w = 0.0f;
float g_edit_pinch_h = 0.0f;
float g_edit_pinch_w2 = 0.0f;
float g_edit_pinch_h2 = 0.0f;
float g_edit_pinch_font = 0.0f;
float g_editor_x0 = 0.0f, g_editor_y0 = 0.0f;
float g_editor_x1 = 0.0f, g_editor_y1 = 0.0f;
bool g_editor_rect_valid = false;

struct ScreenInfo
{
    float w, h;
    float s;            /* uniform size scale, keeps round controls round */
    float sx, sy;       /* per-axis scale used to anchor items to the screen */
};

ScreenInfo GetScreenInfo()
{
    ImGuiIO *io = igGetIO_Nil();
    ScreenInfo sc{};
    if (io != NULL)
    {
        sc.w = io->DisplaySize.x;
        sc.h = io->DisplaySize.y;
    }
    if (sc.w > 0.0f && sc.h > 0.0f)
    {
        /* The touch canvas fills the whole display: control positions are
         * mapped onto the real screen so they hug its edges on any aspect
         * ratio, while their sizes stay uniform so circles stay round. */
        sc.sx = sc.w / kCanvasW;
        sc.sy = sc.h / kCanvasH;
        sc.s = std::min(sc.sx, sc.sy);
    }
    return sc;
}

void ItemGeometry(const TouchItem &it, const ScreenInfo &sc,
                  float *cx, float *cy, float *hw, float *hh)
{
    *cx = (it.x + it.w * 0.5f) * sc.sx;
    *cy = (it.y + it.h * 0.5f) * sc.sy;
    /* The camera area covers exactly the right half of the screen. */
    const bool stretch = (it.behavior == B_AIM);
    *hw = it.w * 0.5f * (stretch ? sc.sx : sc.s);
    *hh = it.h * 0.5f * (stretch ? sc.sy : sc.s);
}

bool IsCircle(const TouchItem &it)
{
    return std::fabs(it.w - it.h) <= 0.5f;
}

bool HitItem(const TouchItem &it, const ScreenInfo &sc, float x, float y)
{
    float cx, cy, hw, hh;
    ItemGeometry(it, sc, &cx, &cy, &hw, &hh);
    const bool stretch = (it.behavior == B_AIM);
    const float hx = it.w2 * 0.5f * (stretch ? sc.sx : sc.s);
    const float hy = it.h2 * 0.5f * (stretch ? sc.sy : sc.s);
    const float dx = x - cx;
    const float dy = y - cy;
    if (IsCircle(it) || it.behavior == B_MOVE || it.behavior == B_DPAD)
    {
        return dx * dx + dy * dy <= hx * hx;
    }
    return std::fabs(dx) <= hx && std::fabs(dy) <= hy;
}

bool GamepadConnected()
{
    return SDL_HasGamepad() || MikuPan_GetController() != NULL;
}

bool ItemShown(int index, int page)
{
    if (g_items[index].hidden && !g_edit_mode) return false;
    if ((g_items[index].page_mask & (1u << page)) == 0) return false;
    /* While a gamepad is connected / in use, the on-screen settings button
     * is hidden; the gamepad's Home (Guide) button opens the menu instead.
     * It is hidden in the layout editor too: that page has its own Save and
     * Exit button. */
    if (g_items[index].behavior == B_SETTINGS
        && (g_edit_mode || g_pad_used || GamepadConnected()))
    {
        return false;
    }
    return true;
}

int FindItemAt(float x, float y, const ScreenInfo &sc, int page)
{
    /* Later entries win, mirroring the reference hit order. The aim zone is
     * the background of the camera view and is checked separately. */
    int hit = -1;
    for (int i = 0; i < kItemCount; ++i)
    {
        if (g_items[i].behavior == B_AIM) continue;
        if (!ItemShown(i, page)) continue;
        if (HitItem(g_items[i], sc, x, y)) hit = i;
    }
    if (hit >= 0) return hit;
    for (int i = 0; i < kItemCount; ++i)
    {
        if (g_items[i].behavior != B_AIM) continue;
        if (!ItemShown(i, page)) continue;
        if (HitItem(g_items[i], sc, x, y)) return i;
    }
    return -1;
}

int FindMoveItem()
{
    for (int i = 0; i < kItemCount; ++i)
    {
        if (g_items[i].behavior == B_MOVE) return i;
    }
    return -1;
}

int ActivePage()
{
    return g_edit_mode ? g_edit_page : g_page;
}

/* ------------------------------------------------------------------ */
/* Context                                                             */
/* ------------------------------------------------------------------ */

bool IsFinderMode()
{
    const int mode = plyr_wrk.mode;
    return mode == PMODE_FINDER || mode == PMODE_FINDER_IN
        || mode == PMODE_FINDER_END || mode == PMODE_FIN_CAM;
}

bool AnyOverlayOpen()
{
    return MikuPan_UiIsMenuOpen() != 0
        || MikuPan_RmlOptionsIsOpen() != 0
        || MikuPan_RmlSaveLoadIsOpen() != 0
        || MikuPan_RmlSavePointIsOpen() != 0
        || MikuPan_RmlSavePointInputEnabled() != 0;
}

/* Title album (写真館) and in-game album. Both draw their own on-screen
 * pagination/back/confirm buttons and handle taps through the game's
 * legacy mouse, so the gameplay touch overlay has to stay out of the way:
 * otherwise its own buttons sit on top of the album controls and swallow
 * the taps. */
bool IsAlbumScreen()
{
    if (sys_wrk.game_mode == GAME_MODE_INGAME)
    {
        return ingame_wrk.mode == INGAME_MODE_MENU
            && ig_menu_wrk.mode == IGMENU_MODE_ALBM;
    }
    if (outgame_wrk.mode != OUTGAME_MODE_TITLE)
    {
        return false;
    }
    const int mode = title_wrk.mode;
    return (mode >= TITLE_ALBM_LOAD_PRE && mode <= TITLE_ALBM_LOAD_MODE)
        || mode == TITLE_ALBM_LOAD0;
}

int CurrentPage()
{
    if (MikuPan_IsMoviePlaying())
    {
        return PAGE_MOVIE;
    }
    if (sys_wrk.game_mode != GAME_MODE_INGAME)
    {
        return PAGE_COMMON;
    }
    if (sys_wrk.pause != 0
        || ingame_wrk.mode == INGAME_MODE_PAUSE
        || ingame_wrk.mode == INGAME_MODE_MENU
        || ingame_wrk.mode == INGAME_MODE_SPD_MAP
        || ingame_wrk.mode == INGAME_MODE_SPD_OPT
        || ingame_wrk.mode == INGAME_MODE_SAVE_POINT)
    {
        return PAGE_PAUSE;
    }
    if (IsFinderMode())
    {
        return PAGE_CAMERA;
    }
    return PAGE_EXPLORE;
}

bool ControlsShown()
{
    if (g_edit_mode) return true;
    return !g_pad_used && !AnyOverlayOpen() && !IsAlbumScreen();
}

/* ------------------------------------------------------------------ */
/* Button / stick mapping                                              */
/* ------------------------------------------------------------------ */

/* Reference alt field is a PS2 key index (0..3 dpad, 4 triangle, 5 cross,
 * 6 square, 7 circle, 8 L1, 9 L2, 10 R1, 11 R2, 12 start, 13 select,
 * 14 L3, 15 R3). The "press" field of the reference is a game-context
 * action id of 零 红蝶, so the controls are mapped by meaning onto the
 * Fatal Frame 1 actions in MikuPan. */
int ButtonFor(Behavior b)
{
    const bool shoulder_toggle = MikuPan_KeyProfileUsesFinderShoulderToggle() != 0;
    switch (b)
    {
        case B_RUN:        return MIKUPAN_CONTROLLER_SQUARE;   /* Run / Quick Turn */
        case B_TURN:       return MIKUPAN_CONTROLLER_TRIANGLE; /* 180° turn (Turn Around) */
        case B_INSPECT:    return MIKUPAN_CONTROLLER_CROSS;    /* Search / Obtain */
        case B_RAISE:                                          /* Finder ON */
        case B_LOWER:                                          /* Finder OFF */
            return shoulder_toggle ? MIKUPAN_CONTROLLER_R1
                                   : MIKUPAN_CONTROLLER_CIRCLE;
        case B_MAP:        return MIKUPAN_CONTROLLER_SELECT;   /* map */
        case B_MENU:       return MIKUPAN_CONTROLLER_TRIANGLE; /* menu */
        case B_PAUSE_GAME: return MIKUPAN_CONTROLLER_START;    /* pause */
        case B_SHOOT:                                          /* shutter */
            return shoulder_toggle ? MIKUPAN_CONTROLLER_CIRCLE
                                   : MIKUPAN_CONTROLLER_R1;
        case B_POWER:      return MIKUPAN_CONTROLLER_R1;       /* special function */
        case B_FILM:       return MIKUPAN_CONTROLLER_L3;       /* no FF1 action */
        case B_LENS:       return MIKUPAN_CONTROLLER_R3;       /* no FF1 action */
        case B_CONFIRM:    return MIKUPAN_CONTROLLER_CROSS;    /* OK (alt 5) */
        case B_BACK:       return MIKUPAN_CONTROLLER_TRIANGLE; /* back / cancel (alt 4) */
        case B_START:      return MIKUPAN_CONTROLLER_START;    /* start (alt 12) */
        case B_SKIP:       return MIKUPAN_CONTROLLER_START;    /* skip movie */
        case B_PREV:       return MIKUPAN_CONTROLLER_L1;       /* previous page (alt 8) */
        case B_NEXT:       return MIKUPAN_CONTROLLER_R1;       /* next page (alt 10) */
        case B_NEAR:       return MIKUPAN_CONTROLLER_L2;       /* zoom in */
        case B_FAR:        return MIKUPAN_CONTROLLER_R2;       /* zoom out */
        default:           return -1;
    }
}

void ClearFingers()
{
    for (TouchFinger &f : g_fingers)
    {
        f.active = false;
        f.item = -1;
        f.id = 0;
    }
}

void ClearEditFingers()
{
    for (EditFinger &f : g_edit_fingers)
    {
        f.active = false;
        f.id = 0;
    }
    g_edit_drag = -1;
    g_edit_pinch = -1;
}

TouchFinger *FingerById(SDL_FingerID id)
{
    for (TouchFinger &f : g_fingers)
    {
        if (f.active && f.id == id) return &f;
    }
    return nullptr;
}

EditFinger *EditFingerById(SDL_FingerID id)
{
    for (EditFinger &f : g_edit_fingers)
    {
        if (f.active && f.id == id) return &f;
    }
    return nullptr;
}

int EditFingerIndex(const EditFinger *f)
{
    return static_cast<int>(f - g_edit_fingers);
}

void NormalizeStick(float &vx, float &vy, float radius)
{
    if (radius <= 0.0001f)
    {
        vx = 0.0f;
        vy = 0.0f;
        return;
    }
    const float len = std::sqrt(vx * vx + vy * vy);
    if (len <= 0.0001f)
    {
        vx = 0.0f;
        vy = 0.0f;
        return;
    }
    float n = len / radius;
    if (n > 1.0f) n = 1.0f;
    vx = vx / len * n;
    vy = vy / len * n;
}

/* ------------------------------------------------------------------ */
/* Layout editing                                                      */
/* ------------------------------------------------------------------ */

void ClampItem(TouchItem &it)
{
    it.w = std::clamp(it.w, 32.0f, 2400.0f);
    it.h = std::clamp(it.h, 32.0f, 1400.0f);
    it.w2 = std::clamp(it.w2, std::max(24.0f, it.w), 2560.0f);
    it.h2 = std::clamp(it.h2, std::max(24.0f, it.h), 1440.0f);
    it.font_size = std::clamp(it.font_size, 0.0f, 200.0f);
    it.x = std::clamp(it.x, -it.w * 0.5f, kCanvasW - it.w * 0.5f);
    it.y = std::clamp(it.y, -it.h * 0.5f, kCanvasH - it.h * 0.5f);
}

void ScaleSelected(float factor)
{
    if (g_edit_selected < 0 || g_edit_selected >= kItemCount) return;
    TouchItem &it = g_items[g_edit_selected];
    const float cx = it.x + it.w * 0.5f;
    const float cy = it.y + it.h * 0.5f;
    it.w *= factor;
    it.h *= factor;
    it.w2 *= factor;
    it.h2 *= factor;
    it.font_size *= factor;
    it.x = cx - it.w * 0.5f;
    it.y = cy - it.h * 0.5f;
    ClampItem(it);
}

bool PointInEditor(float x, float y)
{
    return g_editor_rect_valid && x >= g_editor_x0 && x <= g_editor_x1
        && y >= g_editor_y0 && y <= g_editor_y1;
}

void ApplyEdit(const ScreenInfo &sc)
{
    if (g_edit_selected < 0 || g_edit_selected >= kItemCount) return;
    TouchItem &it = g_items[g_edit_selected];

    if (g_edit_drag >= 0 && g_edit_fingers[g_edit_drag].active)
    {
        if (g_edit_pinch >= 0 && g_edit_fingers[g_edit_pinch].active)
        {
            const EditFinger &f0 = g_edit_fingers[g_edit_drag];
            const EditFinger &f1 = g_edit_fingers[g_edit_pinch];
            const float dx = f1.x - f0.x;
            const float dy = f1.y - f0.y;
            const float d = std::sqrt(dx * dx + dy * dy);
            if (g_edit_pinch_dist > 1.0f && d > 1.0f)
            {
                float ratio = d / g_edit_pinch_dist;
                ratio = std::clamp(ratio, 0.2f, 4.0f);
                it.w = g_edit_pinch_w * ratio;
                it.h = g_edit_pinch_h * ratio;
                it.w2 = std::max(g_edit_pinch_w2 * ratio, it.w);
                it.h2 = std::max(g_edit_pinch_h2 * ratio, it.h);
                it.font_size = g_edit_pinch_font * ratio;
                const float mx = (f0.x + f1.x) * 0.5f;
                const float my = (f0.y + f1.y) * 0.5f;
                const float cx = mx / sc.sx;
                const float cy = my / sc.sy;
                it.x = cx - it.w * 0.5f;
                it.y = cy - it.h * 0.5f;
                ClampItem(it);
            }
        }
        else
        {
            const EditFinger &f = g_edit_fingers[g_edit_drag];
            const float cx = f.x / sc.sx;
            const float cy = f.y / sc.sy;
            it.x = cx - g_edit_drag_off_x;
            it.y = cy - g_edit_drag_off_y;
            ClampItem(it);
        }
    }
}

/* ------------------------------------------------------------------ */
/* Input                                                               */
/* ------------------------------------------------------------------ */

void ApplyFingers(const ScreenInfo &sc)
{
    MikuPan_AndroidTouchReset();
    for (int i = 0; i < kItemCount; ++i)
    {
        g_item_active[i] = false;
        g_item_owner[i] = -1;
    }
    for (int i = 0; i < 4; ++i) g_dpad_dirs[i] = false;

    if (!ControlsShown()) return;

    const bool finder = (g_page == PAGE_CAMERA);
    /* The game can swap finder sticks (action profile "finder swap sticks"):
     * swapped -> move reads the left stick and aim reads the right stick,
     * classic -> move reads the right stick and aim reads the left stick. */
    const bool swapped = finder && MikuPan_KeyProfileSwapsFinderSticks() != 0;

    for (int fi = 0; fi < kMaxFingers; ++fi)
    {
        const TouchFinger &f = g_fingers[fi];
        if (!f.active || f.item < 0) continue;
        const int item_index = f.item;
        const TouchItem &it = g_items[item_index];
        if (!ItemShown(item_index, g_page)) continue;

        float cx, cy, hw, hh;
        ItemGeometry(it, sc, &cx, &cy, &hw, &hh);

        switch (it.behavior)
        {
            case B_MOVE:
            case B_AIM:
            {
                /* Floating stick: the base sits under the thumb where it
                 * landed, the knob follows the drag. */
                /* Reference: aim divides the drag by scale*140/(opt*0.01),
                 * i.e. 0.78 * half-size at the default sensitivity. */
                const float radius = (it.behavior == B_MOVE)
                    ? std::max(hw, hh) : 281.0f * sc.s;
                float vx = f.x - f.start_x;
                float vy = f.y - f.start_y;
                NormalizeStick(vx, vy, radius);
                if (it.behavior == B_AIM)
                {
                    const float k = std::max(0.1f, g_aim_sensitivity);
                    vx *= k;
                    vy *= k;
                    const float len = std::sqrt(vx * vx + vy * vy);
                    if (len > 1.0f)
                    {
                        vx /= len;
                        vy /= len;
                    }
                }
                int x_axis, y_axis;
                if (it.behavior == B_MOVE)
                {
                    if (finder && !swapped)
                    {
                        x_axis = MIKUPAN_STICK_RX;
                        y_axis = MIKUPAN_STICK_RY;
                    }
                    else
                    {
                        x_axis = MIKUPAN_STICK_LX;
                        y_axis = MIKUPAN_STICK_LY;
                    }
                }
                else
                {
                    if (finder && !swapped)
                    {
                        x_axis = MIKUPAN_STICK_LX;
                        y_axis = MIKUPAN_STICK_LY;
                    }
                    else
                    {
                        x_axis = MIKUPAN_STICK_RX;
                        y_axis = MIKUPAN_STICK_RY;
                    }
                }
                MikuPan_AndroidTouchSetStick(x_axis, vx);
                MikuPan_AndroidTouchSetStick(y_axis, vy);
                g_item_active[item_index] = true;
                g_item_owner[item_index] = fi;
                break;
            }
            case B_DPAD:
            {
                const float dx = f.x - cx;
                const float dy = f.y - cy;
                const float dead = std::max(hw, hh) * 0.2f;
                if (std::max(std::fabs(dx), std::fabs(dy)) < dead)
                    break;
                int dir;
                if (std::fabs(dx) > std::fabs(dy))
                {
                    dir = dx > 0.0f ? 3 : 2;
                }
                else
                {
                    dir = dy > 0.0f ? 1 : 0;
                }
                static const int dpad_buttons[4] = {
                    MIKUPAN_CONTROLLER_DPAD_UP,
                    MIKUPAN_CONTROLLER_DPAD_DOWN,
                    MIKUPAN_CONTROLLER_DPAD_LEFT,
                    MIKUPAN_CONTROLLER_DPAD_RIGHT,
                };
                MikuPan_AndroidTouchButton(dpad_buttons[dir], 1);
                g_dpad_dirs[dir] = true;
                g_item_active[item_index] = true;
                g_item_owner[item_index] = fi;
                break;
            }
            default:
            {
                const int button = ButtonFor(it.behavior);
                if (button >= 0)
                {
                    MikuPan_AndroidTouchButton(button, 1);
                    g_item_active[item_index] = true;
                    g_item_owner[item_index] = fi;
                }
                break;
            }
        }
    }
}

/* ------------------------------------------------------------------ */
/* Rendering                                                           */
/* ------------------------------------------------------------------ */

/* Warm paper palette taken from the reference build's ui::kit touch
 * drawing routines (DrawTouchCircle/DrawTouchPill/DrawTouchStick). */
constexpr ImU32 kGlass       = IM_COL32(22, 21, 17, 143);
constexpr ImU32 kGlassOn     = IM_COL32(150, 92, 76, 200);
constexpr ImU32 kEdge        = IM_COL32(186, 179, 161, 120);
constexpr ImU32 kEdgeOn      = IM_COL32(242, 236, 224, 245);
constexpr ImU32 kText        = IM_COL32(236, 230, 214, 235);
constexpr ImU32 kTextOn      = IM_COL32(255, 250, 240, 255);
constexpr ImU32 kAccent      = IM_COL32(206, 110, 99, 220);

void DrawCenteredText(ImDrawList *dl, float cx, float cy, float size,
                      ImU32 color, const char *text)
{
    if (text == nullptr || text[0] == '\0' || size <= 0.0f) return;
    ImFont *font = MikuPan_GetTitleBlockFont();
    if (font == nullptr) return;
    const ImVec2_c ts = ImFont_CalcTextSizeA(font, size, 100000.0f, 0.0f, text, NULL, NULL);
    ImDrawList_AddText_FontPtr(dl, font, size,
        ImVec2{cx - ts.x * 0.5f, cy - ts.y * 0.5f}, color, text, NULL, 0.0f, NULL);
}

void DrawDpad(ImDrawList *dl, float cx, float cy, float r, float th,
              const bool *dirs, bool on)
{
    ImDrawList_AddCircleFilled(dl, ImVec2{cx, cy}, r, kGlass, 48);
    ImDrawList_AddCircle(dl, ImVec2{cx, cy}, r, on ? kEdgeOn : kEdge, 48,
                         std::max(th, r * 0.02f), 0);
    ImDrawList_AddCircle(dl, ImVec2{cx, cy}, r * 0.68f, IM_COL32(186, 179, 161, 40),
                         40, std::max(th * 0.6f, r * 0.012f), 0);
    const float off = r * 0.52f;
    const float t = r * 0.22f;
    for (int d = 0; d < 4; ++d)
    {
        const bool lit = dirs != nullptr && dirs[d];
        const ImU32 col = lit ? kEdgeOn : IM_COL32(186, 179, 161, 120);
        ImVec2 tip, left, right;
        switch (d)
        {
            case 0:
                tip = ImVec2{cx, cy - off - t};
                left = ImVec2{cx - t * 0.8f, cy - off + t * 0.6f};
                right = ImVec2{cx + t * 0.8f, cy - off + t * 0.6f};
                break;
            case 1:
                tip = ImVec2{cx, cy + off + t};
                left = ImVec2{cx - t * 0.8f, cy + off - t * 0.6f};
                right = ImVec2{cx + t * 0.8f, cy + off - t * 0.6f};
                break;
            case 2:
                tip = ImVec2{cx - off - t, cy};
                left = ImVec2{cx - off + t * 0.6f, cy - t * 0.8f};
                right = ImVec2{cx - off + t * 0.6f, cy + t * 0.8f};
                break;
            default:
                tip = ImVec2{cx + off + t, cy};
                left = ImVec2{cx + off - t * 0.6f, cy - t * 0.8f};
                right = ImVec2{cx + off - t * 0.6f, cy + t * 0.8f};
                break;
        }
        ImDrawList_AddTriangleFilled(dl, tip, left, right, col);
    }
}

void DrawStickBase(ImDrawList *dl, float cx, float cy, float r, float th,
                   bool on, float kx, float ky)
{
    ImDrawList_AddCircleFilled(dl, ImVec2{cx, cy}, r, kGlass, 56);
    ImDrawList_AddCircle(dl, ImVec2{cx, cy}, r, on ? kEdgeOn : kEdge, 56,
                         std::max(th, r * 0.02f), 0);
    ImDrawList_AddCircle(dl, ImVec2{cx, cy}, r * 0.72f, IM_COL32(186, 179, 161, 35),
                         48, std::max(th * 0.6f, r * 0.012f), 0);
    for (int i = 0; i < 4; ++i)
    {
        const float a = -1.57079632679f + i * 1.57079632679f;
        const ImVec2 tip{cx + std::cos(a) * r * 0.90f, cy + std::sin(a) * r * 0.90f};
        const ImVec2 l{cx + std::cos(a + 0.14f) * r * 0.78f, cy + std::sin(a + 0.14f) * r * 0.78f};
        const ImVec2 rr{cx + std::cos(a - 0.14f) * r * 0.78f, cy + std::sin(a - 0.14f) * r * 0.78f};
        ImDrawList_AddTriangleFilled(dl, tip, l, rr, IM_COL32(186, 179, 161, 95));
    }
    const float kr = r * 0.42f;
    ImDrawList_AddCircleFilled(dl, ImVec2{kx, ky}, kr, on ? IM_COL32(58, 55, 45, 230) : IM_COL32(46, 44, 37, 190), 40);
    ImDrawList_AddCircle(dl, ImVec2{kx, ky}, kr, on ? kEdgeOn : IM_COL32(216, 210, 192, 150),
                         40, std::max(th * 0.8f, kr * 0.04f), 0);
    ImDrawList_AddCircleFilled(dl, ImVec2{kx, ky}, std::max(kr * 0.22f, 3.0f), kAccent, 16);
}

const char *EditDisplayName(const TouchItem &it)
{
    if (it.label[0] != '\0') return it.label;
    switch (it.behavior)
    {
        case B_MOVE: return MikuPan_Translate("Move stick");
        case B_DPAD: return MikuPan_Translate("Direction pad");
        case B_AIM:  return MikuPan_Translate("Camera area");
        default:     return MikuPan_Translate("Control");
    }
}

void DrawItem(ImDrawList *dl, int index, const ScreenInfo &sc, float th)
{
    const TouchItem &it = g_items[index];
    const int page = ActivePage();
    if (!ItemShown(index, page)) return;

    float cx, cy, hw, hh;
    ItemGeometry(it, sc, &cx, &cy, &hw, &hh);
    const bool active = g_item_active[index];
    const float text_size = it.font_size * sc.s;

    if (g_edit_mode && it.behavior == B_AIM)
    {
        /* The camera area is the background of the right half of the
         * screen; in edit mode show it as a translucent rectangle. */
        ImDrawList_AddRectFilled(dl, ImVec2{cx - hw, cy - hh},
            ImVec2{cx + hw, cy + hh}, IM_COL32(80, 90, 110, 45), 0.0f, 0);
        ImDrawList_AddRect(dl, ImVec2{cx - hw, cy - hh},
            ImVec2{cx + hw, cy + hh},
            g_edit_selected == index ? kAccent : kEdge,
            hh * 0.08f, std::max(th, hh * 0.01f), 0);
        DrawCenteredText(dl, cx, cy, std::max(28.0f, hh * 0.05f),
            kText, MikuPan_Translate("Camera area"));
        return;
    }

    switch (it.behavior)
    {
        case B_AIM:
        {
            const int fi = g_item_owner[index];
            if (fi >= 0 && g_fingers[fi].active)
            {
                const TouchFinger &f = g_fingers[fi];
                ImDrawList_AddCircle(dl, ImVec2{f.x, f.y}, sc.s * 46.0f,
                    kAccent, 28, std::max(th, sc.s * 3.0f), 0);
                ImDrawList_AddCircleFilled(dl, ImVec2{f.x, f.y}, sc.s * 8.0f,
                    IM_COL32(242, 236, 224, 150), 12);
                ImDrawList_AddCircle(dl, ImVec2{f.start_x, f.start_y}, sc.s * 64.0f,
                    IM_COL32(186, 179, 161, 60), 28, std::max(th * 0.6f, sc.s * 2.0f), 0);
            }
            return;
        }
        case B_DPAD:
        {
            DrawDpad(dl, cx, cy, std::max(hw, hh), th, g_dpad_dirs, active);
            break;
        }
        case B_MOVE:
        {
            const float r = std::max(hw, hh);
            /* At rest in its place; while held, the base is where the thumb
             * landed and the knob follows the thumb. */
            float bx = cx, by = cy;
            const int fi = g_item_owner[index];
            if (fi >= 0 && g_fingers[fi].active)
            {
                const TouchFinger &f = g_fingers[fi];
                bx = f.start_x;
                by = f.start_y;
                float vx = f.x - f.start_x;
                float vy = f.y - f.start_y;
                const float len = std::sqrt(vx * vx + vy * vy);
                if (len > r)
                {
                    vx = vx / len * r;
                    vy = vy / len * r;
                }
                DrawStickBase(dl, bx, by, r, th, active, bx + vx, by + vy);
            }
            else
            {
                DrawStickBase(dl, bx, by, r, th, false, bx, by);
            }
            break;
        }
        default:
        {
            if (IsCircle(it))
            {
                const float r = std::min(hw, hh);
                ImDrawList_AddCircleFilled(dl, ImVec2{cx, cy}, r, active ? kGlassOn : kGlass, 48);
                ImDrawList_AddCircle(dl, ImVec2{cx, cy}, r, active ? kEdgeOn : kEdge, 48,
                                     std::max(th, r * 0.035f), 0);
            }
            else
            {
                const float rad = std::min(hh, hw) * 0.55f;
                ImDrawList_AddRectFilled(dl,
                    ImVec2{cx - hw, cy - hh}, ImVec2{cx + hw, cy + hh},
                    active ? kGlassOn : kGlass, rad, 0);
                ImDrawList_AddRect(dl,
                    ImVec2{cx - hw, cy - hh}, ImVec2(cx + hw, cy + hh),
                    active ? kEdgeOn : kEdge, rad, std::max(th, hh * 0.05f), 0);
            }
            /* Shrink the label to fit the circle if needed. */
            float size = text_size;
            if (IsCircle(it) && it.label[0] != '\0')
            {
                ImFont *font = MikuPan_GetTitleBlockFont();
                if (font != nullptr)
                {
                    const ImVec2_c ts = ImFont_CalcTextSizeA(font, size, 100000.0f, 0.0f, it.label, NULL, NULL);
                    const float maxw = std::min(hw, hh) * 1.55f;
                    if (ts.x > maxw && ts.x > 0.0f) size *= maxw / ts.x;
                }
            }
            DrawCenteredText(dl, cx, cy, size, active ? kTextOn : kText, it.label);
            break;
        }
    }

    if (g_edit_mode)
    {
        if (g_edit_selected == index)
        {
            ImDrawList_AddRect(dl, ImVec2{cx - hw - th * 2.0f, cy - hh - th * 2.0f},
                ImVec2{cx + hw + th * 2.0f, cy + hh + th * 2.0f},
                kAccent, std::min(hw, hh) * 0.3f + 4.0f, th * 2.0f, 0);
        }
        if (it.label[0] == '\0')
        {
            DrawCenteredText(dl, cx, cy, std::max(24.0f, std::min(hw, hh) * 0.28f),
                kText, EditDisplayName(it));
        }
        if (it.hidden)
        {
            const float rad = IsCircle(it) ? std::min(hw, hh)
                                           : std::min(hh, hw) * 0.55f;
            ImDrawList_AddRectFilled(dl, ImVec2{cx - hw, cy - hh},
                ImVec2{cx + hw, cy + hh}, IM_COL32(0, 0, 0, 150), rad, 0);
            DrawCenteredText(dl, cx, cy, std::max(22.0f, std::min(hw, hh) * 0.4f),
                kTextOn, MikuPan_Translate("Deleted"));
        }
    }
}

const char *EditPageName(int page)
{
    switch (page)
    {
        case PAGE_COMMON:       return MikuPan_Translate("Title / Common");
        case PAGE_EXPLORE:      return MikuPan_Translate("Explore");
        case PAGE_FIRST_PERSON: return MikuPan_Translate("First Person");
        case PAGE_CAMERA:       return MikuPan_Translate("Camera");
        case PAGE_MOVIE:        return MikuPan_Translate("Movie");
        case PAGE_PAUSE:        return MikuPan_Translate("Pause");
        default:                return "";
    }
}

void DrawEditPanel(const ScreenInfo &sc)
{
    const float ui = std::max(1.0f, sc.h / 720.0f);
    const float w = 680.0f * ui;
    const float fs = igGetFontSize();
    const ImGuiStyle *st = igGetStyle();
    igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding,
        ImVec2{std::max(st->FramePadding.x, fs * 0.75f),
               std::max(st->FramePadding.y, fs * 0.55f)});
    igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,
        ImVec2{st->ItemSpacing.x, std::max(st->ItemSpacing.y, fs * 0.35f)});
    igSetNextWindowPos(ImVec2{sc.w * 0.5f, 16.0f * ui}, ImGuiCond_Always,
                       ImVec2{0.5f, 0.0f});
    igSetNextWindowSize(ImVec2{w, 0.0f}, ImGuiCond_Always);
    igBegin("##touch_layout_editor", NULL,
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove
            | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav
            | ImGuiWindowFlags_AlwaysAutoResize);

    igText("%s", MikuPan_Translate("Touch Layout Editor"));
    igTextDisabled("%s", MikuPan_Translate("Drag a control to move it. Pinch with two fingers or use the buttons to resize it."));
    igSeparator();

    igText("%s: %s", MikuPan_Translate("Page"), EditPageName(g_edit_page));
    if (igButton(MikuPan_Translate("Previous Page"), ImVec2{0.0f, 0.0f}))
    {
        g_edit_page = (g_edit_page + PAGE_COUNT - 1) % PAGE_COUNT;
        g_edit_selected = -1;
        ClearEditFingers();
    }
    igSameLine(0.0f, 8.0f * ui);
    if (igButton(MikuPan_Translate("Next Page"), ImVec2{0.0f, 0.0f}))
    {
        g_edit_page = (g_edit_page + 1) % PAGE_COUNT;
        g_edit_selected = -1;
        ClearEditFingers();
    }

    const char *selected = (g_edit_selected >= 0 && g_edit_selected < kItemCount)
        ? EditDisplayName(g_items[g_edit_selected])
        : MikuPan_Translate("None");
    igText("%s: %s", MikuPan_Translate("Selected"), selected);

    if (igButton(MikuPan_Translate("Enlarge +"), ImVec2{0.0f, 0.0f}))
    {
        ScaleSelected(1.15f);
    }
    igSameLine(0.0f, 8.0f * ui);
    if (igButton(MikuPan_Translate("Shrink -"), ImVec2{0.0f, 0.0f}))
    {
        ScaleSelected(1.0f / 1.15f);
    }
    igSameLine(0.0f, 8.0f * ui);
    if (igButton(MikuPan_Translate("Restore Selected"), ImVec2{0.0f, 0.0f}))
    {
        RestoreGeometry(g_edit_selected);
    }
    igSameLine(0.0f, 8.0f * ui);
    if (igButton(MikuPan_Translate("Reset All"), ImVec2{0.0f, 0.0f}))
    {
        ResetLayoutToDefault();
    }

    igSeparator();
    if (g_edit_selected >= 0 && g_edit_selected < kItemCount)
    {
        const bool deleted = g_items[g_edit_selected].hidden;
        const char *label = deleted ? MikuPan_Translate("Restore Selected Control")
                                    : MikuPan_Translate("Delete Selected Control");
        if (igButton(label, ImVec2{0.0f, 0.0f}))
        {
            g_items[g_edit_selected].hidden = !deleted;
        }
        igSameLine(0.0f, 8.0f * ui);
    }
    if (igButton(MikuPan_Translate("Restore All Deleted"), ImVec2{0.0f, 0.0f}))
    {
        for (int i = 0; i < kItemCount; ++i) g_items[i].hidden = false;
    }
    igSeparator();
    {
        bool disable_left = g_disable_left_half;
        if (igCheckbox(MikuPan_Translate("Disable Left Half Touch"), &disable_left))
        {
            g_disable_left_half = disable_left;
        }
    }
    igSeparator();
    if (igButton(MikuPan_Translate("Save and Exit"), ImVec2{0.0f, 0.0f}))
    {
        MikuPan_AndroidPadSetEditMode(0);
    }

    const ImVec2_c pos = igGetWindowPos();
    const ImVec2_c size = igGetWindowSize();
    g_editor_x0 = pos.x;
    g_editor_y0 = pos.y;
    g_editor_x1 = pos.x + size.x;
    g_editor_y1 = pos.y + size.y;
    g_editor_rect_valid = true;

    igEnd();
    igPopStyleVar(2);
}

} // namespace

int MikuPan_AndroidPadConsumeUiEvent(const SDL_Event *event)
{
    if (event == NULL) return 0;
    const Uint32 type = event->type;
    if (g_edit_mode)
    {
        /* While editing, only touches on the editor panel reach ImGui; all
         * other touches drag or pinch the controls. */
        if (type == SDL_EVENT_MOUSE_MOTION)
        {
            if (event->motion.which != SDL_TOUCH_MOUSEID) return 0;
            if (g_synth_consumed) return 1;
            return PointInEditor(event->motion.x, event->motion.y) ? 0 : 1;
        }
        if (type == SDL_EVENT_MOUSE_BUTTON_DOWN)
        {
            if (event->button.which != SDL_TOUCH_MOUSEID) return 0;
            g_synth_consumed = !PointInEditor(event->button.x, event->button.y);
            return g_synth_consumed ? 1 : 0;
        }
        if (type == SDL_EVENT_MOUSE_BUTTON_UP)
        {
            if (event->button.which != SDL_TOUCH_MOUSEID) return 0;
            g_synth_consumed = false;
            return 0;
        }
        return 0;
    }
    if (type == SDL_EVENT_MOUSE_MOTION)
    {
        if (event->motion.which != SDL_TOUCH_MOUSEID) return 0;
        if (g_synth_consumed) return 1;
        const ScreenInfo sc = GetScreenInfo();
        if (sc.w <= 0.0f || sc.h <= 0.0f) return 0;
        /* With the menu open the touch belongs to ImGui. */
        if (!ControlsShown()) return 0;
        /* Pressing a virtual button consumes the touch even when the left
         * half is locked; only empty spots on the locked half are blocked. */
        if (FindItemAt(event->motion.x, event->motion.y, sc, g_page) >= 0) return 1;
        if (g_disable_left_half && event->motion.x < sc.w * 0.5f) return 1;
        if (g_page == PAGE_CAMERA) return 1;
        return 0;
    }
    if (type == SDL_EVENT_MOUSE_BUTTON_DOWN || type == SDL_EVENT_MOUSE_BUTTON_UP)
    {
        if (event->button.which != SDL_TOUCH_MOUSEID) return 0;
        if (type == SDL_EVENT_MOUSE_BUTTON_DOWN)
        {
            g_synth_consumed = false;
            const ScreenInfo sc = GetScreenInfo();
            if (sc.w <= 0.0f || sc.h <= 0.0f) return 0;
            if (!ControlsShown()) return 0;
            if (FindItemAt(event->button.x, event->button.y, sc, g_page) >= 0)
            {
                g_synth_consumed = true;
                return 1;
            }
            if (g_disable_left_half && event->button.x < sc.w * 0.5f)
            {
                g_synth_consumed = true;
                return 1;
            }
            /* The finder page aims with the right half of the screen; a
             * touch there must never reach the game as a left click. */
            if (g_page == PAGE_CAMERA)
            {
                g_synth_consumed = true;
                return 1;
            }
            return 0;
        }
        if (g_synth_consumed)
        {
            g_synth_consumed = false;
            return 1;
        }
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* Public API                                                          */
/* ------------------------------------------------------------------ */

void MikuPan_AndroidPadReset(void)
{
    g_synth_consumed = false;
    ClearFingers();
    ClearEditFingers();
    MikuPan_AndroidTouchReset();
}

void MikuPan_AndroidPadNotifyGamepadUsed(void)
{
    g_synth_consumed = false;
    g_pad_used = true;
    ClearFingers();
    MikuPan_AndroidTouchReset();
}

void MikuPan_AndroidPadSetEditMode(int enabled)
{
    EnsureLayout();
    if (enabled)
    {
        if (g_edit_mode) return;
        if (MikuPan_UiIsMenuOpen()) MikuPan_UiCloseMenu();
        if (MikuPan_RmlOptionsIsOpen()) MikuPan_RmlOptionsHandleCancel();
        g_edit_mode = true;
        g_edit_page = g_page;
        g_edit_selected = -1;
        ClearFingers();
        ClearEditFingers();
        g_synth_consumed = false;
        g_editor_rect_valid = false;
        MikuPan_ClearGameplayInput();
        MikuPan_AndroidTouchReset();
    }
    else
    {
        if (!g_edit_mode) return;
        SaveLayout();
        g_edit_mode = false;
        g_edit_selected = -1;
        ClearEditFingers();
        g_synth_consumed = false;
        g_editor_rect_valid = false;
        MikuPan_ClearGameplayInput();
        MikuPan_AndroidTouchReset();
    }
}

int MikuPan_AndroidPadIsEditing(void)
{
    return g_edit_mode ? 1 : 0;
}

void MikuPan_AndroidPadResetLayout(void)
{
    EnsureLayout();
    ResetLayoutToDefault();
    SaveLayout();
}

int MikuPan_AndroidPadGetDisableLeftHalf(void)
{
    EnsureLayout();
    return g_disable_left_half ? 1 : 0;
}

void MikuPan_AndroidPadSetDisableLeftHalf(int enabled)
{
    EnsureLayout();
    g_disable_left_half = enabled != 0;
    SaveLayout();
}

float MikuPan_AndroidPadGetAimSensitivity(void)
{
    EnsureLayout();
    return g_aim_sensitivity;
}

void MikuPan_AndroidPadSetAimSensitivity(float sensitivity)
{
    EnsureLayout();
    if (std::isnan(sensitivity)) sensitivity = 1.0f;
    g_aim_sensitivity = std::clamp(sensitivity, 0.1f, 5.0f);
}

void MikuPan_AndroidPadSaveSettings(void)
{
    EnsureLayout();
    SaveLayout();
}

void MikuPan_AndroidPadProcessEvent(const SDL_Event *event)
{
    if (event == NULL) return;
    EnsureLayout();

    switch (event->type)
    {
        case SDL_EVENT_WINDOW_FOCUS_LOST:
        {
            g_synth_consumed = false;
            ClearFingers();
            ClearEditFingers();
            MikuPan_AndroidTouchReset();
            return;
        }
        case SDL_EVENT_FINGER_DOWN:
        {
            if (g_edit_mode)
            {
                const ScreenInfo sc = GetScreenInfo();
                if (sc.w <= 0.0f || sc.h <= 0.0f) return;
                const float x = event->tfinger.x * sc.w;
                const float y = event->tfinger.y * sc.h;
                if (PointInEditor(x, y)) return;
                EditFinger *slot = nullptr;
                for (EditFinger &f : g_edit_fingers)
                {
                    if (!f.active) { slot = &f; break; }
                }
                if (slot == nullptr) return;
                slot->id = event->tfinger.fingerID;
                slot->active = true;
                slot->x = x;
                slot->y = y;
                const int slot_index = EditFingerIndex(slot);
                const int item = FindItemAt(x, y, sc, g_edit_page);
                if (item >= 0)
                {
                    g_edit_selected = item;
                    if (g_edit_drag < 0)
                    {
                        g_edit_drag = slot_index;
                        g_edit_pinch = -1;
                        const float cx = x / sc.sx;
                        const float cy = y / sc.sy;
                        g_edit_drag_off_x = cx - g_items[item].x;
                        g_edit_drag_off_y = cy - g_items[item].y;
                    }
                    else if (g_edit_pinch < 0 && g_edit_drag != slot_index)
                    {
                        const EditFinger &f0 = g_edit_fingers[g_edit_drag];
                        const float dx = x - f0.x;
                        const float dy = y - f0.y;
                        g_edit_pinch_dist = std::sqrt(dx * dx + dy * dy);
                        if (g_edit_pinch_dist > 1.0f)
                        {
                            g_edit_pinch = slot_index;
                            const TouchItem &it = g_items[g_edit_selected];
                            g_edit_pinch_w = it.w;
                            g_edit_pinch_h = it.h;
                            g_edit_pinch_w2 = it.w2;
                            g_edit_pinch_h2 = it.h2;
                            g_edit_pinch_font = it.font_size;
                        }
                    }
                }
                return;
            }
            g_pad_used = false;
            const ScreenInfo sc = GetScreenInfo();
            if (sc.w <= 0.0f || sc.h <= 0.0f) return;
            const float x = event->tfinger.x * sc.w;
            const float y = event->tfinger.y * sc.h;
            if (!ControlsShown()) return;
            int item = FindItemAt(x, y, sc, g_page);
            if (item < 0 && g_disable_left_half && x < sc.w * 0.5f) return;
            if (item < 0 && g_page == PAGE_CAMERA && x < sc.w * 0.5f)
            {
                /* The camera page uses the whole right half as the view
                 * control, so the left half mirrors it for movement: any
                 * empty spot on the left lands a floating move stick. */
                item = FindMoveItem();
                if (item >= 0 && !ItemShown(item, g_page)) item = -1;
            }
            if (item < 0) return;

            if (g_items[item].behavior == B_SETTINGS)
            {
                MikuPan_UiToggleMenu();
                ClearFingers();
                return;
            }

            TouchFinger *slot = nullptr;
            for (TouchFinger &f : g_fingers)
            {
                if (!f.active) { slot = &f; break; }
            }
            if (slot == nullptr) return;
            slot->id = event->tfinger.fingerID;
            slot->active = true;
            slot->item = item;
            slot->start_x = x;
            slot->start_y = y;
            slot->x = x;
            slot->y = y;
            return;
        }
        case SDL_EVENT_FINGER_MOTION:
        {
            if (g_edit_mode)
            {
                EditFinger *f = EditFingerById(event->tfinger.fingerID);
                if (f == nullptr) return;
                const ScreenInfo sc = GetScreenInfo();
                if (sc.w <= 0.0f || sc.h <= 0.0f) return;
                f->x = event->tfinger.x * sc.w;
                f->y = event->tfinger.y * sc.h;
                return;
            }
            TouchFinger *f = FingerById(event->tfinger.fingerID);
            if (f == nullptr) return;
            const ScreenInfo sc = GetScreenInfo();
            if (sc.w <= 0.0f || sc.h <= 0.0f) return;
            f->x = event->tfinger.x * sc.w;
            f->y = event->tfinger.y * sc.h;
            return;
        }
        case SDL_EVENT_FINGER_UP:
        case SDL_EVENT_FINGER_CANCELED:
        {
            if (g_edit_mode)
            {
                EditFinger *f = EditFingerById(event->tfinger.fingerID);
                if (f == nullptr) return;
                const int index = EditFingerIndex(f);
                f->active = false;
                f->id = 0;
                if (index == g_edit_drag)
                {
                    g_edit_drag = -1;
                    g_edit_pinch = -1;
                }
                if (index == g_edit_pinch)
                {
                    g_edit_pinch = -1;
                    if (g_edit_drag >= 0 && g_edit_fingers[g_edit_drag].active
                        && g_edit_selected >= 0)
                    {
                        const ScreenInfo sc = GetScreenInfo();
                        if (sc.w > 0.0f && sc.h > 0.0f)
                        {
                            const EditFinger &f = g_edit_fingers[g_edit_drag];
                            g_edit_drag_off_x = f.x / sc.sx
                                - g_items[g_edit_selected].x;
                            g_edit_drag_off_y = f.y / sc.sy
                                - g_items[g_edit_selected].y;
                        }
                    }
                }
                return;
            }
            TouchFinger *f = FingerById(event->tfinger.fingerID);
            if (f != nullptr)
            {
                f->active = false;
                f->item = -1;
                f->id = 0;
            }
            return;
        }
        default:
            return;
    }
}

void MikuPan_AndroidPadTick(void)
{
    EnsureLayout();
    const ScreenInfo sc = GetScreenInfo();
    if (g_edit_mode)
    {
        /* Editing never sends input to the game. */
        MikuPan_AndroidTouchReset();
        for (int i = 0; i < kItemCount; ++i)
        {
            g_item_active[i] = false;
            g_item_owner[i] = -1;
        }
        for (int i = 0; i < 4; ++i) g_dpad_dirs[i] = false;
        if (sc.w > 0.0f && sc.h > 0.0f) ApplyEdit(sc);
        return;
    }

    const int page = CurrentPage();
    if (page != g_page)
    {
        g_page = page;
        ClearFingers();
    }
    if (AnyOverlayOpen())
    {
        ClearFingers();
    }

    if (sc.w <= 0.0f || sc.h <= 0.0f)
    {
        MikuPan_AndroidTouchReset();
        return;
    }
    ApplyFingers(sc);
}

void MikuPan_AndroidPadRender(void)
{
    EnsureLayout();
    const ScreenInfo sc = GetScreenInfo();
    if (sc.w <= 0.0f || sc.h <= 0.0f) return;

    ImDrawList *dl = igGetForegroundDrawList_Nil();
    if (dl == nullptr) return;

    const float th = std::max(2.0f, sc.h / 900.0f);
    /* Overlays (menu, options, save dialogs) and gamepad use hide the whole
     * virtual pad, including the 设置 button. */
    if (!ControlsShown()) return;
    for (int i = 0; i < kItemCount; ++i)
    {
        DrawItem(dl, i, sc, th);
    }
    if (g_edit_mode)
    {
        DrawEditPanel(sc);
    }
}

#endif // __ANDROID__
