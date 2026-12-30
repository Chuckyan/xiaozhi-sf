#include "xiaozhi_jelly_ui.h"
#include <rtthread.h>
#include <stdlib.h>
#include <string.h>

/* ============== 颜色与情绪配色表（玻璃果冻猫 Jelly Glass） ============== */
typedef struct
{
    const char *name;
    xz_emotion_t emo;
} xz_emo_map_t;

typedef struct
{
    uint32_t eye_top;
    uint32_t eye_bot;
    uint32_t accent;
    uint8_t blush_opa;
} xz_emo_palette_t;

static const xz_emo_map_t k_emo_map[] = {
    {"neutral", XZ_EMO_NEUTRAL},
    {"happy", XZ_EMO_HAPPY},
    {"laughing", XZ_EMO_LAUGHING},
    {"funny", XZ_EMO_LAUGHING},
    {"loving", XZ_EMO_LOVING},
    {"kissy", XZ_EMO_KISSY},
    {"winking", XZ_EMO_WINKING},
    {"angry", XZ_EMO_ANGRY},
    {"sad", XZ_EMO_SAD},
    {"crying", XZ_EMO_CRYING},
    {"embarrassed", XZ_EMO_EMBARRASSED},
    {"surprised", XZ_EMO_SURPRISED},
    {"shocked", XZ_EMO_SURPRISED},
    {"thinking", XZ_EMO_THINKING},
    {"confused", XZ_EMO_CONFUSED},
    {"silly", XZ_EMO_CONFUSED},
    {"cool", XZ_EMO_COOL},
    {"confident", XZ_EMO_COOL},
    {"relaxed", XZ_EMO_RELAXED},
    {"delicious", XZ_EMO_DELICIOUS},
    {"sleepy", XZ_EMO_SLEEPY},
    {"sleep", XZ_EMO_SLEEPY},
};

static const xz_emo_palette_t k_emo_palettes[XZ_EMO_COUNT] = {
    [XZ_EMO_NEUTRAL] = {0x38BDF8, 0x2563EB, 0x2563EB, 130},
    [XZ_EMO_HAPPY] = {0xFBBF24, 0xF97316, 0xEA580C, 165},
    [XZ_EMO_LAUGHING] = {0xFCD34D, 0xF97316, 0xEA580C, 180},
    [XZ_EMO_LOVING] = {0xFB7185, 0xEC4899, 0xDB2777, 210},
    [XZ_EMO_KISSY] = {0xF472B6, 0xE11D48, 0xDB2777, 200},
    [XZ_EMO_WINKING] = {0x38BDF8, 0x6366F1, 0x4F46E5, 165},
    [XZ_EMO_ANGRY] = {0xFB7185, 0xE11D48, 0xBE123C, 195},
    [XZ_EMO_SAD] = {0x93C5FD, 0x4F46E5, 0x4338CA, 95},
    [XZ_EMO_CRYING] = {0x60A5FA, 0x2563EB, 0x1D4ED8, 120},
    [XZ_EMO_EMBARRASSED] = {0xF9A8D4, 0xF43F5E, 0xE11D48, 225},
    [XZ_EMO_SURPRISED] = {0x38BDF8, 0x0EA5E9, 0x0284C7, 140},
    [XZ_EMO_THINKING] = {0xC084FC, 0x6366F1, 0x4F46E5, 100},
    [XZ_EMO_CONFUSED] = {0xA78BFA, 0x6366F1, 0x4F46E5, 110},
    [XZ_EMO_COOL] = {0x2DD4BF, 0x0284C7, 0x0369A1, 90},
    [XZ_EMO_RELAXED] = {0x67E8F9, 0x0EA5E9, 0x0284C7, 150},
    [XZ_EMO_DELICIOUS] = {0xFBBF24, 0xFB7185, 0xE11D48, 185},
    [XZ_EMO_SLEEPY] = {0x67E8F9, 0x3B82F6, 0x2563EB, 115},
};

static volatile uint8_t s_audio_level = 0;

void xz_jelly_ui_set_audio_level(uint8_t level)
{
    if (level > 100)
        level = 100;
    s_audio_level = level;
}

xz_emotion_t xz_emotion_from_str(const char *str)
{
    if (!str || str[0] == '\0')
        return XZ_EMO_NEUTRAL;

    for (size_t i = 0; i < sizeof(k_emo_map) / sizeof(k_emo_map[0]); i++)
    {
        if (strcmp(str, k_emo_map[i].name) == 0)
            return k_emo_map[i].emo;
    }
    return XZ_EMO_NEUTRAL;
}

xz_weather_cat_t xz_weather_cat_from_code(const char *code)
{
    if (!code || code[0] == '\0')
        return XZ_WEATHER_UNKNOWN;

    int c = atoi(code);
    if (c == 99)
        return XZ_WEATHER_UNKNOWN;
    if ((c >= 0 && c <= 3) || c == 38)
        return XZ_WEATHER_SUNNY;
    if (c >= 4 && c <= 8)
        return XZ_WEATHER_CLOUDY;
    if (c == 9)
        return XZ_WEATHER_OVERCAST;
    if (c == 11 || c == 12)
        return XZ_WEATHER_THUNDER;
    if (c == 10 || (c >= 13 && c <= 19))
        return XZ_WEATHER_RAIN;
    if ((c >= 20 && c <= 25) || c == 37)
        return XZ_WEATHER_SNOW;
    if (c >= 26 && c <= 36)
        return XZ_WEATHER_FOG;
    return XZ_WEATHER_UNKNOWN;
}

/* ============== 通用轻量绘图工具 ============== */
static inline int32_t smin(int32_t a, int32_t b)
{
    return (a < b) ? a : b;
}

static inline int32_t smax(int32_t a, int32_t b)
{
    return (a > b) ? a : b;
}

static void obj_clean_base(lv_obj_t *obj)
{
    lv_obj_remove_style_all(obj);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_pad_all(obj, 0, 0);
    lv_obj_set_style_margin_all(obj, 0, 0);
}

