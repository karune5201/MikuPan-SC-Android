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
#include "mikupan/io/mikupan_controller.h"
#include "mikupan/ui/mikupan_rml_options.h"
#include "mikupan/ui/mikupan_rml_save_load.h"
#include "mikupan/ui/mikupan_rml_save_point.h"
#include "mikupan/ui/mikupan_ui.h"
#include "mikupan/ui/mikupan_ui_theme.h"
#include "os/key_cnf.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>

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
};

struct TouchItem
{
    const char *label;
    Behavior behavior;
    float x, y, w, h;       /* rect on the 2560x1440 canvas */
    float w2, h2;           /* expanded touch area */
    unsigned page_mask;     /* bit per TouchPage */
    float font_size;        /* 0: no label */
};

/* Pages: 0 通用 1 探索 2 第一人称 3 射影机 4 影片 5 暂停 */
const TouchItem kItems[] = {
    /*  0 */ {"",         B_MOVE,       240,  824, 264, 264, 276, 276, 14,  0},
    /*  1 */ {"",         B_DPAD,       240,  824, 320, 320, 336, 336, 33,  0},
    /*  2 */ {"奔跑",     B_RUN,        284,  526, 152, 152, 160, 160,  6, 48},
    /*  3 */ {"180°",     B_TURN,       128,  296, 112, 112, 132, 132, 14, 52},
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
    /* 14 */ {"收机",     B_LOWER,     2284,  592, 118, 118, 132, 132,  8, 54},
    /* 15 */ {"",         B_AIM,       1280,    0,1280,1440,1280,1440, 12,  0},
    /* 16 */ {"确定",     B_CONFIRM,   2160,  824, 194, 194, 200, 200, 33, 58},
    /* 17 */ {"取消",     B_BACK,      2200,  530, 164, 164, 172, 172,  1, 50},
    /* 18 */ {"开始",     B_START,     2048,   66, 168,  84, 172, 124,  1, 32},
    /* 19 */ {"跳过",     B_SKIP,      2048,   66, 168,  84, 172, 124, 16, 32},
    /* 20 */ {"返回",     B_BACK,      2200,  530, 164, 164, 172, 172, 32, 50},
    /* 21 */ {"上页",     B_PREV,      2048,  228, 168,  84, 172, 124,  1, 32},
    /* 22 */ {"下页",     B_NEXT,      2288,  228, 168,  84, 172, 124,  1, 32},
};
constexpr int kItemCount = static_cast<int>(sizeof(kItems) / sizeof(kItems[0]));

constexpr int kMaxFingers = 10;

struct TouchFinger
{
    SDL_FingerID id;
    bool active;
    int item;
    float start_x, start_y;
    float x, y;
};

TouchFinger g_fingers[kMaxFingers];
bool g_pad_used = false;
int g_page = PAGE_EXPLORE;
bool g_synth_consumed = false;

bool g_item_active[kItemCount];
bool g_dpad_dirs[4];               /* up, down, left, right */
int g_item_owner[kItemCount];      /* finger index or -1 */

struct ScreenInfo
{
    float w, h;
    float s;
    float ox, oy;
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
        /* The game's 2D interface is drawn in the centred 640x448 PS2
         * viewport of the picture, so lay the touch canvas out inside that
         * same rect instead of the whole display. */
        int render_w = MikuPan_GetRenderResolutionWidth();
        int render_h = MikuPan_GetRenderResolutionHeight();
        if (render_w <= 0 || render_h <= 0)
        {
            render_w = 640;
            render_h = 448;
        }
        const float picture_aspect = (float)render_w / (float)render_h;
        float picture_w, picture_h;
        if (sc.w / sc.h > picture_aspect)
        {
            picture_h = sc.h;
            picture_w = sc.h * picture_aspect;
        }
        else
        {
            picture_w = sc.w;
            picture_h = sc.w / picture_aspect;
        }
        const float scale = std::min((float)render_w / 640.0f,
                                     (float)render_h / 448.0f);
        const float unit = picture_w / (float)render_w;
        const float ui_w = 640.0f * scale * unit;
        const float ui_h = 448.0f * scale * unit;
        const float ui_x = (sc.w - ui_w) * 0.5f;
        const float ui_y = (sc.h - ui_h) * 0.5f;

