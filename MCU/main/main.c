//============== main.c ==============
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_random.h"
#include "driver/gpio.h"
#include "driver/ledc.h"

// WiFi和AWS IoT相关
#include "esp_wifi_bsp.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "nvs_flash.h"
#include "my_aws_iot.h"
#include "cJSON.h"

// UI界面相关
#include "ic_reader.h"
#include "waveshare_rgb_lcd_port.h"
#include "lvgl_port.h"
#include "lvgl_ui.h"
#include "esp_heap_caps.h"
#include <inttypes.h>

// 全局变量
static bool wash_output_running = false;
static esp_timer_handle_t wash_timer_handle = NULL;
static uint32_t on_time_us = 0;
static uint32_t off_time_us = 0;

static int pulse_count = 0;
static int total_pulses = 0;

// 洗车控制相关定义
#define WASH_OUTPUT_PIN     GPIO_NUM_6
#define LEDC_TIMER          LEDC_TIMER_0
#define LEDC_MODE           LEDC_LOW_SPEED_MODE
#define LEDC_CHANNEL        LEDC_CHANNEL_0
#define LEDC_DUTY_RES       LEDC_TIMER_13_BIT  // 设置占空比分辨率为13位
#define LEDC_FREQUENCY      2000  // 2kHz频率（可以根据需要调整）

// 定义输入 GPIO
#define GPIO_INPUT_11 11
#define GPIO_INPUT_12 12
#define GPIO_INPUT_13 13


// 洗车配置结构体
typedef struct {
    uint32_t pulse_width_ms;    // 脉宽(ms): 50-500ms
    uint32_t duty_cycle;        // 占空比: 0-8191 (13位分辨率)
    bool enable_debug_stop;     // 调试功能：洗车时按start可停止
} wash_config_t;

static const char *TAG = "MAIN";
static bool wifi_connected = false;
// static bool card_read_once = false;  // 标记是否已读取过卡号
static bool ui_initialized = false;  // 标记UI是否已初始化

// 洗车配置声明 (从配置文件获取)
wash_config_t get_current_wash_config(void);
void print_all_wash_configs(void);



// 全局变量
card_msg_t msg;
float user_balance = 0.0;
int wash_cost = 4;  // 默认洗车消费从UI获取
char current_card_id[32] = "wait for card";  // 当前读取的卡号

// 状态机
typedef enum {
    WAIT_CARD_READ,      // 等待读卡
    WAIT_BALANCE_QUERY,  // 等待余额查询响应
    WAIT_DEDUCT_RESPONSE,// 等待扣费响应
    WAIT_START_BUTTON,
    WASHING,             // 洗车中
    IDLE                 // 空闲状态
} WashState;

const char *wash_state_str[] = {
    "WAIT_CARD_READ",
    "WAIT_BALANCE_QUERY", 
    "WAIT_DEDUCT_RESPONSE",
    "WAIT_START_BUTTON",
    "WASHING",
    "IDLE"
};

static WashState wash_state = WAIT_CARD_READ;
extern bool subscribe_flag;
static char last_card_id[32] = {0};

static wash_config_t wash_config;
static WashState last_state = IDLE;

// 函数声明
static void event_handler(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data);
void my_espwifi_Init(void);
void mqtt_handler_task(void *pvParameters);
void continuous_card_reader_task(void *pvParameters);
void wash_output_init(void);
void start_wash_output(wash_config_t *config);
void stop_wash_output(void);
void clear_current_card(void);
void system_self_check_task(void *pvParameters);

//================= 新增按钮 =================
#define PRESS_INTERVAL_US 200000   // 200ms

static QueueHandle_t gpio_evt_queue = NULL;
static int64_t last_press_time[3] = {0}; // 每个按钮的上次触发时间

// ISR 回调：只发消息
static void IRAM_ATTR gpio_isr_handler(void* arg) {
    int gpio_num = (int) arg;
    xQueueSendFromISR(gpio_evt_queue, &gpio_num, NULL);
}