static lv_obj_t *make_rect(lv_obj_t *parent, int32_t w, int32_t h,
                           int32_t radius, uint32_t color, lv_opa_t opa)
{
    lv_obj_t *o = lv_obj_create(parent);
    obj_clean_base(o);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_radius(o, radius, 0);
    lv_obj_set_style_bg_color(o, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(o, opa, 0);
    return o;
}

static lv_obj_t *make_arc(lv_obj_t *parent, int32_t size, int32_t width,
                          uint16_t start_deg, uint16_t end_deg,
                          uint32_t color, lv_opa_t opa)
{
    lv_obj_t *a = lv_arc_create(parent);
    lv_obj_remove_style(a, NULL, LV_PART_KNOB);
    lv_obj_remove_flag(a, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(a, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(a, size, size);
    lv_obj_set_style_bg_opa(a, LV_OPA_0, LV_PART_MAIN);
    lv_obj_set_style_border_width(a, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(a, 0, LV_PART_MAIN);
    lv_obj_set_style_arc_opa(a, LV_OPA_0, LV_PART_INDICATOR);
    lv_obj_set_style_arc_width(a, 0, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(a, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_set_style_arc_width(a, width, LV_PART_MAIN);
    lv_obj_set_style_arc_opa(a, opa, LV_PART_MAIN);
    lv_obj_set_style_arc_rounded(a, true, LV_PART_MAIN);
    lv_arc_set_rotation(a, 0);
    lv_arc_set_bg_angles(a, start_deg, end_deg);
    lv_arc_set_value(a, 0);
    return a;
}

static void obj_set_hidden(lv_obj_t *obj, bool hidden)
{
    if (!obj)
        return;
    if (hidden)
        lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
    else
        lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
}

static void set_jelly_gradient(lv_obj_t *obj, uint32_t top_col, uint32_t bot_col)
{
    lv_obj_set_style_bg_color(obj, lv_color_hex(top_col), 0);
    lv_obj_set_style_bg_grad_color(obj, lv_color_hex(bot_col), 0);
    lv_obj_set_style_bg_grad_dir(obj, LV_GRAD_DIR_VER, 0);
}

/* 创建玻璃果冻猫耳+胶囊底托 */
static lv_obj_t *make_frosted_badge(lv_obj_t *parent, int32_t w, int32_t h,
                                    int32_t radius, lv_opa_t bg_opa,
                                    int32_t border_w)
{
    lv_obj_t *b = make_rect(parent, w, h, radius, 0xFFFFFF, bg_opa);
    lv_obj_set_style_bg_grad_color(b, lv_color_hex(0xE0F2FE), 0);
    lv_obj_set_style_bg_grad_dir(b, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_border_color(b, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_width(b, border_w, 0);
    lv_obj_set_style_border_opa(b, LV_OPA_COVER, 0);
    return b;
}

/* 绘制矢量闪电（用于充电指示与雷阵雨天气） */
static lv_obj_t *build_lightning_bolt(lv_obj_t *parent, int32_t size,
                                      uint32_t color)
{
    lv_obj_t *box = make_rect(parent, size, size, 0, 0x000000, LV_OPA_0);
    int32_t w1 = smax(2, size * 36 / 100);
    int32_t h1 = smax(3, size * 48 / 100);
    int32_t bar_h = smax(2, size * 20 / 100);

    /* 上半斜段 */
    lv_obj_t *top = make_rect(box, w1, h1, smax(1, w1 / 2), color, LV_OPA_COVER);
    lv_obj_set_pos(top, size * 30 / 100, size * 6 / 100);
    /* 中间横折 */
    lv_obj_t *mid =
        make_rect(box, size * 62 / 100, bar_h, smax(1, bar_h / 2), color, LV_OPA_COVER);
    lv_obj_set_pos(mid, size * 18 / 100, size * 42 / 100);
    /* 下半斜段 */
    lv_obj_t *bot = make_rect(box, w1, h1, smax(1, w1 / 2), color, LV_OPA_COVER);
    lv_obj_set_pos(bot, size * 40 / 100, size * 46 / 100);
    /* 高光内芯 */
    lv_obj_t *tip =
        make_rect(box, smax(2, size * 22 / 100), smax(2, size * 26 / 100), 1,
                  0xFEF08A, LV_OPA_COVER);
    lv_obj_set_pos(tip, size * 46 / 100, size * 66 / 100);
    return box;
}

/* ============== 主对话页：玻璃果冻猫大双眼 ============== */
struct xz_jelly_face
{
    lv_obj_t *root;
    lv_obj_t *pill;
    lv_obj_t *ear_l;
    lv_obj_t *ear_r;
    lv_obj_t *ear_in_l;
    lv_obj_t *ear_in_r;
    lv_obj_t *cheeks[2];

    lv_obj_t *eye_box[2];      /* 正常渐变果冻眼 */
    lv_obj_t *eye_glint[2];    /* 顶部月牙反光条 */
    lv_obj_t *eye_dot[2];      /* 底部小反光点 */
    lv_obj_t *eye_arc[2];      /* 弯笑眼 / 哭眼 / 眨眼弧线 */
    lv_obj_t *brow_arc[2];     /* 生气 / 委屈 / 思考 / 惊讶眉弧 */
    lv_obj_t *shades_l;        /* 酷炫墨镜左 */
    lv_obj_t *shades_r;        /* 酷炫墨镜右 */
    lv_obj_t *shades_bridge;   /* 墨镜鼻梁 */
    lv_obj_t *shades_glint_l;
    lv_obj_t *shades_glint_r;

    lv_obj_t *mouth_arc;       /* 笑 / 撇嘴 / 放松嘴 */
    lv_obj_t *mouth_open;      /* 大笑 / 惊讶 / 亲亲嘴 */
    lv_obj_t *mouth_tongue;    /* 美味吐舌 / 大笑内舌 */
    lv_obj_t *mouth_dots[5];   /* 讲话 / 聆听 5 颗果冻气泡 */

    lv_obj_t *tear[2];         /* 委屈 / 哭泣泪滴 */
    lv_obj_t *sweat;           /* 尴尬汗滴 */
    lv_obj_t *spark[2];        /* 开心 / 爱心闪烁小星/粉点 */
    lv_obj_t *badge_label;     /* "?" / "Z" */

    lv_timer_t *timer;
    xz_emotion_t emotion;
    xz_voice_mode_t voice_mode;
    bool paused;

    int32_t w;
    int32_t h;
    int32_t pill_w;
    int32_t pill_h;
    int32_t base_pill_y;
    int32_t eye_w;
    int32_t eye_h;
    int32_t eye_x[2];
    int32_t eye_y;
    uint32_t tick;
};

static void face_apply_visuals(xz_jelly_face_t *f)
{
    if (!f)
        return;

    const xz_emo_palette_t *pal = &k_emo_palettes[f->emotion];
    int32_t pw = f->pill_w;
    int32_t ph = f->pill_h;
    int32_t cx = pw / 2;
    int32_t ew = f->eye_w;
    int32_t eh = f->eye_h;

    /* 腮红透明度与耳廓微光 */
    for (int i = 0; i < 2; i++)
    {
        lv_obj_set_style_bg_opa(f->cheeks[i], pal->blush_opa, 0);
        set_jelly_gradient(f->eye_box[i], pal->eye_top, pal->eye_bot);
        lv_obj_set_style_arc_color(f->eye_arc[i], lv_color_hex(pal->eye_bot), LV_PART_MAIN);
        lv_obj_set_style_arc_color(f->brow_arc[i], lv_color_hex(pal->accent), LV_PART_MAIN);
        set_jelly_gradient(f->mouth_dots[i], pal->eye_top, pal->eye_bot);
    }
    for (int i = 2; i < 5; i++)
    {
        set_jelly_gradient(f->mouth_dots[i], pal->eye_top, pal->eye_bot);
    }
    lv_obj_set_style_arc_color(f->mouth_arc, lv_color_hex(pal->accent), LV_PART_MAIN);
    lv_obj_set_style_bg_color(f->mouth_open, lv_color_hex(pal->accent), 0);

    /* 默认隐藏所有覆盖件 */
    for (int i = 0; i < 2; i++)
    {
        obj_set_hidden(f->eye_box[i], false);
        obj_set_hidden(f->eye_arc[i], true);
        obj_set_hidden(f->brow_arc[i], true);
        obj_set_hidden(f->tear[i], true);
        obj_set_hidden(f->spark[i], true);
        lv_obj_set_size(f->eye_box[i], ew, eh);
        lv_obj_set_style_radius(f->eye_box[i], ew / 2, 0);
        lv_obj_set_pos(f->eye_box[i], f->eye_x[i], f->eye_y);
        obj_set_hidden(f->eye_glint[i], false);
        obj_set_hidden(f->eye_dot[i], false);
    }
    obj_set_hidden(f->shades_l, true);
    obj_set_hidden(f->shades_r, true);
    obj_set_hidden(f->shades_bridge, true);
    obj_set_hidden(f->shades_glint_l, true);
    obj_set_hidden(f->shades_glint_r, true);
    obj_set_hidden(f->mouth_arc, true);
    obj_set_hidden(f->mouth_open, true);
    obj_set_hidden(f->mouth_tongue, true);
    obj_set_hidden(f->sweat, true);
    obj_set_hidden(f->badge_label, true);
    for (int i = 0; i < 5; i++)
        obj_set_hidden(f->mouth_dots[i], true);

    xz_emotion_t eff_emo = f->emotion;
    if (f->voice_mode == XZ_VOICE_SLEEPING)
        eff_emo = XZ_EMO_SLEEPY;

    /* ---- 眼睛形态配置 ---- */
    switch (eff_emo)
    {
    case XZ_EMO_HAPPY:
    case XZ_EMO_LAUGHING:
    case XZ_EMO_DELICIOUS:
        for (int i = 0; i < 2; i++)
        {
            obj_set_hidden(f->eye_box[i], true);
            obj_set_hidden(f->eye_arc[i], false);
            lv_arc_set_bg_angles(f->eye_arc[i], 200, 340);
            lv_obj_set_pos(f->eye_arc[i], f->eye_x[i] - 3, f->eye_y + 2);
        }
        if (eff_emo == XZ_EMO_HAPPY || eff_emo == XZ_EMO_LAUGHING)
        {
            obj_set_hidden(f->spark[0], false);
            obj_set_hidden(f->spark[1], false);
            lv_obj_set_style_bg_color(f->spark[0], lv_color_hex(0xFCD34D), 0);
            lv_obj_set_style_bg_color(f->spark[1], lv_color_hex(0xFCD34D), 0);
        }
        break;

    case XZ_EMO_LOVING:
        for (int i = 0; i < 2; i++)
        {
            lv_obj_set_size(f->eye_box[i], ew + 4, eh - 2);
            lv_obj_set_style_radius(f->eye_box[i], (eh - 2) / 2, 0);
            lv_obj_set_pos(f->eye_box[i], f->eye_x[i] - 2, f->eye_y + 1);
            obj_set_hidden(f->spark[i], false);
            lv_obj_set_style_bg_color(f->spark[i], lv_color_hex(0xFB7185), 0);
        }
        break;

    case XZ_EMO_KISSY:
        obj_set_hidden(f->eye_box[1], true);
        obj_set_hidden(f->eye_arc[1], false);
        lv_arc_set_bg_angles(f->eye_arc[1], 200, 340);
        lv_obj_set_pos(f->eye_arc[1], f->eye_x[1] - 3, f->eye_y + 2);
        obj_set_hidden(f->spark[1], false);
        lv_obj_set_style_bg_color(f->spark[1], lv_color_hex(0xFB7185), 0);
        break;

    case XZ_EMO_WINKING:
        obj_set_hidden(f->eye_box[1], true);
        obj_set_hidden(f->eye_arc[1], false);
        lv_arc_set_bg_angles(f->eye_arc[1], 200, 340);
        lv_obj_set_pos(f->eye_arc[1], f->eye_x[1] - 3, f->eye_y + 2);
        obj_set_hidden(f->spark[1], false);
        lv_obj_set_style_bg_color(f->spark[1], lv_color_hex(0xFCD34D), 0);
        break;

    case XZ_EMO_ANGRY:
        for (int i = 0; i < 2; i++)
        {
            lv_obj_set_size(f->eye_box[i], ew, eh - 8);
            lv_obj_set_style_radius(f->eye_box[i], ew / 2, 0);
            lv_obj_set_pos(f->eye_box[i], f->eye_x[i], f->eye_y + 7);
            obj_set_hidden(f->brow_arc[i], false);
            lv_obj_set_pos(f->brow_arc[i], f->eye_x[i] - 3, f->eye_y - 12);
        }
        lv_arc_set_bg_angles(f->brow_arc[0], 280, 345);
        lv_arc_set_bg_angles(f->brow_arc[1], 195, 260);
        break;

    case XZ_EMO_SAD:
        for (int i = 0; i < 2; i++)
        {
            lv_obj_set_pos(f->eye_box[i], f->eye_x[i], f->eye_y + 3);
            obj_set_hidden(f->brow_arc[i], false);
            lv_obj_set_pos(f->brow_arc[i], f->eye_x[i] - 3, f->eye_y - 13);
            obj_set_hidden(f->tear[i], i == 0);
        }
        lv_arc_set_bg_angles(f->brow_arc[0], 200, 260);
        lv_arc_set_bg_angles(f->brow_arc[1], 280, 340);
        break;

    case XZ_EMO_CRYING:
        for (int i = 0; i < 2; i++)
        {
            obj_set_hidden(f->eye_box[i], true);
            obj_set_hidden(f->eye_arc[i], false);
            lv_arc_set_bg_angles(f->eye_arc[i], 25, 155);
            lv_obj_set_pos(f->eye_arc[i], f->eye_x[i] - 3, f->eye_y - 2);
            obj_set_hidden(f->tear[i], false);
        }
        break;

    case XZ_EMO_EMBARRASSED:
        for (int i = 0; i < 2; i++)
        {
            lv_obj_set_size(f->eye_box[i], ew - 2, eh - 6);
            lv_obj_set_style_radius(f->eye_box[i], (ew - 2) / 2, 0);
            lv_obj_set_pos(f->eye_box[i], f->eye_x[i] + 3, f->eye_y + 4);
        }
        obj_set_hidden(f->sweat, false);
        break;

    case XZ_EMO_SURPRISED:
        for (int i = 0; i < 2; i++)
        {
            lv_obj_set_size(f->eye_box[i], ew + 4, eh + 4);
            lv_obj_set_style_radius(f->eye_box[i], (ew + 4) / 2, 0);
            lv_obj_set_pos(f->eye_box[i], f->eye_x[i] - 2, f->eye_y - 3);
            obj_set_hidden(f->brow_arc[i], false);
            lv_arc_set_bg_angles(f->brow_arc[i], 210, 330);
            lv_obj_set_pos(f->brow_arc[i], f->eye_x[i] - 3, f->eye_y - 16);
        }
        break;

    case XZ_EMO_THINKING:
    case XZ_EMO_CONFUSED:
        for (int i = 0; i < 2; i++)
        {
            lv_obj_set_pos(f->eye_box[i], f->eye_x[i] + 6, f->eye_y - 3);
        }
        obj_set_hidden(f->brow_arc[1], false);
        lv_arc_set_bg_angles(f->brow_arc[1], 210, 325);
        lv_obj_set_pos(f->brow_arc[1], f->eye_x[1] + 2, f->eye_y - 15);
        lv_label_set_text(f->badge_label, "?");
        lv_obj_set_style_text_color(f->badge_label, lv_color_hex(pal->accent), 0);
        obj_set_hidden(f->badge_label, false);
        break;

    case XZ_EMO_COOL:
        for (int i = 0; i < 2; i++)
            obj_set_hidden(f->eye_box[i], true);
        obj_set_hidden(f->shades_l, false);
        obj_set_hidden(f->shades_r, false);
        obj_set_hidden(f->shades_bridge, false);
        obj_set_hidden(f->shades_glint_l, false);
        obj_set_hidden(f->shades_glint_r, false);
        break;

    case XZ_EMO_RELAXED:
        for (int i = 0; i < 2; i++)
        {
            lv_obj_set_size(f->eye_box[i], ew + 4, 9);
            lv_obj_set_style_radius(f->eye_box[i], 5, 0);
            lv_obj_set_pos(f->eye_box[i], f->eye_x[i] - 2, f->eye_y + eh / 2 - 3);
            obj_set_hidden(f->eye_glint[i], true);
            obj_set_hidden(f->eye_dot[i], true);
        }
        break;

    case XZ_EMO_SLEEPY:
        for (int i = 0; i < 2; i++)
        {
            lv_obj_set_size(f->eye_box[i], ew + 4, 8);
            lv_obj_set_style_radius(f->eye_box[i], 4, 0);
            lv_obj_set_pos(f->eye_box[i], f->eye_x[i] - 2, f->eye_y + eh / 2 - 2);
            obj_set_hidden(f->eye_glint[i], true);
            obj_set_hidden(f->eye_dot[i], true);
        }
        lv_label_set_text(f->badge_label, "Z");
        lv_obj_set_style_text_color(f->badge_label, lv_color_hex(pal->eye_bot), 0);
        obj_set_hidden(f->badge_label, false);
        break;

    case XZ_EMO_NEUTRAL:
    default:
        break;
    }

    /* ---- 嘴巴与语音气泡配置 ---- */
    if (f->voice_mode == XZ_VOICE_SPEAKING || f->voice_mode == XZ_VOICE_LISTENING)
    {
        for (int i = 0; i < 5; i++)
            obj_set_hidden(f->mouth_dots[i], false);
        return;
    }

    int32_t mouth_y = ph * 62 / 100;
    switch (eff_emo)
    {
    case XZ_EMO_LAUGHING:
        lv_obj_set_size(f->mouth_open, 24, 16);
        lv_obj_set_style_radius(f->mouth_open, 8, 0);
        lv_obj_set_pos(f->mouth_open, cx - 12, mouth_y + 2);
        obj_set_hidden(f->mouth_open, false);
        lv_obj_set_size(f->mouth_tongue, 14, 7);
        lv_obj_set_pos(f->mouth_tongue, cx - 7, mouth_y + 10);
        obj_set_hidden(f->mouth_tongue, false);
        break;

    case XZ_EMO_DELICIOUS:
        lv_arc_set_bg_angles(f->mouth_arc, 25, 155);
        lv_obj_set_pos(f->mouth_arc, cx - 13, mouth_y - 6);
        obj_set_hidden(f->mouth_arc, false);
        lv_obj_set_size(f->mouth_tongue, 10, 9);
        lv_obj_set_pos(f->mouth_tongue, cx + 2, mouth_y + 10);
        obj_set_hidden(f->mouth_tongue, false);
        break;

    case XZ_EMO_ANGRY:
    case XZ_EMO_SAD:
    case XZ_EMO_CRYING:
        lv_arc_set_bg_angles(f->mouth_arc, 205, 335);
        lv_obj_set_pos(f->mouth_arc, cx - 13, mouth_y + 5);
        obj_set_hidden(f->mouth_arc, false);
        break;

    case XZ_EMO_SURPRISED:
    case XZ_EMO_SLEEPY:
        lv_obj_set_size(f->mouth_open, 12, 12);
        lv_obj_set_style_radius(f->mouth_open, 6, 0);
        lv_obj_set_pos(f->mouth_open, cx - 6, mouth_y + 4);
        obj_set_hidden(f->mouth_open, false);
        break;

    case XZ_EMO_KISSY:
        lv_obj_set_size(f->mouth_open, 9, 9);
        lv_obj_set_style_radius(f->mouth_open, 5, 0);
        lv_obj_set_pos(f->mouth_open, cx - 2, mouth_y + 5);
        obj_set_hidden(f->mouth_open, false);
        break;

    case XZ_EMO_THINKING:
    case XZ_EMO_CONFUSED:
    case XZ_EMO_EMBARRASSED:
        lv_obj_set_size(f->mouth_open, 10, 6);
        lv_obj_set_style_radius(f->mouth_open, 3, 0);
        lv_obj_set_pos(f->mouth_open, cx + 2, mouth_y + 6);
        obj_set_hidden(f->mouth_open, false);
        break;

    default:
        lv_arc_set_bg_angles(f->mouth_arc, 25, 155);
        lv_obj_set_pos(f->mouth_arc, cx - 13, mouth_y - 6);
        obj_set_hidden(f->mouth_arc, false);
        break;
    }
}

static void face_anim_timer_cb(lv_timer_t *timer)
{
    xz_jelly_face_t *f = (xz_jelly_face_t *)lv_timer_get_user_data(timer);
    if (!f || f->paused)
        return;

    f->tick++;
    uint32_t t = f->tick;

    /* 1. 轻柔呼吸上下浮动 (±2px) */
    int32_t bob = ((t / 12) % 4 == 1) ? -2 : (((t / 12) % 4 == 3) ? 1 : 0);
    lv_obj_set_y(f->pill, f->base_pill_y + bob);

    /* 2. 自然眨眼（仅针对显示中的果冻眼状态） */
    bool can_blink = (f->voice_mode != XZ_VOICE_SLEEPING) &&
                     (f->emotion == XZ_EMO_NEUTRAL || f->emotion == XZ_EMO_LOVING ||
                      f->emotion == XZ_EMO_SAD || f->emotion == XZ_EMO_THINKING ||
                      f->emotion == XZ_EMO_CONFUSED || f->emotion == XZ_EMO_SURPRISED ||
                      f->emotion == XZ_EMO_EMBARRASSED || f->emotion == XZ_EMO_WINKING);
    if (can_blink)
    {
        uint32_t phase = t % 60; /* ~3.6 秒眨眼一次 */
        int32_t target_h = f->eye_h;
        if (f->emotion == XZ_EMO_SURPRISED)
            target_h = f->eye_h + 4;
        else if (f->emotion == XZ_EMO_EMBARRASSED)
            target_h = f->eye_h - 6;

        bool blinking = (phase == 56 || phase == 57);
        int32_t cur_h = blinking ? 6 : target_h;
        int32_t cur_y = f->eye_y + (f->eye_h - cur_h) / 2;
        int eyes_cnt = (f->emotion == XZ_EMO_WINKING) ? 1 : 2;
        for (int i = 0; i < eyes_cnt; i++)
        {
            if (lv_obj_has_flag(f->eye_box[i], LV_OBJ_FLAG_HIDDEN))
                continue;
            lv_obj_set_height(f->eye_box[i], cur_h);
            lv_obj_set_y(f->eye_box[i], cur_y);
            obj_set_hidden(f->eye_glint[i], blinking);
            obj_set_hidden(f->eye_dot[i], blinking);
        }
    }

    /* 3. 讲话 / 聆听时 5 颗果冻气泡随实时 PCM 音量律动 */
    if (f->voice_mode == XZ_VOICE_SPEAKING || f->voice_mode == XZ_VOICE_LISTENING)
    {
        static const uint8_t k_weights[5] = {55, 85, 100, 85, 55};
        int32_t amp = (f->voice_mode == XZ_VOICE_SPEAKING)
                          ? smax((int32_t)s_audio_level, 28)
                          : 35;
        int32_t base_y = f->pill_h * 74 / 100;
        int32_t cx = f->pill_w / 2;
        int32_t gap = 12;

        for (int i = 0; i < 5; i++)
        {
            uint32_t wphase = (t * 2 + i * 3) % 8;
            int32_t wave = (wphase < 4) ? (int32_t)wphase : (8 - (int32_t)wphase);
            int32_t d = 6 + (amp * k_weights[i]) / 1050 + wave;
            if (d > 16)
                d = 16;
            if (d < 6)
                d = 6;
            lv_obj_set_size(f->mouth_dots[i], d, d);
            lv_obj_set_style_radius(f->mouth_dots[i], d / 2, 0);
            lv_obj_set_pos(f->mouth_dots[i], cx + (i - 2) * gap - d / 2, base_y - d / 2);
        }
    }

    /* 4. 眼泪下落 / Zzz 上浮 / 星星轻闪 */
    if (f->emotion == XZ_EMO_SAD || f->emotion == XZ_EMO_CRYING)
    {
        int32_t dy = (int32_t)((t % 12) * 1);
        for (int i = 0; i < 2; i++)
        {
            if (!lv_obj_has_flag(f->tear[i], LV_OBJ_FLAG_HIDDEN))
                lv_obj_set_y(f->tear[i], f->eye_y + f->eye_h + 2 + dy);
        }
    }
    if (f->emotion == XZ_EMO_SLEEPY || f->voice_mode == XZ_VOICE_SLEEPING ||
        f->emotion == XZ_EMO_THINKING || f->emotion == XZ_EMO_CONFUSED)
    {
        int32_t shift = ((t / 6) % 2 == 0) ? 0 : -4;
        lv_obj_set_y(f->badge_label, f->pill_h * 12 / 100 + shift);
    }
}

xz_jelly_face_t *xz_jelly_face_create(lv_obj_t *parent, int32_t w, int32_t h)
{
    xz_jelly_face_t *f = (xz_jelly_face_t *)rt_calloc(1, sizeof(xz_jelly_face_t));
    if (!f)
        return NULL;

    f->w = w;
    f->h = h;
    f->pill_w = w - 6;
    f->pill_h = h - 14;
    f->base_pill_y = 12;
    f->eye_w = smax(22, f->pill_w * 19 / 100);
    f->eye_h = smax(28, f->pill_h * 46 / 100);
    f->eye_x[0] = f->pill_w * 30 / 100 - f->eye_w / 2;
    f->eye_x[1] = f->pill_w * 70 / 100 - f->eye_w / 2;
    f->eye_y = f->pill_h * 22 / 100;
    f->emotion = XZ_EMO_NEUTRAL;
    f->voice_mode = XZ_VOICE_IDLE;

    f->root = make_rect(parent, w, h, 0, 0x000000, LV_OPA_0);

    /* 可爱猫耳（放在主胶囊后面的两侧顶部） */
    int32_t ear_sz = smax(20, f->pill_h * 34 / 100);
    f->ear_l = make_frosted_badge(f->root, ear_sz, ear_sz, 10, 195, 2);
    lv_obj_set_pos(f->ear_l, f->pill_w * 18 / 100, 2);
    f->ear_r = make_frosted_badge(f->root, ear_sz, ear_sz, 10, 195, 2);
    lv_obj_set_pos(f->ear_r, f->pill_w * 82 / 100 - ear_sz + 6, 2);

    f->ear_in_l = make_rect(f->ear_l, ear_sz / 2, ear_sz / 2, ear_sz / 4, 0xFDA4AF, 150);
    lv_obj_align(f->ear_in_l, LV_ALIGN_TOP_MID, 0, 5);
    f->ear_in_r = make_rect(f->ear_r, ear_sz / 2, ear_sz / 2, ear_sz / 4, 0xFDA4AF, 150);
    lv_obj_align(f->ear_in_r, LV_ALIGN_TOP_MID, 0, 5);

    /* 乳白冰透主胶囊 */
    f->pill = make_frosted_badge(f->root, f->pill_w, f->pill_h,
                                 f->pill_h / 2 - 4, 178, 2);
    lv_obj_set_pos(f->pill, 3, f->base_pill_y);

    /* 腮红 */
    int32_t cw = smax(14, f->pill_w * 11 / 100);
    int32_t ch = smax(7, f->pill_h * 11 / 100);
    f->cheeks[0] = make_rect(f->pill, cw, ch, ch / 2, 0xFDA4AF, 130);
    lv_obj_set_pos(f->cheeks[0], f->pill_w * 12 / 100, f->pill_h * 60 / 100);
    f->cheeks[1] = make_rect(f->pill, cw, ch, ch / 2, 0xFDA4AF, 130);
    lv_obj_set_pos(f->cheeks[1], f->pill_w * 88 / 100 - cw, f->pill_h * 60 / 100);

    /* 渐变果冻双眼 + 高光 + 弧线眼 + 眉弧 + 装饰点 */
    for (int i = 0; i < 2; i++)
    {
        f->eye_box[i] = make_rect(f->pill, f->eye_w, f->eye_h,
                                  f->eye_w / 2, 0x38BDF8, LV_OPA_COVER);
        lv_obj_set_pos(f->eye_box[i], f->eye_x[i], f->eye_y);
        lv_obj_set_style_border_color(f->eye_box[i], lv_color_hex(0xFFFFFF), 0);
        lv_obj_set_style_border_width(f->eye_box[i], 2, 0);

        /* 顶部月牙高光 */
        int32_t gw = smax(10, f->eye_w * 48 / 100);
        f->eye_glint[i] = make_rect(f->eye_box[i], gw, 5, 3, 0xFFFFFF, 225);
        lv_obj_align(f->eye_glint[i], LV_ALIGN_TOP_MID, -2, 5);

        /* 底部反光小点 */
        f->eye_dot[i] = make_rect(f->eye_box[i], 6, 6, 3, 0xFFFFFF, 185);
        lv_obj_align(f->eye_dot[i], LV_ALIGN_BOTTOM_RIGHT, -6, -6);

        /* 弧线眼（开心/眨眼/哭泣） */
        f->eye_arc[i] = make_arc(f->pill, f->eye_w + 6, 6, 200, 340, 0x2563EB, LV_OPA_COVER);
        lv_obj_set_pos(f->eye_arc[i], f->eye_x[i] - 3, f->eye_y + 2);

        /* 眉毛弧（生气/委屈/思考/惊讶） */
        f->brow_arc[i] = make_arc(f->pill, f->eye_w + 6, 4, 210, 330, 0x2563EB, LV_OPA_COVER);
        lv_obj_set_pos(f->brow_arc[i], f->eye_x[i] - 3, f->eye_y - 12);

        /* 眼泪 */
        f->tear[i] = make_rect(f->pill, 7, 10, 4, 0x38BDF8, 225);
        lv_obj_set_style_border_color(f->tear[i], lv_color_hex(0xFFFFFF), 0);
        lv_obj_set_style_border_width(f->tear[i], 1, 0);
        lv_obj_set_pos(f->tear[i], f->eye_x[i] + f->eye_w / 2 - 4, f->eye_y + f->eye_h + 2);

        /* 星星/粉心闪烁点 */
        f->spark[i] = make_rect(f->pill, 8, 8, 4, 0xFCD34D, LV_OPA_COVER);
        lv_obj_set_pos(f->spark[i], i == 0 ? f->pill_w * 12 / 100 : f->pill_w * 84 / 100,
                       f->pill_h * 16 / 100);
    }

    /* 酷炫墨镜 */
    int32_t sw = f->eye_w + 18;
    int32_t sh = smax(22, f->eye_h * 64 / 100);
    f->shades_l = make_rect(f->pill, sw, sh, 10, 0x0EA5E9, LV_OPA_COVER);
    set_jelly_gradient(f->shades_l, 0x2DD4BF, 0x0284C7);
    lv_obj_set_style_border_color(f->shades_l, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_width(f->shades_l, 2, 0);
    lv_obj_set_pos(f->shades_l, f->eye_x[0] - 9, f->eye_y + 4);

    f->shades_r = make_rect(f->pill, sw, sh, 10, 0x0EA5E9, LV_OPA_COVER);
    set_jelly_gradient(f->shades_r, 0x2DD4BF, 0x0284C7);
    lv_obj_set_style_border_color(f->shades_r, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_width(f->shades_r, 2, 0);
    lv_obj_set_pos(f->shades_r, f->eye_x[1] - 9, f->eye_y + 4);

    f->shades_bridge = make_rect(f->pill, 22, 5, 2, 0x0369A1, LV_OPA_COVER);
    lv_obj_set_pos(f->shades_bridge, f->pill_w / 2 - 11, f->eye_y + sh / 2 + 1);

    f->shades_glint_l = make_rect(f->shades_l, sw / 2, 4, 2, 0xFFFFFF, 210);
    lv_obj_align(f->shades_glint_l, LV_ALIGN_TOP_MID, 0, 4);
    f->shades_glint_r = make_rect(f->shades_r, sw / 2, 4, 2, 0xFFFFFF, 210);
    lv_obj_align(f->shades_glint_r, LV_ALIGN_TOP_MID, 0, 4);

    /* 嘴巴 */
    f->mouth_arc = make_arc(f->pill, 26, 4, 25, 155, 0x2563EB, LV_OPA_COVER);
    f->mouth_open = make_rect(f->pill, 22, 14, 7, 0xEA580C, LV_OPA_COVER);
    f->mouth_tongue = make_rect(f->pill, 12, 7, 4, 0xFDA4AF, LV_OPA_COVER);

    for (int i = 0; i < 5; i++)
    {
        f->mouth_dots[i] = make_rect(f->pill, 8, 8, 4, 0x38BDF8, LV_OPA_COVER);
        lv_obj_set_pos(f->mouth_dots[i], f->pill_w / 2 + (i - 2) * 12 - 4,
                       f->pill_h * 74 / 100 - 4);
    }

    /* 汗滴与 "?" / "Z" 角标 */
    f->sweat = make_rect(f->pill, 7, 11, 4, 0x7DD3FC, 235);
    lv_obj_set_style_border_color(f->sweat, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_width(f->sweat, 1, 0);
    lv_obj_set_pos(f->sweat, f->pill_w * 82 / 100, f->pill_h * 18 / 100);

    f->badge_label = lv_label_create(f->pill);
    lv_label_set_text(f->badge_label, "Z");
    lv_obj_set_style_text_color(f->badge_label, lv_color_hex(0x4F46E5), 0);
    lv_obj_set_pos(f->badge_label, f->pill_w * 86 / 100, f->pill_h * 12 / 100);

    face_apply_visuals(f);
    f->timer = lv_timer_create(face_anim_timer_cb, 60, f);
    return f;
}

void xz_jelly_face_set_emotion(xz_jelly_face_t *face, xz_emotion_t emo)
{
    if (!face || emo >= XZ_EMO_COUNT)
        return;
    face->emotion = emo;
    face_apply_visuals(face);
}

void xz_jelly_face_set_emotion_str(xz_jelly_face_t *face, const char *str)
{
    xz_jelly_face_set_emotion(face, xz_emotion_from_str(str));
}

void xz_jelly_face_set_voice_mode(xz_jelly_face_t *face, xz_voice_mode_t mode)
{
    if (!face || face->voice_mode == mode)
        return;
    face->voice_mode = mode;
    face_apply_visuals(face);
}

void xz_jelly_face_set_paused(xz_jelly_face_t *face, bool paused)
{
    if (!face || face->paused == paused)
        return;
    face->paused = paused;
    if (face->timer)
    {
        if (paused)
            lv_timer_pause(face->timer);
        else
            lv_timer_resume(face->timer);
    }
}

lv_obj_t *xz_jelly_face_get_obj(xz_jelly_face_t *face)
{
    return face ? face->root : NULL;
}

/* ============== 待机页：迷你玻璃果冻猫多表情徽章 ============== */
struct xz_jelly_mini_face
{
    lv_obj_t *root;
    lv_obj_t *pill;
    lv_obj_t *eye[2];
    lv_obj_t *eye_arc[2];
    lv_obj_t *mouth;
    lv_obj_t *mouth_arc;
    lv_obj_t *cheek[2];
    lv_obj_t *badge;
    int32_t w;
    int32_t h;
    xz_emotion_t emotion;
};

static void mini_apply(xz_jelly_mini_face_t *m)
{
    if (!m)
        return;

    const xz_emo_palette_t *pal = &k_emo_palettes[m->emotion];
    int32_t pw = m->w;
    int32_t ph = m->h - 3;

    for (int i = 0; i < 2; i++)
    {
        obj_set_hidden(m->eye[i], false);
        obj_set_hidden(m->eye_arc[i], true);
        lv_obj_set_size(m->eye[i], 5, 7);
        lv_obj_set_style_radius(m->eye[i], 3, 0);
        lv_obj_set_pos(m->eye[i], (i == 0) ? (pw / 2 - 7) : (pw / 2 + 2), ph * 26 / 100);
        set_jelly_gradient(m->eye[i], pal->eye_top, pal->eye_bot);
        lv_obj_set_style_arc_color(m->eye_arc[i], lv_color_hex(pal->eye_bot), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(m->cheek[i], pal->blush_opa, 0);
    }
    obj_set_hidden(m->mouth, true);
    obj_set_hidden(m->mouth_arc, true);
    obj_set_hidden(m->badge, true);
    lv_obj_set_style_arc_color(m->mouth_arc, lv_color_hex(pal->accent), LV_PART_MAIN);
    lv_obj_set_style_bg_color(m->mouth, lv_color_hex(pal->accent), 0);

    switch (m->emotion)
    {
    case XZ_EMO_HAPPY:
    case XZ_EMO_LAUGHING:
    case XZ_EMO_DELICIOUS:
        for (int i = 0; i < 2; i++)
        {
            obj_set_hidden(m->eye[i], true);
            obj_set_hidden(m->eye_arc[i], false);
            lv_arc_set_bg_angles(m->eye_arc[i], 200, 340);
        }
        lv_arc_set_bg_angles(m->mouth_arc, 25, 155);
        lv_obj_set_pos(m->mouth_arc, pw / 2 - 4, ph * 56 / 100 - 3);
        obj_set_hidden(m->mouth_arc, false);
        break;

    case XZ_EMO_WINKING:
    case XZ_EMO_KISSY:
        obj_set_hidden(m->eye[1], true);
        obj_set_hidden(m->eye_arc[1], false);
        lv_arc_set_bg_angles(m->eye_arc[1], 200, 340);
        obj_set_hidden(m->mouth, false);
        lv_obj_set_size(m->mouth, 4, 4);
        lv_obj_set_style_radius(m->mouth, 2, 0);
        lv_obj_set_pos(m->mouth, pw / 2 - 2, ph * 64 / 100);
        break;

    case XZ_EMO_LOVING:
        for (int i = 0; i < 2; i++)
        {
            lv_obj_set_size(m->eye[i], 6, 6);
            lv_obj_set_style_radius(m->eye[i], 3, 0);
        }
        lv_arc_set_bg_angles(m->mouth_arc, 25, 155);
        lv_obj_set_pos(m->mouth_arc, pw / 2 - 4, ph * 56 / 100 - 3);
        obj_set_hidden(m->mouth_arc, false);
        break;

    case XZ_EMO_ANGRY:
        for (int i = 0; i < 2; i++)
        {
            lv_obj_set_size(m->eye[i], 6, 4);
            lv_obj_set_style_radius(m->eye[i], 2, 0);
            lv_obj_set_y(m->eye[i], ph * 34 / 100);
        }
        lv_arc_set_bg_angles(m->mouth_arc, 200, 340);
        lv_obj_set_pos(m->mouth_arc, pw / 2 - 4, ph * 68 / 100);
        obj_set_hidden(m->mouth_arc, false);
        break;

    case XZ_EMO_SAD:
    case XZ_EMO_CRYING:
        for (int i = 0; i < 2; i++)
        {
            obj_set_hidden(m->eye[i], true);
            obj_set_hidden(m->eye_arc[i], false);
            lv_arc_set_bg_angles(m->eye_arc[i], 20, 160);
        }
        lv_arc_set_bg_angles(m->mouth_arc, 205, 335);
        lv_obj_set_pos(m->mouth_arc, pw / 2 - 4, ph * 68 / 100);
        obj_set_hidden(m->mouth_arc, false);
        obj_set_hidden(m->badge, false);
        lv_obj_set_style_bg_color(m->badge, lv_color_hex(0x38BDF8), 0);
        break;

    case XZ_EMO_COOL:
        for (int i = 0; i < 2; i++)
        {
            lv_obj_set_size(m->eye[i], 8, 5);
            lv_obj_set_style_radius(m->eye[i], 2, 0);
            lv_obj_set_pos(m->eye[i], (i == 0) ? (pw / 2 - 9) : (pw / 2 + 1), ph * 30 / 100);
        }
        lv_arc_set_bg_angles(m->mouth_arc, 25, 155);
        lv_obj_set_pos(m->mouth_arc, pw / 2 - 4, ph * 56 / 100 - 3);
        obj_set_hidden(m->mouth_arc, false);
        break;

    case XZ_EMO_SLEEPY:
    case XZ_EMO_RELAXED:
        for (int i = 0; i < 2; i++)
        {
            lv_obj_set_size(m->eye[i], 6, 2);
            lv_obj_set_style_radius(m->eye[i], 1, 0);
            lv_obj_set_y(m->eye[i], ph * 40 / 100);
        }
        obj_set_hidden(m->mouth, false);
        lv_obj_set_size(m->mouth, 3, 3);
        lv_obj_set_style_radius(m->mouth, 2, 0);
        lv_obj_set_pos(m->mouth, pw / 2 - 1, ph * 64 / 100);
        if (m->emotion == XZ_EMO_SLEEPY)
        {
            obj_set_hidden(m->badge, false);
            lv_obj_set_style_bg_color(m->badge, lv_color_hex(0x60A5FA), 0);
        }
        break;

    case XZ_EMO_SURPRISED:
        for (int i = 0; i < 2; i++)
        {
            lv_obj_set_size(m->eye[i], 6, 8);
            lv_obj_set_style_radius(m->eye[i], 3, 0);
        }
        obj_set_hidden(m->mouth, false);
        lv_obj_set_size(m->mouth, 5, 5);
        lv_obj_set_style_radius(m->mouth, 3, 0);
        lv_obj_set_pos(m->mouth, pw / 2 - 2, ph * 62 / 100);
        break;

    case XZ_EMO_THINKING:
    case XZ_EMO_CONFUSED:
        for (int i = 0; i < 2; i++)
            lv_obj_set_pos(m->eye[i], (i == 0) ? (pw / 2 - 6) : (pw / 2 + 3), ph * 24 / 100);
        obj_set_hidden(m->mouth, false);
        lv_obj_set_size(m->mouth, 5, 2);
        lv_obj_set_style_radius(m->mouth, 1, 0);
        lv_obj_set_pos(m->mouth, pw / 2 - 2, ph * 68 / 100);
        obj_set_hidden(m->badge, false);
        lv_obj_set_style_bg_color(m->badge, lv_color_hex(0x8B5CF6), 0);
        break;

    case XZ_EMO_EMBARRASSED:
        obj_set_hidden(m->badge, false);
        lv_obj_set_style_bg_color(m->badge, lv_color_hex(0x7DD3FC), 0);
        /* fall through */
    case XZ_EMO_NEUTRAL:
    default:
        lv_arc_set_bg_angles(m->mouth_arc, 25, 155);
        lv_obj_set_pos(m->mouth_arc, pw / 2 - 4, ph * 56 / 100 - 3);
        obj_set_hidden(m->mouth_arc, false);
        break;
    }
}

xz_jelly_mini_face_t *xz_jelly_mini_face_create(lv_obj_t *parent, int32_t w, int32_t h)
{
    xz_jelly_mini_face_t *m =
        (xz_jelly_mini_face_t *)rt_calloc(1, sizeof(xz_jelly_mini_face_t));
    if (!m)
        return NULL;

    m->w = w;
    m->h = h;
    m->emotion = XZ_EMO_SLEEPY;
    m->root = make_rect(parent, w, h, 0, 0x000000, LV_OPA_0);

    /* 小猫耳 */
    lv_obj_t *el = make_frosted_badge(m->root, 7, 7, 3, 210, 1);
    lv_obj_set_pos(el, 3, 0);
    lv_obj_t *er = make_frosted_badge(m->root, 7, 7, 3, 210, 1);
    lv_obj_set_pos(er, w - 10, 0);

    /* 小胶囊 */
    m->pill = make_frosted_badge(m->root, w, h - 3, (h - 3) / 2, 185, 1);
    lv_obj_set_pos(m->pill, 0, 3);

    for (int i = 0; i < 2; i++)
    {
        m->cheek[i] = make_rect(m->pill, 4, 3, 2, 0xFDA4AF, 120);
        lv_obj_set_pos(m->cheek[i], (i == 0) ? 2 : (w - 6), (h - 3) * 58 / 100);
        m->eye[i] = make_rect(m->pill, 5, 7, 3, 0x38BDF8, LV_OPA_COVER);
        m->eye_arc[i] = make_arc(m->pill, 8, 2, 200, 340, 0x2563EB, LV_OPA_COVER);
        lv_obj_set_pos(m->eye_arc[i], (i == 0) ? (w / 2 - 8) : (w / 2 + 1), (h - 3) * 26 / 100);
    }
    m->mouth = make_rect(m->pill, 4, 4, 2, 0x2563EB, LV_OPA_COVER);
    m->mouth_arc = make_arc(m->pill, 8, 2, 25, 155, 0x2563EB, LV_OPA_COVER);
    m->badge = make_rect(m->root, 5, 5, 3, 0x60A5FA, LV_OPA_COVER);
    lv_obj_set_pos(m->badge, w - 5, 0);

    mini_apply(m);
    return m;
}

void xz_jelly_mini_face_set_emotion(xz_jelly_mini_face_t *mini, xz_emotion_t emo)
{
    if (!mini || emo >= XZ_EMO_COUNT)
        return;
    mini->emotion = emo;
    mini_apply(mini);
}

void xz_jelly_mini_face_set_emotion_str(xz_jelly_mini_face_t *mini, const char *str)
{
    xz_jelly_mini_face_set_emotion(mini, xz_emotion_from_str(str));
}

lv_obj_t *xz_jelly_mini_face_get_obj(xz_jelly_mini_face_t *mini)
{
    return mini ? mini->root : NULL;
}

/* ============== 纯代码玻璃果冻风蓝牙图标 ============== */
struct xz_jelly_ble_icon
{
    lv_obj_t *root;
    lv_obj_t *stem;
    lv_obj_t *top_arc;
    lv_obj_t *bot_arc;
    lv_obj_t *off_dot;
};

xz_jelly_ble_icon_t *xz_jelly_ble_icon_create(lv_obj_t *parent, int32_t size,
                                              bool show_badge)
{
    xz_jelly_ble_icon_t *ic =
        (xz_jelly_ble_icon_t *)rt_calloc(1, sizeof(xz_jelly_ble_icon_t));
    if (!ic)
        return NULL;

    ic->root = show_badge
                   ? make_frosted_badge(parent, size, size, size / 3, 175, 1)
                   : make_rect(parent, size, size, 0, 0x000000, LV_OPA_0);

    int32_t cx = size / 2;
    ic->stem = make_rect(ic->root, 2, smax(10, size * 60 / 100), 1, 0x0284C7, LV_OPA_COVER);
    lv_obj_align(ic->stem, LV_ALIGN_CENTER, -1, 0);

    int32_t asz = smax(8, size * 36 / 100);
    ic->top_arc = make_arc(ic->root, asz, 2, 260, 100, 0x0284C7, LV_OPA_COVER);
    lv_obj_set_pos(ic->top_arc, cx - 2, size * 20 / 100);

    ic->bot_arc = make_arc(ic->root, asz, 2, 260, 100, 0x0284C7, LV_OPA_COVER);
    lv_obj_set_pos(ic->bot_arc, cx - 2, size * 48 / 100);

    ic->off_dot = make_rect(ic->root, 6, 6, 3, 0xFB7185, LV_OPA_COVER);
    lv_obj_set_style_border_color(ic->off_dot, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_width(ic->off_dot, 1, 0);
    lv_obj_align(ic->off_dot, LV_ALIGN_TOP_RIGHT, -1, 1);

    xz_jelly_ble_icon_set_connected(ic, false);
    return ic;
}

void xz_jelly_ble_icon_set_connected(xz_jelly_ble_icon_t *icon, bool connected)
{
    if (!icon)
        return;
    uint32_t col = connected ? 0x0284C7 : 0x94A3B8;
    lv_obj_set_style_bg_color(icon->stem, lv_color_hex(col), 0);
    lv_obj_set_style_arc_color(icon->top_arc, lv_color_hex(col), LV_PART_MAIN);
    lv_obj_set_style_arc_color(icon->bot_arc, lv_color_hex(col), LV_PART_MAIN);
    obj_set_hidden(icon->off_dot, connected);
}

lv_obj_t *xz_jelly_ble_icon_get_obj(xz_jelly_ble_icon_t *icon)
{
    return icon ? icon->root : NULL;
}

/* ============== 纯代码玻璃果冻风网络信号图标 ============== */
struct xz_jelly_net_icon
{
    lv_obj_t *root;
    lv_obj_t *arc_outer;
    lv_obj_t *arc_inner;
    lv_obj_t *dot;
    lv_obj_t *off_dot;
};

xz_jelly_net_icon_t *xz_jelly_net_icon_create(lv_obj_t *parent, int32_t size,
                                              bool show_badge)
{
    xz_jelly_net_icon_t *ic =
        (xz_jelly_net_icon_t *)rt_calloc(1, sizeof(xz_jelly_net_icon_t));
    if (!ic)
        return NULL;

    ic->root = show_badge
                   ? make_frosted_badge(parent, size, size, size / 3, 175, 1)
                   : make_rect(parent, size, size, 0, 0x000000, LV_OPA_0);

    int32_t d1 = smax(14, size * 74 / 100);
    int32_t d2 = smax(9, size * 46 / 100);
    ic->arc_outer = make_arc(ic->root, d1, 2, 220, 320, 0x0EA5E9, LV_OPA_COVER);
    lv_obj_align(ic->arc_outer, LV_ALIGN_CENTER, 0, 3);

    ic->arc_inner = make_arc(ic->root, d2, 2, 220, 320, 0x10B981, LV_OPA_COVER);
    lv_obj_align(ic->arc_inner, LV_ALIGN_CENTER, 0, 4);

    ic->dot = make_rect(ic->root, 4, 4, 2, 0x10B981, LV_OPA_COVER);
    lv_obj_align(ic->dot, LV_ALIGN_BOTTOM_MID, 0, -4);

    ic->off_dot = make_rect(ic->root, 6, 6, 3, 0xFB7185, LV_OPA_COVER);
    lv_obj_set_style_border_color(ic->off_dot, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_width(ic->off_dot, 1, 0);
    lv_obj_align(ic->off_dot, LV_ALIGN_TOP_RIGHT, -1, 1);

    xz_jelly_net_icon_set_connected(ic, false);
    return ic;
}

void xz_jelly_net_icon_set_connected(xz_jelly_net_icon_t *icon, bool connected)
{
    if (!icon)
        return;
    lv_obj_set_style_arc_color(icon->arc_outer,
                               lv_color_hex(connected ? 0x0EA5E9 : 0x94A3B8),
                               LV_PART_MAIN);
    lv_obj_set_style_arc_color(icon->arc_inner,
                               lv_color_hex(connected ? 0x10B981 : 0x94A3B8),
                               LV_PART_MAIN);
    lv_obj_set_style_bg_color(icon->dot,
                              lv_color_hex(connected ? 0x10B981 : 0x94A3B8), 0);
    obj_set_hidden(icon->off_dot, connected);
}

lv_obj_t *xz_jelly_net_icon_get_obj(xz_jelly_net_icon_t *icon)
{
    return icon ? icon->root : NULL;
}

/* ============== 纯代码充电闪电图标 ============== */
lv_obj_t *xz_jelly_charge_icon_create(lv_obj_t *parent, int32_t size)
{
    return build_lightning_bolt(parent, size, 0xFBBF24);
}

/* ============== 纯代码 8 分类天气图标 ============== */
struct xz_jelly_weather_icon
{
    lv_obj_t *root;
    lv_obj_t *sun;
    lv_obj_t *cloud_l;
    lv_obj_t *cloud_r;
    lv_obj_t *cloud_base;
    lv_obj_t *rain[3];
    lv_obj_t *snow[3];
    lv_obj_t *bolt;
    lv_obj_t *fog[3];
    lv_obj_t *unknown_lbl;
    xz_weather_cat_t cat;
};

static void weather_apply(xz_jelly_weather_icon_t *w)
{
    if (!w)
        return;

    obj_set_hidden(w->sun, true);
    obj_set_hidden(w->cloud_l, true);
    obj_set_hidden(w->cloud_r, true);
    obj_set_hidden(w->cloud_base, true);
    obj_set_hidden(w->bolt, true);
    obj_set_hidden(w->unknown_lbl, true);
    for (int i = 0; i < 3; i++)
    {
        obj_set_hidden(w->rain[i], true);
        obj_set_hidden(w->snow[i], true);
        obj_set_hidden(w->fog[i], true);
    }

    uint32_t cloud_col = 0xFFFFFF;
    switch (w->cat)
    {
    case XZ_WEATHER_SUNNY:
        obj_set_hidden(w->sun, false);
        lv_obj_align(w->sun, LV_ALIGN_CENTER, 0, 0);
        break;

    case XZ_WEATHER_CLOUDY:
        obj_set_hidden(w->sun, false);
        lv_obj_align(w->sun, LV_ALIGN_TOP_RIGHT, -2, 2);
        cloud_col = 0xFFFFFF;
        obj_set_hidden(w->cloud_l, false);
        obj_set_hidden(w->cloud_r, false);
        obj_set_hidden(w->cloud_base, false);
        break;

    case XZ_WEATHER_OVERCAST:
        cloud_col = 0xCBD5E1;
        obj_set_hidden(w->cloud_l, false);
        obj_set_hidden(w->cloud_r, false);
        obj_set_hidden(w->cloud_base, false);
        break;

    case XZ_WEATHER_RAIN:
        cloud_col = 0xE0F2FE;
        obj_set_hidden(w->cloud_l, false);
        obj_set_hidden(w->cloud_r, false);
        obj_set_hidden(w->cloud_base, false);
        for (int i = 0; i < 3; i++)
            obj_set_hidden(w->rain[i], false);
        break;

    case XZ_WEATHER_THUNDER:
        cloud_col = 0x94A3B8;
        obj_set_hidden(w->cloud_l, false);
        obj_set_hidden(w->cloud_r, false);
        obj_set_hidden(w->cloud_base, false);
        obj_set_hidden(w->bolt, false);
        break;

    case XZ_WEATHER_SNOW:
        cloud_col = 0xFFFFFF;
        obj_set_hidden(w->cloud_l, false);
        obj_set_hidden(w->cloud_r, false);
        obj_set_hidden(w->cloud_base, false);
        for (int i = 0; i < 3; i++)
            obj_set_hidden(w->snow[i], false);
        break;

    case XZ_WEATHER_FOG:
        for (int i = 0; i < 3; i++)
            obj_set_hidden(w->fog[i], false);
        break;

    case XZ_WEATHER_UNKNOWN:
    default:
        obj_set_hidden(w->unknown_lbl, false);
        break;
    }

    lv_obj_set_style_bg_color(w->cloud_l, lv_color_hex(cloud_col), 0);
    lv_obj_set_style_bg_color(w->cloud_r, lv_color_hex(cloud_col), 0);
    lv_obj_set_style_bg_color(w->cloud_base, lv_color_hex(cloud_col), 0);
}

xz_jelly_weather_icon_t *xz_jelly_weather_icon_create(lv_obj_t *parent, int32_t size)
{
    xz_jelly_weather_icon_t *w =
        (xz_jelly_weather_icon_t *)rt_calloc(1, sizeof(xz_jelly_weather_icon_t));
    if (!w)
        return NULL;

    w->root = make_rect(parent, size, size, 0, 0x000000, LV_OPA_0);
    w->cat = XZ_WEATHER_SUNNY;

    /* 太阳 */
    int32_t sun_sz = smax(10, size * 48 / 100);
    w->sun = make_rect(w->root, sun_sz, sun_sz, sun_sz / 2, 0xFBBF24, LV_OPA_COVER);
    lv_obj_set_style_border_color(w->sun, lv_color_hex(0xFEF08A), 0);
    lv_obj_set_style_border_width(w->sun, 2, 0);

    /* 云朵（双圆顶 + 圆角底座） */
    int32_t cl_sz = smax(9, size * 44 / 100);
    int32_t cr_sz = smax(8, size * 36 / 100);
    w->cloud_l = make_rect(w->root, cl_sz, cl_sz, cl_sz / 2, 0xFFFFFF, LV_OPA_COVER);
    lv_obj_set_pos(w->cloud_l, size * 16 / 100, size * 20 / 100);

    w->cloud_r = make_rect(w->root, cr_sz, cr_sz, cr_sz / 2, 0xFFFFFF, LV_OPA_COVER);
    lv_obj_set_pos(w->cloud_r, size * 46 / 100, size * 28 / 100);

    w->cloud_base = make_rect(w->root, size * 80 / 100, smax(7, size * 30 / 100),
                              smax(4, size * 15 / 100), 0xFFFFFF, LV_OPA_COVER);
    lv_obj_set_pos(w->cloud_base, size * 10 / 100, size * 38 / 100);

    /* 雨滴 / 雪点 */
    for (int i = 0; i < 3; i++)
    {
        w->rain[i] = make_rect(w->root, 2, 5, 1, 0x0EA5E9, LV_OPA_COVER);
        lv_obj_set_pos(w->rain[i], size * (24 + i * 24) / 100, size * 74 / 100);

        w->snow[i] = make_rect(w->root, 4, 4, 2, 0x7DD3FC, LV_OPA_COVER);
        lv_obj_set_pos(w->snow[i], size * (22 + i * 24) / 100,
                       size * ((i == 1) ? 79 : 72) / 100);
    }

    /* 雷电 */
    w->bolt = build_lightning_bolt(w->root, smax(9, size * 42 / 100), 0xFBBF24);
    lv_obj_align(w->bolt, LV_ALIGN_BOTTOM_MID, 0, 0);

    /* 雾/霾条 */
    for (int i = 0; i < 3; i++)
    {
        int32_t fw = size * (i == 1 ? 82 : 66) / 100;
        w->fog[i] = make_rect(w->root, fw, 3, 2, 0x94A3B8, 210);
        lv_obj_align(w->fog[i], LV_ALIGN_TOP_MID, (i == 0) ? -2 : ((i == 2) ? 2 : 0),
                     size * (24 + i * 24) / 100);
    }

    /* 未知 "?" */
    w->unknown_lbl = lv_label_create(w->root);
    lv_label_set_text(w->unknown_lbl, "?");
    lv_obj_set_style_text_color(w->unknown_lbl, lv_color_hex(0x0F3557), 0);
    lv_obj_center(w->unknown_lbl);

    weather_apply(w);
    return w;
}

void xz_jelly_weather_icon_set_category(xz_jelly_weather_icon_t *icon,
                                        xz_weather_cat_t cat)
{
    if (!icon || icon->cat == cat)
        return;
    icon->cat = cat;
    weather_apply(icon);
}

void xz_jelly_weather_icon_set_code(xz_jelly_weather_icon_t *icon,
                                    const char *code)
{
    xz_jelly_weather_icon_set_category(icon, xz_weather_cat_from_code(code));
}

lv_obj_t *xz_jelly_weather_icon_get_obj(xz_jelly_weather_icon_t *icon)
{
    return icon ? icon->root : NULL;
}
