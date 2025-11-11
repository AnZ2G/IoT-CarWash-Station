/*
 * SPDX-FileCopyrightText: 2022 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: CC0-1.0
 */

#include "waveshare_rgb_lcd_port.h"

static const char *TAG = "example";

// VSYNC event callback function
IRAM_ATTR static bool rgb_lcd_on_vsync_event(esp_lcd_panel_handle_t panel, const esp_lcd_rgb_panel_event_data_t *edata, void *user_ctx)
{
    return lvgl_port_notify_rgb_vsync();
}



#if CONFIG_EXAMPLE_LCD_TOUCH_CONTROLLER_GT911
/**
 * @brief I2C master initialization
 */

// 全局定义
SemaphoreHandle_t i2c_mutex;

// 实现安全的I2C读写函数
// 安全的I2C读取函数（16位寄存器地址）
esp_err_t safe_i2c_read(uint8_t addr, uint16_t reg, uint8_t *data, size_t len)
{
    if (i2c_mutex == NULL) {
        ESP_LOGE(TAG, "I2C mutex not initialized");
        return ESP_FAIL;
    }
    
    esp_err_t ret = ESP_FAIL;
    uint8_t reg_addr[2] = {(reg >> 8) & 0xFF, reg & 0xFF}; // 16位地址，高字节在前
    
    if (xSemaphoreTake(i2c_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        // 先写寄存器地址
        ret = i2c_master_write_to_device(I2C_MASTER_NUM, addr, reg_addr, 2, I2C_MASTER_TIMEOUT_MS / portTICK_PERIOD_MS);
        if (ret == ESP_OK) {
            // 然后读取数据
            ret = i2c_master_read_from_device(I2C_MASTER_NUM, addr, data, len, I2C_MASTER_TIMEOUT_MS / portTICK_PERIOD_MS);
        } else {
            ESP_LOGE(TAG, "Failed to write register address 0x%04X to device 0x%02X", reg, addr);
        }
        xSemaphoreGive(i2c_mutex);
    } else {
        ESP_LOGE(TAG, "Could not acquire I2C mutex for read");
    }
    
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "I2C read failed: device=0x%02X, reg=0x%04X, error=0x%X", addr, reg, ret);
    }
    
    return ret;
}

// 安全的I2C写入函数（16位寄存器地址）
esp_err_t safe_i2c_write(uint8_t addr, uint16_t reg, uint8_t *data, size_t len)
{
    if (i2c_mutex == NULL) {
        ESP_LOGE(TAG, "I2C mutex not initialized");
        return ESP_FAIL;
    }
    
    esp_err_t ret = ESP_FAIL;
    uint8_t buffer[len + 2];
    buffer[0] = (reg >> 8) & 0xFF; // 16位地址，高字节在前
    buffer[1] = reg & 0xFF;
    memcpy(&buffer[2], data, len);
    
    if (xSemaphoreTake(i2c_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        ret = i2c_master_write_to_device(I2C_MASTER_NUM, addr, buffer, len + 2, I2C_MASTER_TIMEOUT_MS / portTICK_PERIOD_MS);
        xSemaphoreGive(i2c_mutex);
    } else {
        ESP_LOGE(TAG, "Could not acquire I2C mutex for write");
    }
    
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "I2C write failed: device=0x%02X, reg=0x%04X, error=0x%X", addr, reg, ret);
    }
    
    return ret;
}

// 安全的I2C写入函数（单字节数据，16位寄存器地址）
esp_err_t safe_i2c_write_byte(uint8_t addr, uint16_t reg, uint8_t data)
{
    return safe_i2c_write(addr, reg, &data, 1);
}

static esp_err_t i2c_master_init(void)
{
    int i2c_master_port = I2C_MASTER_NUM;
    // 在i2c_master_init()中添加：
    i2c_mutex = xSemaphoreCreateMutex();

    i2c_config_t i2c_conf = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = I2C_MASTER_SDA_IO,
        .scl_io_num = I2C_MASTER_SCL_IO,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = I2C_MASTER_FREQ_HZ,
    };

    // 配置 I2C 参数
    esp_err_t ret = i2c_param_config(i2c_master_port, &i2c_conf);
    if (ret != ESP_OK) return ret;

    // 安装 I2C 驱动, 指定中断标志 ESP_INTR_FLAG_LEVEL2
    ret = i2c_driver_install(i2c_master_port, i2c_conf.mode, 0, 0, ESP_INTR_FLAG_LEVEL2);
    return ret;
}

