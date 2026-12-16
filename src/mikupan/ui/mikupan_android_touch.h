#ifndef MIKUPAN_ANDROID_TOUCH_H
#define MIKUPAN_ANDROID_TOUCH_H

#include <SDL3/SDL_events.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Android on-screen gamepad. The layout (positions, sizes, labels, per-screen
 * visibility) is copied from "零 红蝶 0.1.1": 25 controls on a 2560x1440
 * canvas, with pages 通用 / 探索 / 第一人称 / 射影机 / 影片 / 暂停. */
void MikuPan_AndroidPadProcessEvent(const SDL_Event *event);
/* Swallows the synthetic mouse events SDL generates from a finger that is
 * pressing an on-screen control, so ImGui / RML UI do not see the tap. */
int MikuPan_AndroidPadConsumeUiEvent(const SDL_Event *event);
void MikuPan_AndroidPadTick(void);
void MikuPan_AndroidPadRender(void);
void MikuPan_AndroidPadReset(void);
void MikuPan_AndroidPadNotifyGamepadUsed(void);
/* Layout editor: move, pinch/enlarge and restore the on-screen controls. */
void MikuPan_AndroidPadSetEditMode(int enabled);
int MikuPan_AndroidPadIsEditing(void);
void MikuPan_AndroidPadResetLayout(void);
/* When enabled, touches that land on the left half of the screen are
 * ignored for the on-screen controls and never reach the game. */
int MikuPan_AndroidPadGetDisableLeftHalf(void);
void MikuPan_AndroidPadSetDisableLeftHalf(int enabled);
/* Camera look (right-half swipe / aim stick) sensitivity multiplier. */
float MikuPan_AndroidPadGetAimSensitivity(void);
void MikuPan_AndroidPadSetAimSensitivity(float sensitivity);
void MikuPan_AndroidPadSaveSettings(void);

#ifdef __cplusplus
}
#endif

#endif // MIKUPAN_ANDROID_TOUCH_H