        sc.s = std::min(ui_w / kCanvasW, ui_h / kCanvasH);
        sc.ox = ui_x + (ui_w - kCanvasW * sc.s) * 0.5f;
        sc.oy = ui_y + (ui_h - kCanvasH * sc.s) * 0.5f;
    }
    return sc;
}

void ItemGeometry(const TouchItem &it, const ScreenInfo &sc,
                  float *cx, float *cy, float *hw, float *hh)
{
    *cx = sc.ox + (it.x + it.w * 0.5f) * sc.s;
    *cy = sc.oy + (it.y + it.h * 0.5f) * sc.s;
    *hw = it.w * 0.5f * sc.s;
    *hh = it.h * 0.5f * sc.s;
}

bool IsCircle(const TouchItem &it)
{
    return std::fabs(it.w - it.h) <= 0.5f;
}

bool HitItem(const TouchItem &it, const ScreenInfo &sc, float x, float y)
{
    float cx, cy, hw, hh;
    ItemGeometry(it, sc, &cx, &cy, &hw, &hh);
    const float hx = it.w2 * 0.5f * sc.s;
    const float hy = it.h2 * 0.5f * sc.s;
    const float dx = x - cx;
    const float dy = y - cy;
    if (IsCircle(it) || it.behavior == B_MOVE || it.behavior == B_DPAD)
    {
        return dx * dx + dy * dy <= hx * hx;
    }
    return std::fabs(dx) <= hx && std::fabs(dy) <= hy;
}

bool ItemShown(int index, int page)
{
    return (kItems[index].page_mask & (1u << page)) != 0;
}

int FindItemAt(float x, float y, const ScreenInfo &sc)
{
    /* Later entries win, mirroring the reference hit order. The aim zone is
     * the background of the camera view and is checked separately. */
    int hit = -1;
    for (int i = 0; i < kItemCount; ++i)
    {
        if (kItems[i].behavior == B_AIM) continue;
        if (!ItemShown(i, g_page)) continue;
        if (HitItem(kItems[i], sc, x, y)) hit = i;
    }
    if (hit >= 0) return hit;
    for (int i = 0; i < kItemCount; ++i)
    {
        if (kItems[i].behavior != B_AIM) continue;
        if (!ItemShown(i, g_page)) continue;
        if (HitItem(kItems[i], sc, x, y)) return i;
    }
    return -1;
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
    return !g_pad_used && !AnyOverlayOpen();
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
        case B_POWER:      return MIKUPAN_CONTROLLER_L1;       /* special function */
        case B_FILM:       return MIKUPAN_CONTROLLER_L3;       /* no FF1 action */
        case B_LENS:       return MIKUPAN_CONTROLLER_R3;       /* no FF1 action */
        case B_CONFIRM:    return MIKUPAN_CONTROLLER_CROSS;    /* OK (alt 5) */
        case B_BACK:       return MIKUPAN_CONTROLLER_CIRCLE;   /* cancel (alt 7) */
        case B_START:      return MIKUPAN_CONTROLLER_START;    /* start (alt 12) */
        case B_SKIP:       return MIKUPAN_CONTROLLER_START;    /* skip movie */
        case B_PREV:       return MIKUPAN_CONTROLLER_L1;       /* previous page (alt 8) */
        case B_NEXT:       return MIKUPAN_CONTROLLER_R1;       /* next page (alt 10) */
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

TouchFinger *FingerById(SDL_FingerID id)
{
    for (TouchFinger &f : g_fingers)
    {
        if (f.active && f.id == id) return &f;
    }
    return nullptr;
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

    for (int fi = 0; fi < kMaxFingers; ++fi)
    {
        const TouchFinger &f = g_fingers[fi];
        if (!f.active || f.item < 0) continue;
        const int item_index = f.item;
        const TouchItem &it = kItems[item_index];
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
                if (it.behavior == B_MOVE)
                {
                    MikuPan_AndroidTouchSetStick(MIKUPAN_STICK_LX, vx);
                    MikuPan_AndroidTouchSetStick(MIKUPAN_STICK_LY, vy);
                }
                else
                {
                    MikuPan_AndroidTouchSetStick(MIKUPAN_STICK_RX, vx);
                    MikuPan_AndroidTouchSetStick(MIKUPAN_STICK_RY, vy);
                }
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

void DrawItem(ImDrawList *dl, int index, const ScreenInfo &sc, float th)
{
    const TouchItem &it = kItems[index];
    if (!ItemShown(index, g_page)) return;

    float cx, cy, hw, hh;
    ItemGeometry(it, sc, &cx, &cy, &hw, &hh);
    const bool active = g_item_active[index];
    const float text_size = it.font_size * sc.s;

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
            return;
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
            return;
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
                    ImVec2{cx - hw, cy - hh}, ImVec2{cx + hw, cy + hh},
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
            return;
        }
    }
}

} // namespace