// GPIO initialization
void gpio_init(void)
{
    // // Zero-initialize the config structure
    // gpio_config_t io_conf = {};
    // // Disable interrupt
    // io_conf.intr_type = GPIO_INTR_DISABLE;
    // // Bit mask of the pins, use GPIO4 here
    // io_conf.pin_bit_mask = GPIO_INPUT_PIN_SEL;
    // // Set as input mode
    // io_conf.mode = GPIO_MODE_OUTPUT;

    // gpio_config(&io_conf);

        // 只配置非中断GPIO
    gpio_config_t io_conf = {};
    io_conf.intr_type = GPIO_INTR_DISABLE;
    io_conf.pin_bit_mask = GPIO_INPUT_PIN_SEL & ~(1ULL << EXAMPLE_PIN_NUM_TOUCH_INT);
    io_conf.mode = GPIO_MODE_OUTPUT;
    gpio_config(&io_conf);
}

// Reset the touch screen
// void waveshare_esp32_s3_touch_reset()
// {
//     ESP_LOGI(TAG, "I2C1");
//     uint8_t write_buf = 0x01;
//     safe_i2c_write(0x24, &write_buf, 1);
//     ESP_LOGI(TAG, "I2C2");  
    
//     write_buf = 0x2C;
//     safe_i2c_write(0x38, &write_buf, 1);
//     ESP_LOGI(TAG, "I2C3");
//     vTaskDelay(pdMS_TO_TICKS(100)); // 使用非阻塞延迟
    
//     gpio_set_level(GPIO_INPUT_IO_4, 0);
//     ESP_LOGI(TAG, "I2C4");
//     vTaskDelay(pdMS_TO_TICKS(100));
    
//     write_buf = 0x2E;
//     ESP_LOGI(TAG, "I2C5");
//     safe_i2c_write(0x38, &write_buf, 1);
//     vTaskDelay(pdMS_TO_TICKS(200));
// }


// 通过CH422G控制信号（无寄存器地址，直接写入数据）
esp_err_t ch422g_control(uint8_t ch422g_addr, uint8_t control_byte)
{
    if (i2c_mutex == NULL) {
        ESP_LOGE(TAG, "I2C mutex not initialized");
        return ESP_FAIL;
    }
    
    esp_err_t ret = ESP_FAIL;
    
    if (xSemaphoreTake(i2c_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        // CH422G通常只需要写入控制字节，不需要寄存器地址
        ret = i2c_master_write_to_device(I2C_MASTER_NUM, ch422g_addr, &control_byte, 1, I2C_MASTER_TIMEOUT_MS / portTICK_PERIOD_MS);
        xSemaphoreGive(i2c_mutex);
    } else {
        ESP_LOGE(TAG, "Could not acquire I2C mutex for CH422G control");
    }
    
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "CH422G control failed: address=0x%02X, data=0x%02X, error=0x%X", ch422g_addr, control_byte, ret);
    } else {
        ESP_LOGI(TAG, "CH422G control: address=0x%02X, data=0x%02X", ch422g_addr, control_byte);
    }
    
    return ret;
}

// 触摸屏复位通过CH422G
void touch_reset_via_ch422g(void)
{
    ESP_LOGI(TAG, "Starting touch reset via CH422G");
    
    // 第一步：向0x24地址写入0x01
    if (ch422g_control(0x24, 0x01) != ESP_OK) {
        ESP_LOGE(TAG, "Failed to write to CH422G at 0x24");
        return;
    }
    vTaskDelay(pdMS_TO_TICKS(10));
    
    // 第二步：向0x38地址写入0x2C
    if (ch422g_control(0x38, 0x2C) != ESP_OK) {
        ESP_LOGE(TAG, "Failed to write to CH422G at 0x38");
        return;
    }
    vTaskDelay(pdMS_TO_TICKS(100));
    
    // 第三步：设置某个CH422G输出为低电平
    // 这里需要根据具体硬件设计确定如何控制GPIO4
    // 假设通过向0x24地址写入0x00来控制GPIO4为低
    if (ch422g_control(0x24, 0x00) != ESP_OK) {
        ESP_LOGE(TAG, "Failed to set GPIO4 low via CH422G");
        return;
    }
    vTaskDelay(pdMS_TO_TICKS(100));
    
    // 第四步：向0x38地址写入0x2E
    if (ch422g_control(0x38, 0x2E) != ESP_OK) {
        ESP_LOGE(TAG, "Failed to write to CH422G at 0x38");
        return;
    }
    vTaskDelay(pdMS_TO_TICKS(200));
    
    ESP_LOGI(TAG, "Touch reset via CH422G completed");
}

