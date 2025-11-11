idf_component_register(SRCS "ic_reader.c" "hid_host.c"
                       INCLUDE_DIRS "."
                       PRIV_REQUIRES usb esp_driver_gpio
                       )