// ==== LVGL 回调封装 ====
static void lvgl_press_minus_cb(void* param) { lvgl_ui_press_minus(); }
static void lvgl_press_plus_cb(void* param)  { lvgl_ui_press_plus(); }
static void lvgl_press_start_cb(void* param) { lvgl_ui_press_start(); }

// ==== 按键处理任务 ====
static void button_task(void* arg) {
    int io_num;

    while (1) {
        if (xQueueReceive(gpio_evt_queue, &io_num, portMAX_DELAY)) {
            int idx = -1;
            if (io_num == GPIO_INPUT_11) idx = 0;   // -
            else if (io_num == GPIO_INPUT_12) idx = 1; // +
            else if (io_num == GPIO_INPUT_13) idx = 2; // Start

            if (idx >= 0) {
                int level = gpio_get_level(io_num);

                // 只在按下(低电平)时处理
                if (level == 0) {
                    int64_t now = esp_timer_get_time();

                    if (now - last_press_time[idx] > PRESS_INTERVAL_US) {
                        last_press_time[idx] = now;

                        // ==== 按键功能映射 ====
                        if (io_num == GPIO_INPUT_11) {
                            ESP_LOGI(TAG, "物理按钮 GPIO11 -> -");
                            lv_async_call(lvgl_press_minus_cb, NULL);
                        } else if (io_num == GPIO_INPUT_12) {
                            ESP_LOGI(TAG, "物理按钮 GPIO12 -> +");
                            lv_async_call(lvgl_press_plus_cb, NULL);
                        } else if (io_num == GPIO_INPUT_13) {
                            ESP_LOGI(TAG, "物理按钮 GPIO13 -> Start");
                            lv_async_call(lvgl_press_start_cb, NULL);
                        }
                    }
                }
            }
        }
    }
}


// 初始化洗车输出GPIO
void wash_output_init(void) {
    gpio_config_t io_conf = {
        .pin_bit_mask = 1ULL << WASH_OUTPUT_PIN,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };
    ESP_ERROR_CHECK(gpio_config(&io_conf));
    gpio_set_level(WASH_OUTPUT_PIN, 0);

    ESP_LOGI(TAG, "洗车GPIO输出初始化完成 - GPIO%d", WASH_OUTPUT_PIN);
}

// 定时器回调：输出低电平脉冲
static void wash_toggle_cb(void *arg) {
    if (pulse_count < total_pulses) {
        // 先拉低
        gpio_set_level(WASH_OUTPUT_PIN, 1);

        // 延时 pulse_width_ms 再恢复高电平
        vTaskDelay(pdMS_TO_TICKS(on_time_us / 1000));
        gpio_set_level(WASH_OUTPUT_PIN, 0);

        pulse_count++;

        ESP_LOGI(TAG, "已输出第 %d 个脉冲 (共 %d)", pulse_count, total_pulses);

        // 继续下一次
        ESP_ERROR_CHECK(esp_timer_start_once(wash_timer_handle, off_time_us));
    } else {
        ESP_LOGI(TAG, "脉冲输出完成，共 %d 次", total_pulses);
        stop_wash_output();
    }
}


// 启动洗车输出 (PWM模拟)
void start_wash_output(wash_config_t *config) {
    if (wash_output_running) {
        ESP_LOGW(TAG, "洗车输出已在运行中");
        return;
    }

    // 每个脉冲低电平时间
    on_time_us  = config->pulse_width_ms * 1000;
    // 脉冲间隔时间（高电平保持时间）
    off_time_us = config->pulse_width_ms * 1000;

    // 次数 = 消费金额
    total_pulses = wash_cost;
    pulse_count = 0;

    // 创建定时器
    if (wash_timer_handle == NULL) {
        const esp_timer_create_args_t timer_args = {
            .callback = &wash_toggle_cb,
            .name = "wash_timer"
        };
        ESP_ERROR_CHECK(esp_timer_create(&timer_args, &wash_timer_handle));
    }

    wash_output_running = true;
    gpio_set_level(WASH_OUTPUT_PIN, 0);  // 常态高电平

    ESP_LOGI(TAG, "启动洗车输出 - 次数:%d, 脉宽:%" PRIu32 "ms", 
             total_pulses, config->pulse_width_ms);

    // 启动第一次
    ESP_ERROR_CHECK(esp_timer_start_once(wash_timer_handle, off_time_us));
}


