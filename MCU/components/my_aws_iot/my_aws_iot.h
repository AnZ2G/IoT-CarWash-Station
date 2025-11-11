#ifndef AWS_IOT_H
#define AWS_IOT_H

#include "mqtt_client.h"
#include <stdbool.h>

// AWS IoT配置
#define AWS_IOT_ENDPOINT "a26l8nuw2kmbza-ats.iot.ca-central-1.amazonaws.com"
#define AWS_IOT_PORT 8883
#define AWS_IOT_CLIENT_ID "ESP32_Device_001"

// MQTT主题
#define TOPIC_PUBLISH "devices/1/request"
#define TOPIC_SUBSCRIBE "devices/1/response"

// 函数声明

// 初始化 AWS IoT
void aws_iot_init(void);

// 发布数据（旧接口，默认发到 TOPIC_PUBLISH）
void aws_iot_publish_data(const char* data);

// 新接口：发布到指定主题
void aws_iot_publish(const char *topic, const char *payload);

// 新接口：订阅指定主题，带回调
typedef void (*aws_iot_message_callback_t)(const char *topic, const char *payload);
unsigned char aws_iot_subscribe(const char *topic, aws_iot_message_callback_t cb);

// 检查是否已连接
bool aws_iot_is_connected(void);
void aws_iot_attempt_reconnect(void);

#endif