// 配置GT911为中断模式
void gt911_set_interrupt_mode(void)
{
    uint8_t config_value;
    
    ESP_LOGI(TAG, "Configuring GT911 for interrupt mode");
    
    // 读取当前配置寄存器 0x804E
    if (safe_i2c_read(0x5D, 0x804E, &config_value, 1) == ESP_OK) {
        ESP_LOGI(TAG, "Current GT911 config value: 0x%02X", config_value);
        
        // 设置中断模式位 (bit6)
        if (!(config_value & 0x40)) {
            config_value |= 0x40;
            
            ESP_LOGI(TAG, "New GT911 config value: 0x%02X", config_value);
            
            // 写回配置
            if (safe_i2c_write_byte(0x5D, 0x804E, config_value) == ESP_OK) {
                ESP_LOGI(TAG, "GT911 interrupt mode set successfully");
                
                // 可能需要软复位GT911使配置生效
                // 这里可以通过CH422G控制GT911的复位引脚
                vTaskDelay(pdMS_TO_TICKS(50));
                touch_reset_via_ch422g();
            } else {
                ESP_LOGE(TAG, "Failed to set GT911 interrupt mode");
            }
        } else {
            ESP_LOGI(TAG, "GT911 already in interrupt mode");
        }
    } else {
        ESP_LOGE(TAG, "Failed to read GT911 config");
        
        // 尝试使用备用地址 0x14
        ESP_LOGI(TAG, "Trying alternate address 0x14");
        if (safe_i2c_read(0x14, 0x804E, &config_value, 1) == ESP_OK) {
            ESP_LOGI(TAG, "Found GT911 at address 0x14");
            
            // 设置中断模式位 (bit6)
            config_value |= 0x40;
            
            // 写回配置
            if (safe_i2c_write_byte(0x14, 0x804E, config_value) == ESP_OK) {
                ESP_LOGI(TAG, "GT911 interrupt mode set successfully at address 0x14");
                vTaskDelay(pdMS_TO_TICKS(50));
                touch_reset_via_ch422g();
            } else {
                ESP_LOGE(TAG, "Failed to set GT911 interrupt mode at address 0x14");
            }
        } else {
            ESP_LOGE(TAG, "GT911 not found at either address 0x5D or 0x14");
        }
    }
}

// I2C扫描函数
// I2C扫描函数
void i2c_scan(void)
{
    ESP_LOGI(TAG, "Scanning I2C bus...");
    
    int found_count = 0;
    
    for (int addr = 0x08; addr < 0x78; addr++) {
        i2c_cmd_handle_t cmd = i2c_cmd_link_create();
        i2c_master_start(cmd);
        i2c_master_write_byte(cmd, (addr << 1) | I2C_MASTER_WRITE, true);
        i2c_master_stop(cmd);
        
        esp_err_t ret = i2c_master_cmd_begin(I2C_MASTER_NUM, cmd, 50 / portTICK_PERIOD_MS);
        i2c_cmd_link_delete(cmd);
        
        if (ret == ESP_OK) {
            ESP_LOGI(TAG, "Found device at address: 0x%02X", addr);
            found_count++;
        }
    }
    
    if (found_count == 0) {
        ESP_LOGI(TAG, "No I2C devices found");
    } else {
        ESP_LOGI(TAG, "I2C scan complete, found %d devices", found_count);
    }
}


#endif

