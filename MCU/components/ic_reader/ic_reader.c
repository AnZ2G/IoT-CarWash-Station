#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_err.h"
#include "esp_log.h"
#include "usb/usb_host.h"
#include "hid_host.h"
#include "hid_usage_keyboard.h"
#include "ic_reader.h"
#include "soc/usb_wrap_reg.h"
#include "soc/usb_wrap_struct.h"
#include "soc/usb_wrap_reg.h"
#include "soc/soc.h"
#include "hal/regi2c_ctrl.h"
#include "esp_rom_sys.h"
#include <stdint.h>
#include <inttypes.h>


static const char *TAG = "IC_READER";

// 内部队列和缓冲区
static QueueHandle_t card_queue = NULL;
static QueueHandle_t app_event_queue = NULL;
static char card_number_buffer[16] = {0};
static int buffer_index = 0;

// HID协议名称
static const char *hid_proto_name_str[] = { "NONE", "KEYBOARD", "MOUSE" };

// 防重复初始化标志与 USB 任务句柄
static bool usb_initialized = false;
static TaskHandle_t usb_task_handle = NULL;


static bool hid_device_connected = false;
static SemaphoreHandle_t hid_device_ready_sem = NULL;

// ===================== 内部函数 =====================
static void hid_host_keyboard_report_callback(const uint8_t *const data, const int length)
{
    if (length < sizeof(hid_keyboard_input_report_boot_t)) return;

    const hid_keyboard_input_report_boot_t *kb_report = (const hid_keyboard_input_report_boot_t *)data;
    for (int i = 0; i < HID_KEYBOARD_KEY_MAX; i++) {
        uint8_t key_code = kb_report->key[i];
        if (key_code == 0) continue;

        char digit;
        if (key_code >= HID_KEY_1 && key_code <= HID_KEY_0) {
            digit = (key_code == HID_KEY_0) ? '0' : '1' + (key_code - HID_KEY_1);
            if (buffer_index < (int)sizeof(card_number_buffer) - 1) {
                card_number_buffer[buffer_index++] = digit;
                // ESP_LOGI(TAG, "接收数字: %c (当前: %.*s)", digit, buffer_index, card_number_buffer);
            }
        } else if (key_code == HID_KEY_ENTER) {
            card_number_buffer[buffer_index] = '\0';

            card_msg_t msg;
            memset(&msg, 0, sizeof(msg));
            strncpy(msg.card_number, card_number_buffer, sizeof(msg.card_number) - 1);
            msg.valid = (buffer_index == 10);

            if (card_queue) {
                xQueueSend(card_queue, &msg, 0);
            }

            buffer_index = 0;
            memset(card_number_buffer, 0, sizeof(card_number_buffer));
        }
    }
}

static void hid_host_generic_report_callback(const uint8_t *const data, const int length)
{
    ESP_LOGI(TAG, "通用HID数据 [%d字节]:", length);
    for (int i = 0; i < length; i++) {
        printf("%02X ", data[i]);
    }
    printf("\n");
}

static void hid_host_interface_callback(hid_host_device_handle_t hid_device_handle,
                                        const hid_host_interface_event_t event,
                                        void *arg)
{
    uint8_t data[64] = {0};
    size_t data_length = 0;
    hid_host_dev_params_t dev_params;
    if (hid_host_device_get_params(hid_device_handle, &dev_params) != ESP_OK) {
        ESP_LOGW(TAG, "hid_host_device_get_params 失败");
        return;
    }

    switch (event) {
    case HID_HOST_INTERFACE_EVENT_INPUT_REPORT:
        if (hid_host_device_get_raw_input_report_data(hid_device_handle, data, sizeof(data), &data_length) != ESP_OK) {
            ESP_LOGW(TAG, "get_raw_input_report_data 失败");
            return;
        }
        if (dev_params.sub_class == HID_SUBCLASS_BOOT_INTERFACE && dev_params.proto == HID_PROTOCOL_KEYBOARD) {
            hid_host_keyboard_report_callback(data, data_length);
        } else {
            hid_host_generic_report_callback(data, data_length);
        }
        break;

    case HID_HOST_INTERFACE_EVENT_DISCONNECTED:
        ESP_LOGI(TAG, "HID设备 '%s' 已断开", hid_proto_name_str[dev_params.proto]);
        hid_device_connected = false;   // ✅ 新增：标记断开
        if (hid_host_device_close(hid_device_handle) != ESP_OK) {
            ESP_LOGW(TAG, "hid_host_device_close 失败");
        }
        break;

    case HID_HOST_INTERFACE_EVENT_TRANSFER_ERROR:
        ESP_LOGW(TAG, "HID设备 '%s' 传输错误", hid_proto_name_str[dev_params.proto]);
        break;

    default:
        ESP_LOGW(TAG, "HID设备 '%s' 未处理事件", hid_proto_name_str[dev_params.proto]);
        break;
    }
}