// 停止洗车输出
void stop_wash_output(void) {
    if (!wash_output_running) return;

    if (wash_timer_handle) {
        esp_timer_stop(wash_timer_handle);
    }
    gpio_set_level(WASH_OUTPUT_PIN, 0);

    wash_output_running = false;
    ESP_LOGI(TAG, "停止洗车输出");
}

// 清除当前卡号
void clear_current_card(void) {
    memset(current_card_id, 0, sizeof(current_card_id));
    user_balance = 0.0;
    ESP_LOGI(TAG, "当前卡号和余额已清除");

    if (ui_initialized && lvgl_port_lock(100)) {
        lvgl_ui_clear_card_id();   // 新写的函数，真正清除显示
        lvgl_ui_clear_balance();   // 新写的函数，真正清除显示
        lvgl_port_unlock();
    }
}

// 处理新卡片读取的函数
// 修改后的处理新卡片读取的函数
void process_new_card(const char* card_number) {
    // 如果正在洗车，忽略新卡片
    if (wash_state == WASHING) {
        ESP_LOGI(TAG, "洗车进行中，忽略新卡片: %s", card_number);
        return;
    }
    
    // 如果当前没有卡号（空字符串），或者是不同卡号
    bool is_first_card = (strlen(current_card_id) == 0);
    bool is_different_card = (strcmp(current_card_id, card_number) != 0);
    
    if (!is_first_card && !is_different_card && wash_state != IDLE) {
        ESP_LOGI(TAG, "相同卡号，当前状态: %s，忽略", wash_state_str[wash_state]);
        return;
    }
    
    // 更新当前卡号
    strncpy(current_card_id, card_number, sizeof(current_card_id) - 1);
    current_card_id[sizeof(current_card_id) - 1] = '\0';
    
    ESP_LOGI(TAG, "%s: %s", is_first_card ? "首次读到卡号" : "处理新卡片", current_card_id);
    
    // 更新UI显示新卡号
    if (ui_initialized && lvgl_port_lock(100)) {
        lvgl_ui_set_card_id_str(current_card_id);
        lvgl_port_unlock();
    }
    
    // 如果MQTT已连接且已订阅，直接查询余额
    if (wifi_connected && aws_iot_is_connected() && subscribe_flag) {
        char query_msg[256];
        snprintf(query_msg, sizeof(query_msg), 
            "{\"action\":\"query_balance\",\"user_id\":\"%s\"}", current_card_id);
        aws_iot_publish("devices/1/request", query_msg);
        wash_state = WAIT_BALANCE_QUERY;
        ESP_LOGI(TAG, "发送余额查询请求");
    } else {
        // 等待MQTT连接和订阅完成
        wash_state = WAIT_CARD_READ;
    }
}

// 持续读卡任务
void continuous_card_reader_task(void *pvParameters) {
    ESP_LOGI(TAG, "启动持续读卡任务");
    card_msg_t msg;
    
    while (1) {
        // 尝试读取卡片，超时时间设为5秒
        if (usb_hid_receive_card(&msg, pdMS_TO_TICKS(5000))) {
            if (msg.valid && strlen(msg.card_number) > 0) {
                ESP_LOGI(TAG, "读到卡号: %s", msg.card_number);
                process_new_card(msg.card_number);
            } else {
                ESP_LOGW(TAG, "读到无效卡号: %s", msg.card_number);
            }
        }
        // 没有读到卡或超时，继续下一轮
        vTaskDelay(pdMS_TO_TICKS(100)); // 短暂延时避免CPU占用过高
    }
}