int MikuPan_AndroidPadConsumeUiEvent(const SDL_Event *event)
{
    if (event == NULL) return 0;
    const Uint32 type = event->type;
    if (type == SDL_EVENT_MOUSE_MOTION)
    {
        if (event->motion.which != SDL_TOUCH_MOUSEID) return 0;
        if (g_synth_consumed) return 1;
        if (!ControlsShown()) return 0;
        const ScreenInfo sc = GetScreenInfo();
        if (sc.w <= 0.0f || sc.h <= 0.0f) return 0;
        if (g_page == PAGE_CAMERA) return 1;
        return FindItemAt(event->motion.x, event->motion.y, sc) >= 0;
    }
    if (type == SDL_EVENT_MOUSE_BUTTON_DOWN || type == SDL_EVENT_MOUSE_BUTTON_UP)
    {
        if (event->button.which != SDL_TOUCH_MOUSEID) return 0;
        if (type == SDL_EVENT_MOUSE_BUTTON_DOWN)
        {
            g_synth_consumed = false;
            if (!ControlsShown()) return 0;
            /* The finder page aims with the right half of the screen; a
             * touch there must never reach the game as a left click. */
            if (g_page == PAGE_CAMERA)
            {
                g_synth_consumed = true;
                return 1;
            }
            const ScreenInfo sc = GetScreenInfo();
            if (sc.w <= 0.0f || sc.h <= 0.0f) return 0;
            if (FindItemAt(event->button.x, event->button.y, sc) >= 0)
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
    MikuPan_AndroidTouchReset();
}

void MikuPan_AndroidPadNotifyGamepadUsed(void)
{
    g_synth_consumed = false;
    g_pad_used = true;
    ClearFingers();
    MikuPan_AndroidTouchReset();
}

void MikuPan_AndroidPadProcessEvent(const SDL_Event *event)
{
    if (event == NULL) return;

    switch (event->type)
    {
        case SDL_EVENT_WINDOW_FOCUS_LOST:
        {
            g_synth_consumed = false;
            ClearFingers();
            MikuPan_AndroidTouchReset();
            return;
        }
        case SDL_EVENT_FINGER_DOWN:
        {
            g_pad_used = false;
            if (!ControlsShown()) return;
            const ScreenInfo sc = GetScreenInfo();
            if (sc.w <= 0.0f || sc.h <= 0.0f) return;
            const float x = event->tfinger.x * sc.w;
            const float y = event->tfinger.y * sc.h;
            const int item = FindItemAt(x, y, sc);
            if (item < 0) return;

            if (kItems[item].behavior == B_SETTINGS)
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

    const ScreenInfo sc = GetScreenInfo();
    if (sc.w <= 0.0f || sc.h <= 0.0f)
    {
        MikuPan_AndroidTouchReset();
        return;
    }
    ApplyFingers(sc);
}

void MikuPan_AndroidPadRender(void)
{
    const ScreenInfo sc = GetScreenInfo();
    if (sc.w <= 0.0f || sc.h <= 0.0f) return;
    if (!ControlsShown()) return;

    ImDrawList *dl = igGetForegroundDrawList_Nil();
    if (dl == nullptr) return;

    const float th = std::max(2.0f, sc.h / 900.0f);
    for (int i = 0; i < kItemCount; ++i)
    {
        DrawItem(dl, i, sc, th);
    }
}

#endif // __ANDROID__
