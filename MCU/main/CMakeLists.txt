idf_component_register(
    SRCS "carwash_config.c" "bg.c" "waveshare_rgb_lcd_port.c" "main.c" "lvgl_port.c" "lvgl_ui.c" "carwash_config.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES ic_reader
    REQUIRES 
        nvs_flash 
        esp_wifi 
        esp_netif
        esp_event
        json
        esp_timer
        freertos
        my_aws_iot
        esp_wifi_bsp
        mqtt)

idf_component_get_property(lvgl_lib lvgl__lvgl COMPONENT_LIB)
target_compile_options(${lvgl_lib} PRIVATE -Wno-format)
