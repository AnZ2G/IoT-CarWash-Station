//============== lvgl_ui.c ==============
#include "lvgl_ui.h"
#include "esp_log.h"
#include "esp_attr.h"
#include <ctype.h>

LV_IMG_DECLARE(bg);

static const char *TAG = "lvgl_ui";

/* UI 元素全局变量 */
static lv_obj_t *label_card_id;
static lv_obj_t *label_balance;
static lv_obj_t *label_amount;
static lv_obj_t *label_time;
static lv_obj_t *label_status;  // 新增状态标签
static lv_obj_t *btn_minus;
static lv_obj_t *btn_plus;
static lv_obj_t *btn_start;
static lv_obj_t *lbl_start;

/* 数据 */
static int amount = 4;       // 消费金额
static int balance = 0;      // 余额，从MQTT获取
static uint32_t card_id = 0; // 卡号，从读卡器获取
static lv_timer_t *timer = NULL;
static int remaining_time = 0; // 秒数
static bool is_washing = false; // 洗车状态
static bool start_pressed = false; // start按键状态标志

static void update_status(const char *status) {
    if (label_status) {
        lv_label_set_text(label_status, status);
    }
}

static void update_amount_display(void) {
    lv_label_set_text_fmt(label_amount, "Amount: $%d", amount);
    lv_label_set_text_fmt(label_time, "Available Time: %d:00", amount);

    // 更新减号按钮状态
    if (amount <= 4) {
        lv_obj_add_state(btn_minus, LV_STATE_DISABLED);
    } else {
        lv_obj_clear_state(btn_minus, LV_STATE_DISABLED);
    }

    // 更新加号按钮状态
    if (amount >= 20) {
        lv_obj_add_state(btn_plus, LV_STATE_DISABLED);
    } else {
        lv_obj_clear_state(btn_plus, LV_STATE_DISABLED);
    }

    // ✅ 根据余额动态更新状态 & Start按钮颜色
    if (balance >= amount) {
        update_status("Ready to wash!");
        lv_obj_set_style_bg_color(label_status, lv_color_hex(0x00ff00), 0); // 状态绿
        lv_obj_set_style_bg_color(btn_start, lv_color_hex(0x45b7d1), 0);    // Start蓝
    } else {
        update_status("Insufficient balance!");
        lv_obj_set_style_bg_color(label_status, lv_color_hex(0xff0000), 0); // 状态红
        lv_obj_set_style_bg_color(btn_start, lv_color_hex(0xff0000), 0);    // Start红
    }
}

/* 倒计时回调 */
static void timer_cb(lv_timer_t * t) {
    if (remaining_time > 0) {
        remaining_time--;
        int m = remaining_time / 60;
        int s = remaining_time % 60;
        lv_label_set_text_fmt(label_time, "Washing Time: %02d:%02d", m, s);
        
        if (remaining_time == 0) {
            update_status("Wash Complete!");
        }
    } else {
        lv_timer_del(timer);
        timer = NULL;
        is_washing = false;
        update_status("Please swipe card on the right");
        lv_obj_set_style_bg_color(btn_start, lv_color_hex(0x45b7d1), 0);    // Start蓝
        lv_label_set_text(lbl_start, "Start");
        // 重置显示
        lv_label_set_text_fmt(label_time, "Available Time: %d:00", amount);
        ESP_LOGI(TAG, "Washing finished");
    }
}

/* 按钮事件回调 */
static void btn_event_cb(lv_event_t * e) {
    lv_obj_t *btn = lv_event_get_target(e);
    if (e->code != LV_EVENT_CLICKED) return;

    if (btn == btn_minus && amount > 4 && !is_washing) {
        // 洗车时禁用调整金额
        amount--;
        update_amount_display();
    }
    else if (btn == btn_plus && amount < 14 && !is_washing) {
        // 洗车时禁用调整金额
        amount++;
        update_amount_display();
    }
    else if (btn == btn_start) {
        if (!is_washing) {
            // 正常状态：检查余额是否足够
            if (balance >= amount) {
                start_pressed = true; // 设置start按键标志
                update_status("Processing payment...");
                ESP_LOGI(TAG, "User pressed start, amount=%d", amount);
            } else {
                update_status("Insufficient balance!");
                ESP_LOGW(TAG, "Start pressed but insufficient balance: %d < %d", balance, amount);
            }
        } else {
            // 🆕 洗车进行中：调试停止功能
            start_pressed = true; // 设置按键标志，让主程序处理停止逻辑
            update_status("Stopping wash...");
            lv_obj_set_style_bg_color(label_status, lv_color_hex(0xff6b00), 0); // 橙色
            ESP_LOGI(TAG, "User pressed start during washing - debug stop requested");
        }
    }
}