// Initialize RGB LCD
esp_err_t waveshare_esp32_s3_rgb_lcd_init()
{
    ESP_LOGI(TAG, "Install RGB LCD panel driver"); // Log the start of the RGB LCD panel driver installation
    esp_lcd_panel_handle_t panel_handle = NULL; // Declare a handle for the LCD panel
    esp_lcd_rgb_panel_config_t panel_config = {
        .clk_src = LCD_CLK_SRC_DEFAULT, // Set the clock source for the panel
        .timings =  {
            .pclk_hz = EXAMPLE_LCD_PIXEL_CLOCK_HZ, // Pixel clock frequency
            .h_res = EXAMPLE_LCD_H_RES, // Horizontal resolution
            .v_res = EXAMPLE_LCD_V_RES, // Vertical resolution
            .hsync_pulse_width = 4, // Horizontal sync pulse width
            .hsync_back_porch = 8, // Horizontal back porch
            .hsync_front_porch = 8, // Horizontal front porch
            .vsync_pulse_width = 4, // Vertical sync pulse width
            .vsync_back_porch = 8, // Vertical back porch
            .vsync_front_porch = 8, // Vertical front porch
            .flags = {
                .pclk_active_neg = 1, // Active low pixel clock
            },
        },
        .data_width = EXAMPLE_RGB_DATA_WIDTH, // Data width for RGB
        .bits_per_pixel = EXAMPLE_RGB_BIT_PER_PIXEL, // Bits per pixel
        .num_fbs = LVGL_PORT_LCD_RGB_BUFFER_NUMS, // Number of frame buffers
        .bounce_buffer_size_px = EXAMPLE_RGB_BOUNCE_BUFFER_SIZE, // Bounce buffer size in pixels
        .sram_trans_align = 4, // SRAM transaction alignment
        .psram_trans_align = 64, // PSRAM transaction alignment
        .hsync_gpio_num = EXAMPLE_LCD_IO_RGB_HSYNC, // GPIO number for horizontal sync
        .vsync_gpio_num = EXAMPLE_LCD_IO_RGB_VSYNC, // GPIO number for vertical sync
        .de_gpio_num = EXAMPLE_LCD_IO_RGB_DE, // GPIO number for data enable
        .pclk_gpio_num = EXAMPLE_LCD_IO_RGB_PCLK, // GPIO number for pixel clock
        .disp_gpio_num = EXAMPLE_LCD_IO_RGB_DISP, // GPIO number for display
        .data_gpio_nums = {
            EXAMPLE_LCD_IO_RGB_DATA0,
            EXAMPLE_LCD_IO_RGB_DATA1,
            EXAMPLE_LCD_IO_RGB_DATA2,
            EXAMPLE_LCD_IO_RGB_DATA3,
            EXAMPLE_LCD_IO_RGB_DATA4,
            EXAMPLE_LCD_IO_RGB_DATA5,
            EXAMPLE_LCD_IO_RGB_DATA6,
            EXAMPLE_LCD_IO_RGB_DATA7,
            EXAMPLE_LCD_IO_RGB_DATA8,
            EXAMPLE_LCD_IO_RGB_DATA9,
            EXAMPLE_LCD_IO_RGB_DATA10,
            EXAMPLE_LCD_IO_RGB_DATA11,
            EXAMPLE_LCD_IO_RGB_DATA12,
            EXAMPLE_LCD_IO_RGB_DATA13,
            EXAMPLE_LCD_IO_RGB_DATA14,
            EXAMPLE_LCD_IO_RGB_DATA15,
        },
        .flags = {
            .fb_in_psram = 1, // Use PSRAM for framebuffer
        },
    };

    // Create a new RGB panel with the specified configuration
    ESP_ERROR_CHECK(esp_lcd_new_rgb_panel(&panel_config, &panel_handle));

    ESP_LOGI(TAG, "Initialize RGB LCD panel"); // Log the initialization of the RGB LCD panel
    ESP_ERROR_CHECK(esp_lcd_panel_init(panel_handle)); // Initialize the LCD panel

    esp_lcd_touch_handle_t tp_handle = NULL; // Declare a handle for the touch panel
#if CONFIG_EXAMPLE_LCD_TOUCH_CONTROLLER_GT911
    ESP_LOGI(TAG, "Initialize I2C bus"); // Log the initialization of the I2C bus
    i2c_master_init(); // Initialize the I2C master

    ESP_LOGI(TAG, "I2C scan"); // Log touch LCD initialization

    i2c_scan();

    ESP_LOGI(TAG, "Initialize Touch LCD"); // Log touch LCD initialization

    // 通过CH422G复位触摸屏
    touch_reset_via_ch422g();

    // 配置GT911为中断模式
    gt911_set_interrupt_mode();

    ESP_LOGI(TAG, "Initialize GPIO"); // Log GPIO initialization
    gpio_init(); // Initialize GPIO pins
    
    esp_lcd_panel_io_handle_t tp_io_handle = NULL; // Declare a handle for touch panel I/O
    const esp_lcd_panel_io_i2c_config_t tp_io_config = ESP_LCD_TOUCH_IO_I2C_GT911_CONFIG(); // Configure I2C for GT911 touch controller

    ESP_LOGI(TAG, "Initialize I2C panel IO"); // Log I2C panel I/O initialization
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_i2c((esp_lcd_i2c_bus_handle_t)I2C_MASTER_NUM, &tp_io_config, &tp_io_handle)); // Create new I2C panel I/O

    
    // waveshare_esp32_s3_touch_reset(); // Reset the touch panel

    ESP_LOGI(TAG, "Initialize touch controller GT911"); // Log touch controller initialization
    const esp_lcd_touch_config_t tp_cfg = {
        .x_max = EXAMPLE_LCD_H_RES, // Set maximum X coordinate
        .y_max = EXAMPLE_LCD_V_RES, // Set maximum Y coordinate
        .rst_gpio_num = EXAMPLE_PIN_NUM_TOUCH_RST, // GPIO number for reset
        .int_gpio_num = EXAMPLE_PIN_NUM_TOUCH_INT, // GPIO number for interrupt
        .levels = {
            .reset = 0, // Reset level
            .interrupt = 0, // Interrupt level
        },
        .flags = {
            .swap_xy = 0, // No swap of X and Y
            .mirror_x = 0, // No mirroring of X
            .mirror_y = 0, // No mirroring of Y
        },
    };
    ESP_ERROR_CHECK(esp_lcd_touch_new_i2c_gt911(tp_io_handle, &tp_cfg, &tp_handle)); // Create new I2C GT911 touch controller