// MQTT消息处理回调
static void mqtt_response_callback(const char *topic, const char *payload) {
    ESP_LOGI(TAG, "收到订阅消息, topic=%s, payload=%s", topic, payload);

    cJSON *json = cJSON_Parse(payload);
    if (!json) return;

    const cJSON *status = cJSON_GetObjectItem(json, "status");
    const cJSON *balance = cJSON_GetObjectItem(json, "balance");
    const cJSON *new_balance = cJSON_GetObjectItem(json, "new_balance");
    const cJSON *user_id = cJSON_GetObjectItem(json, "user_id");


    // 🆕 远程控制指令：重启
    if (status && strcmp(status->valuestring, "reset") == 0) {
        ESP_LOGW(TAG, "⚠️ 收到远程重启指令，2秒后重启设备...");
        vTaskDelay(2000 / portTICK_PERIOD_MS);
        esp_restart();
    }

    // 🆕 自检响应：系统正常
    if (status && strcmp(status->valuestring, "ok") == 0) {
        ESP_LOGI(TAG, "✅ 自检通过");
        cJSON_Delete(json);
        return;
    }

    // 验证是否是当前用户的响应
    if (user_id && strcmp(user_id->valuestring, current_card_id) != 0) {
        ESP_LOGW(TAG, "收到其他用户的响应，忽略");
        cJSON_Delete(json);
        return;
    }

    if (balance && wash_state == WAIT_BALANCE_QUERY) {
        user_balance = balance->valuedouble;
        ESP_LOGI(TAG, "查询到用户余额: %.2f", user_balance);
        
        // 更新UI显示余额 (只有在可以获取锁的情况下才更新，说明UI已初始化)
        if(ui_initialized && lvgl_port_lock(100)) {
            lvgl_ui_set_balance((int)user_balance);
            lvgl_port_unlock();
        }
        
        if (user_balance >= wash_cost) {
            // 余额足够
            wash_state = WAIT_START_BUTTON;  // 改为等待按钮，不直接扣费
        } else {
            ESP_LOGI(TAG, "余额不足，无法洗车。余额: %.2f, 需要: %d", user_balance, wash_cost);
            wash_state = IDLE;
        }
    } 
    else if (status && wash_state == WAIT_DEDUCT_RESPONSE) {
        if (strcmp(status->valuestring, "success") == 0) {
            ESP_LOGI(TAG, "扣费成功，开始洗车");
            wash_state = WASHING;
            
            // 更新UI显示新余额和开始洗车 (只有在可以获取锁的情况下才更新)
            if (new_balance && ui_initialized && lvgl_port_lock(100)) {
                lvgl_ui_set_balance((int)new_balance->valuedouble);
                lvgl_ui_start_wash(wash_cost);  // 开始洗车倒计时
                lvgl_port_unlock();
            }
            
            // 🆕 启动洗车输出
            start_wash_output(&wash_config);
            
        } else {
            const cJSON *message = cJSON_GetObjectItem(json, "message");
            if (message && message->valuestring) {
                ESP_LOGI(TAG, "扣费失败: %s", message->valuestring);
            } else {
                ESP_LOGI(TAG, "扣费失败: 未提供具体原因");
            }
            wash_state = IDLE;  // 进入空闲状态
        }
    }
    cJSON_Delete(json);
}

