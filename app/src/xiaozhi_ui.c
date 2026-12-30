#include "rtthread.h"
#include "bf0_hal.h"
#include "drv_io.h"
#include "littlevgl2rtt.h"
#include "lv_tiny_ttf.h"
#include "string.h"
#include "xiaozhi_client_public.h"
#include "bf0_pm.h"
#include "gui_app_pm.h"
#include "drv_gpio.h"
#include "lv_timer.h"
#include "lv_display.h"
#include "lv_obj_pos.h"
#include "ulog.h"
#include "drv_flash.h"
#include "xiaozhi_websocket.h"
#include "bts2_app_inc.h"
#include "ble_connection_manager.h"
#include "bt_connection_manager.h"
#include "bt_env.h"
#include "./mcp/mcp_api.h"
#include "xiaozhi_ui.h"
#include "../weather/weather.h"
#include "xiaozhi_audio.h"
#include "../kws/app_recorder_process.h"
#include "../board/board_hardware.h"
#include "xiaozhi_screen.h"
#include "charge.h"
#include "bt_pan_ota.h"

#define UPDATE_REAL_WEATHER_AND_TIME 11
#define LCD_DEVICE_NAME "lcd"
#define TOUCH_NAME "touch"
#define SCALE_DPX(val) LV_DPX((val) * g_scale)
#define IDLE_TIME_LIMIT (20000)
#define SHOW_TEXT_LEN 90
#define CONT_IDLE 0x01
#define CONT_HIDDEN 0x02
#define CONT_DEFAULT_STATUS (CONT_IDLE | CONT_HIDDEN)
#define USING_TOUCH_SWITCH 1
#define USING_BTN_SWITCH 0
#define ANIM_TIMEOUT 300
#define BRT_TB_SIZE (sizeof(brigtness_tb) / sizeof(brigtness_tb[0]))
#define BASE_WIDTH 390
#define BASE_HEIGHT 450
// 默认oled电池图标尺寸
#define OUTLINE_W 58
#define OUTLINE_H 33
// LCD_USING_ST7789电池图标尺寸
#define OUTLINE_W_ST7789 38
#define OUTLINE_H_ST7789 18

// 定义UI消息类型
typedef enum
{
    UI_MSG_CHAT_STATUS,
    UI_MSG_CHAT_OUTPUT,
    UI_MSG_UPDATE_EMOJI,
    UI_MSG_UPDATE_BLE,
    UI_MSG_TTS_OUTPUT,
    UI_MSG_TTS_SWITCH_PART,
    UI_MSG_BUTTON_PRESSED,
    UI_MSG_BUTTON_RELEASED,
    UI_MSG_TIME_UPDATE,
    UI_MSG_WEATHER_UPDATE,
    UI_MSG_STANDBY_EMOJI,
    UI_MSG_SWITCH_TO_STANDBY,
    UI_MSG_SWITCH_TO_MAIN,
    UI_MSG_UPDATE_WEATHER_AND_TIME,
    UI_MSG_STANDBY_CHAT_OUTPUT,
    UI_MSG_VOLUME_UPDATE,     // 更新下拉菜单里面的音量进度条
    UI_MSG_BRIGHTNESS_UPDATE, // 更新下拉菜单里面的亮度进度条
    UI_MSG_CHARGE_STATUS_CHANGED,
    UI_MSG_SHOW_UPDATE_CONFIRM,
    UI_MSG_UPDATE_LATEST_VERSION,
    UI_MSG_CONFIRM_BUTTON_EVENT,
    UI_MSG_REINIT_AUDIO

} ui_msg_type_t;

// 定义UI消息结构
typedef struct
{
    ui_msg_type_t type;
    char *data;
} ui_msg_t;
rt_mq_t ui_msg_queue = RT_NULL;

static lv_obj_t *wakeup_switch = NULL;
static lv_obj_t *interrupt_switch = NULL;
static lv_timer_t *standby_update_timer = NULL;
static rt_timer_t bg_update_timer = NULL;
static rt_timer_t g_split_text_timer = RT_NULL;
static lv_obj_t *g_label_for_second_part = NULL;
static uint8_t cont_status = CONT_DEFAULT_STATUS;
static uint32_t anim_tick = 0;
static rt_device_t lcd_device;
static lv_obj_t *charging_icon = NULL;
static lv_obj_t *standby_charging_icon = NULL;
static volatile uint8_t g_charge_status_isr_pending = 0;
static volatile uint8_t g_charge_status_isr_value = 0;

lv_obj_t *cont = NULL;
lv_timer_t *ui_sleep_timer = NULL;
rt_mailbox_t g_ui_task_mb = RT_NULL;
rt_timer_t update_time_ui_timer = RT_NULL;
rt_timer_t update_weather_ui_timer = RT_NULL;
rt_tick_t last_listen_tick = 0;
uint8_t vad_enable = 1;                       // 0是支持打断，1是不支持打断
uint8_t last_charge_status = 0;               // 上次充电状态
lv_obj_t *g_screen_before_low_battery = NULL; // 记录低电量关机前的页面

#if defined(KWS_ENABLE_DEFAULT) && KWS_ENABLE_DEFAULT
uint8_t aec_enabled = 1;
#else
uint8_t aec_enabled = 1;
#endif
#if defined(__CC_ARM) || defined(__CLANG_ARM)
L2_RET_BSS_SECT_BEGIN(g_second_part) // 6000地址
static char g_second_part[512];
L2_RET_BSS_SECT_END
#else
static char g_second_part[512] L2_RET_BSS_SECT(g_second_part);
#endif

extern date_time_t g_current_time;
extern rt_mailbox_t g_bt_app_mb;
extern const unsigned char droid_sans_fallback_font[];
extern const int droid_sans_fallback_font_size;
extern bool shutdown_state;
extern lv_obj_t *shutdown_screen;
extern lv_obj_t *sleep_screen;
extern lv_obj_t *low_battery_shutdown_screen;
extern lv_obj_t *low_battery_warning_screen;
extern lv_obj_t *g_startup_screen;
extern bool g_skip_startup;
extern bool lowpower_shutdown_state;
extern bool g_low_power_mode;

static struct rt_semaphore update_ui_sema;

/*Create style with the new font*/
static lv_style_t style;
static lv_style_t style2;

static lv_style_t style_battery;

static lv_obj_t *volume_slider = NULL;
static lv_obj_t *brightness_lines = NULL;

static lv_obj_t *update_switch = NULL;
/*缩放因子*/
static float g_scale = 1.0f;

/*字体资源*/
extern const unsigned char xiaozhi_font[];
extern const int xiaozhi_font_size;
extern BOOL g_pan_connected;

/* 对话画面（纯代码玻璃果冻猫） */
lv_obj_t *main_container;
static lv_obj_t *header_row;
static lv_obj_t *img_container;

static lv_obj_t *global_label1;
static lv_obj_t *global_label2;

static xz_jelly_face_t *g_main_face = NULL;
static xz_jelly_mini_face_t *g_standby_face = NULL;
static xz_jelly_ble_icon_t *g_chat_ble_icon = NULL;
static xz_jelly_net_icon_t *g_chat_net_icon = NULL;
static xz_jelly_ble_icon_t *g_standby_ble_icon = NULL;
static xz_jelly_net_icon_t *g_standby_net_icon = NULL;
static xz_jelly_weather_icon_t *g_weather_icon = NULL;

lv_obj_t *chat_time_label = NULL; // 对话界面时间标签

lv_font_t *font_medium;

/* 保留背景图与待机多色时间数字图片资源 */
extern const lv_image_dsc_t background; // 背景图片
extern const lv_image_dsc_t img_0;      // 数字图片资源
extern const lv_image_dsc_t img_1;
extern const lv_image_dsc_t img_2;
extern const lv_image_dsc_t img_3;
extern const lv_image_dsc_t img_4;
extern const lv_image_dsc_t img_5;
extern const lv_image_dsc_t img_6;
extern const lv_image_dsc_t img_7;
extern const lv_image_dsc_t img_8;
extern const lv_image_dsc_t img_9;

lv_obj_t *hour_tens_img;                // 小时十位数图片
lv_obj_t *hour_units_img;               // 小时个位数图片
lv_obj_t *minute_tens_img;              // 分钟十位数图片
lv_obj_t *minute_units_img;             // 分钟个位数图片
lv_obj_t *temperature_label = NULL;     // 温度标签
lv_obj_t *last_update_label = NULL;     // 上次更新时间标签
lv_obj_t *battery_arc = NULL;           // 电池圆环显示
lv_obj_t *battery_percent_label = NULL; // 电池电量百分比标签
lv_obj_t *bluetooth_icon = NULL;        // 蓝牙图标
lv_obj_t *img_emoji = NULL;             // 表情图标
lv_obj_t *network_icon = NULL;          // 网络图标

lv_obj_t *weather_bgimg; // 天气背景图片
lv_obj_t *weather_icon;  // 天气图标
// ui_Image_calendar 已删除
lv_obj_t *standby_screen = NULL; // 待机界面
lv_obj_t *ui_Label_ip = NULL;    // 地址和温度标签
// last_time 已删除
lv_obj_t *ui_Label_year = NULL; // 年份
lv_obj_t *ui_Label_day = NULL;  // 日期
// 秒数显示变量已删除
lv_obj_t *ui_Arc2 = NULL; // 电池容器
lv_obj_t *ui_Label3 = NULL;

// xiaozhi2
extern rt_mailbox_t g_button_event_mb;
extern xiaozhi_ws_t g_xz_ws;
extern xz_audio_t xz_audio;
extern rt_mailbox_t g_battery_mb;
xz_audio_t *thiz = &xz_audio;

// 全局变量存储当前电池电量
static int g_battery_level = 60;         // 默认为满电
static lv_obj_t *g_battery_fill = NULL;  // 电池填充对象
static lv_obj_t *g_battery_label = NULL; // 电量标签

// 更新确认弹框
lv_obj_t *update_confirm_popup = NULL;
static lv_obj_t *update_confirm_label = NULL;
lv_obj_t *update_button = NULL;
lv_obj_t *cancel_button = NULL;
// 最新版本标签
static lv_obj_t *latest_version_label = NULL;
char latest_version[32] = {0};

// 缩放因子计算
float get_scale_factor(void)
{
    lv_disp_t *disp = lv_disp_get_default();
    lv_coord_t scr_width = lv_disp_get_hor_res(disp);
    lv_coord_t scr_height = lv_disp_get_ver_res(disp);

    float scale_x = (float)scr_width / 390;  // BASE_WIDTH = 390
    float scale_y = (float)scr_height / 450; // BASE_HEIGHT = 450

    return (scale_x < scale_y) ? scale_x : scale_y;
}

static rt_err_t charger_event_callback(rt_device_t dev, rt_size_t size)
{
    rt_kprintf("charger event callback\n");
    if (size == RT_CHARGE_EVENT_DETECT)
    {
        /* 由于中断回调不能直接malloc 内存，所以只能通过全局变量的方式保存状态
         */
        rt_uint8_t status = rt_pin_read(CHARGE_DETECT_PIN);
        g_charge_status_isr_value = status;
        g_charge_status_isr_pending = 1;
    }
    return RT_EOK;
}
static void set_charge_icon()
{
    rt_uint8_t current_charge_status;
    rt_err_t err = rt_charge_get_detect_status(&current_charge_status);
    if (err == RT_EOK)
    {
        xiaozhi_ui_update_charge_status(current_charge_status);
    }
    else
    {
        rt_kprintf("Failed to get charge detect status\n");
    }
}
void ctrl_wakeup(bool is_wakeup)
{
    if (wakeup_switch != NULL)
    {
        if (is_wakeup)
        {
            lv_obj_add_state(wakeup_switch, LV_STATE_CHECKED);
            aec_enabled = 1;
        }
        else
        {
            lv_obj_clear_state(wakeup_switch, LV_STATE_CHECKED);
            aec_enabled = 0;
        }
    }
}

void ctrl_interrupt(bool is_interrupt)
{
    if (interrupt_switch != NULL)
    {
        if (!is_interrupt)
        {
            lv_obj_add_state(interrupt_switch, LV_STATE_CHECKED);
            vad_enable = 1; // 1是不打断
        }
        else
        {
            lv_obj_clear_state(interrupt_switch, LV_STATE_CHECKED);
            vad_enable = 0;
        }
    }
}
void xz_set_lcd_brightness(uint16_t level)
{
    rt_device_t bl_device = rt_device_find("lcd");
    RT_ASSERT(bl_device);

    int ret = rt_device_open(bl_device, RT_DEVICE_OFLAG_RDWR);
    if (ret == RT_EOK || ret == -RT_EBUSY)
    {
        rt_device_control(bl_device, RTGRAPHIC_CTRL_SET_BRIGHTNESS, &level);
    }
    if (bl_device != NULL && ret == RT_EOK)
        rt_device_close(bl_device);
}
// 亮度表需要按照从小到大排序
static const uint16_t brigtness_tb[] = {
    LCD_BRIGHTNESS_MIN,
    LCD_BRIGHTNESS_MID,
    LCD_BRIGHTNESS_MAX,
};

