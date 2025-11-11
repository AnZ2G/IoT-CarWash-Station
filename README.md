# IoT-CarWash-Station

---

## Overview

The **IoT Car Wash Station** is a complete IoT-based car wash payment and control system, integrating **RFID user identification**, **AWS IoT cloud services**, and **local touchscreen control**.  
Users can scan an RFID card, view their balance, select wash duration, and start washing directly through the touchscreen interface. The system synchronizes transactions and user data to AWS, with a **Flask WebApp** for management and data monitoring.

---

## Repository Structure

```
IoT-CarWash-Station/
│
├── MCU/                 # Firmware for ESP32-S3 Touch LCD Controller
│
├── WebAPP/              # Flask-based web management dashboard
│
├── AWS/                 # Lambda functions for database access and transaction handling
│
├── 3DModel/             # OpenSCAD models for device enclosure
│
├── Docs/                # Hardware documentation and demo materials
│   ├── real_operation.gif     # Real hardware demo (RFID + LCD + relay)
│   └── webapp_dashboard.gif   # WebApp usage demo
│
└── README.md
```

For detailed hardware documentation, visit:  
🔗 [Waveshare ESP32-S3-Touch-LCD-4.3 Wiki](https://www.waveshare.com/wiki/ESP32-S3-Touch-LCD-4.3)

---

## System Architecture

```
[RFID Card Reader] ── USB HID ──> [ESP32-S3 LCD Controller]
                                     │
                                     │ MQTT over WiFi (Bi-directional)
                                     ▼
                                [AWS IoT Core]
                                     │
                                     ▼
                                [DynamoDB Database]
                                     │
                                     ▼
                              [Flask WebApp Dashboard]
```

- The **RFID Reader** communicates directly with the **ESP32-S3** via USB HID.  
- The **ESP32-S3** exchanges data with **AWS IoT Core** (user info, balance, and transaction logs).  
- The **Flask WebApp** connects to **DynamoDB**, allowing administrators to view and manage user data, add new users, and monitor system statistics.

---

## Demonstrations

| Component | Preview |
|------------|----------|
| ESP32-S3 LCD Interface | ![LCD Demo](Docs/real_operation.gif) |
| Flask Web Dashboard | ![Web Demo](Docs/webapp_dashboard.gif) |

---

## Included Modules

- **MCU (ESP32-S3)**  
  Touchscreen control, RFID reading, AWS IoT connectivity, relay control.

- **WebApp (Flask)**  
  User management, balance updates, data visualization, and statistics.

- **AWS Lambda + DynamoDB**  
  Cloud storage and logic layer for user transactions.

- **3DModel (OpenSCAD)**  
  Mechanical design of the device casing and mounting structure.

---

## License

This project is provided for educational and prototyping purposes.  
Please review or add a license file (`LICENSE`) if redistribution or modification is planned.
