#ifndef LVGL_UI_H
#define LVGL_UI_H

#include "lvgl.h"
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// UI主函数
void example_my_ui(void);

// API接口函数
void lvgl_ui_set_card_id(uint32_t new_card_id);    // 设置卡号
void lvgl_ui_set_card_id_str(const char* card_id_str); // 设置卡号str
void lvgl_ui_set_balance(int new_balance);          // 设置余额
int lvgl_ui_get_amount(void);                       // 获取当前选择的消费金额
void lvgl_ui_start_wash(int wash_amount);           // 开始洗车倒计时
bool lvgl_ui_is_washing(void);                      // 检查是否正在洗车
void lvgl_ui_stop_wash(void);                       // 强制停止洗车

// 新增 start 按键相关接口
bool lvgl_ui_is_start_pressed(void);
void lvgl_ui_clear_start_pressed(void);
void lvgl_ui_clear_card_id(void);
void lvgl_ui_clear_balance(void);

//============== API for Physical Buttons ==============

// 模拟按下减号按钮
void lvgl_ui_press_minus(void);

// 模拟按下加号按钮
void lvgl_ui_press_plus(void);

// 模拟按下Start按钮
void lvgl_ui_press_start(void);

// 供外部查询HID设备是否已连接
bool usb_hid_is_device_ready(void);

// 返回: true=设备已连接，false=超时
bool usb_hid_wait_for_device(uint32_t timeout_ms);

#ifdef __cplusplus
}
#endif

#endif // LVGL_UI_H