#endif // CONFIG_EXAMPLE_LCD_TOUCH_CONTROLLER_GT911

    ESP_ERROR_CHECK(lvgl_port_init(panel_handle, tp_handle)); // Initialize LVGL with the panel and touch handles

    // Register callbacks for RGB panel events
    esp_lcd_rgb_panel_event_callbacks_t cbs = {
#if EXAMPLE_RGB_BOUNCE_BUFFER_SIZE > 0
        .on_bounce_frame_finish = rgb_lcd_on_vsync_event, // Callback for bounce frame finish
#else
        .on_vsync = rgb_lcd_on_vsync_event, // Callback for vertical sync
#endif
    };
    ESP_ERROR_CHECK(esp_lcd_rgb_panel_register_event_callbacks(panel_handle, &cbs, NULL)); // Register event callbacks

    return ESP_OK; // Return success 
}

/******************************* Turn on the screen backlight **************************************/
esp_err_t wavesahre_rgb_lcd_bl_on()
{
    //Configure CH422G to output mode 
    uint8_t write_buf = 0x01;
    i2c_master_write_to_device(I2C_MASTER_NUM, 0x24, &write_buf, 1, I2C_MASTER_TIMEOUT_MS / portTICK_PERIOD_MS);

    //Pull the backlight pin high to light the screen backlight 
    write_buf = 0x1E;
    i2c_master_write_to_device(I2C_MASTER_NUM, 0x38, &write_buf, 1, I2C_MASTER_TIMEOUT_MS / portTICK_PERIOD_MS);
    return ESP_OK;
}