static void hid_host_device_event(hid_host_device_handle_t hid_device_handle,
                                  const hid_host_driver_event_t event,
                                  void *arg)
{
    hid_host_dev_params_t dev_params;
    if (hid_host_device_get_params(hid_device_handle, &dev_params) != ESP_OK) {
        ESP_LOGW(TAG, "hid_host_device_get_params 失败 (device_event)");
        return;
    }

    if (event == HID_HOST_DRIVER_EVENT_CONNECTED) {
        ESP_LOGI(TAG, "HID设备已连接: '%s'", hid_proto_name_str[dev_params.proto]);
        
        // 设置连接标志
        hid_device_connected = true;
        
        const hid_host_device_config_t dev_config = {
            .callback = hid_host_interface_callback,
            .callback_arg = NULL
        };
        if (hid_host_device_open(hid_device_handle, &dev_config) != ESP_OK) {
            ESP_LOGW(TAG, "hid_host_device_open 失败");
            return;
        }

        if (dev_params.sub_class == HID_SUBCLASS_BOOT_INTERFACE) {
            if (hid_class_request_set_protocol(hid_device_handle, HID_REPORT_PROTOCOL_BOOT) != ESP_OK) {
                ESP_LOGW(TAG, "hid_class_request_set_protocol 失败");
            }
            if (dev_params.proto == HID_PROTOCOL_KEYBOARD) {
                if (hid_class_request_set_idle(hid_device_handle, 0, 0) != ESP_OK) {
                    ESP_LOGW(TAG, "hid_class_request_set_idle 失败");
                }
            }
        }
        if (hid_host_device_start(hid_device_handle) != ESP_OK) {
            ESP_LOGW(TAG, "hid_host_device_start 失败");
        }
    }
}

static void hid_host_device_callback(hid_host_device_handle_t hid_device_handle,
                                     const hid_host_driver_event_t event,
                                     void *arg)
{
    app_event_queue_t evt = { .handle = hid_device_handle, .event = event, .arg = arg };
    if (app_event_queue) {
        xQueueSend(app_event_queue, &evt, 0);
    }
}

// USB 后台任务：负责安装 usb_host 并处理底层事件
static void usb_lib_task(void *arg)
{
    TaskHandle_t notify_to = (TaskHandle_t)arg;

    const usb_host_config_t host_config = {
        .skip_phy_setup = false,
        .intr_flags = ESP_INTR_FLAG_LEVEL1,
    };

    esp_err_t err = usb_host_install(&host_config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "usb_host_install() 失败: %s", esp_err_to_name(err));
        // 通知调用者安装失败（避免阻塞），并退出任务
        if (notify_to) xTaskNotifyGive(notify_to);
        usb_task_handle = NULL;
        vTaskDelete(NULL);
        return;
    }

    ESP_LOGI(TAG, "usb_host_install() 成功");
    // 通知调用者继续（例如安装 hid_host）
    if (notify_to) xTaskNotifyGive(notify_to);

    while (1) {
        uint32_t event_flags = 0;
        esp_err_t r = usb_host_lib_handle_events(portMAX_DELAY, &event_flags);
        if (r != ESP_OK) {
            ESP_LOGW(TAG, "usb_host_lib_handle_events 返回: %s", esp_err_to_name(r));
        }
        if (event_flags & USB_HOST_LIB_EVENT_FLAGS_NO_CLIENTS) {
            ESP_LOGI(TAG, "USB_HOST_LIB_EVENT_FLAGS_NO_CLIENTS -> usb_host_device_free_all()");
            esp_err_t e = usb_host_device_free_all();
            if (e != ESP_OK) {
                ESP_LOGW(TAG, "usb_host_device_free_all() 失败: %s", esp_err_to_name(e));
            }
        }
        vTaskDelay(pdMS_TO_TICKS(1));
    }

    // unreachable
    // vTaskDelete(NULL);
}

static void usb_otg_force_hotplug(void)
{
    // 将 D+/D- 强制下拉并短暂关闭 pad，让外设认为被断电/拔出，再恢复。
    // 预计效果：外设会看到线路断开 -> 变为未配置状态 -> 当 host 重新初始化时会重新枚举。
    // 小心：这些位是内部寄存器，API/名字在不同 IDF 版本可能略有差异。

    // 1) 先确保 pad enable 为 0（关闭 PAD）
    USB_WRAP.otg_conf.pad_enable = 0;

    // 2) 强制 D+/D- 下拉（模拟物理断开）
    USB_WRAP.otg_conf.dp_pulldown = 1;
    USB_WRAP.otg_conf.dm_pulldown = 1;

    // 3) 拉长一点时间保证设备检测到（根据设备可调）
    vTaskDelay(pdMS_TO_TICKS(120)); // 100~200ms 常见可行

    // 4) 释放下拉，并重新启用 pad
    USB_WRAP.otg_conf.dp_pulldown = 0;
    USB_WRAP.otg_conf.dm_pulldown = 0;
    USB_WRAP.otg_conf.pad_enable = 1;

    // 5) 等待 PHY/外设稳定
    vTaskDelay(pdMS_TO_TICKS(150));
}

