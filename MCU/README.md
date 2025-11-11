# MCU Firmware — ESP32-S3 Touch LCD (4.3")

---

## Overview

This firmware runs on the Waveshare ESP32-S3 4.3" Touch LCD development board, serving as the control and user interface unit for the IoT Car Wash Station.  
It connects to an RFID card reader (USB HID mode), displays the UI using LVGL, communicates with the AWS IoT Core through MQTT, and controls the washing system via relay output.

Board reference: https://www.waveshare.com/wiki/ESP32-S3-Touch-LCD-4.3

---

## System Functions

- **RFID Card Reading (USB HID mode)**  
  Reads user card ID through an external USB card reader and queries the AWS database for balance information.  

- **LVGL UI Display**  
  Displays the following on screen:  
  - Card number  
  - User balance  
  - Wash amount (adjustable with + / − buttons)  
  - "Start" button to begin washing session  

- **Relay Control**  
  Controls washing system power or valve to manage available washing time.

- **AWS MQTT Communication**  
  - Fetches user info from DynamoDB  
  - Uploads transaction records after wash sessions  

---

## Directory Structure

The MCU project is built under the ESP-IDF framework with modular component separation.

```
MCU/
│
├── components/
│   ├── esp_wifi_bsp/                     # Official ESP WiFi library
│   ├── espressif_esp_lcd_touch/          # Official ESP LCD Touch base
│   ├── espressif_esp_lcd_touch_gt911/    # GT911 touch driver
│   ├── ic_reader/                        # HID card reader driver
│   ├── lvgl_lvgl/                        # LVGL GUI library
│   └── my_aws_iot/                       # AWS IoT MQTT connection module
│
├── main/
│   ├── bg.c                              # Background image for UI
│   ├── carwash_config.c                  # Configuration parameters
│   ├── carwash_control.h                 # Relay & system control interface
│   ├── lvgl_port.c / lvgl_port.h         # LVGL hardware interface
│   ├── lvgl_ui.c / lvgl_ui.h             # UI layout & logic
│   ├── waveshare_rgb_lcd_port.c / .h     # LCD interface driver
│   ├── main.c                            # Entry point (system initialization)
│   ├── CMakeLists.txt
│   ├── idf_component.yml
│   └── Kconfig.projbuild
│
└── README.md
```

---

## Build & Flash Instructions

1. **Development Environment**  
   ESP-IDF v5.x (recommended)  
   LVGL v8.x  
   Python 3.8+  

2. **Setup**
   ```bash
   idf.py set-target esp32s3
   idf.py menuconfig   # Configure WiFi and AWS MQTT parameters
   ```

3. **Build**
   ```bash
   idf.py build
   ```

4. **Flash & Monitor**
   ```bash
   idf.py -p /dev/ttyUSB0 flash monitor
   ```

---

## Dependencies

- ESP-IDF  
- LVGL  
- Waveshare ESP32-S3-Touch-LCD-4.3  
- AWS IoT Core  

---

## Hardware Summary

| Component | Description |
|------------|-------------|
| MCU | Waveshare ESP32-S3 4.3" Touch LCD |
| RFID Reader | USB HID card reader |
| Display | 800×480 RGB LCD (GT911 touch) |
| Relay | Control signal output for wash system |
| Power | 5V DC |

---

## Notes

- HID card reader operates in USB Host mode (ESP32-S3 native USB).  
- Ensure WiFi credentials and AWS endpoint are configured before flashing.  
- Recommended to use external 5V power for stable operation when LCD backlight is on.