/******************************* Turn off the screen backlight **************************************/
esp_err_t wavesahre_rgb_lcd_bl_off()
{
    //Configure CH422G to output mode 
    uint8_t write_buf = 0x01;
    i2c_master_write_to_device(I2C_MASTER_NUM, 0x24, &write_buf, 1, I2C_MASTER_TIMEOUT_MS / portTICK_PERIOD_MS);

    //Turn off the screen backlight by pulling the backlight pin low 
    write_buf = 0x1A;
    i2c_master_write_to_device(I2C_MASTER_NUM, 0x38, &write_buf, 1, I2C_MASTER_TIMEOUT_MS / portTICK_PERIOD_MS);
    return ESP_OK;
}

/******************************* Example code **************************************/
static void draw_event_cb(lv_event_t *e) // Draw event callback function 
{
    lv_obj_draw_part_dsc_t *dsc = lv_event_get_draw_part_dsc(e); // Get the draw part descriptor 
    if (dsc->part == LV_PART_ITEMS)
    {                                                                 // If drawing chart items 
        lv_obj_t *obj = lv_event_get_target(e);                       // Get the target object of the event 
        lv_chart_series_t *ser = lv_chart_get_series_next(obj, NULL); // Get the series of the chart 
        uint32_t cnt = lv_chart_get_point_count(obj);                 // Get the number of points in the chart 
        /* Make older values more transparent */
        dsc->rect_dsc->bg_opa = (LV_OPA_COVER * dsc->id) / (cnt - 1); // Set opacity based on the index 

        /* Make smaller values blue, higher values red  */
        lv_coord_t *x_array = lv_chart_get_x_array(obj, ser); // Get the X-axis array 
        lv_coord_t *y_array = lv_chart_get_y_array(obj, ser); // Get the Y-axis array 
        /* dsc->id is the drawing order, but we need the index of the point being drawn dsc->id  */
        uint32_t start_point = lv_chart_get_x_start_point(obj, ser); // Get the start point of the chart 
        uint32_t p_act = (start_point + dsc->id) % cnt;              // Calculate the actual index based on the start point 
        lv_opa_t x_opa = (x_array[p_act] * LV_OPA_50) / 200;         // Calculate X-axis opacity 
        lv_opa_t y_opa = (y_array[p_act] * LV_OPA_50) / 1000;        // Calculate Y-axis opacity 

        dsc->rect_dsc->bg_color = lv_color_mix(lv_palette_main(LV_PALETTE_RED), // Mix colors 
                                               lv_palette_main(LV_PALETTE_BLUE),
                                               x_opa + y_opa);
    }
}

static void add_data(lv_timer_t *timer) // Timer callback to add data to the chart 
{
    lv_obj_t *chart = timer->user_data;                                                                        // Get the chart associated with the timer 
    lv_chart_set_next_value2(chart, lv_chart_get_series_next(chart, NULL), lv_rand(0, 200), lv_rand(0, 1000)); // Add random data to the chart 
}

// This demo UI is adapted from LVGL official example: https://docs.lvgl.io/master/examples.html#scatter-chart
void example_lvgl_demo_ui() // LVGL demo UI initialization function 
{
    lv_obj_t *scr = lv_scr_act();                                              // Get the current active screen 
    lv_obj_t *chart = lv_chart_create(scr);                                    // Create a chart object 
    lv_obj_set_size(chart, 200, 150);                                          // Set chart size 
    lv_obj_align(chart, LV_ALIGN_CENTER, 0, 0);                                // Center the chart on the screen 
    lv_obj_add_event_cb(chart, draw_event_cb, LV_EVENT_DRAW_PART_BEGIN, NULL); // Add draw event callback 
    lv_obj_set_style_line_width(chart, 0, LV_PART_ITEMS);                      /* Remove chart lines  */

    lv_chart_set_type(chart, LV_CHART_TYPE_SCATTER); // Set chart type to scatter 

    lv_chart_set_axis_tick(chart, LV_CHART_AXIS_PRIMARY_X, 5, 5, 5, 1, true, 30);  // Set X-axis ticks 
    lv_chart_set_axis_tick(chart, LV_CHART_AXIS_PRIMARY_Y, 10, 5, 6, 5, true, 50); // Set Y-axis ticks 

    lv_chart_set_range(chart, LV_CHART_AXIS_PRIMARY_X, 0, 200);  // Set X-axis range 
    lv_chart_set_range(chart, LV_CHART_AXIS_PRIMARY_Y, 0, 1000); // Set Y-axis range 

    lv_chart_set_point_count(chart, 50); // Set the number of points in the chart 

    lv_chart_series_t *ser = lv_chart_add_series(chart, lv_palette_main(LV_PALETTE_RED), LV_CHART_AXIS_PRIMARY_Y); // Add a series to the chart 
    for (int i = 0; i < 50; i++)
    {                                                                            // Add random points to the chart 
        lv_chart_set_next_value2(chart, ser, lv_rand(0, 200), lv_rand(0, 1000)); // Set X and Y values 
    }

    lv_timer_create(add_data, 100, chart); // Create a timer to add new data every 100ms 
}


