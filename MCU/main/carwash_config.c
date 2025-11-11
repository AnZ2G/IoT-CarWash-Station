//============== carwash_config.c ==============
#include "carwash_control.h"
#include "esp_log.h"

static const char *TAG = "CARWASH_CONFIG";

// 可调参数配置区域
static wash_config_t wash_configs[] = {
    // 配置0:50%占空比，2kHz
    {
        .pulse_width_ms = 250,      // 脉宽250ms (注：实际由频率控制，此参数用于显示)
        .duty_cycle = 4095,         // 50%占空比 (8191/2)
        .enable_debug_stop = true   // 启用调试停止
    },
    // 配置1:75%占空比，2kHz  
    {
        .pulse_width_ms = 250,      // 脉宽250ms
        .duty_cycle = 6143,         // 75%占空比 (8191*3/4)
        .enable_debug_stop = true   // 启用调试停止
    },
    // 配置2:25%占空比，1kHz
    {
        .pulse_width_ms = 500,      // 脉宽500ms (1kHz对应)
        .duty_cycle = 4095,         // 50%占空比 (8191/2)
        .enable_debug_stop = true   // 启用调试停止
    },
    // 配置3:60%占空比，5kHz
    {
        .pulse_width_ms = 100,      // 脉宽100ms (5kHz对应)
        .duty_cycle = 4914,         // 60%占空比 (8191*0.6)
        .enable_debug_stop = true   // 启用调试停止
    }
};

// 当前使用的配置索引 (可以修改这里来切换配置)
static int current_config_index = 2;  // 默认使用配置1

/**
 * @brief 获取当前洗车配置
 */
wash_config_t get_current_wash_config(void) {
    if (current_config_index >= 0 && current_config_index < sizeof(wash_configs)/sizeof(wash_configs[0])) {
        ESP_LOGI(TAG, "使用洗车配置%d: 占空比=%.1f%%, 调试停止=%s", 
                 current_config_index + 1,
                 (wash_configs[current_config_index].duty_cycle * 100.0) / 8191,
                 wash_configs[current_config_index].enable_debug_stop ? "启用" : "禁用");
        return wash_configs[current_config_index];
    } else {
        ESP_LOGW(TAG, "配置索引无效，使用默认配置");
        return wash_configs[0];
    }
}

/**
 * @brief 设置当前洗车配置
 * @param index 配置索引 (0-3)
 * @return true: 设置成功, false: 索引无效
 */
bool set_current_wash_config(int index) {
    if (index >= 0 && index < sizeof(wash_configs)/sizeof(wash_configs[0])) {
        current_config_index = index;
        ESP_LOGI(TAG, "切换到洗车配置%d", index + 1);
        return true;
    } else {
        return false;
    }
}

/**
 * @brief 获取配置数量
 */
int get_wash_config_count(void) {
    return sizeof(wash_configs)/sizeof(wash_configs[0]);
}

/**
 * @brief 打印所有可用配置
 */
void print_all_wash_configs(void) {
    ESP_LOGI(TAG, "可用洗车配置:");
    for (int i = 0; i < sizeof(wash_configs)/sizeof(wash_configs[0]); i++) {
        ESP_LOGI(TAG, "配置%d: 占空比=%.1f%%, 脉宽显示=%lums, 调试停止=%s", 
                 i + 1,
                 (wash_configs[i].duty_cycle * 100.0) / 8191,
                 wash_configs[i].pulse_width_ms,
                 wash_configs[i].enable_debug_stop ? "启用" : "禁用");
    }
    ESP_LOGI(TAG, "当前使用配置%d", current_config_index + 1);
}

/**
 * @brief 自定义洗车配置
 * @param duty_percent 占空比百分比 (0.0-100.0)
 * @param enable_debug 是否启用调试停止
 * @return 自定义配置
 */
wash_config_t create_custom_wash_config(float duty_percent, bool enable_debug) {
    wash_config_t custom_config;
    
    // 限制占空比范围
    if (duty_percent < 0.0) duty_percent = 0.0;
    if (duty_percent > 100.0) duty_percent = 100.0;
    
    custom_config.duty_cycle = (uint32_t)((duty_percent / 100.0) * 8191);
    custom_config.pulse_width_ms = 250;  // 固定显示值
    custom_config.enable_debug_stop = enable_debug;
    
    ESP_LOGI(TAG, "创建自定义配置: 占空比=%.1f%% (%lu), 调试停止=%s", 
             duty_percent, custom_config.duty_cycle, enable_debug ? "启用" : "禁用");
    
    return custom_config;
}