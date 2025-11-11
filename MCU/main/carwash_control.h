//============== carwash_control.h ==============
#ifndef CARWASH_CONTROL_H
#define CARWASH_CONTROL_H

#include <stdbool.h>
#include <stdint.h>
#include "driver/gpio.h"
#include "driver/ledc.h"

#ifdef __cplusplus
extern "C" {
#endif

// 洗车控制相关定义
#define WASH_OUTPUT_PIN     GPIO_NUM_6
#define LEDC_TIMER          LEDC_TIMER_0
#define LEDC_MODE           LEDC_LOW_SPEED_MODE
#define LEDC_CHANNEL        LEDC_CHANNEL_0
#define LEDC_DUTY_RES       LEDC_TIMER_13_BIT  // 设置占空比分辨率为13位
#define LEDC_FREQUENCY      2000  // 2kHz频率（可以根据需要调整）

// 洗车配置结构体
typedef struct {
    uint32_t pulse_width_ms;    // 脉宽(ms): 50-500ms (注：实际由LEDC频率控制)
    uint32_t duty_cycle;        // 占空比: 0-8191 (13位分辨率)
    bool enable_debug_stop;     // 调试功能：洗车时按start可停止
} wash_config_t;

/**
 * @brief 初始化洗车输出GPIO和LEDC
 */
void wash_output_init(void);

/**
 * @brief 启动洗车输出
 * @param config 洗车配置参数
 */
void start_wash_output(wash_config_t *config);

/**
 * @brief 停止洗车输出
 */
void stop_wash_output(void);

/**
 * @brief 检查洗车输出状态
 * @return true: 洗车输出运行中, false: 洗车输出已停止
 */
bool is_wash_output_running(void);

/**
 * @brief 设置洗车输出占空比
 * @param duty_cycle 占空比值 (0-8191)
 */
void set_wash_duty_cycle(uint32_t duty_cycle);

/**
 * @brief 设置洗车输出频率
 * @param frequency 频率值 (Hz)
 */
void set_wash_frequency(uint32_t frequency);

/**
 * @brief 获取默认洗车配置
 * @return 默认洗车配置
 */
wash_config_t get_default_wash_config(void);

#ifdef __cplusplus
}
#endif

#endif // CARWASH_CONTROL_H