// // ========== 阶段 1：LCD + Touch Reset ==========
// esp_err_t waveshare_esp32_s3_rgb_lcd_init_stage1(esp_lcd_panel_handle_t *out_panel)
// {
//     ESP_LOGI(TAG, "Install RGB LCD panel driver");
//     esp_lcd_rgb_panel_config_t panel_config = {
//         .clk_src = LCD_CLK_SRC_DEFAULT,
//         .timings = {
//             .pclk_hz = EXAMPLE_LCD_PIXEL_CLOCK_HZ,
//             .h_res = EXAMPLE_LCD_H_RES,
//             .v_res = EXAMPLE_LCD_V_RES,
//             .hsync_pulse_width = 4,
//             .hsync_back_porch = 8,
//             .hsync_front_porch = 8,
//             .vsync_pulse_width = 4,
//             .vsync_back_porch = 8,
//             .vsync_front_porch = 8,
//             .flags = {
//                 .pclk_active_neg = 1,
//             },
//         },
//         .data_width = EXAMPLE_RGB_DATA_WIDTH,
//         .bits_per_pixel = EXAMPLE_RGB_BIT_PER_PIXEL,
//         .num_fbs = LVGL_PORT_LCD_RGB_BUFFER_NUMS,
//         .bounce_buffer_size_px = EXAMPLE_RGB_BOUNCE_BUFFER_SIZE,
//         .sram_trans_align = 4,
//         .psram_trans_align = 64,
//         .hsync_gpio_num = EXAMPLE_LCD_IO_RGB_HSYNC,
//         .vsync_gpio_num = EXAMPLE_LCD_IO_RGB_VSYNC,
//         .de_gpio_num = EXAMPLE_LCD_IO_RGB_DE,
//         .pclk_gpio_num = EXAMPLE_LCD_IO_RGB_PCLK,
//         .disp_gpio_num = EXAMPLE_LCD_IO_RGB_DISP,
//         .data_gpio_nums = {
//             EXAMPLE_LCD_IO_RGB_DATA0,
//             EXAMPLE_LCD_IO_RGB_DATA1,
//             EXAMPLE_LCD_IO_RGB_DATA2,
//             EXAMPLE_LCD_IO_RGB_DATA3,
//             EXAMPLE_LCD_IO_RGB_DATA4,
//             EXAMPLE_LCD_IO_RGB_DATA5,
//             EXAMPLE_LCD_IO_RGB_DATA6,
//             EXAMPLE_LCD_IO_RGB_DATA7,
//             EXAMPLE_LCD_IO_RGB_DATA8,
//             EXAMPLE_LCD_IO_RGB_DATA9,
//             EXAMPLE_LCD_IO_RGB_DATA10,
//             EXAMPLE_LCD_IO_RGB_DATA11,
//             EXAMPLE_LCD_IO_RGB_DATA12,
//             EXAMPLE_LCD_IO_RGB_DATA13,
//             EXAMPLE_LCD_IO_RGB_DATA14,
//             EXAMPLE_LCD_IO_RGB_DATA15,
//         },
//         .flags = {
//             .fb_in_psram = 1,
//         },
//     };

//     esp_lcd_panel_handle_t panel_handle = NULL;
//     ESP_ERROR_CHECK(esp_lcd_new_rgb_panel(&panel_config, &panel_handle));
//     ESP_LOGI(TAG, "Initialize RGB LCD panel");
//     ESP_ERROR_CHECK(esp_lcd_panel_init(panel_handle));