// MQTT处理任务
void mqtt_handler_task(void *pvParameters) {
    ESP_LOGI(TAG, "启动MQTT处理任务");
    
    while (1) {
        // 尝试订阅响应主题
        if (wifi_connected && aws_iot_is_connected() && !subscribe_flag) {
            subscribe_flag = aws_iot_subscribe("devices/1/response", mqtt_response_callback);
            if(subscribe_flag) {
                ESP_LOGI(TAG, "成功订阅主题 devices/1/response");
                
                // 如果已经读取到卡号且还未查询余额，现在开始查询
                if (strlen(current_card_id) > 0 && wash_state == WAIT_CARD_READ) {
                    char query_msg[256];
                    snprintf(query_msg, sizeof(query_msg), 
                        "{\"action\":\"query_balance\",\"user_id\":\"%s\"}", current_card_id);
                    aws_iot_publish("devices/1/request", query_msg);
                    wash_state = WAIT_BALANCE_QUERY;
                    ESP_LOGI(TAG, "发送余额查询请求");
                }
            }
        }
        
        // 从UI获取洗车消费金额
        if (ui_initialized) {
            wash_cost = lvgl_ui_get_amount();
        }
        
        // 检查用户是否按下了start按键
        if (wash_state == WAIT_START_BUTTON && ui_initialized) {
            if (lvgl_ui_is_start_pressed()) {  // 检查start按键状态
                ESP_LOGI(TAG, "用户按下start按键，开始扣费");
                // 清除按键状态，避免重复触发
                lvgl_ui_clear_start_pressed();
                // 发送扣费请求
                char msg_buf[256];
                snprintf(msg_buf, sizeof(msg_buf),
                    "{\"action\":\"deduct_balance\",\"user_id\":\"%s\",\"amount\":%d,\"reason\":\"CarWash\"}", 
                    current_card_id, wash_cost);
                aws_iot_publish("devices/1/request", msg_buf);
                wash_state = WAIT_DEDUCT_RESPONSE;
                ESP_LOGI(TAG, "发送扣费请求，金额: %d", wash_cost);
            }
        }
        
        // 🆕 调试功能：洗车过程中按start可以停止洗车
        if (wash_state == WASHING && wash_config.enable_debug_stop && ui_initialized) {
            if (lvgl_ui_is_start_pressed()) {
                ESP_LOGI(TAG, "调试功能：用户在洗车过程中按下start，强制停止洗车");
                lvgl_ui_clear_start_pressed();
                
                // 停止洗车输出
                stop_wash_output();
                
                // 清除当前卡号，准备下一次洗车
                clear_current_card();
                wash_state = IDLE;
                ESP_LOGI(TAG, "洗车已强制停止，系统进入空闲状态");

                // 强制停止UI洗车状态
                if (lvgl_port_lock(100)) {
                    lvgl_ui_stop_wash();
                    lvgl_port_unlock();
                }
            }
        }
        
        // 定期打印状态信息
        ESP_LOGI(TAG, "当前状态: %s, 洗车输出: %s", 
                 wash_state_str[wash_state], 
                 wash_output_running ? "运行中" : "停止");
        if (strlen(current_card_id) > 0) {
            ESP_LOGI(TAG, "当前卡号: %s, 洗车金额: %d", current_card_id, wash_cost);
        }
        
        // 检查洗车是否完成
        if (wash_state == WASHING && ui_initialized && !lvgl_ui_is_washing()) {
            ESP_LOGI(TAG, "洗车完成，停止输出并清除卡号");
            
            // 停止洗车输出
            stop_wash_output();
            
            // 清除当前卡号，准备下一次洗车
            clear_current_card();
            
            wash_state = IDLE;
        }
        
        vTaskDelay(5000 / portTICK_PERIOD_MS); // 每5秒检查一次
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "启动整合系统");

    // 配置 GPIO 输入，上拉 + 下降沿中断
    gpio_config_t io_conf_in = {
        .pin_bit_mask = (1ULL << GPIO_INPUT_11) | (1ULL << GPIO_INPUT_12) | (1ULL << GPIO_INPUT_13),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_NEGEDGE,  // 按下触发
    };
    gpio_config(&io_conf_in);

    // 创建队列
    gpio_evt_queue = xQueueCreate(10, sizeof(int));

    // 安装 ISR 服务
    gpio_install_isr_service(0);

    gpio_isr_handler_add(GPIO_INPUT_11, gpio_isr_handler, (void*) GPIO_INPUT_11);
    gpio_isr_handler_add(GPIO_INPUT_12, gpio_isr_handler, (void*) GPIO_INPUT_12);
    gpio_isr_handler_add(GPIO_INPUT_13, gpio_isr_handler, (void*) GPIO_INPUT_13);

    // 创建按键处理任务
    xTaskCreate(button_task, "button_task", 4096, NULL, 10, NULL);
    
    // 获取洗车配置
    wash_config = get_current_wash_config();
    print_all_wash_configs();
    
    // 初始化洗车输出
    wash_output_init();

    ESP_LOGI(TAG, "准备初始化USB HID组件");
    
    // 1. 初始化 USB HID 底层（创建队列、安装驱动等）
    usb_hid_init();

    // 2. 创建任务
    xTaskCreatePinnedToCore(usb_hid_task, "usb_hid_task", 4096, NULL, 5, NULL, 0);

    // 3. 轮询等待设备连接（最多30秒）
    ESP_LOGI(TAG, "等待USB读卡器连接...");
    if (usb_hid_wait_for_device(15000)) {
        ESP_LOGI(TAG, "USB读卡器已连接");
    } else {
        ESP_LOGW(TAG, "等待超时");
    }
    
    // 初始化WiFi
    my_espwifi_Init();

    // 现在初始化屏幕和UI
    ESP_LOGI(TAG, "初始化屏幕和UI");
    waveshare_esp32_s3_rgb_lcd_init();

    ESP_LOGI(TAG, "初始化LVGL UI");
    if(lvgl_port_lock(-1)) {
        example_my_ui();
        // 设置初始显示文本
        lvgl_ui_set_card_id_str("wait for card");
        // lvgl_ui_set_status("wait for card");  // 如果有这个函数的话
        // 或者如果没有专门的状态设置函数，可能需要：
        // lvgl_ui_clear_balance();  // 清除余额显示
        lvgl_port_unlock();
    }
    ui_initialized = true; // 标记UI已初始化
    
    // 清空 current_card_id，等待实际读卡
    memset(current_card_id, 0, sizeof(current_card_id));
    
    // 创建持续读卡任务
    xTaskCreatePinnedToCore(continuous_card_reader_task, "continuous_card_reader", 4096, NULL, 4, NULL, 1);
    
    // 创建MQTT处理任务
    xTaskCreate(&mqtt_handler_task, "mqtt_handler_task", 4096, NULL, 3, NULL);
    
    ESP_LOGI(TAG, "系统初始化完成，等待网络连接...");
    ESP_LOGI(TAG, "洗车配置 - 脉宽:%" PRIu32 "ms, 占空比:%.1f%%, 调试停止:%s", 
            wash_config.pulse_width_ms, 
            (wash_config.duty_cycle * 100.0) / 8191,
            wash_config.enable_debug_stop ? "启用" : "禁用");

    vTaskDelay(pdMS_TO_TICKS(5000));   
    
    // 创建自检任务
    xTaskCreatePinnedToCore(system_self_check_task, "system_self_check_task", 4096, NULL, 3, NULL, 1);
}