// 文本复制函数
static char *ui_strdup(const char *str)
{
    if (str == RT_NULL)
        return RT_NULL;
    size_t len = strlen(str) + 1;
    char *copy = (char *)rt_malloc(len);
    if (copy)
    {
        memcpy(copy, str, len);
    }
    return copy;
}

// 文本释放函数
static void ui_free(char *str)
{
    if (str)
    {
        rt_free(str);
    }
}

void ui_sleep_callback(lv_timer_t *timer)
{
    rt_kprintf("in dai_ji,so xiu mian");
    if (thiz->vad_enabled)
    {
        thiz->vad_enabled = false;
        rt_kprintf("in PM,so vad_close\n");
        xz_aec_mic_close(thiz);
    }
    if (aec_enabled)
    {
        kws_demo();
    }
    show_sleep_countdown_and_sleep();
    lv_timer_delete(ui_sleep_timer);
    ui_sleep_timer = NULL;
}

void ui_update_real_weather_and_time(void);

static void standby_update_callback(lv_timer_t *timer)
{
    ui_update_real_weather_and_time();

    // 删除定时器（一次性使用）
    lv_timer_delete(timer);
    standby_update_timer = NULL;
}

static void switch_cont_anim(bool hidden);
static void contdown_anim_ready_cb(struct _lv_anim_t *anim)
{
    switch_cont_anim(true);
    cont_status |= CONT_HIDDEN;
    cont_status &= (uint8_t)(~CONT_IDLE);
    LOG_I("%s", __func__);
}

static void countdown_anim(void)
{
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_delete(cont, NULL);
    lv_anim_set_var(&a, cont);
    lv_anim_set_values(&a, 0, 100);
    lv_anim_set_duration(&a, 3000);
    lv_anim_set_ready_cb(&a, contdown_anim_ready_cb);
    lv_anim_start(&a);
    LOG_I("%s", __func__);
}

static void countdown_anim_del(void)
{
    lv_anim_delete(cont, NULL);
}

static void enable_indev(bool enable)
{
    lv_indev_t *i = lv_indev_get_next(NULL);
    while (i)
    {
        if ((lv_indev_get_type(i) != LV_INDEV_TYPE_POINTER))
        {
            if (!enable)
            {
                lv_indev_reset(i, NULL);
            }
            lv_indev_enable(i, enable);
        }
        i = lv_indev_get_next(i);
    }
}

static void switch_cont_anim_ready_cb(struct lv_anim_t *anim)
{
    lv_obj_t *obj = anim->var;
    if (lv_obj_get_y(obj) + lv_obj_get_height(obj) > 0)
    {
        countdown_anim();
    }
    cont_status |= CONT_IDLE;
    anim_tick = 0;
    enable_indev(true);

    LOG_I("%s:status %d", __func__, cont_status);
}

static void switch_cont_anim(bool hidden)
{
    LOG_I("%s:hidden %d", __func__, hidden);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, cont);
    lv_anim_del(cont, NULL);
    enable_indev(false);

    if (hidden)
    {
        lv_anim_set_values(&a, lv_obj_get_y(cont), -lv_obj_get_height(cont));
        lv_anim_set_ready_cb(&a, switch_cont_anim_ready_cb);
    }
    else
    {
        lv_anim_set_values(&a, lv_obj_get_y(cont), 0);
        lv_anim_set_ready_cb(&a, switch_cont_anim_ready_cb);
    }
    lv_anim_set_duration(&a, 200);
    lv_anim_set_exec_cb(&a, (lv_anim_exec_xcb_t)lv_obj_set_y);

    lv_anim_start(&a);
    anim_tick = lv_tick_get();
}

static void switch_anim_timeout_check(void)
{
    if (anim_tick && (anim_tick + ANIM_TIMEOUT < lv_tick_get()) &&
        0 == (cont_status & CONT_IDLE))
    {
        LOG_I("%s:to set hidden %d", __func__, cont_status & CONT_HIDDEN);
        if (cont_status & CONT_HIDDEN)
        {
            switch_cont_anim(true);
        }
        else
        {
            switch_cont_anim(false);
        }
    }
}

static void header_row_event_handler(struct _lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_SHORT_CLICKED)
    {
        if (0 == (cont_status & CONT_IDLE))
            return;
        if (cont_status & CONT_HIDDEN)
        {
            switch_cont_anim(false);
            cont_status &= (uint8_t)~CONT_HIDDEN;
        }
        else
        {
            switch_cont_anim(true);
            cont_status |= CONT_HIDDEN;
        }
        cont_status &= (uint8_t)(~CONT_IDLE);
    }
}

static lv_obj_t *create_tip_label(lv_obj_t *parent, const char *tips,
                                  uint8_t row, uint8_t col)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_add_flag(obj, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_remove_style_all(obj);
    lv_obj_set_grid_cell(obj, LV_GRID_ALIGN_STRETCH, col, 1,
                         LV_GRID_ALIGN_STRETCH, row, 1);
    lv_obj_set_style_bg_opa(obj, 0, 0);
    lv_obj_set_scrollbar_mode(obj, LV_SCROLLBAR_MODE_OFF);

    lv_obj_t *label = lv_label_create(obj);
    lv_obj_add_style(label, &style, 0);
    lv_label_set_text_fmt(label, tips);
    lv_obj_center(label);
    return label;
}