// 强制复位 USB PHY
static void usb_phy_soft_reset(void)
{
    ESP_LOGI("USB", "Soft reset USB PHY...");

    // 关闭 USB pad
    REG_CLR_BIT(USB_WRAP_OTG_CONF_REG, USB_WRAP_USB_PAD_ENABLE);

    // 拉低一段时间
    esp_rom_delay_us(1000);

    // 重新使能 USB pad
    REG_SET_BIT(USB_WRAP_OTG_CONF_REG, USB_WRAP_USB_PAD_ENABLE);

    ESP_LOGI("USB", "USB PHY reset done");
}


// 数据转换函数（添加更多安全检查）
void convert_card_number(uint32_t decimal_card, card_msg_t *msg) {
    // 1. 将10位十进制转换为32位16进制
    uint32_t hex_value = decimal_card;
    
    // 2. 字节反转 (将 2B B9 03 74 变成 74 03 B9 2B)
    uint8_t byte0 = (hex_value >> 24) & 0xFF;  // 最高字节
    uint8_t byte1 = (hex_value >> 16) & 0xFF;
    uint8_t byte2 = (hex_value >> 8) & 0xFF;
    uint8_t byte3 = hex_value & 0xFF;          // 最低字节
    
    // 反转字节顺序
    uint32_t reversed_hex = (byte3 << 24) | (byte2 << 16) | (byte1 << 8) | byte0;
    
    // 4. 最终的十进制值就是反转后的值（uint32_t范围内，无需额外检查）
    uint32_t final_decimal = reversed_hex;
    
    // 5. 存储结果
    // 存放反转后的10进制数（确保10位，前面补0）
    snprintf(msg->card_number, sizeof(msg->card_number), "%010" PRIu32, final_decimal);
    
    // 存放反转后的16进制数(8位，前面补0)
    snprintf(msg->hex_number, sizeof(msg->hex_number), "%08" PRIX32, reversed_hex);
    
    msg->valid = true;
    
    // 6. 打印详细日志
    ESP_LOGI(TAG, "=== Card Number Conversion ===");
    ESP_LOGI(TAG, "Original decimal: %" PRIu32, decimal_card);
    ESP_LOGI(TAG, "Original hex: %08" PRIX32, hex_value);
    ESP_LOGI(TAG, "Byte breakdown: %02X %02X %02X %02X", byte0, byte1, byte2, byte3);
    ESP_LOGI(TAG, "Reversed bytes: %02X %02X %02X %02X", byte3, byte2, byte1, byte0);
    ESP_LOGI(TAG, "Reversed hex: %08" PRIX32, reversed_hex);
    ESP_LOGI(TAG, "Final decimal: %" PRIu32, final_decimal);
    ESP_LOGI(TAG, "Card decimal number: %s", msg->card_number);
    ESP_LOGI(TAG, "Card hexa number: %s", msg->hex_number);
    ESP_LOGI(TAG, "================================");
}

