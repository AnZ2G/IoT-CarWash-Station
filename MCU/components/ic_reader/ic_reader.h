#ifndef IC_READER_H
#define IC_READER_H

#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "hid_host.h"

// HID事件队列结构体
typedef struct {
    hid_host_device_handle_t handle;
    hid_host_driver_event_t event;
    void *arg;
} app_event_queue_t;

// 卡号结构体
typedef struct {
    char card_number[16];        // 存放10进制卡号
    char hex_number[16];         // 存放16进制卡号
    bool valid;
} card_msg_t;

// 初始化USB HID读卡器
void usb_hid_init(void);

// 接收刷卡消息
bool usb_hid_receive_card(card_msg_t *msg, TickType_t ticks_to_wait);

// HID事件处理任务
void usb_hid_task(void *arg);

bool usb_hid_is_connected(void);

#endif // IC_READER_H