// WiFi初始化函数
void my_espwifi_Init(void)
{
    nvs_flash_init();
    esp_netif_init();
    esp_event_loop_create_default();
    esp_netif_create_default_wifi_sta();
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    esp_wifi_init(&cfg);
    
    esp_event_handler_instance_t Instance_WIFI_IP;
    esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &event_handler, NULL, &Instance_WIFI_IP);
    esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &event_handler, NULL, &Instance_WIFI_IP);
    
    wifi_config_t wifi_config = {
        .sta = {
            // .ssid = "silun",
            // .password = "12345678",
            .ssid = "coinwash",
            .password = "Mimashi123",
            .scan_method = WIFI_FAST_SCAN,  // 快速扫描
            .threshold.rssi = -127,
            .threshold.authmode = WIFI_AUTH_WPA2_PSK,
        },
    };
    
    esp_wifi_set_mode(WIFI_MODE_STA);
    esp_wifi_set_config(WIFI_IF_STA, &wifi_config);
    esp_wifi_start();
}

// WiFi事件处理函数
static void event_handler(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data)
{
    if (event_id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    }
    else if (event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;
        char ip[25];
        uint32_t pxip = event->ip_info.ip.addr;
        sprintf(ip, "%d.%d.%d.%d", (uint8_t)(pxip), (uint8_t)(pxip >> 8), (uint8_t)(pxip >> 16), (uint8_t)(pxip >> 24));
        printf("IP:%s\n", ip);
        wifi_connected = true;
        
        // WiFi连接成功后初始化AWS IoT
        aws_iot_init();
        ESP_LOGI(TAG, "WiFi连接成功，AWS IoT初始化完成");
    }
    else if(event_id == WIFI_EVENT_STA_DISCONNECTED) {
        printf("Disconnected\n");
        wifi_connected = false;
        esp_wifi_connect(); // 重新连接
    }
}