static lv_obj_t *create_switch(lv_obj_t *parent, lv_event_cb_t cb, uint8_t row,
                               uint8_t col, uint8_t checked)
{
    lv_obj_t *sw = lv_switch_create(parent);
    lv_obj_add_flag(sw, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_event_cb(sw, cb, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_set_grid_cell(sw, LV_GRID_ALIGN_STRETCH, col, 1,
                         LV_GRID_ALIGN_STRETCH, row, 1);
    lv_obj_set_style_radius(sw, 200, 0); // to avoid memory malloc failed
    lv_obj_set_style_bg_color(sw, lv_color_hex(0x38BDF8),
                              LV_PART_INDICATOR | LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(sw, lv_color_hex(0x475569), LV_PART_MAIN);
    if (checked)
        lv_obj_add_state(sw, LV_STATE_CHECKED);
    return sw;
}

static lv_obj_t *create_slider(lv_obj_t *parent, lv_event_cb_t cb, uint8_t row,
                               uint8_t col, int32_t min, int32_t max,
                               uint8_t val)
{
    lv_obj_t *slider = lv_slider_create(parent);
    lv_obj_set_grid_cell(slider, LV_GRID_ALIGN_STRETCH, col, 2,
                         LV_GRID_ALIGN_STRETCH, row, 1);
    lv_obj_add_event_cb(slider, cb, LV_EVENT_VALUE_CHANGED, NULL);
    lv_slider_set_range(slider, min, max);
    lv_slider_set_value(slider, val, LV_ANIM_OFF);
    lv_obj_add_flag(slider, LV_OBJ_FLAG_EVENT_BUBBLE);
    return slider;
}

static lv_obj_t *create_lines(lv_obj_t *parent, lv_event_cb_t cb, uint8_t row,
                              uint8_t col, uint16_t cnt, uint16_t val)
{
#define COL_PAD_ALL_PCT 10

    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_add_flag(obj, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_remove_style_all(obj);
    lv_obj_set_grid_cell(obj, LV_GRID_ALIGN_STRETCH, col, 2,
                         LV_GRID_ALIGN_STRETCH, row, 1);
    lv_obj_set_style_bg_opa(obj, 0, 0);
    lv_obj_set_scrollbar_mode(obj, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_layout(obj, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(obj, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(obj, LV_FLEX_ALIGN_SPACE_BETWEEN,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *btn;
    for (uint32_t i = 0; i < cnt; i++)
    {
        btn = lv_btn_create(obj);
        lv_obj_remove_style_all(btn);
        lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
        if (brigtness_tb[i] <= val)
            lv_obj_set_style_bg_color(
                btn, lv_palette_main(LV_PALETTE_LIGHT_GREEN), 0);
        else
            lv_obj_set_style_bg_color(btn, lv_palette_main(LV_PALETTE_GREY), 0);
        lv_obj_set_size(btn, LV_PCT((100 - COL_PAD_ALL_PCT) / cnt), LV_PCT(80));
        lv_obj_add_flag(btn, LV_OBJ_FLAG_EVENT_BUBBLE);
        lv_obj_add_event_cb(btn, cb, LV_EVENT_SHORT_CLICKED, (void *)i);
        lv_obj_set_ext_click_area(btn, LV_DPX(8));
        lv_obj_set_user_data(btn, obj);
    }
    return obj;
}

static lv_obj_t *create_button(lv_obj_t *parent, lv_event_cb_t cb,
                               const char *text, uint8_t row, uint8_t col)
{
    lv_obj_t *btn = lv_btn_create(parent);
    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, NULL);
    lv_obj_set_grid_cell(btn, LV_GRID_ALIGN_STRETCH, col, 2,
                         LV_GRID_ALIGN_STRETCH, row, 1);

    // 设置按钮内边距，确保文本不会贴边
    lv_obj_set_style_pad_all(btn, 10, 0);
    lv_obj_set_style_pad_top(btn, 15, 0);
    lv_obj_set_style_pad_bottom(btn, 15, 0);

    // 设置默认按钮颜色
    lv_obj_set_style_bg_color(btn, lv_color_hex(0x1976D2),
                              LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);

    lv_obj_t *label = lv_label_create(btn);
    lv_obj_add_style(label, &style, 0);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP); // 允许文本换行
    lv_obj_set_width(label, LV_PCT(100)); // 设置标签宽度为100%，以便换行生效

    // 将标签居中放置在按钮内
    lv_obj_center(label);

    return btn;
}
static void cont_event_handler(struct lv_event_t *e)
{
    lv_obj_t *cont = lv_event_get_current_target_obj(e);
    lv_event_code_t code = lv_event_get_code(e);
    static uint32_t press_tick = 0;
    static lv_point_t press_pos = {0};

    if (lv_obj_get_y(cont) != 0)
        return;

    if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST)
    {
        uint32_t release_tick = lv_tick_get();
        lv_point_t release_pos;
        lv_indev_get_point(lv_indev_get_act(), &release_pos);
        int32_t dx = release_pos.x - press_pos.x;
        int32_t dy = release_pos.y - press_pos.y;
        if (release_tick - press_tick < 500 && dy < 0 && abs(dy) > 50)
        {
            switch_cont_anim(true);
            cont_status |= CONT_HIDDEN;
            cont_status &= ~CONT_IDLE;
        }
        else
        {
            countdown_anim();
        }
    }
    else if (code == LV_EVENT_PRESSED)
    {
        countdown_anim_del();

        press_tick = lv_tick_get();
        lv_indev_get_point(lv_indev_get_act(), &press_pos);
    }
}

static void vad_switch_event_handler(struct _lv_event_t *e)
{
    lv_obj_t *obj = lv_event_get_current_target(e);
    //    vad_set_enable(lv_obj_has_state(obj, LV_STATE_CHECKED));
    //    send_xz_config_msg_to_main();
    vad_enable = !vad_enable; // 取反
    rt_kprintf("vad_status: %d\n", vad_enable);
}

static void aec_switch_event_handler(struct _lv_event_t *e)
{
    lv_obj_t *obj = lv_event_get_current_target(e);
    //    aec_set_enable(lv_obj_has_state(obj, LV_STATE_CHECKED));
    //    send_xz_config_msg_to_main();
    aec_enabled = !aec_enabled; // 取反
    rt_kprintf("aec_status: %d\n", aec_enabled);
}

static void slider_event_handler(struct _lv_event_t *e)
{
    lv_obj_t *slider = lv_event_get_current_target_obj(e);
    audio_server_set_private_volume(AUDIO_TYPE_LOCAL_MUSIC,
                                    lv_slider_get_value(slider)); // 设置音量
}

static void line_event_handler(struct _lv_event_t *e)
{
    uint32_t idx = (uint32_t)lv_event_get_user_data(e);
    lv_obj_t *obj = lv_event_get_current_target_obj(e);
    lv_obj_t *parent = (lv_obj_t *)lv_obj_get_user_data(obj);
    uint32_t cnt = lv_obj_get_child_count(parent);
    lv_obj_t *child;
    uint16_t i = 0;
    while (i < cnt)
    {
        child = lv_obj_get_child(parent, i);
        if (i <= idx)
        {
            lv_obj_set_style_bg_color(
                child, lv_palette_main(LV_PALETTE_LIGHT_GREEN), 0);
        }
        else
        {
            lv_obj_set_style_bg_color(child, lv_palette_main(LV_PALETTE_GREY),
                                      0);
        }
        i++;
    }
    rt_kprintf("set brightness %d", brigtness_tb[idx]);
    xz_set_lcd_brightness(brigtness_tb[idx]);
}

void xiaozhi_ui_update_confirm_popup(ui_msg_type_t type, BOOL needs_update);

static void update_switch_event_handler(struct _lv_event_t *e)
{
    // 获取按钮和标签对象
    lv_obj_t *btn = lv_event_get_target(e);
    lv_obj_t *label = lv_obj_get_child(btn, 0);

    // 添加空指针检查
    if (btn == RT_NULL || label == RT_NULL)
    {
        LOG_E("Button or label is NULL");
        return;
    }

    // 获取按钮当前的文本
    const char *current_text = lv_label_get_text(label);

    // 如果当前是"检查更新状态，执行检查更新操作
    if (strcmp(current_text, "检查更新") == 0)
    {
        lv_obj_set_style_bg_color(update_switch, lv_color_hex(0x90EE90),
                                  LV_PART_MAIN | LV_STATE_DEFAULT);
        // 调用OTA检查版本函数
        // 构建动态URL
        char *chip_id = get_client_id();
        char *dynamic_ota_url = build_ota_query_url(chip_id);
        int result = dfu_pan_query_latest_version(
            dynamic_ota_url, VERSION, latest_version, sizeof(latest_version));
        // 根据返回值判断是否有更新
        BOOL needs_update = (result > 0) ? RT_TRUE : RT_FALSE;
        LOG_D("OTA check result: %d", result);
        // 发送消息，显示弹框，根据是否需要更新显示按钮
        xiaozhi_ui_update_confirm_popup(UI_MSG_SHOW_UPDATE_CONFIRM,
                                        needs_update);
    }
}
// 添加弹框按钮事件处理函数
static void update_confirm_button_event_handler(lv_event_t *e)
{
    lv_obj_t *btn = lv_event_get_target(e);
    lv_event_code_t code = lv_event_get_code(e);

    if (code == LV_EVENT_CLICKED)
    {
        // 获取按钮上的标签文本
        lv_obj_t *label = lv_obj_get_child(btn, 0);
        const char *button_text = lv_label_get_text(label);

        if (strcmp(button_text, "更新") == 0)
        {
            // 用户点击更新按钮
            LOG_I("User confirmed OTA update");

            // 隐藏弹框
            if (update_confirm_popup)
            {
                lv_obj_add_flag(update_confirm_popup, LV_OBJ_FLAG_HIDDEN);
            }
            // 在这里设置更新标志位
            if (dfu_pan_set_update_flags() != 0)
            {
                LOG_E("Failed to mark versions for update");
                return;
            }

            // 执行OTA更新流程
            // 检查是否有需要更新的文件
            BOOL needs_update = RT_FALSE;
            for (int i = 0; i < MAX_FIRMWARE_FILES; i++)
            {
                struct firmware_file_info temp_version;
                if (dfu_pan_get_firmware_file_info(i, &temp_version) == 0 &&
                    temp_version.needs_update)
                {
                    needs_update = RT_TRUE;
                    break;
                }
            }

            if (!needs_update)
            {
                LOG_I("No firmware files need update.");
                xiaozhi_ui_chat_output("没有需要更新的固件");
                xiaozhi_ui_standby_chat_output("无需更新");
                return;
            }

            LOG_I("System will reboot to OTA mode...");

            // 延迟一段时间确保消息显示
            rt_thread_mdelay(2000);

            // 重启系统
            HAL_PMU_Reboot();
        }
        else if (strcmp(button_text, "取消") == 0)
        {
            // 用户点击取消按钮
            LOG_I("User cancelled OTA update");
            // 将下滑菜单按钮恢复颜色
            lv_obj_set_style_bg_color(update_switch, lv_color_hex(0x1976D2),
                                      LV_PART_MAIN);

            // 隐藏弹框
            if (update_confirm_popup)
            {
                lv_obj_add_flag(update_confirm_popup, LV_OBJ_FLAG_HIDDEN);
            }
        }
    }
}

rt_err_t xiaozhi_ui_obj_init()
{
    // 如果是低电量模式，只创建基本的屏幕，不创建对话界面
    if (!g_skip_startup)
    {
        rt_kprintf("Low battery mode: skipping normal UI initialization\n");

        // 只创建一个基本的黑屏，其他什么都不做
        lv_obj_set_style_bg_color(lv_screen_active(), lv_color_hex(0x000000),
                                  LV_PART_MAIN | LV_STATE_DEFAULT);

        return RT_EOK;
    }

    // 绑定中文字体供纯代码角标 ("?" / "Z") 使用
    xz_jelly_ui_set_font(font_medium);

    // 获取屏幕分辨率（默认按 1.69" 横屏 280x240 排版，换大屏时按比例自动放大）
    lv_coord_t scr_width = lv_disp_get_hor_res(NULL);
    lv_coord_t scr_height = lv_disp_get_ver_res(NULL);
    float sx = (float)scr_width / 280.0f;
    float sy = (float)scr_height / 240.0f;
    float ui_s = (sx < sy) ? sx : sy;

    /* ==================== 待机时钟页 (standby_screen · 横屏 280x240 圆角安全区) ==================== */
    standby_screen = lv_obj_create(NULL);
    lv_obj_clear_flag(standby_screen, LV_OBJ_FLAG_SCROLLABLE);

    // 保留原蓝天白云背景图
    LV_IMAGE_DECLARE(background);
    lv_obj_set_style_bg_img_src(standby_screen, &background, 0);
    lv_obj_set_style_bg_opa(standby_screen, LV_OPA_COVER, 0);

    // 顶部透明状态栏（单击下拉设置菜单，避开 1.69" 大圆角）
    lv_obj_t *standby_header_row = lv_obj_create(standby_screen);
    lv_obj_remove_flag(standby_header_row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(standby_header_row, scr_width, (int32_t)(42 * sy));
    lv_obj_set_style_bg_opa(standby_header_row, LV_OPA_0, 0);
    lv_obj_set_style_border_width(standby_header_row, 0, 0);
    lv_obj_set_style_pad_all(standby_header_row, 0, 0);
    lv_obj_align(standby_header_row, LV_ALIGN_TOP_MID, 0, 0);
#if USING_TOUCH_SWITCH
    lv_obj_add_event_cb(standby_header_row, header_row_event_handler,
                        LV_EVENT_ALL, NULL);
#endif

    // 左侧：保留白色日期（年 + 月日，内缩避开左上圆角）
    lv_obj_t *st_date_row = lv_obj_create(standby_header_row);
    lv_obj_remove_style_all(st_date_row);
    lv_obj_remove_flag(st_date_row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(st_date_row, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_set_size(st_date_row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(st_date_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(st_date_row, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(st_date_row, (int32_t)(3 * sx), 0);
    lv_obj_align(st_date_row, LV_ALIGN_LEFT_MID, (int32_t)(22 * sx), (int32_t)(4 * sy));

    ui_Label_year = lv_label_create(st_date_row);
    lv_label_set_text(ui_Label_year, "2026年");
    lv_obj_set_style_text_font(ui_Label_year, font_medium, 0);
    lv_obj_set_style_text_color(ui_Label_year, lv_color_hex(0xFFFFFF), 0);

    ui_Label_day = lv_label_create(st_date_row);
    lv_label_set_text(ui_Label_day, "12月30日");
    lv_obj_set_style_text_font(ui_Label_day, font_medium, 0);
    lv_obj_set_style_text_color(ui_Label_day, lv_color_hex(0xFFFFFF), 0);

    // 右侧：迷你果冻猫多表情 + 高对比度蓝牙 + 高对比度网络 + 圆环电池（内缩避开右上圆角）
    lv_obj_t *st_right_row = lv_obj_create(standby_header_row);
    lv_obj_remove_style_all(st_right_row);
    lv_obj_remove_flag(st_right_row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(st_right_row, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_set_size(st_right_row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(st_right_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(st_right_row, LV_FLEX_ALIGN_END,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(st_right_row, (int32_t)(3 * ui_s), 0);
    lv_obj_align(st_right_row, LV_ALIGN_RIGHT_MID, (int32_t)(-20 * sx), (int32_t)(4 * sy));

    g_standby_face = xz_jelly_mini_face_create(
        st_right_row, (int32_t)(26 * ui_s), (int32_t)(22 * ui_s));
    img_emoji = xz_jelly_mini_face_get_obj(g_standby_face);

    g_standby_ble_icon = xz_jelly_ble_icon_create(
        st_right_row, (int32_t)(20 * ui_s), true);
    bluetooth_icon = xz_jelly_ble_icon_get_obj(g_standby_ble_icon);

    g_standby_net_icon = xz_jelly_net_icon_create(
        st_right_row, (int32_t)(20 * ui_s), true);
    network_icon = xz_jelly_net_icon_get_obj(g_standby_net_icon);

    // 玻璃果冻风环形电池
    int32_t ring_sz = (int32_t)(26 * ui_s);
    battery_arc = lv_arc_create(st_right_row);
    lv_obj_set_size(battery_arc, ring_sz, ring_sz);
    lv_arc_set_rotation(battery_arc, 270);
    lv_arc_set_bg_angles(battery_arc, 0, 360);
    lv_arc_set_value(battery_arc, g_battery_level);
    lv_obj_remove_style(battery_arc, NULL, LV_PART_KNOB);
    lv_obj_remove_flag(battery_arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(battery_arc, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(battery_arc, 175, LV_PART_MAIN);
    lv_obj_set_style_radius(battery_arc, ring_sz / 2, LV_PART_MAIN);
    lv_obj_set_style_arc_color(battery_arc, lv_color_hex(0xCBD5E1), LV_PART_MAIN);
    lv_obj_set_style_arc_color(battery_arc, lv_color_hex(0x34D399), LV_PART_INDICATOR);
    lv_obj_set_style_arc_width(battery_arc, 3, LV_PART_MAIN);
    lv_obj_set_style_arc_width(battery_arc, 3, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(battery_arc, true, LV_PART_INDICATOR);

    battery_percent_label = lv_label_create(battery_arc);
    lv_label_set_text_fmt(battery_percent_label, "%d", g_battery_level);
    lv_obj_set_style_text_color(battery_percent_label, lv_color_hex(0x0F3557), 0);
    lv_obj_set_style_text_font(battery_percent_label, font_medium, 0);
    lv_obj_align(battery_percent_label, LV_ALIGN_CENTER, 0, 0);

    standby_charging_icon = xz_jelly_charge_icon_create(battery_arc, (int32_t)(14 * ui_s));
    lv_obj_align(standby_charging_icon, LV_ALIGN_CENTER, 0, 0);
    lv_obj_add_flag(standby_charging_icon, LV_OBJ_FLAG_HIDDEN);

    // 中间：保留原有多色圆体数字时钟 (img_0..img_9，横屏居中排布)
    int32_t digit_zoom = (int32_t)(166 * ui_s);
    int32_t clk_y = (int32_t)(-12 * sy);
    LV_IMAGE_DECLARE(img_1);
    LV_IMAGE_DECLARE(img_2);
    LV_IMAGE_DECLARE(img_3);
    LV_IMAGE_DECLARE(img_4);

    hour_tens_img = lv_img_create(standby_screen);
    lv_img_set_src(hour_tens_img, &img_1);
    lv_obj_align(hour_tens_img, LV_ALIGN_CENTER, (int32_t)(-84 * sx), clk_y);
    lv_img_set_zoom(hour_tens_img, digit_zoom);
    lv_obj_set_style_img_recolor_opa(hour_tens_img, LV_OPA_TRANSP, 0);
    lv_obj_set_style_img_opa(hour_tens_img, LV_OPA_COVER, 0);

    hour_units_img = lv_img_create(standby_screen);
    lv_img_set_src(hour_units_img, &img_2);
    lv_obj_align(hour_units_img, LV_ALIGN_CENTER, (int32_t)(-31 * sx), clk_y);
    lv_img_set_zoom(hour_units_img, digit_zoom);
    lv_obj_set_style_img_recolor_opa(hour_units_img, LV_OPA_TRANSP, 0);
    lv_obj_set_style_img_opa(hour_units_img, LV_OPA_COVER, 0);

    // 居中双圆点冒号（纯代码）
    int32_t dot_sz = (int32_t)(7 * ui_s);
    lv_obj_t *colon_top = lv_obj_create(standby_screen);
    lv_obj_remove_style_all(colon_top);
    lv_obj_remove_flag(colon_top, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(colon_top, dot_sz, dot_sz);
    lv_obj_set_style_radius(colon_top, dot_sz / 2, 0);
    lv_obj_set_style_bg_color(colon_top, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(colon_top, 230, 0);
    lv_obj_align(colon_top, LV_ALIGN_CENTER, 0, clk_y - (int32_t)(9 * sy));

    lv_obj_t *colon_bot = lv_obj_create(standby_screen);
    lv_obj_remove_style_all(colon_bot);
    lv_obj_remove_flag(colon_bot, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(colon_bot, dot_sz, dot_sz);
    lv_obj_set_style_radius(colon_bot, dot_sz / 2, 0);
    lv_obj_set_style_bg_color(colon_bot, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(colon_bot, 230, 0);
    lv_obj_align(colon_bot, LV_ALIGN_CENTER, 0, clk_y + (int32_t)(9 * sy));

    minute_tens_img = lv_img_create(standby_screen);
    lv_img_set_src(minute_tens_img, &img_3);
    lv_obj_align(minute_tens_img, LV_ALIGN_CENTER, (int32_t)(31 * sx), clk_y);
    lv_img_set_zoom(minute_tens_img, digit_zoom);
    lv_obj_set_style_img_recolor_opa(minute_tens_img, LV_OPA_TRANSP, 0);
    lv_obj_set_style_img_opa(minute_tens_img, LV_OPA_COVER, 0);

    minute_units_img = lv_img_create(standby_screen);
    lv_img_set_src(minute_units_img, &img_4);
    lv_obj_align(minute_units_img, LV_ALIGN_CENTER, (int32_t)(84 * sx), clk_y);
    lv_img_set_zoom(minute_units_img, digit_zoom);
    lv_obj_set_style_img_recolor_opa(minute_units_img, LV_OPA_TRANSP, 0);
    lv_obj_set_style_img_opa(minute_units_img, LV_OPA_COVER, 0);

    // 底部：玻璃果冻风天气胶囊
    weather_bgimg = lv_obj_create(standby_screen);
    lv_obj_remove_style_all(weather_bgimg);
    lv_obj_remove_flag(weather_bgimg, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(weather_bgimg, (int32_t)(156 * sx), (int32_t)(30 * sy));
    lv_obj_set_style_bg_color(weather_bgimg, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_grad_color(weather_bgimg, lv_color_hex(0xE0F2FE), 0);
    lv_obj_set_style_bg_grad_dir(weather_bgimg, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_opa(weather_bgimg, 180, 0);
    lv_obj_set_style_border_color(weather_bgimg, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_width(weather_bgimg, 2, 0);
    lv_obj_set_style_radius(weather_bgimg, (int32_t)(15 * ui_s), 0);
    lv_obj_set_flex_flow(weather_bgimg, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(weather_bgimg, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(weather_bgimg, (int32_t)(6 * sx), 0);
    lv_obj_align(weather_bgimg, LV_ALIGN_BOTTOM_MID, 0, (int32_t)(-44 * sy));

    g_weather_icon = xz_jelly_weather_icon_create(weather_bgimg, (int32_t)(22 * ui_s));
    weather_icon = xz_jelly_weather_icon_get_obj(g_weather_icon);

    ui_Label_ip = lv_label_create(weather_bgimg);
    lv_label_set_text(ui_Label_ip, "IP.00°");
    lv_obj_add_style(ui_Label_ip, &style2, 0);
    lv_obj_set_style_text_color(ui_Label_ip, lv_color_hex(0x0F3557), 0);

    // 底部状态提示胶囊（避开底部圆角）
    lv_obj_t *st_status_pill = lv_obj_create(standby_screen);
    lv_obj_remove_style_all(st_status_pill);
    lv_obj_remove_flag(st_status_pill, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(st_status_pill, LV_SIZE_CONTENT, (int32_t)(24 * sy));
    lv_obj_set_style_max_width(st_status_pill, scr_width - (int32_t)(64 * sx), 0);
    lv_obj_set_style_bg_color(st_status_pill, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(st_status_pill, 165, 0);
    lv_obj_set_style_border_color(st_status_pill, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_width(st_status_pill, 1, 0);
    lv_obj_set_style_radius(st_status_pill, (int32_t)(12 * ui_s), 0);
    lv_obj_set_style_pad_hor(st_status_pill, (int32_t)(10 * sx), 0);
    lv_obj_align(st_status_pill, LV_ALIGN_BOTTOM_MID, 0, (int32_t)(-14 * sy));

    ui_Label3 = lv_label_create(st_status_pill);
    lv_obj_add_style(ui_Label3, &style2, 0);
    lv_obj_set_style_text_color(ui_Label3, lv_color_hex(0x0F3557), 0);
    lv_label_set_text(ui_Label3, "等待连接");
    lv_obj_center(ui_Label3);

    /* ==================== 主对话页 (main_container · 横屏 280x240 居中大双眼 + 圆角安全区) ==================== */
    main_container = lv_obj_create(lv_screen_active());
    lv_obj_remove_flag(main_container, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(main_container, scr_width, scr_height);
    lv_obj_set_style_pad_all(main_container, 0, 0);
    lv_obj_set_style_margin_all(main_container, 0, 0);
    lv_obj_set_style_bg_img_src(main_container, &background, 0);
    lv_obj_set_style_bg_opa(main_container, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(main_container, 0, 0);

    lv_obj_set_flex_flow(main_container, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(main_container, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_gap(main_container, 0, 0);

    // 顶部状态栏（避开左上/右上圆角，左侧白色时间 + 居中状态胶囊 + 右侧蓝牙/网络/电池）
    header_row = lv_obj_create(main_container);
    lv_obj_remove_flag(header_row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(header_row, scr_width, (int32_t)(38 * sy));
    lv_obj_set_style_pad_all(header_row, 0, 0);
    lv_obj_set_style_margin_all(header_row, 0, 0);
    lv_obj_set_style_bg_opa(header_row, LV_OPA_0, 0);
    lv_obj_set_style_border_width(header_row, 0, 0);
#if USING_TOUCH_SWITCH
    lv_obj_add_event_cb(header_row, header_row_event_handler, LV_EVENT_ALL,
                        NULL);
#endif

    // 左上角：保留原白色时间标签（内缩避开圆角）
    chat_time_label = lv_label_create(header_row);
    lv_label_set_text(chat_time_label, "00:00");
    lv_obj_add_style(chat_time_label, &style2, 0);
    lv_obj_set_style_text_color(chat_time_label, lv_color_hex(0xFFFFFF), 0);
    lv_obj_align(chat_time_label, LV_ALIGN_LEFT_MID, (int32_t)(24 * sx), (int32_t)(4 * sy));

    // 中间：冰透状态胶囊（略向左偏移，给右侧 蓝牙+网络+电池 留足空间）
    lv_obj_t *chat_status_pill = lv_obj_create(header_row);
    lv_obj_remove_style_all(chat_status_pill);
    lv_obj_remove_flag(chat_status_pill, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(chat_status_pill, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_set_size(chat_status_pill, LV_SIZE_CONTENT, (int32_t)(22 * sy));
    lv_obj_set_style_max_width(chat_status_pill, (int32_t)(96 * sx), 0);
    lv_obj_set_style_bg_color(chat_status_pill, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(chat_status_pill, 178, 0);
    lv_obj_set_style_border_color(chat_status_pill, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_width(chat_status_pill, 1, 0);
    lv_obj_set_style_radius(chat_status_pill, (int32_t)(11 * ui_s), 0);
    lv_obj_set_style_pad_hor(chat_status_pill, (int32_t)(8 * sx), 0);
    lv_obj_align(chat_status_pill, LV_ALIGN_CENTER, (int32_t)(-22 * sx), (int32_t)(4 * sy));

    global_label1 = lv_label_create(chat_status_pill);
    lv_obj_add_style(global_label1, &style2, 0);
    lv_obj_set_style_text_color(global_label1, lv_color_hex(0x0F3557), 0);
    lv_label_set_text(global_label1, "连接中...");
    lv_obj_center(global_label1);

    // 右侧：高对比度蓝牙 + 高对比度网络 + 精巧胶囊电池（内缩避开右上圆角）
    lv_obj_t *chat_right_row = lv_obj_create(header_row);
    lv_obj_remove_style_all(chat_right_row);
    lv_obj_remove_flag(chat_right_row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(chat_right_row, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_set_size(chat_right_row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(chat_right_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(chat_right_row, LV_FLEX_ALIGN_END,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(chat_right_row, (int32_t)(3 * ui_s), 0);
    lv_obj_align(chat_right_row, LV_ALIGN_RIGHT_MID, (int32_t)(-24 * sx), (int32_t)(4 * sy));

    g_chat_ble_icon = xz_jelly_ble_icon_create(
        chat_right_row, (int32_t)(20 * ui_s), true);

    g_chat_net_icon = xz_jelly_net_icon_create(
        chat_right_row, (int32_t)(20 * ui_s), true);

    lv_obj_t *battery_outline = lv_obj_create(chat_right_row);
    lv_obj_set_style_border_width(battery_outline, 2, 0);
    lv_obj_set_style_border_color(battery_outline, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_color(battery_outline, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(battery_outline, 175, 0);
    lv_obj_set_style_pad_all(battery_outline, 0, 0);
    lv_obj_set_style_radius(battery_outline, (int32_t)(9 * ui_s), 0);
    lv_obj_clear_flag(battery_outline, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(battery_outline, OUTLINE_W_ST7789, OUTLINE_H_ST7789);
    lv_obj_add_flag(battery_outline, LV_OBJ_FLAG_EVENT_BUBBLE);

/*---------------------------------下滑菜单（深色半透保障可读性）-----------------*/
#define CONT_W scr_width
#define CONT_H scr_height
#define CONT_W_PER(x) ((CONT_W) * (x) / 100)
#define CONT_H_PER(x) ((CONT_H) * (x) / 100)

    static int32_t col_dsc[] = {0, 1, LV_GRID_FR(1), 0, LV_GRID_TEMPLATE_LAST};
    col_dsc[0] = CONT_W_PER(30);
    col_dsc[1] = CONT_W_PER(24);
    col_dsc[3] = CONT_W_PER(10);

    static int32_t row_dsc[] = {0, 0, 0, 0, 0, 0, 0, 0, LV_GRID_TEMPLATE_LAST};
    row_dsc[0] = CONT_H_PER(4);
    row_dsc[1] = row_dsc[2] = CONT_H_PER(12);
    row_dsc[3] = row_dsc[4] = CONT_H_PER(8);
    row_dsc[5] = CONT_H_PER(8);
    row_dsc[6] = CONT_H_PER(8);
    row_dsc[7] = CONT_H_PER(8);
    cont = lv_obj_create(lv_screen_active());
    lv_obj_remove_style_all(cont);
    lv_obj_set_style_grid_column_dsc_array(cont, col_dsc, 0);
    lv_obj_set_style_grid_row_dsc_array(cont, row_dsc, 0);
    lv_obj_set_size(cont, CONT_W, CONT_H);
    lv_obj_set_style_bg_color(cont, lv_color_hex(0x0F172A), 0);
    lv_obj_set_style_bg_opa(cont, 215, 0);
    lv_obj_set_pos(cont, 0, -CONT_H);
    lv_obj_set_layout(cont, LV_LAYOUT_GRID);
    lv_obj_set_scrollbar_mode(cont, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_style_pad_row(cont, 10, 0);
#if USING_TOUCH_SWITCH
    lv_obj_add_event_cb(cont, cont_event_handler, LV_EVENT_ALL, NULL);
#endif

    create_tip_label(cont, "不打断", 1, 0); // vad
    interrupt_switch = create_switch(cont, vad_switch_event_handler, 1, 2, 1);
    create_tip_label(cont, "唤醒", 2, 0); // aec
    wakeup_switch = create_switch(cont, aec_switch_event_handler, 2, 2, 1);
    create_tip_label(cont, "音量", 3, 0);
    volume_slider =
        create_slider(cont, slider_event_handler, 3, 1, VOL_MIN_LEVEL,
                      VOL_MAX_LEVEL, VOL_DEFAULE_LEVEL);
    create_tip_label(cont, "亮度", 4, 0);
    brightness_lines = create_lines(cont, line_event_handler, 4, 1, BRT_TB_SIZE,
                                    LCD_BRIGHTNESS_DEFAULT);
    create_tip_label(cont, "检查更新", 5, 0);
    update_switch =
        create_button(cont, update_switch_event_handler, "检查更新", 5, 2);
    create_tip_label(cont, VERSION, 6, 2);
    create_tip_label(cont, "版本号:", 6, 0);
    create_tip_label(cont, "新版本:", 7, 1);
    latest_version_label = create_tip_label(cont, latest_version, 7, 2);

    // 创建弹框（初始隐藏）
    update_confirm_popup = lv_obj_create(lv_screen_active());
    lv_obj_set_size(update_confirm_popup, (int32_t)(230 * sx), (int32_t)(160 * sy));
    lv_obj_center(update_confirm_popup);
    lv_obj_set_style_bg_color(update_confirm_popup, lv_color_hex(0x0F172A), 0);
    lv_obj_set_style_bg_opa(update_confirm_popup, 235, 0);
    lv_obj_set_style_border_color(update_confirm_popup, lv_color_hex(0x38BDF8), 0);
    lv_obj_set_style_border_width(update_confirm_popup, 2, 0);
    lv_obj_set_style_radius(update_confirm_popup, 14, 0);
    lv_obj_add_flag(update_confirm_popup, LV_OBJ_FLAG_HIDDEN);

    update_confirm_label = lv_label_create(update_confirm_popup);
    lv_label_set_text(update_confirm_label, "提示");
    lv_obj_align(update_confirm_label, LV_ALIGN_TOP_MID, 0, 16);
    lv_obj_set_style_text_color(update_confirm_label, lv_color_hex(0xFFFFFF), 0);
    lv_obj_add_style(update_confirm_label, &style, 0);

    update_button = lv_button_create(update_confirm_popup);
    lv_obj_set_size(update_button, 86, 34);
    lv_obj_align(update_button, LV_ALIGN_BOTTOM_MID, -50, -14);
    lv_obj_add_event_cb(update_button, update_confirm_button_event_handler,
                        LV_EVENT_CLICKED, NULL);

    lv_obj_t *update_button_label = lv_label_create(update_button);
    lv_label_set_text(update_button_label, "更新");
    lv_obj_center(update_button_label);
    lv_obj_add_style(update_button_label, &style, 0);

    cancel_button = lv_button_create(update_confirm_popup);
    lv_obj_set_size(cancel_button, 86, 34);
    lv_obj_align(cancel_button, LV_ALIGN_BOTTOM_MID, 50, -14);
    lv_obj_add_event_cb(cancel_button, update_confirm_button_event_handler,
                        LV_EVENT_CLICKED, NULL);

    lv_obj_t *cancel_button_label = lv_label_create(cancel_button);
    lv_label_set_text(cancel_button_label, "取消");
    lv_obj_center(cancel_button_label);
    lv_obj_add_style(cancel_button_label, &style, 0);

    /*------------------对话页果冻胶囊电池内部---------------------*/
    g_battery_fill = lv_obj_create(battery_outline);
    lv_obj_set_style_outline_width(g_battery_fill, 0, 0);
    lv_obj_set_style_outline_pad(g_battery_fill, 0, 0);
    lv_obj_set_style_border_width(g_battery_fill, 0, 0);
    lv_obj_set_style_bg_color(g_battery_fill, lv_color_hex(0x34D399), 0);
    lv_obj_set_size(g_battery_fill, OUTLINE_W_ST7789 - 4, OUTLINE_H_ST7789 - 4);
    lv_obj_set_style_radius(g_battery_fill, 7, 0);
    lv_obj_align(g_battery_fill, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_clear_flag(g_battery_fill, LV_OBJ_FLAG_SCROLLABLE);

    g_battery_label = lv_label_create(battery_outline);
    lv_label_set_text_fmt(g_battery_label, "%d%%", g_battery_level);
    lv_obj_set_style_text_color(g_battery_label, lv_color_hex(0x0F3557), 0);
    lv_obj_set_style_text_font(g_battery_label, font_medium, 0);
    lv_obj_align(g_battery_label, LV_ALIGN_CENTER, 0, 0);

    charging_icon = xz_jelly_charge_icon_create(battery_outline, (int32_t)(12 * ui_s));
    lv_obj_add_flag(charging_icon, LV_OBJ_FLAG_HIDDEN);
    lv_obj_align(charging_icon, LV_ALIGN_RIGHT_MID, -2, 0);

    // ====== 中间：居中玻璃果冻猫大双眼（更大更立体） ======
    img_container = lv_obj_create(main_container);
    lv_obj_remove_flag(img_container, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(img_container, scr_width, (int32_t)(146 * sy));
    lv_obj_set_style_bg_opa(img_container, LV_OPA_0, 0);
    lv_obj_set_style_pad_all(img_container, 0, 0);
    lv_obj_set_style_margin_all(img_container, 0, 0);
    lv_obj_set_style_border_width(img_container, 0, 0);

    g_main_face = xz_jelly_face_create(
        img_container, (int32_t)(224 * sx), (int32_t)(132 * sy));
    if (g_main_face)
    {
        lv_obj_align(xz_jelly_face_get_obj(g_main_face), LV_ALIGN_CENTER, 0, 0);
    }

    // ====== 底部：精巧半透冰玻字幕条（避开底部圆角，不再过大遮挡表情） ======
    lv_obj_t *text_container = lv_obj_create(main_container);
    lv_obj_remove_flag(text_container, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(text_container, scr_width, (int32_t)(56 * sy));
    lv_obj_set_style_bg_opa(text_container, LV_OPA_0, 0);
    lv_obj_set_style_pad_all(text_container, 0, 0);
    lv_obj_set_style_margin_all(text_container, 0, 0);
    lv_obj_set_style_border_width(text_container, 0, 0);

    lv_obj_t *subtitle_card = lv_obj_create(text_container);
    lv_obj_remove_style_all(subtitle_card);
    lv_obj_remove_flag(subtitle_card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(subtitle_card, scr_width - (int32_t)(52 * sx), (int32_t)(40 * sy));
    lv_obj_set_style_bg_color(subtitle_card, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_grad_color(subtitle_card, lv_color_hex(0xE0F2FE), 0);
    lv_obj_set_style_bg_grad_dir(subtitle_card, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_opa(subtitle_card, 150, 0);
    lv_obj_set_style_border_color(subtitle_card, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_width(subtitle_card, 1, 0);
    lv_obj_set_style_border_opa(subtitle_card, 210, 0);
    lv_obj_set_style_radius(subtitle_card, (int32_t)(15 * ui_s), 0);
    lv_obj_set_style_pad_hor(subtitle_card, (int32_t)(10 * sx), 0);
    lv_obj_set_style_pad_ver(subtitle_card, (int32_t)(2 * sy), 0);
    lv_obj_align(subtitle_card, LV_ALIGN_TOP_MID, 0, (int32_t)(3 * sy));

    global_label2 = lv_label_create(subtitle_card);
    lv_label_set_long_mode(global_label2, LV_LABEL_LONG_WRAP);
    lv_obj_add_style(global_label2, &style2, 0);
    lv_obj_set_style_text_color(global_label2, lv_color_hex(0x0F3557), 0);
    lv_obj_set_width(global_label2, LV_PCT(100));
    lv_obj_set_style_text_align(global_label2, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(global_label2);

    // 同步当前蓝牙与网络连接状态到待机页与对话页图标
    xiaozhi_ui_set_standby_ble(g_bt_app_env.bt_connected ? true : false);
    xiaozhi_ui_set_standby_net(g_pan_connected ? true : false);

    show_startup_animation();

    return RT_EOK;
}

// 音量进度条更新函数
void xiaozhi_ui_update_volume(int volume)
{
    if (ui_msg_queue != RT_NULL)
    {
        ui_msg_t *msg = (ui_msg_t *)rt_malloc(sizeof(ui_msg_t));
        if (msg != RT_NULL)
        {
            msg->type = UI_MSG_VOLUME_UPDATE;
            msg->data = (char *)rt_malloc(sizeof(int));
            if (msg->data != RT_NULL)
            {
                *((int *)msg->data) = volume;
                if (rt_mq_send(ui_msg_queue, &msg, sizeof(ui_msg_t *)) !=
                    RT_EOK)
                {
                    LOG_E("Failed to send volume update UI message");
                    rt_free(msg->data);
                    rt_free(msg);
                }
            }
            else
            {
                rt_free(msg);
            }
        }
    }
}
// 屏幕亮度进度条更新函数
void xiaozhi_ui_update_brightness(int brightness)
{
    if (ui_msg_queue != RT_NULL)
    {
        ui_msg_t *msg = (ui_msg_t *)rt_malloc(sizeof(ui_msg_t));
        if (msg != RT_NULL)
        {
            msg->type = UI_MSG_BRIGHTNESS_UPDATE;
            msg->data = (char *)rt_malloc(sizeof(int));
            if (msg->data != RT_NULL)
            {
                *((int *)msg->data) = brightness;
                if (rt_mq_send(ui_msg_queue, &msg, sizeof(ui_msg_t *)) !=
                    RT_EOK)
                {
                    LOG_E("Failed to send brightness update UI message");
                    rt_free(msg->data);
                    rt_free(msg);
                }
            }
            else
            {
                rt_free(msg);
            }
        }
    }
}
// 充电状态更新函数
void xiaozhi_ui_update_charge_status(uint8_t is_charging)
{
    if (ui_msg_queue != RT_NULL)
    {
        ui_msg_t *msg = (ui_msg_t *)rt_malloc(sizeof(ui_msg_t));
        if (msg != RT_NULL)
        {
            msg->type = UI_MSG_CHARGE_STATUS_CHANGED;
            msg->data = (char *)rt_malloc(sizeof(uint8_t));
            if (msg->data != RT_NULL)
            {
                *((uint8_t *)msg->data) = is_charging;
                if (rt_mq_send(ui_msg_queue, &msg, sizeof(ui_msg_t *)) !=
                    RT_EOK)
                {
                    LOG_E("Failed to send charge status update UI message");
                    rt_free(msg->data);
                    rt_free(msg);
                }
            }
            else
            {
                rt_free(msg);
            }
        }
    }
    else
    {
        rt_kprintf("ui_msg_queue = null\n");
    }
}

void xiaozhi_ui_update_standby_emoji(char *string) // emoji
{
    if (ui_msg_queue != RT_NULL)
    {
        ui_msg_t *msg = (ui_msg_t *)rt_malloc(sizeof(ui_msg_t));
        if (msg != RT_NULL)
        {
            msg->type = UI_MSG_STANDBY_EMOJI;
            msg->data = ui_strdup(string);
            if (rt_mq_send(ui_msg_queue, &msg, sizeof(ui_msg_t *)) != RT_EOK)
            {
                LOG_E("Failed to send standby emoji UI message");
                rt_free(msg->data);
                rt_free(msg);
            }
        }
    }
}
void ui_update_real_weather_and_time(void)
{
    // 异步发送消息更新天气和时间
    if (ui_msg_queue != RT_NULL)
    {
        ui_msg_t *msg = (ui_msg_t *)rt_malloc(sizeof(ui_msg_t));
        if (msg != RT_NULL)
        {
            msg->type = UI_MSG_UPDATE_WEATHER_AND_TIME;
            msg->data = RT_NULL;
            if (rt_mq_send(ui_msg_queue, &msg, sizeof(ui_msg_t *)) != RT_EOK)
            {
                LOG_E("Failed to send weather/time update message");
                rt_free(msg);
            }
        }
    }
}

void ui_swith_to_standby_screen(void)
{
    if (ui_msg_queue != RT_NULL)
    {
        ui_msg_t *msg = (ui_msg_t *)rt_malloc(sizeof(ui_msg_t));
        if (msg != RT_NULL)
        {
            msg->type = UI_MSG_SWITCH_TO_STANDBY;
            msg->data = RT_NULL;
            if (rt_mq_send(ui_msg_queue, &msg, sizeof(ui_msg_t *)) != RT_EOK)
            {
                LOG_E("Failed to send switch to standby UI message");
                rt_free(msg);
            }
        }
    }
}

void ui_switch_to_xiaozhi_screen(void)
{
    if (ui_msg_queue != RT_NULL)
    {
        ui_msg_t *msg = (ui_msg_t *)rt_malloc(sizeof(ui_msg_t));
        if (msg != RT_NULL)
        {
            msg->type = UI_MSG_SWITCH_TO_MAIN;
            msg->data = RT_NULL;
            if (rt_mq_send(ui_msg_queue, &msg, sizeof(ui_msg_t *)) != RT_EOK)
            {
                LOG_E("Failed to send switch to MAIN UI message");
                rt_free(msg);
            }
        }
    }
}

void update_xiaozhi_ui_time(void *parameter)
{

    // 获取当前时间
    xiaozhi_time_get_current(&g_current_time);

    // 使用消息队列发送更新UI的消息到UI线程
    extern rt_mq_t ui_msg_queue;
    if (ui_msg_queue != RT_NULL)
    {
        ui_msg_t *msg = (ui_msg_t *)rt_malloc(sizeof(ui_msg_t));
        if (msg != RT_NULL)
        {
            msg->type = UI_MSG_TIME_UPDATE;
            msg->data = RT_NULL;

            if (rt_mq_send(ui_msg_queue, &msg, sizeof(ui_msg_t *)) != RT_EOK)
            {
                LOG_E("Failed to send time update UI message");
                rt_free(msg);
            }
        }
    }
    else
    {
        // 如果没有消息队列，回退到直接调用（保持向后兼容）
        time_ui_update_callback();
    }
}
void update_xiaozhi_ui_weather(void *parameter)
{

    // 使用消息队列发送更新UI的消息到UI线程
    extern rt_mq_t ui_msg_queue;
    if (ui_msg_queue != RT_NULL)
    {
        ui_msg_t *msg = (ui_msg_t *)rt_malloc(sizeof(ui_msg_t));
        if (msg != RT_NULL)
        {
            msg->type = UI_MSG_WEATHER_UPDATE; // 需要定义这个消息类型
            msg->data = RT_NULL;               // 天气更新不需要额外数据

            if (rt_mq_send(ui_msg_queue, &msg, sizeof(ui_msg_t *)) != RT_EOK)
            {
                LOG_E("Failed to send weather update UI message");
                rt_free(msg);
            }
        }
    }
    else
    {
        // 如果没有消息队列，回退到直接调用（保持向后兼容）
        weather_ui_update_callback();
    }
}

void xiaozhi_ui_chat_status(char *string) // top text
{
    if (ui_msg_queue != RT_NULL)
    {
        ui_msg_t *msg = (ui_msg_t *)rt_malloc(sizeof(ui_msg_t));
        if (msg != RT_NULL)
        {
            msg->type = UI_MSG_CHAT_STATUS;
            msg->data = ui_strdup(string);
            if (rt_mq_send(ui_msg_queue, &msg, sizeof(ui_msg_t *)) != RT_EOK)
            {
                LOG_E("Failed to send UI message");
                rt_free(msg->data);
                rt_free(msg);
            }
        }
    }
}

void xiaozhi_ui_reinit_audio(void)
{
    if (ui_msg_queue != RT_NULL)
    {
        ui_msg_t *msg = (ui_msg_t *)rt_malloc(sizeof(ui_msg_t));
        if (msg != RT_NULL)
        {
            msg->type = UI_MSG_REINIT_AUDIO;
            msg->data = RT_NULL;
            if (rt_mq_send(ui_msg_queue, &msg, sizeof(ui_msg_t *)) != RT_EOK)
            {
                LOG_E("Failed to send reinit audio UI message");
                rt_free(msg);
            }
        }
    }
}

void xiaozhi_ui_standby_chat_output(char *string)
{
    if (ui_msg_queue != RT_NULL)
    {
        ui_msg_t *msg = (ui_msg_t *)rt_malloc(sizeof(ui_msg_t));
        if (msg != RT_NULL)
        {
            msg->type = UI_MSG_STANDBY_CHAT_OUTPUT;
            msg->data = ui_strdup(string);
            if (rt_mq_send(ui_msg_queue, &msg, sizeof(ui_msg_t *)) != RT_EOK)
            {
                LOG_E("Failed to send standby_chat UI message");
                rt_free(msg->data);
                rt_free(msg);
            }
        }
    }
}

void xiaozhi_ui_chat_output(char *string)
{
    if (ui_msg_queue != RT_NULL)
    {
        ui_msg_t *msg = (ui_msg_t *)rt_malloc(sizeof(ui_msg_t));
        if (msg != RT_NULL)
        {
            msg->type = UI_MSG_CHAT_OUTPUT;
            msg->data = ui_strdup(string);
            if (rt_mq_send(ui_msg_queue, &msg, sizeof(ui_msg_t *)) != RT_EOK)
            {
                LOG_E("Failed to send UI message");
                rt_free(msg->data);
                rt_free(msg);
            }
        }
    }
}

static void switch_to_second_part(void *parameter)
{
    if (ui_msg_queue != RT_NULL)
    {
        ui_msg_t *msg = (ui_msg_t *)rt_malloc(sizeof(ui_msg_t));
        if (msg != RT_NULL)
        {
            msg->type = UI_MSG_TTS_SWITCH_PART;
            msg->data = RT_NULL; // 这个消息不需要数据
            if (rt_mq_send(ui_msg_queue, &msg, sizeof(ui_msg_t *)) != RT_EOK)
            {
                rt_free(msg);
            }
        }
    }
}
void xiaozhi_ui_tts_output(char *string)
{
    if (ui_msg_queue != RT_NULL)
    {
        ui_msg_t *msg = (ui_msg_t *)rt_malloc(sizeof(ui_msg_t));
        if (msg != RT_NULL)
        {
            msg->type = UI_MSG_TTS_OUTPUT;
            msg->data = ui_strdup(string);
            if (rt_mq_send(ui_msg_queue, &msg, sizeof(ui_msg_t *)) != RT_EOK)
            {
                ui_free(msg->data);
                rt_free(msg);
            }
        }
    }
}

void xiaozhi_ui_update_emoji(char *string) // emoji
{
    if (ui_msg_queue != RT_NULL)
    {
        ui_msg_t *msg = (ui_msg_t *)rt_malloc(sizeof(ui_msg_t));
        if (msg != RT_NULL)
        {
            msg->type = UI_MSG_UPDATE_EMOJI;
            msg->data = ui_strdup(string);
            if (rt_mq_send(ui_msg_queue, &msg, sizeof(ui_msg_t *)) != RT_EOK)
            {
                LOG_E("Failed to send UI message");
                rt_free(msg->data);
                rt_free(msg);
            }
        }
    }
}

void xiaozhi_ui_update_ble(char *string) // ble
{
    if (ui_msg_queue != RT_NULL)
    {
        ui_msg_t *msg = (ui_msg_t *)rt_malloc(sizeof(ui_msg_t));
        if (msg != RT_NULL)
        {
            msg->type = UI_MSG_UPDATE_BLE;
            msg->data = ui_strdup(string);
            if (rt_mq_send(ui_msg_queue, &msg, sizeof(ui_msg_t *)) != RT_EOK)
            {
                LOG_E("Failed to send UI message");
                rt_free(msg->data);
                rt_free(msg);
            }
        }
    }
}

// 更新确认弹框的函数
void xiaozhi_ui_update_confirm_popup(ui_msg_type_t type, BOOL needs_update)
{
    if (ui_msg_queue != RT_NULL)
    {
        ui_msg_t *msg = (ui_msg_t *)rt_malloc(sizeof(ui_msg_t));
        if (msg != RT_NULL)
        {
            msg->type = type;
            if (type == UI_MSG_SHOW_UPDATE_CONFIRM)
            {
                msg->data = (char *)rt_malloc(sizeof(BOOL));
                if (msg->data != RT_NULL)
                {
                    *((BOOL *)msg->data) = needs_update;
                    if (rt_mq_send(ui_msg_queue, &msg, sizeof(ui_msg_t *)) !=
                        RT_EOK)
                    {
                        LOG_E("Failed to send show update confirm UI message");
                        rt_free(msg->data);
                        rt_free(msg);
                    }
                }
                else
                {
                    rt_free(msg);
                }
            }
            else
            {
                msg->data = RT_NULL;
                if (rt_mq_send(ui_msg_queue, &msg, sizeof(ui_msg_t *)) !=
                    RT_EOK)
                {
                    LOG_E("Failed to send UI message");
                    rt_free(msg);
                }
            }
        }
    }
}
// 更新最新版本号显示的函数
void xiaozhi_ui_update_latest_version(char *version)
{
    if (ui_msg_queue != RT_NULL)
    {
        ui_msg_t *msg = (ui_msg_t *)rt_malloc(sizeof(ui_msg_t));
        if (msg != RT_NULL)
        {
            msg->type = UI_MSG_UPDATE_LATEST_VERSION;
            msg->data = ui_strdup(version);
            if (rt_mq_send(ui_msg_queue, &msg, sizeof(ui_msg_t *)) != RT_EOK)
            {
                LOG_E("Failed to send update latest version UI message");
                rt_free(msg->data);
                rt_free(msg);
            }
        }
    }
}

// 用于发送模拟按钮更新确认弹框按钮事件的UI消息
void xiaozhi_ui_update_confirm_button_event(bool is_update_button)
{
    if (ui_msg_queue != RT_NULL)
    {
        ui_msg_t *msg = (ui_msg_t *)rt_malloc(sizeof(ui_msg_t));
        if (msg != RT_NULL)
        {
            msg->type = UI_MSG_CONFIRM_BUTTON_EVENT;
            // 使用 data 字段存储按钮类型信息：1表示更新按钮，0表示取消按钮
            msg->data = (char *)rt_malloc(sizeof(bool));
            if (msg->data != RT_NULL)
            {
                memcpy(msg->data, &is_update_button, sizeof(bool));
                if (rt_mq_send(ui_msg_queue, &msg, sizeof(ui_msg_t *)) !=
                    RT_EOK)
                {
                    LOG_E("Failed to send update confirm button event UI "
                          "message");
                    rt_free(msg->data);
                    rt_free(msg);
                }
            }
            else
            {
                rt_free(msg);
            }
        }
    }
}

static void pm_event_handler(gui_pm_event_type_t event)
{
    LOG_I("in pm_event_handle");
    lv_obj_t *now_screen = lv_screen_active();
    switch (event)
    {
    case GUI_PM_EVT_SUSPEND:
    {
        LOG_I("in GUI_PM_EVT_SUSPEND");
        xz_jelly_face_set_paused(g_main_face, true);
        lv_timer_enable(false);
        g_low_power_mode = true;
        break;
    }
    case GUI_PM_EVT_RESUME:
    {

        g_low_power_mode = false;

        if (update_time_ui_timer)
        {
            rt_timer_start(update_time_ui_timer); // 醒来继续开定时器更新ui
        }

        if (update_weather_ui_timer)
        {
            rt_timer_start(update_weather_ui_timer);
        }

        lv_timer_enable(true);
        xz_jelly_face_set_paused(g_main_face, (now_screen == standby_screen));
        if (ui_sleep_timer)
        {
            lv_timer_delete(ui_sleep_timer);
            ui_sleep_timer = NULL;
        }
        if (shutdown_state &&
            lowpower_shutdown_state) // 如果是关机消息触发的唤醒，就不再切换到对话界面去了
        {
            rt_kprintf("恢复屏幕-> 对话\n");
            ui_switch_to_xiaozhi_screen();
            shutdown_state = TRUE;
            lowpower_shutdown_state = TRUE;
        }
        if (!thiz->vad_enabled)
        {
            thiz->vad_enabled = true;
            xz_aec_mic_open(thiz);
            rt_kprintf("PM resume: mic reopened\n");
        }
        break;
    }
    default:
    {
        RT_ASSERT(0);
    }
    }
}
void pm_ui_init()
{

    int8_t wakeup_pin;
    uint16_t gpio_pin;
    GPIO_TypeDef *gpio;

    gpio = GET_GPIO_INSTANCE(BSP_KEY1_PIN);
    gpio_pin = GET_GPIOx_PIN(BSP_KEY1_PIN);

    wakeup_pin = HAL_HPAON_QueryWakeupPin(gpio, gpio_pin);
    RT_ASSERT(wakeup_pin >= 0);

    lcd_device = rt_device_find(LCD_DEVICE_NAME);
    if (lcd_device == RT_NULL)
    {
        LOG_I("lcd_device!=NULL!");
        RT_ASSERT(0);
    }
#ifdef BSP_USING_PM
    pm_enable_pin_wakeup(wakeup_pin, AON_PIN_MODE_DOUBLE_EDGE);
    gui_ctx_init();
    gui_pm_init(lcd_device, pm_event_handler);
#endif
}
void xiaozhi_ui_set_standby_ble(bool connected)
{
    xz_jelly_ble_icon_set_connected(g_standby_ble_icon, connected);
    xz_jelly_ble_icon_set_connected(g_chat_ble_icon, connected);
}

void xiaozhi_ui_set_standby_net(bool connected)
{
    xz_jelly_net_icon_set_connected(g_standby_net_icon, connected);
    xz_jelly_net_icon_set_connected(g_chat_net_icon, connected);
}

void xiaozhi_ui_set_weather_code(const char *code)
{
    xz_jelly_weather_icon_set_code(g_weather_icon, code);
}

void xiaozhi_update_battery_level(int level)
{
    // 确保电量在 0 到 100 之间
    g_battery_level = level;
    if (g_battery_fill)
    {
        int width = (OUTLINE_W_ST7789 - 4) * g_battery_level / 100;

        if (width < 2 && g_battery_level > 0)
            width = 2;                           // 最小宽度为 2
        lv_obj_set_width(g_battery_fill, width); // 根据电量设置填充宽度

        // 更新颜色（玻璃果冻配色）
        if (g_battery_level <= 20)
        {
            lv_obj_set_style_bg_color(g_battery_fill, lv_color_hex(0xFB7185), 0);
        }
        else if (g_battery_level <= 50)
        {
            lv_obj_set_style_bg_color(g_battery_fill, lv_color_hex(0xFBBF24), 0);
        }
        else
        {
            lv_obj_set_style_bg_color(g_battery_fill, lv_color_hex(0x34D399), 0);
        }
    }

    if (g_battery_label)
    {
        lv_label_set_text_fmt(g_battery_label, "%d%%", g_battery_level);
    }

    // 状态栏的环形电池显示
    if (battery_arc)
    {
        lv_arc_set_value(battery_arc, g_battery_level);

        if (g_battery_level <= 20)
        {
            lv_obj_set_style_arc_color(battery_arc, lv_color_hex(0xFB7185),
                                       LV_PART_INDICATOR);
        }
        else if (g_battery_level <= 50)
        {
            lv_obj_set_style_arc_color(battery_arc, lv_color_hex(0xFBBF24),
                                       LV_PART_INDICATOR);
        }
        else
        {
            lv_obj_set_style_arc_color(battery_arc, lv_color_hex(0x34D399),
                                       LV_PART_INDICATOR);
        }
    }

    if (battery_percent_label)
    {
        lv_label_set_text_fmt(battery_percent_label, "%d", g_battery_level);
    }
}

void xiaozhi_ui_task(void *args)
{
    rt_err_t ret = RT_EOK;
    rt_uint32_t ms;
    static rt_device_t touch_device;
    rt_sem_init(&update_ui_sema, "update_ui", 1, RT_IPC_FLAG_FIFO);
    rt_kprintf("xiaozhi_ui_task start\n");
    // 初始化UI消息队列
    ui_msg_queue =
        rt_mq_create("ui_msg", sizeof(ui_msg_t *), 20, RT_IPC_FLAG_FIFO);
    if (ui_msg_queue == RT_NULL)
    {
        LOG_E("Failed to create UI message queue");
        return;
    }
    // 初始化UI消息邮箱
    if (g_ui_task_mb == RT_NULL)
    {
        g_ui_task_mb = rt_mb_create("ui_mb", 8, RT_IPC_FLAG_FIFO);
        RT_ASSERT(g_ui_task_mb != RT_NULL);
    }
    /* init littlevGL */
    ret = littlevgl2rtt_init("lcd");
    if (ret != RT_EOK)
    {
        return;
    }

#ifdef BSP_USING_PM
    pm_ui_init();
#endif
    // 如果是低电量模式，简化初始化
    if (!g_skip_startup)
    {
        rt_kprintf("Low battery mode: simplified UI task initialization\n");

        // 只创建必要的字体和样式
        float scale = get_scale_factor();
        g_scale = scale;

        const int base_font_size = 30;
        const int adjusted_font_size = (int)(base_font_size * scale + 0.5f);

        lv_style_init(&style);
        lv_font_t *font = lv_tiny_ttf_create_data(
            xiaozhi_font, xiaozhi_font_size, adjusted_font_size);
        lv_style_set_text_font(&style, font);
        lv_style_set_text_align(&style, LV_TEXT_ALIGN_CENTER);
        lv_style_set_text_color(&style, lv_color_hex(0xFFFFFF));
        lv_obj_set_style_bg_color(lv_screen_active(), lv_color_hex(0x000000),
                                  LV_PART_MAIN | LV_STATE_DEFAULT);

        ret = xiaozhi_ui_obj_init();
        if (ret != RT_EOK)
        {
            return;
        }

        // 低电量模式下的简化主循环
        while (1)
        {
            rt_uint32_t ui_event;

            // 只处理低电量相关的UI事件
            if (rt_mb_recv(g_ui_task_mb, &ui_event, 0) == RT_EOK)
            {
                if (ui_event == UI_EVENT_LOW_BATTERY_WARNING)
                {
                    show_low_battery_warning();
                }
            }

            if (RT_EOK == rt_sem_trytake(&update_ui_sema))
            {
                ms = lv_task_handler();
                rt_thread_mdelay(ms);
                rt_sem_release(&update_ui_sema);
            }
        }
        return; // 低电量模式下不执行后续的正常初始化
    }
    float scale = get_scale_factor();

    const int medium_font_size = (int)(25 * scale + 0.5f); // 秒显示
    // 创建不同大小的字体并赋值给全局变量

    font_medium = lv_tiny_ttf_create_data(xiaozhi_font, xiaozhi_font_size,
                                          medium_font_size);

    g_scale = scale; // 保存全局缩放因子
    rt_kprintf("Scale factor: %.2f\n", scale);
    const int base_font_size = 30;
    const int adjusted_font_size = (int)(base_font_size * scale + 0.5f);

    const int base_font_size_battery = 14;
    const int adjusted_font_size_battery =
        (int)(base_font_size_battery * scale + 0.5f);
    lv_style_init(&style2);
    lv_style_set_text_font(&style2, font_medium);
    lv_style_set_text_align(&style2, LV_TEXT_ALIGN_CENTER);
    lv_style_set_text_color(&style2, lv_color_hex(0xFFFFFF));

    lv_style_init(&style);
    lv_font_t *font = lv_tiny_ttf_create_data(xiaozhi_font, xiaozhi_font_size,
                                              adjusted_font_size);
    lv_style_set_text_font(&style, font);
    lv_style_set_text_align(&style, LV_TEXT_ALIGN_CENTER);
    lv_style_set_text_color(&style, lv_color_hex(0xFFFFFF));
    lv_obj_set_style_bg_color(lv_screen_active(), lv_color_hex(0x000000),
                              LV_PART_MAIN | LV_STATE_DEFAULT); // SET BG COLOR

    ret = xiaozhi_ui_obj_init();
    if (ret != RT_EOK)
    {
        return;
    }

    rt_charge_set_rx_ind(charger_event_callback); // 初始化充电检测
    set_charge_icon();

    xiaozhi_ui_update_ble("close");
    xiaozhi_ui_chat_status("连接中...");
    xiaozhi_ui_chat_output("等待连接...");
    xiaozhi_ui_update_emoji("neutral");

    // 每秒更新时间的ui
    if (!update_time_ui_timer)
    {
        update_time_ui_timer =
            rt_timer_create("update_ui_time", update_xiaozhi_ui_time, NULL,
                            rt_tick_from_millisecond(1000), // 每秒更新time的ui
                            RT_TIMER_FLAG_PERIODIC | RT_TIMER_FLAG_SOFT_TIMER);
    }
    else
    {
        rt_timer_stop(update_time_ui_timer);
    }
    rt_timer_start(update_time_ui_timer);

    // 更新天气
    if (!update_weather_ui_timer)
    {
        update_weather_ui_timer =
            rt_timer_create("update_ui_time", update_xiaozhi_ui_weather, NULL,
                            rt_tick_from_millisecond(1800000), // 30分钟
                            RT_TIMER_FLAG_PERIODIC | RT_TIMER_FLAG_SOFT_TIMER);
    }
    else
    {
        rt_timer_stop(update_weather_ui_timer);
    }
    rt_timer_start(update_weather_ui_timer);

    while (1)
    {
        rt_uint32_t btn_event;
        rt_uint32_t ui_event;
        // 先处理充电消息
        if (g_charge_status_isr_pending)
        {
            uint8_t v = g_charge_status_isr_value;
            g_charge_status_isr_pending = 0;
            xiaozhi_ui_update_charge_status(v);
        }
        if (g_kws_force_exit)
        {
            g_kws_force_exit = 0;
            kws_demo_stop();
        }

        // 处理关机事件
        if (rt_mb_recv(g_ui_task_mb, &ui_event, 0) == RT_EOK)
        {
            if (ui_event == UI_EVENT_SHUTDOWN)
            {
                show_shutdown();
            }
            else if (ui_event == UI_EVENT_LOW_BATTERY_SHUTDOWN)
            {
                g_screen_before_low_battery = lv_screen_active();
                show_low_battery_shutdown();
            }
            else if (ui_event == UI_EVENT_LOW_BATTERY_WARNING)
            {
                show_low_battery_warning();
            }
        }
        // 处理按钮事件
        if (rt_mb_recv(g_button_event_mb, &btn_event, 0) == RT_EOK)
        {
            rt_kprintf("button event: %d\n", btn_event);
            switch (btn_event)
            {
            case BUTTON_EVENT_PRESSED:
                ws_send_speak_abort(&g_xz_ws.clnt, g_xz_ws.session_id,
                                    kAbortReasonWakeWordDetected);
                xz_speaker(0); // 关闭扬声器
                rt_kprintf("vad_enabled jjjjjk\n");
#ifdef BSP_USING_PM
                if (!thiz->vad_enabled)
                {
                    rt_kprintf("vad_enabled\n");
                    thiz->vad_enabled = true;
                    xz_aec_mic_open(thiz);
                }
#endif
                xiaozhi_ui_chat_status("聆听中...");
                break;

            case BUTTON_EVENT_RELEASED:
                xiaozhi_ui_chat_status("待命中...");
#if !PKG_XIAOZHI_USING_AEC
                ws_send_listen_stop(&g_xz_ws.clnt, g_xz_ws.session_id);
                xz_mic(0);
#endif // !PKG_XIAOZHI_USING_AEC
                break;

            default:
                break;
            }
        }

        rt_uint32_t battery_level;
        if (rt_mb_recv(g_battery_mb, &battery_level, 0) == RT_EOK)
        {
            // rt_kprintf("Battery level received: %d\n", battery_level);
            xiaozhi_update_battery_level(battery_level);
        }

        // 处理UI消息队列中的消息
        ui_msg_t *msg;
        while (rt_mq_recv(ui_msg_queue, &msg, sizeof(ui_msg_t *), 0) == RT_EOK)
        {
            switch (msg->type)
            {
            case UI_MSG_STANDBY_CHAT_OUTPUT:
                if (msg->data)
                {
                    lv_label_set_text(ui_Label3, msg->data);
                }
                break;
            case UI_MSG_UPDATE_WEATHER_AND_TIME:
                LOG_I("update weather and time\n");
                rt_mb_send(g_bt_app_mb, UPDATE_REAL_WEATHER_AND_TIME);
                break;
            case UI_MSG_STANDBY_EMOJI:
                if (msg->data)
                {
                    // 待机页迷你小表情同步支持全部小智情绪
                    xz_jelly_mini_face_set_emotion_str(g_standby_face, msg->data);
                }
                break;
            case UI_MSG_SWITCH_TO_STANDBY:
                if (standby_screen)
                {
                    lv_screen_load(standby_screen);
                    lv_obj_set_parent(cont, lv_screen_active());
                    lv_obj_set_parent(update_confirm_popup, lv_screen_active());
                    lv_obj_move_foreground(cont);
                }
                xz_jelly_face_set_paused(g_main_face, true);

                // mic关闭，开启KWS
                xz_aec_mic_close(thiz);
                if (aec_enabled)
                {
                    kws_demo();
                }

                if (ui_sleep_timer != NULL)
                {
                    lv_timer_delete(ui_sleep_timer);
                    ui_sleep_timer = NULL;
                }
                if (g_pan_connected)
                {
                    rt_kprintf("create sleep timer1\n");
                    ui_sleep_timer =
                        lv_timer_create(ui_sleep_callback, 60000, NULL);
                }

                if (standby_update_timer != NULL)
                {
                    lv_timer_delete(standby_update_timer);
                }

                // 创建定时器，稍后执行更新
                standby_update_timer =
                    lv_timer_create(standby_update_callback, 100, NULL);

                break;

            case UI_MSG_SWITCH_TO_MAIN:
                if (main_container)
                {
                    if (ui_sleep_timer)
                    {
                        lv_timer_delete(ui_sleep_timer);
                        ui_sleep_timer = NULL;
                    }

                    lv_screen_load(lv_obj_get_screen(main_container));
                    lv_obj_set_parent(cont, lv_screen_active());
                    lv_obj_set_parent(update_confirm_popup, lv_screen_active());
                    lv_obj_move_foreground(cont);
                }
                xz_jelly_face_set_paused(g_main_face, false);
                // mic开启，关闭KWS
                xz_aec_mic_open(thiz);
                if (g_kws_force_exit)
                {
                    g_kws_force_exit = 0;
                    kws_demo_stop();
                }
                break;
            case UI_MSG_WEATHER_UPDATE:
                weather_ui_update_callback();
                break;
            case UI_MSG_TIME_UPDATE:
                time_ui_update_callback();
                break;
            case UI_MSG_CHAT_STATUS:
                if (msg->data)
                {
                    lv_label_set_text(global_label1, msg->data);
                    if (strstr(msg->data, "聆听") != NULL)
                    {
                        xz_jelly_face_set_voice_mode(g_main_face, XZ_VOICE_LISTENING);
                    }
                    else if (strstr(msg->data, "讲话") != NULL)
                    {
                        xz_jelly_face_set_voice_mode(g_main_face, XZ_VOICE_SPEAKING);
                    }
                    else if (strstr(msg->data, "休眠") != NULL ||
                             strstr(msg->data, "睡眠") != NULL)
                    {
                        xz_jelly_face_set_voice_mode(g_main_face, XZ_VOICE_SLEEPING);
                    }
                    else
                    {
                        xz_jelly_face_set_voice_mode(g_main_face, XZ_VOICE_IDLE);
                    }
                }
                break;
            case UI_MSG_CHAT_OUTPUT:
                if (msg->data)
                {
                    lv_label_set_text(global_label2, msg->data);
                }
                break;
            case UI_MSG_VOLUME_UPDATE:
                if (msg->data)
                {
                    int volume = *((int *)msg->data);
                    if (volume_slider)
                    {
                        lv_slider_set_value(volume_slider, volume, LV_ANIM_OFF);
                    }
                }
                break;
            case UI_MSG_BRIGHTNESS_UPDATE:
                if (msg->data)
                {
                    int brightness = *((int *)msg->data);
                    // 更新亮度显示条
                    if (brightness_lines)
                    {
                        uint32_t cnt = lv_obj_get_child_count(brightness_lines);
                        lv_obj_t *child;
                        uint16_t i = 0;
                        // 根据亮度值更新显示条的颜色
                        while (i < cnt)
                        {
                            child = lv_obj_get_child(brightness_lines, i);
                            if (brigtness_tb[i] <= brightness)
                                lv_obj_set_style_bg_color(
                                    child,
                                    lv_palette_main(LV_PALETTE_LIGHT_GREEN), 0);
                            else
                                lv_obj_set_style_bg_color(
                                    child, lv_palette_main(LV_PALETTE_GREY), 0);
                            i++;
                        }
                    }
                }
                break;
            case UI_MSG_CHARGE_STATUS_CHANGED:
                if (msg->data)
                {
                    uint8_t is_charging = *((uint8_t *)msg->data);
                    bool should_show_charging =
                        is_charging && (g_battery_level < 100);
                    if (charging_icon)
                    {
                        if (should_show_charging)
                        {
                            lv_obj_clear_flag(charging_icon,
                                              LV_OBJ_FLAG_HIDDEN);
                            rt_kprintf("显示充电图标\n");
                        }
                        else
                        {
                            if (is_charging && g_battery_level >= 100)
                            {
                                rt_kprintf(
                                    "电量已满，隐藏充电图标 (电量: %d%%)\n",
                                    g_battery_level);
                                lv_obj_add_flag(charging_icon,
                                                LV_OBJ_FLAG_HIDDEN);
                            }
                            else
                            {
                                rt_kprintf("隐藏充电图标\n");
                                lv_obj_add_flag(charging_icon,
                                                LV_OBJ_FLAG_HIDDEN);
                            }
                        }
                    }
                    if (standby_charging_icon)
                    {
                        if (should_show_charging)
                        {
                            lv_obj_clear_flag(standby_charging_icon,
                                              LV_OBJ_FLAG_HIDDEN);
                            if (battery_percent_label)
                                lv_obj_add_flag(battery_percent_label,
                                                LV_OBJ_FLAG_HIDDEN);
                            rt_kprintf("显示待机界面充电图标 (电量: %d%%)\n",
                                       g_battery_level);
                        }
                        else
                        {
                            lv_obj_add_flag(standby_charging_icon,
                                            LV_OBJ_FLAG_HIDDEN);
                            if (battery_percent_label)
                                lv_obj_clear_flag(battery_percent_label,
                                                  LV_OBJ_FLAG_HIDDEN);
                            if (is_charging && g_battery_level >= 100)
                            {
                                rt_kprintf("电量已满，隐藏待机界面充电图标 "
                                           "(电量: %d%%)\n",
                                           g_battery_level);
                            }
                            else
                            {
                                rt_kprintf("隐藏待机界面充电图标\n");
                            }
                        }
                    }
                }
                break;
            case UI_MSG_UPDATE_EMOJI:
                if (msg->data)
                {
                    // 主对话页与待机页迷你小表情均支持完整小智多表情映射
                    xz_jelly_face_set_emotion_str(g_main_face, msg->data);
                    xz_jelly_mini_face_set_emotion_str(g_standby_face, msg->data);
                }
                break;
            case UI_MSG_UPDATE_BLE:
                if (msg->data)
                {
                    bool pan_on = (strcmp(msg->data, "open") == 0);
                    bool ble_on = pan_on || (g_bt_app_env.bt_connected ? true : false);
                    bool net_on = pan_on || (g_pan_connected ? true : false);
                    xiaozhi_ui_set_standby_ble(ble_on);
                    xiaozhi_ui_set_standby_net(net_on);
                }
                break;
            case UI_MSG_TTS_OUTPUT:
                if (msg->data)
                {
                    int len = strlen(msg->data);
                    rt_kprintf("len == %d\n", len);

                    if (len > SHOW_TEXT_LEN)
                    {
                        // 查看 SHOW_TEXT_LEN 是否落在一个多字节字符中间
                        int cut_pos = SHOW_TEXT_LEN;

                        // 向前调整到完整的 UTF-8 字符起点
                        while (cut_pos > 0 &&
                               ((unsigned char)msg->data[cut_pos] & 0xC0) ==
                                   0x80)
                        {
                            cut_pos--;
                        }

                        if (cut_pos == 0) // 找不到合适的截断点，直接截断
                            cut_pos = SHOW_TEXT_LEN;

                        // 截取第一部分
                        char first_part[SHOW_TEXT_LEN + 1];
                        strncpy(first_part, msg->data, cut_pos);
                        first_part[cut_pos] = '\0'; // 确保字符串结束

                        // 剩余部分从 cut_pos 开始
                        strncpy(g_second_part, msg->data + cut_pos,
                                sizeof(g_second_part) - 1);
                        g_second_part[sizeof(g_second_part) - 1] =
                            '\0'; // 确保结尾
                        g_label_for_second_part = global_label2;

                        lv_label_set_text(global_label2, first_part);
#ifdef BSP_USING_PM
                        lv_display_trigger_activity(NULL);
#endif // BSP_USING_PM

                        // 创建定时器
                        if (!g_split_text_timer)
                        {
                            g_split_text_timer = rt_timer_create(
                                "next_text", switch_to_second_part, NULL,
                                rt_tick_from_millisecond(
                                    7000), // 6.5秒后显示下一部分
                                RT_TIMER_FLAG_ONE_SHOT |
                                    RT_TIMER_FLAG_SOFT_TIMER);
                        }
                        else
                        {
                            rt_timer_stop(g_split_text_timer);
                        }
                        rt_timer_start(g_split_text_timer);
                    }
                    else
                    {
                        lv_label_set_text(global_label2, msg->data);
                    }
                }
                break;
            case UI_MSG_TTS_SWITCH_PART:
                if (g_label_for_second_part && strlen(g_second_part) > 0)
                {
                    int len = strlen(g_second_part);
                    if (len > SHOW_TEXT_LEN)
                    {
                        // 再次分割文本
                        char first_part[SHOW_TEXT_LEN + 1];
                        char remaining[512];

                        // 查找合适的截断点
                        int cut_pos = SHOW_TEXT_LEN;
                        while (cut_pos > 0 &&
                               ((unsigned char)g_second_part[cut_pos] & 0xC0) ==
                                   0x80)
                        {
                            cut_pos--;
                        }

                        strncpy(first_part, g_second_part, cut_pos);
                        first_part[cut_pos] = '\0';

                        strncpy(remaining, g_second_part + cut_pos,
                                sizeof(remaining) - 1);
                        remaining[sizeof(remaining) - 1] = '\0';

                        // 显示当前部分
                        lv_label_set_text(g_label_for_second_part, first_part);

                        // 保存剩余部分
                        strncpy(g_second_part, remaining,
                                sizeof(g_second_part) - 1);
                        g_second_part[sizeof(g_second_part) - 1] = '\0';

                        // 重置定时器以显示下一部分
                        rt_timer_control(
                            g_split_text_timer, RT_TIMER_CTRL_SET_TIME,
                            &(rt_tick_t){rt_tick_from_millisecond(7000)});
                        rt_timer_start(g_split_text_timer);
                    }
                    else
                    {
                        // 最后一部分，直接显示
                        lv_label_set_text(g_label_for_second_part,
                                          g_second_part);
                        memset(g_second_part, 0, sizeof(g_second_part));
                        g_label_for_second_part = NULL;
                    }
                }
                break;
            case UI_MSG_SHOW_UPDATE_CONFIRM:
                if (msg->data)
                {
                    BOOL needs_update = *((BOOL *)msg->data);
                    LOG_D("UI_MSG_SHOW_UPDATE_CONFIRM\n");

                    // 显示弹框
                    if (update_confirm_popup)
                    {

                        lv_obj_remove_flag(update_confirm_popup,
                                           LV_OBJ_FLAG_HIDDEN);
                    }

                    // 根据是否有更新设置弹框内容
                    if (needs_update)
                    {
                        LOG_D("UI_MSG_SHOW_UPDATE_CONFIRM: needs_update\n");
                        // 如果有新版本，显示更新提示和按钮
                        if (update_confirm_label)
                        {
                            char update_text[32];
                            snprintf(update_text, sizeof(update_text),
                                     "发现新版本%s", latest_version);
                            lv_label_set_text(update_confirm_label,
                                              update_text);
                        }
                        if (update_button)
                        {
                            lv_obj_remove_flag(update_button,
                                               LV_OBJ_FLAG_HIDDEN);
                        }
                    }
                    else
                    {
                        LOG_D("UI_MSG_SHOW_UPDATE_CONFIRM: no update\n");
                        // 如果没有新版本，显示无需更新提示并隐藏更新按钮
                        if (update_confirm_label)
                        {
                            lv_label_set_text(update_confirm_label,
                                              "当前已是最新版本");
                        }
                        if (update_button)
                        {
                            lv_obj_add_flag(update_button,
                                            LV_OBJ_FLAG_HIDDEN); // 隐藏更新按钮
                        }
                    }
                }
                break;
            case UI_MSG_UPDATE_LATEST_VERSION:
                if (msg->data && latest_version_label)
                {
                    lv_label_set_text(latest_version_label, msg->data);

                    // 显示版本提示弹框
                    if (update_confirm_popup)
                    {
                        char update_text[32];
                        snprintf(update_text, sizeof(update_text),
                                 "发现新版本%s", msg->data);
                        lv_label_set_text(update_confirm_label, update_text);
                        lv_obj_remove_flag(update_confirm_popup,
                                           LV_OBJ_FLAG_HIDDEN);
                    }
                }
                break;
            case UI_MSG_REINIT_AUDIO:
                rt_kprintf("UI thread: reinitializing audio\n");
                reinit_audio();
                break;
            case UI_MSG_CONFIRM_BUTTON_EVENT:
                // 从消息数据中获取按钮类型
                BOOL is_update_button = *(BOOL *)msg->data;
                // 检查弹框是否已创建且可见
                if (update_confirm_popup &&
                    !lv_obj_has_flag(update_confirm_popup, LV_OBJ_FLAG_HIDDEN))
                {
                    if (is_update_button)
                    {
                        // 模拟点击更新按钮
                        if (update_button &&
                            !lv_obj_has_flag(update_button, LV_OBJ_FLAG_HIDDEN))
                        {
                            lv_obj_send_event(update_button, LV_EVENT_CLICKED,
                                              NULL);
                        }
                    }
                    else
                    {
                        // 模拟点击取消按钮
                        if (cancel_button)
                        {
                            lv_obj_send_event(cancel_button, LV_EVENT_CLICKED,
                                              NULL);
                        }
                    }
                }
                break;
            }
            // 释放消息内存
            ui_free(msg->data);
            rt_free(msg);
        }
        if (RT_EOK == rt_sem_trytake(&update_ui_sema))
        {
            ms = lv_task_handler();
            switch_anim_timeout_check();

            char *current_text = lv_label_get_text(global_label1);
            lv_obj_t *current_screen = lv_screen_active();
            // rt_kprintf("current_screen: %p, main_container: %p\n",
            // current_screen, main_container); rt_kprintf("inactive_time: %d,
            // limit: %d\n", lv_display_get_inactive_time(NULL),
            // IDLE_TIME_LIMIT);
            if (lv_display_get_inactive_time(NULL) > IDLE_TIME_LIMIT &&
                current_screen != standby_screen &&
                current_screen != g_startup_screen &&
                current_screen != shutdown_screen &&
                current_screen != sleep_screen &&
                current_screen != low_battery_shutdown_screen &&
                g_pan_connected) // 如果当前满足了屏幕不活跃的时间，并且当前屏幕不是待机屏幕，当前屏幕不是开机启动屏幕，当前屏幕不是关机屏幕，当前屏幕不是睡眠屏幕
            { // 加这些条件的限制是为了保证只有在对话界面才会进入休眠阶段

                rt_kprintf("listen_tick\n");
                last_listen_tick = 1;
                lv_display_trigger_activity(NULL);
            }
            // 低功耗判断
#ifdef XIAOZHI_USING_MQTT
            if (mqtt_g_state == kDeviceStateUnknown && last_listen_tick > 0 &&
                g_pan_connected && she_bei_ma)
#else
            if (g_xz_ws.is_connected == 0 && last_listen_tick > 0 &&
                g_pan_connected && she_bei_ma)
#endif
            {
                rt_tick_t now = rt_tick_get();
                rt_tick_t delta = now - last_listen_tick;
                rt_kprintf("last_listen_tick: %d, now: %d, delta: %d\n",
                           last_listen_tick, now, delta);
                if (delta < rt_tick_from_millisecond(12000))
                {
                    LOG_I("Websocket disconnected, entering low power mode");
                    lv_display_trigger_activity(NULL);
                    if (thiz->vad_enabled)
                    {
                        thiz->vad_enabled = false;
                        rt_kprintf("in zudon_PM,so vad_close\n");
                        xz_aec_mic_close(thiz);
                    }
                    bt_interface_wr_link_policy_setting(
                        (unsigned char *)&g_bt_app_env.bd_addr,
                        BT_NOTIFY_LINK_POLICY_SNIFF_MODE |
                            BT_NOTIFY_LINK_POLICY_ROLE_SWITCH); // open role
                                                                // switch
                    MCP_RGBLED_CLOSE();
                    show_sleep_countdown_and_sleep();

                    if (aec_enabled)
                    {
                        kws_demo();
                    }
                }
                if (delta > rt_tick_from_millisecond(12000))
                {
                    LOG_I("30s no action \n");
                    lv_display_trigger_activity(NULL);
                    bt_interface_wr_link_policy_setting(
                        (unsigned char *)&g_bt_app_env.bd_addr,
                        BT_NOTIFY_LINK_POLICY_SNIFF_MODE |
                            BT_NOTIFY_LINK_POLICY_ROLE_SWITCH); // open role
                                                                // switch
                    MCP_RGBLED_CLOSE();
                    rt_kprintf("time out,xiu_mian\n");
                    if (standby_screen)
                    {
                        LOG_I("休眠->待机\n");
                        ui_swith_to_standby_screen();
                    }
                }
                last_listen_tick = 0;
            }
            if (gui_is_force_close())
            {
                LOG_I("in force_close");
                bool lcd_drawing;
                rt_device_control(lcd_device, RTGRAPHIC_CTRL_GET_BUSY,
                                  &lcd_drawing);
                if (!lcd_drawing)
                {
                    LOG_I("no input:%d", lv_display_get_inactive_time(NULL));
                    gui_suspend();
                    LOG_I("ui resume");
                    /* force screen to redraw */
                    lv_obj_invalidate(lv_screen_active());
                    /* reset activity timer */
                    lv_display_trigger_activity(NULL);
                }
            }

            rt_thread_mdelay(ms);
            rt_sem_release(&update_ui_sema);
        }
    }
}