// #if CONFIG_EXAMPLE_LCD_TOUCH_CONTROLLER_GT911
//     ESP_LOGI(TAG, "Initialize I2C bus");
//     i2c_master_init();
//     ESP_LOGI(TAG, "Initialize GPIO");
//     gpio_init();

//     // 只做 reset，不初始化 GT911
//     ESP_LOGI(TAG, "Touch reset only");
//     waveshare_esp32_s3_touch_reset();
//     gt911_set_interrupt_mode();

// #endif

//     if (out_panel) {
//         *out_panel = panel_handle;
//     }

//     return ESP_OK;
// }

// // ========== 阶段 2：GT911 初始化 + LVGL ==========
// esp_err_t waveshare_esp32_s3_rgb_lcd_init_stage2(esp_lcd_panel_handle_t panel_handle)
// {
//     esp_lcd_touch_handle_t tp_handle = NULL;

// #if CONFIG_EXAMPLE_LCD_TOUCH_CONTROLLER_GT911
//     esp_lcd_panel_io_handle_t tp_io_handle = NULL;
//     const esp_lcd_panel_io_i2c_config_t tp_io_config = ESP_LCD_TOUCH_IO_I2C_GT911_CONFIG();

//     ESP_LOGI(TAG, "Initialize I2C panel IO");
//     ESP_ERROR_CHECK(esp_lcd_new_panel_io_i2c(
//         (esp_lcd_i2c_bus_handle_t)I2C_MASTER_NUM, 
//         &tp_io_config, 
//         &tp_io_handle
//     ));

//     ESP_LOGI(TAG, "Initialize touch controller GT911");
//     const esp_lcd_touch_config_t tp_cfg = {
//         .x_max = EXAMPLE_LCD_H_RES,
//         .y_max = EXAMPLE_LCD_V_RES,
//         .rst_gpio_num = EXAMPLE_PIN_NUM_TOUCH_RST,
//         .int_gpio_num = EXAMPLE_PIN_NUM_TOUCH_INT,
//         .levels = {
//             .reset = 0,
//             .interrupt = 0,
//         },
//         .flags = {
//             .swap_xy = 0,
//             .mirror_x = 0,
//             .mirror_y = 0,
//         },
//     };
//     ESP_ERROR_CHECK(esp_lcd_touch_new_i2c_gt911(tp_io_handle, &tp_cfg, &tp_handle));
// #endif

//     ESP_ERROR_CHECK(lvgl_port_init(panel_handle, tp_handle));

//     esp_lcd_rgb_panel_event_callbacks_t cbs = {
// #if EXAMPLE_RGB_BOUNCE_BUFFER_SIZE > 0
//         .on_bounce_frame_finish = rgb_lcd_on_vsync_event,
// #else
//         .on_vsync = rgb_lcd_on_vsync_event,
// #endif
//     };
//     ESP_ERROR_CHECK(esp_lcd_rgb_panel_register_event_callbacks(panel_handle, &cbs, NULL));

//     return ESP_OK;
// }

// // touch_reset_only() 完成 reset 后，把 INT 设为输入并禁用中断
// void touch_reset_only(void)
// {
//     // 你的 reset 流程（示例）
//     gpio_set_level(EXAMPLE_PIN_NUM_TOUCH_RST, 0);
//     vTaskDelay(pdMS_TO_TICKS(20));
//     // 根据需要设置 INT 的电平以选择地址
//     gpio_set_level(EXAMPLE_PIN_NUM_TOUCH_INT, 1); // 或 0
//     vTaskDelay(pdMS_TO_TICKS(10));
//     gpio_set_level(EXAMPLE_PIN_NUM_TOUCH_RST, 1);
//     vTaskDelay(pdMS_TO_TICKS(60)); // 等待上电完成

//     // 禁用 INT 中断（非常重要）
//     gpio_set_direction(EXAMPLE_PIN_NUM_TOUCH_INT, GPIO_MODE_INPUT);
//     gpio_intr_disable(EXAMPLE_PIN_NUM_TOUCH_INT);
//     gpio_set_intr_type(EXAMPLE_PIN_NUM_TOUCH_INT, GPIO_INTR_DISABLE);

//     ESP_LOGI(TAG, "touch_reset_only done, INT disabled");
// }

