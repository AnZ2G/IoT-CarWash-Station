#include <stdio.h>
#include <string.h>
#include "my_aws_iot.h"
#include "mqtt_client.h"
#include "esp_log.h"
#include "cJSON.h"

static const char *TAG = "AWS_IOT";

static esp_mqtt_client_handle_t mqtt_client = NULL;
static bool mqtt_connected = false;
bool subscribe_flag = false;          // 保留旧逻辑
static bool client_started = false;   // 防止重复初始化

// 保存回调函数
static aws_iot_message_callback_t user_callback = NULL;

// 证书定义
extern const uint8_t amazon_root_ca1_pem_start[] asm("_binary_AmazonRootCA1_pem_start");
extern const uint8_t amazon_root_ca1_pem_end[] asm("_binary_AmazonRootCA1_pem_end");
extern const uint8_t device_certificate_start[] asm("_binary_certificate_pem_crt_start");
extern const uint8_t device_certificate_end[] asm("_binary_certificate_pem_crt_end");
extern const uint8_t private_key_start[] asm("_binary_private_pem_key_start");
extern const uint8_t private_key_end[] asm("_binary_private_pem_key_end");

static void mqtt_event_handler(void *handler_args, esp_event_base_t base, int32_t event_id, void *event_data)
{
    esp_mqtt_event_handle_t event = event_data;
    esp_mqtt_client_handle_t client = event->client;

    switch ((esp_mqtt_event_id_t)event_id)
    {
    case MQTT_EVENT_CONNECTED:
        ESP_LOGI(TAG, " AWS IoT MQTT连接成功");
        mqtt_connected = true;

        // 重连后需要重新订阅
        if (user_callback)
        {
            int msg_id = esp_mqtt_client_subscribe(client, "devices/1/response", 1);
            ESP_LOGI(TAG, " 订阅主题: devices/1/response, msg_id=%d", msg_id);
            subscribe_flag = true;
        }
        break;

    case MQTT_EVENT_DISCONNECTED:
        ESP_LOGW(TAG, " AWS IoT MQTT断开连接");
        mqtt_connected = false;
        subscribe_flag = false;
        break;

    case MQTT_EVENT_SUBSCRIBED:
        ESP_LOGI(TAG, " 订阅成功, msg_id=%d", event->msg_id);
        break;

    case MQTT_EVENT_PUBLISHED:
        ESP_LOGI(TAG, " 消息发布成功, msg_id=%d", event->msg_id);
        break;

    case MQTT_EVENT_DATA:
        ESP_LOGI(TAG, " 收到消息");
        printf("主题: %.*s\n", event->topic_len, event->topic);
        printf("数据: %.*s\n", event->data_len, event->data);

        if (user_callback)
        {
            // 转成以 '\0' 结尾的字符串
            char topic[event->topic_len + 1];
            char payload[event->data_len + 1];
            memcpy(topic, event->topic, event->topic_len);
            topic[event->topic_len] = '\0';
            memcpy(payload, event->data, event->data_len);
            payload[event->data_len] = '\0';

            user_callback(topic, payload); // 调用上层回调
        }
        break;

    case MQTT_EVENT_ERROR:
        ESP_LOGE(TAG, " MQTT传输错误");
        if (event->error_handle && event->error_handle->error_type == MQTT_ERROR_TYPE_TCP_TRANSPORT)
        {
            ESP_LOGE(TAG, "Transport errno: %s", strerror(event->error_handle->esp_transport_sock_errno));
        }
        break;

    default:
        ESP_LOGD(TAG, "MQTT事件: %d", event->event_id);
        break;
    }
}

void aws_iot_init(void)
{
    if (client_started)
    {
        ESP_LOGW(TAG, " MQTT客户端已启动，跳过重复初始化");
        return;
    }

    ESP_LOGI(TAG, " 初始化AWS IoT MQTT客户端");

    char uri[128];
    snprintf(uri, sizeof(uri), "mqtts://%s:%d", AWS_IOT_ENDPOINT, AWS_IOT_PORT);

    esp_mqtt_client_config_t mqtt_cfg = {
        .broker.address.uri = uri,
        .broker.verification.certificate = (const char *)amazon_root_ca1_pem_start,
        .credentials.client_id = AWS_IOT_CLIENT_ID,
        .credentials.authentication.certificate = (const char *)device_certificate_start,
        .credentials.authentication.key = (const char *)private_key_start,
        .network.disable_auto_reconnect = false,
        .session.disable_clean_session = false,
        .network.timeout_ms = 5000,
    };

    mqtt_client = esp_mqtt_client_init(&mqtt_cfg);
    if (!mqtt_client)
    {
        ESP_LOGE(TAG, " 初始化MQTT客户端失败");
        return;
    }

    esp_mqtt_client_register_event(mqtt_client, ESP_EVENT_ANY_ID, mqtt_event_handler, NULL);

    if (esp_mqtt_client_start(mqtt_client) == ESP_OK)
    {
        client_started = true;
        ESP_LOGI(TAG, " AWS IoT MQTT客户端启动成功");
    }
    else
    {
        ESP_LOGE(TAG, "启动AWS IoT MQTT失败");
    }
}

bool aws_iot_is_connected(void)
{
    return mqtt_connected;
}

void aws_iot_publish(const char *topic, const char *payload)
{
    if (!mqtt_connected)
    {
        ESP_LOGW(TAG, "MQTT未连接，无法发布消息");
        return;
    }

    int msg_id = esp_mqtt_client_publish(mqtt_client, topic, payload, 0, 1, 0);
    ESP_LOGI(TAG, "发布消息到 %s, msg_id=%d, payload=%s", topic, msg_id, payload);
}

unsigned char aws_iot_subscribe(const char *topic, aws_iot_message_callback_t cb)
{
    user_callback = cb;

    if (!mqtt_connected)
    {
        ESP_LOGW(TAG, "当前未连接，等待自动重连后再订阅");
        return 0;
    }

    int msg_id = esp_mqtt_client_subscribe(mqtt_client, topic, 1);
    if (msg_id >= 0)
    {
        ESP_LOGI(TAG, "订阅主题 %s 成功, msg_id=%d", topic, msg_id);
        subscribe_flag = true;
        return 1;
    }

    ESP_LOGE(TAG, "订阅主题 %s 失败", topic);
    return 0;
}

// 🔄 手动重连函数（供自检调用）
void aws_iot_attempt_reconnect(void)
{
    if (!mqtt_connected && mqtt_client && client_started)
    {
        ESP_LOGW(TAG, "尝试手动重连AWS IoT...");
        esp_err_t err = esp_mqtt_client_reconnect(mqtt_client);
        if (err == ESP_OK)
            ESP_LOGI(TAG, "重连请求已发送");
        else
            ESP_LOGE(TAG, "重连失败: %s", esp_err_to_name(err));
    }
}
