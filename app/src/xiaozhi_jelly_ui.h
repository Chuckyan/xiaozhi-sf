#ifndef _XIAOZHI_JELLY_UI_H_
#define _XIAOZHI_JELLY_UI_H_

#include <stdbool.h>
#include <stdint.h>
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum
{
    XZ_EMO_NEUTRAL = 0,
    XZ_EMO_HAPPY,
    XZ_EMO_LAUGHING,
    XZ_EMO_LOVING,
    XZ_EMO_KISSY,
    XZ_EMO_WINKING,
    XZ_EMO_ANGRY,
    XZ_EMO_SAD,
    XZ_EMO_CRYING,
    XZ_EMO_EMBARRASSED,
    XZ_EMO_SURPRISED,
    XZ_EMO_THINKING,
    XZ_EMO_CONFUSED,
    XZ_EMO_COOL,
    XZ_EMO_RELAXED,
    XZ_EMO_DELICIOUS,
    XZ_EMO_SLEEPY,
    XZ_EMO_COUNT
} xz_emotion_t;

typedef enum
{
    XZ_VOICE_IDLE = 0,
    XZ_VOICE_LISTENING,
    XZ_VOICE_SPEAKING,
    XZ_VOICE_SLEEPING
} xz_voice_mode_t;

typedef enum
{
    XZ_WEATHER_SUNNY = 0,
    XZ_WEATHER_CLOUDY,
    XZ_WEATHER_OVERCAST,
    XZ_WEATHER_RAIN,
    XZ_WEATHER_THUNDER,
    XZ_WEATHER_SNOW,
    XZ_WEATHER_FOG,
    XZ_WEATHER_UNKNOWN
} xz_weather_cat_t;

typedef struct xz_jelly_face xz_jelly_face_t;
typedef struct xz_jelly_mini_face xz_jelly_mini_face_t;
typedef struct xz_jelly_ble_icon xz_jelly_ble_icon_t;
typedef struct xz_jelly_net_icon xz_jelly_net_icon_t;
typedef struct xz_jelly_weather_icon xz_jelly_weather_icon_t;

/* 情绪与天气解析 */
xz_emotion_t xz_emotion_from_str(const char *str);
xz_weather_cat_t xz_weather_cat_from_code(const char *code);

/* 绑定中文字体（用于 "?"、"Z" 角标等文本），传 NULL 时使用默认字体 */
void xz_jelly_ui_set_font(const lv_font_t *font);

/* 音频线程安全写入短时音量包络 (0..100)，用于驱动讲话口型张合动画 */
void xz_jelly_ui_set_audio_level(uint8_t level);

/* 主对话页：玻璃果冻猫大双眼（纯 LVGL 代码绘制，无 PNG） */
xz_jelly_face_t *xz_jelly_face_create(lv_obj_t *parent, int32_t w, int32_t h);
void xz_jelly_face_set_emotion(xz_jelly_face_t *face, xz_emotion_t emo);
void xz_jelly_face_set_emotion_str(xz_jelly_face_t *face, const char *str);
void xz_jelly_face_set_voice_mode(xz_jelly_face_t *face, xz_voice_mode_t mode);
void xz_jelly_face_set_paused(xz_jelly_face_t *face, bool paused);
lv_obj_t *xz_jelly_face_get_obj(xz_jelly_face_t *face);

/* 待机页：迷你玻璃果冻猫多表情状态徽章 */
xz_jelly_mini_face_t *xz_jelly_mini_face_create(lv_obj_t *parent, int32_t w, int32_t h);
void xz_jelly_mini_face_set_emotion(xz_jelly_mini_face_t *mini, xz_emotion_t emo);
void xz_jelly_mini_face_set_emotion_str(xz_jelly_mini_face_t *mini, const char *str);
lv_obj_t *xz_jelly_mini_face_get_obj(xz_jelly_mini_face_t *mini);

/* 纯代码玻璃果冻风状态图标 */
xz_jelly_ble_icon_t *xz_jelly_ble_icon_create(lv_obj_t *parent, int32_t size, bool show_badge);
void xz_jelly_ble_icon_set_connected(xz_jelly_ble_icon_t *icon, bool connected);
lv_obj_t *xz_jelly_ble_icon_get_obj(xz_jelly_ble_icon_t *icon);

xz_jelly_net_icon_t *xz_jelly_net_icon_create(lv_obj_t *parent, int32_t size, bool show_badge);
void xz_jelly_net_icon_set_connected(xz_jelly_net_icon_t *icon, bool connected);
lv_obj_t *xz_jelly_net_icon_get_obj(xz_jelly_net_icon_t *icon);

lv_obj_t *xz_jelly_charge_icon_create(lv_obj_t *parent, int32_t size);

xz_jelly_weather_icon_t *xz_jelly_weather_icon_create(lv_obj_t *parent, int32_t size);
void xz_jelly_weather_icon_set_category(xz_jelly_weather_icon_t *icon, xz_weather_cat_t cat);
void xz_jelly_weather_icon_set_code(xz_jelly_weather_icon_t *icon, const char *code);
lv_obj_t *xz_jelly_weather_icon_get_obj(xz_jelly_weather_icon_t *icon);

#ifdef __cplusplus
}
#endif

#endif /* _XIAOZHI_JELLY_UI_H_ */