// ==================== 自检任务 ====================
void system_self_check_task(void *pvParameters) 
{
    const TickType_t delay_time = pdMS_TO_TICKS(300000); // 每300秒自检
    int check_counter = 0;
    static int reconnect_fail_count = 0; // 连续连接失败计数

    while (1)
    {
        ESP_LOGI(TAG, "🩺 [自检] 第 %d 次系统自检开始", ++check_counter);

        bool wifi_ok = wifi_connected;
        bool mqtt_ok = aws_iot_is_connected();

        // 🔹 检查 WiFi 和 MQTT 状态
        if (wifi_ok && mqtt_ok)
        {
            ESP_LOGI(TAG, "✅ WiFi和MQTT连接正常");
            reconnect_fail_count = 0; // 连接正常，清零计数
        }
        else
        {
            ESP_LOGW(TAG, "⚠️ WiFi或MQTT断开，尝试重新连接");
            esp_wifi_connect();   // 尝试重连WiFi

#ifdef aws_iot_attempt_reconnect
            aws_iot_attempt_reconnect(); // 如果有定义可调用
#endif

            reconnect_fail_count++;
            if (reconnect_fail_count >= 2)  // 连续2次（60秒）仍未恢复
            {
                ESP_LOGE(TAG, "❌ 网络连接长期异常，系统将重启");
                esp_restart();
            }
        }

        // 🔹 检查 HID 状态
        bool hid_ok = usb_hid_is_connected();
        if (hid_ok)
            ESP_LOGI(TAG, "✅ HID读卡器状态正常");
        else
            ESP_LOGW(TAG, "⚠️ HID读卡器未连接");

        // 🔹 判断系统整体是否正常
        bool system_ok = (wifi_ok && mqtt_ok && hid_ok);

        // 🔹 发送自检报告
        if (mqtt_ok)
        {
            char msg_buf[128];
            snprintf(msg_buf, sizeof(msg_buf),
                     "{\"action\":\"self_check\",\"status\":\"%s\"}",
                     system_ok ? "ok" : "fail");

            ESP_LOGI(TAG, "📤 发送自检消息: %s", msg_buf);
            aws_iot_publish("devices/1/request", msg_buf);
        }
        else
        {
            ESP_LOGW(TAG, "⚠️ MQTT未连接，跳过自检消息发送");
        }

        // 🆕 自动清除卡号逻辑


        if (wash_state == WAIT_START_BUTTON && strcmp(last_card_id, current_card_id) == 0 && last_state == WAIT_START_BUTTON) {
            ESP_LOGW(TAG, "⚠️ 连续两次自检检测到相同卡号(%s)且状态均为WAIT_START_BUTTON，自动清除卡号", current_card_id);
            strcpy(current_card_id, "wait for card");
            if (ui_initialized && lvgl_port_lock(100)) {
                lvgl_ui_set_card_id_str("wait for card");
                lvgl_port_unlock();
            }
            wash_state = IDLE; 
            clear_current_card();
        }

        // 更新上次状态和卡号
        last_state = wash_state;
        strncpy(last_card_id, current_card_id, sizeof(last_card_id) - 1);
        last_card_id[sizeof(last_card_id) - 1] = '\0';

        ESP_LOGI(TAG, "🩺 [自检] 结束，等待下次周期");
        vTaskDelay(delay_time);
    }
}