// ===================== 对外接口 =====================
// 修改 usb_hid_init 函数
void usb_hid_init(void)
{
    if (usb_initialized) {
        ESP_LOGI(TAG, "usb_hid 已经初始化，跳过重复初始化");
        return;
    }

    // 创建队列（只创建一次）
    if (!card_queue) card_queue = xQueueCreate(5, sizeof(card_msg_t));
    if (!app_event_queue) app_event_queue = xQueueCreate(10, sizeof(app_event_queue_t));
    
    // 创建信号量用于等待HID设备连接
    if (!hid_device_ready_sem) {
        hid_device_ready_sem = xSemaphoreCreateBinary();
        if (hid_device_ready_sem) {
            ESP_LOGI(TAG, "创建HID设备就绪信号量成功");
        } else {
            ESP_LOGE(TAG, "创建HID设备就绪信号量失败");
        }
    }
    hid_device_connected = false;

    // ---- 新增：先尝试卸载老的 hid/usb stack（容错处理） ----
    usb_phy_soft_reset();
    vTaskDelay(pdMS_TO_TICKS(50));

    esp_err_t err;

    err = hid_host_uninstall();
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "hid_host_uninstall() 成功");
    } else if (err == ESP_ERR_INVALID_STATE) {
        ESP_LOGI(TAG, "hid_host_uninstall() 未安装，跳过");
    } else {
        ESP_LOGW(TAG, "hid_host_uninstall() 返回: %s", esp_err_to_name(err));
    }

    err = usb_host_uninstall();
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "usb_host_uninstall() 成功");
    } else if (err == ESP_ERR_INVALID_STATE) {
        ESP_LOGI(TAG, "usb_host_uninstall() 未安装，跳过");
    } else {
        ESP_LOGW(TAG, "usb_host_uninstall() 返回: %s", esp_err_to_name(err));
    }

    // 等待外设稳定回到未配置状态（短延时）
    vTaskDelay(pdMS_TO_TICKS(100));

    // ---- 新增：强制模拟 USB 热插拔（对 OTG PHY 做下拉/恢复） ----
    usb_otg_force_hotplug();

    // 再短延时，确保外设完全回到 Default
    vTaskDelay(pdMS_TO_TICKS(200));

    // 等待外设稳定回到未配置状态
    vTaskDelay(pdMS_TO_TICKS(600));

    // ---- 启动 usb_lib_task（如果尚未创建） ----
    if (usb_task_handle == NULL) {
        TaskHandle_t starter = xTaskGetCurrentTaskHandle();
        BaseType_t task_created = xTaskCreatePinnedToCore(usb_lib_task, "usb_events", 8192, starter, 5, &usb_task_handle, 0);
        if (task_created != pdTRUE) {
            ESP_LOGE(TAG, "创建 usb_lib_task 失败");
            usb_task_handle = NULL;
            return;
        }
    } else {
        ESP_LOGI(TAG, "usb_lib_task 已存在");
    }

    // 等待 usb_lib_task 安装 usb_host 后的通知（3s 超时）
    if (ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(3000)) == 0) {
        ESP_LOGW(TAG, "等待 usb_lib_task 安装超时或失败");
    } else {
        ESP_LOGI(TAG, "收到 usb_lib_task 安装完成通知");
    }

    // ---- 安装 HID Host 驱动 ----
    const hid_host_driver_config_t config = {
        .create_background_task = true,
        .task_priority = 5,
        .stack_size = 4096,
        .core_id = 0,
        .callback = hid_host_device_callback,
        .callback_arg = NULL
    };
    err = hid_host_install(&config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "hid_host_install() 失败: %s", esp_err_to_name(err));
        usb_initialized = false;
    } else {
        ESP_LOGI(TAG, "hid_host_install() 成功，等待设备连接中...");
        usb_initialized = true;
    }
}

// 添加一个辅助函数，供外部查询HID设备是否已连接
bool usb_hid_is_device_ready(void) {
    return hid_device_connected;
}

// 等待HID设备连接（阻塞式，带超时）
bool usb_hid_wait_for_device(uint32_t timeout_ms) {
    uint32_t elapsed = 0;
    const uint32_t check_interval = 100; // 每100ms检查一次
    
    while (elapsed < timeout_ms) {
        if (hid_device_connected) {
            return true;
        }
        vTaskDelay(pdMS_TO_TICKS(check_interval));
        elapsed += check_interval;
    }
    
    return false;
}

// 修复后的读卡函数
bool usb_hid_receive_card(card_msg_t *msg, TickType_t ticks_to_wait) {
    if (!card_queue) return false;
    
    card_msg_t temp_msg;
    if (xQueueReceive(card_queue, &temp_msg, ticks_to_wait) == pdTRUE) {
        // 使用 strtoul 代替 atol，确保无符号转换
        char *endptr;
        uint32_t decimal_card = (uint32_t)strtoul(temp_msg.card_number, &endptr, 10);
        
        // 检查转换是否成功
        if (endptr == temp_msg.card_number || *endptr != '\0') {
            ESP_LOGW(TAG, "Invalid card number format: %s", temp_msg.card_number);
            msg->valid = false;
            return false;
        }
        
        // 检查数值范围（uint32_t最大值是4294967295，已经小于9999999999）
        // 这个检查实际上不需要，因为uint32_t本身就限制了范围
        // 但我们可以检查字符串长度来确保是合理的卡号
        if (strlen(temp_msg.card_number) > 10) {
            ESP_LOGW(TAG, "Card number string too long: %s", temp_msg.card_number);
            msg->valid = false;
            return false;
        }
        
        ESP_LOGI(TAG, "Received card number: %" PRIu32, decimal_card);
        
        // 进行数据转换
        convert_card_number(decimal_card, msg);
        
        return true;
    }
    
    return false;
}

void usb_hid_task(void *arg)
{
    app_event_queue_t evt;
    while (1) {
        if (xQueueReceive(app_event_queue, &evt, portMAX_DELAY)) {
            hid_host_device_event(evt.handle, evt.event, evt.arg);
        }
    }
}

bool usb_hid_is_connected(void)
{
    return hid_device_connected;
}