/* UI 主函数 */
void example_my_ui(void) {
    lv_obj_t *scr = lv_scr_act(); 
    
    // /* 全黑背景 */
    // lv_obj_set_style_bg_color(scr, lv_color_hex(0x1e1e1e), 0);

    /* 背景图 */
    lv_obj_t *bg_img = lv_img_create(scr);
    lv_img_set_src(bg_img, &bg);
    lv_obj_align(bg_img, LV_ALIGN_CENTER, 0, 0);
    
    /* 全局字体引用 */
    LV_FONT_DECLARE(lv_font_montserrat_42);
    // LV_FONT_DECLARE(lv_font_montserrat_24);

    /* 第一行 Card ID */
    label_card_id = lv_label_create(scr);
    lv_label_set_text(label_card_id, "Card ID: Please scan card");
    lv_obj_align(label_card_id, LV_ALIGN_TOP_LEFT, 20, 20);
    lv_obj_set_style_bg_color(label_card_id, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(label_card_id, LV_OPA_0, 0);
    lv_obj_set_style_pad_all(label_card_id, 6, 0);
    lv_obj_set_style_text_font(label_card_id, &lv_font_montserrat_42, 0);
    lv_obj_set_style_text_color(label_card_id, lv_color_white(), 0);

    /* Balance —— 放在右上角 */
    label_balance = lv_label_create(scr);
    lv_label_set_text(label_balance, "Balance: --");
    lv_obj_align(label_balance, LV_ALIGN_TOP_RIGHT, -20, 20);
    lv_obj_set_style_bg_color(label_balance, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(label_balance, LV_OPA_0, 0);
    lv_obj_set_style_pad_all(label_balance, 6, 0);
    lv_obj_set_style_text_font(label_balance, &lv_font_montserrat_42, 0);
    lv_obj_set_style_text_color(label_balance, lv_color_white(), 0);

    /* Amount —— 放在 Card ID 下方，间距 40px */
    label_amount = lv_label_create(scr);
    lv_label_set_text(label_amount, "Amount: $4");
    lv_obj_align_to(label_amount, label_card_id, LV_ALIGN_OUT_BOTTOM_LEFT, 0, 20);
    lv_obj_set_style_bg_color(label_amount, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(label_amount, LV_OPA_0, 0);
    lv_obj_set_style_pad_all(label_amount, 6, 0);
    lv_obj_set_style_text_font(label_amount, &lv_font_montserrat_42, 0);
    lv_obj_set_style_text_color(label_amount, lv_color_white(), 0);

    /* Time —— 放在 Amount 下方，间距 40px */
    label_time = lv_label_create(scr);
    lv_label_set_text(label_time, "Available Time: 4:00");
    lv_obj_align_to(label_time, label_amount, LV_ALIGN_OUT_BOTTOM_LEFT, 0, 20);
    lv_obj_set_style_bg_color(label_time, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(label_time, LV_OPA_0, 0);
    lv_obj_set_style_pad_all(label_time, 6, 0);
    lv_obj_set_style_text_font(label_time, &lv_font_montserrat_42, 0);
    lv_obj_set_style_text_color(label_time, lv_color_white(), 0);

    /* Status —— 放在 Time 下方，间距 40px */
    label_status = lv_label_create(scr);
    lv_label_set_text(label_status, "Status: Waiting for card...");
    lv_obj_align_to(label_status, label_time, LV_ALIGN_OUT_BOTTOM_LEFT, 0, 20);
    lv_obj_set_style_bg_color(label_status, lv_color_hex(0x00ff00), 0);
    lv_obj_set_style_bg_opa(label_status, LV_OPA_0, 0);
    lv_obj_set_style_pad_all(label_status, 6, 0);
    lv_obj_set_style_text_font(label_status, &lv_font_montserrat_42, 0);
    lv_obj_set_style_text_color(label_status, lv_color_white(), 0);

    /* 底部按钮 */
    btn_minus = lv_btn_create(scr);
    lv_obj_set_size(btn_minus, 100, 80);
    lv_obj_align(btn_minus, LV_ALIGN_BOTTOM_LEFT, 60, -20);
    lv_obj_add_event_cb(btn_minus, btn_event_cb, LV_EVENT_ALL, NULL);
    lv_obj_set_style_bg_color(btn_minus, lv_color_hex(0xff6b6b), 0);

    lv_obj_t *lbl_minus = lv_label_create(btn_minus);
    lv_label_set_text(lbl_minus, "-");
    lv_obj_center(lbl_minus);
    lv_obj_set_style_text_font(lbl_minus, &lv_font_montserrat_42, 0);

    btn_plus = lv_btn_create(scr);
    lv_obj_set_size(btn_plus, 100, 80);
    lv_obj_align(btn_plus, LV_ALIGN_BOTTOM_LEFT, 180, -20);
    lv_obj_add_event_cb(btn_plus, btn_event_cb, LV_EVENT_ALL, NULL);
    lv_obj_set_style_bg_color(btn_plus, lv_color_hex(0x4ecdc4), 0);

    lv_obj_t *lbl_plus = lv_label_create(btn_plus);
    lv_label_set_text(lbl_plus, "+");
    lv_obj_center(lbl_plus);
    lv_obj_set_style_text_font(lbl_plus, &lv_font_montserrat_42, 0);

    btn_start = lv_btn_create(scr);
    lv_obj_set_size(btn_start, 150, 80);
    lv_obj_align(btn_start, LV_ALIGN_BOTTOM_RIGHT, -60, -20);
    lv_obj_add_event_cb(btn_start, btn_event_cb, LV_EVENT_ALL, NULL);
    lv_obj_set_style_bg_color(btn_start, lv_color_hex(0x45b7d1), 0);

    lv_obj_t *lbl_start = lv_label_create(btn_start);
    lv_label_set_text(lbl_start, "Start");
    lv_obj_center(lbl_start);
    lv_obj_set_style_text_font(lbl_start, &lv_font_montserrat_42, 0);

    update_amount_display(); // 初始化
    update_status("Waiting for card...");
}

//============== API接口 ==============

// 更新卡号显示
void lvgl_ui_set_card_id(uint32_t new_card_id) {
    card_id = new_card_id;
    if (label_card_id) {
        lv_label_set_text_fmt(label_card_id, "Card ID: %lu", (unsigned long)card_id);
        update_status("Card detected, checking balance...");
    }
}

// 新增：使用字符串更新卡号显示
void lvgl_ui_set_card_id_str(const char* card_str) {
    if (!label_card_id) return;
    
    // 检查是否是 "wait for card"
    if (strcmp(card_str, "wait for card") == 0) {
        lv_label_set_text(label_card_id, "Card ID: wait for card");
        update_status("Please swipe card on the right");
        return;
    }
    
    // 检查卡号长度和格式（必须是10位数字）
    size_t len = strlen(card_str);
    if (len != 10) {
        lv_label_set_text(label_card_id, "Card ID: Invalid");
        update_status("Card error, please retry");
        return;
    }
    
    // 检查是否全是数字
    bool all_digits = true;
    for (size_t i = 0; i < len; i++) {
        if (!isdigit((unsigned char)card_str[i])) {
            all_digits = false;
            break;
        }
    }
    
    if (!all_digits) {
        lv_label_set_text(label_card_id, "Card ID: Invalid");
        update_status("Card error, please retry");
        return;
    }
    
    // 有效的10位数字卡号
    lv_label_set_text_fmt(label_card_id, "Card ID: %s", card_str);
    update_status("Card detected, checking balance...");
}

// 更新余额显示
void lvgl_ui_set_balance(int new_balance) {
    balance = new_balance;
    if (label_balance) {
        lv_label_set_text_fmt(label_balance, "Balance: $%d", balance);
    }

    if (balance >= amount) {
        update_status("Ready to wash!");
        lv_obj_set_style_text_color(label_status, lv_color_hex(0x00ff00), 0);
        lv_obj_set_style_bg_color(btn_start, lv_color_hex(0x45b7d1), 0); // 蓝
    } else {
        update_status("Insufficient balance!");
        lv_obj_set_style_text_color(label_status, lv_color_hex(0xff0000), 0);
        lv_obj_set_style_bg_color(btn_start, lv_color_hex(0xff0000), 0); // 红
    }
}

// 获取当前选择的消费金额
int lvgl_ui_get_amount(void) {
    return amount;
}

// 检查start按键是否被按下 (新增函数)
bool lvgl_ui_is_start_pressed(void) {
    return start_pressed;
}

// 清除start按键状态 (新增函数)
void lvgl_ui_clear_start_pressed(void) {
    start_pressed = false;
}

// 开始洗车（由MQTT触发）
void lvgl_ui_start_wash(int wash_amount) {
    if (is_washing) return; // 防止重复启动
    
    is_washing = true;
    remaining_time = wash_amount * 60; // 转换为秒
    
    if (timer) lv_timer_del(timer);
    timer = lv_timer_create(timer_cb, 1000, NULL); // 1秒刷新
    
    update_status("Washing in progress...");
    lv_obj_set_style_text_color(label_status, lv_color_hex(0xffff00), 0); // 黄色
    
    // 🆕 洗车时修改Start按钮文字和颜色，提示可以停止
    lv_obj_t *lbl_start = lv_obj_get_child(btn_start, 0);
    lv_label_set_text(lbl_start, "Stop");
    lv_obj_set_style_bg_color(btn_start, lv_color_hex(0xff9500), 0); // 橙色
    
    ESP_LOGI(TAG, "Start washing, duration: %d minutes", wash_amount);
}

// 检查是否正在洗车
bool lvgl_ui_is_washing(void) {
    return is_washing;
}

// 强制停止洗车（紧急情况使用）
void lvgl_ui_stop_wash(void) {
    if (timer) {
        lv_timer_del(timer);
        timer = NULL;
    }
    is_washing = false;
    remaining_time = 0;
    update_status("Wash stopped");
    lv_obj_set_style_text_color(label_status, lv_color_hex(0xff0000), 0); // 红色
    lv_label_set_text_fmt(label_time, "Available Time: %d:00", amount);
    
    // 🆕 恢复Start按钮文字和颜色
    lv_obj_t *lbl_start = lv_obj_get_child(btn_start, 0);
    lv_label_set_text(lbl_start, "Start");
    lv_obj_set_style_bg_color(btn_start, lv_color_hex(0x45b7d1), 0); // 恢复蓝色
    
    ESP_LOGI(TAG, "Washing stopped via debug function");
}

void lvgl_ui_clear_card_id(void) {
    // 清空卡号 label 的文本
    lv_label_set_text(label_card_id, "Card ID: wait for card");
}

void lvgl_ui_clear_balance(void) {
    lv_label_set_text(label_balance, "");
}

//============== API for Physical Buttons ==============

// 模拟按下减号按钮
void lvgl_ui_press_minus(void) {
    if (btn_minus) {
        lv_event_send(btn_minus, LV_EVENT_CLICKED, NULL);
    }
}

// 模拟按下加号按钮
void lvgl_ui_press_plus(void) {
    if (btn_plus) {
        lv_event_send(btn_plus, LV_EVENT_CLICKED, NULL);
    }
}

// 模拟按下Start按钮
void lvgl_ui_press_start(void) {
    if (btn_start) {
        lv_event_send(btn_start, LV_EVENT_CLICKED, NULL);
    }
}