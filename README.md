# Defence Surveillance Command

An ESP32-based offline monitoring prototype with real-time ultrasonic proximity detection, wireless communication, voice alerts and a rule-based knowledge assistant.

## Features

- Three-node embedded architecture using ESP-NOW.
- Real-time proximity monitoring with a 30 cm detection threshold.
- Local Wi-Fi dashboard with event history and system diagnostics.
- 3.5-inch ILI9486 TFT status display.
- LED and buzzer alerts, with servo control in the supplied sensor firmware.
- FreeRTOS tasks and task watchdog monitoring.
- Offline technical Q&A and browser-based voice announcements.

## System Architecture

| Controller | Function |
| --- | --- |
| ESP32 DevKit V1 | Ultrasonic sensing and local alerts |
| ESP32-S3 N16R8 | Main controller, web dashboard and TFT display |
| ESP32 DevKit V1 | Offline rule-based knowledge engine |

The sensor and knowledge nodes communicate with the main controller through ESP-NOW. A phone or computer connects directly to the ESP32-S3 access point.

## Hardware

ESP32-S3 N16R8, two ESP32 DevKit V1 boards, HC-SR04 ultrasonic sensor, ILI9486 TFT LCD, LEDs, active buzzer, continuous-rotation servo and regulated power supplies.

## Firmware

| File | Purpose |
| --- | --- |
| [ESP32_S3_Main_Dashboard.ino](firmware/ESP32_S3_Main_Dashboard/ESP32_S3_Main_Dashboard.ino) | Main controller and web interface |
| [LocalTFT.h](firmware/ESP32_S3_Main_Dashboard/LocalTFT.h) | TFT display driver |
| [ESP32_Sensor_Node.ino](firmware/ESP32_Sensor_Node/ESP32_Sensor_Node.ino) | Sensor processing and alerts |
| [ESP32_Knowledge_Engine.ino](firmware/ESP32_Knowledge_Engine/ESP32_Knowledge_Engine.ino) | Offline knowledge assistant |

## Setup

1. Install Arduino IDE, Espressif ESP32 board package 3.x and ESP32Servo.
2. Follow the [pin connections](docs/Defence_Surveillance_Pin_Connections.txt), verifying voltage compatibility.
3. Configure ESP-NOW peer MAC addresses for your boards and replace the example AP password in the main sketch.
4. Upload each sketch to its corresponding board. Keep LocalTFT.h in the main sketch folder.
5. Connect to the DEFENCE_AI Wi-Fi access point and open http://192.168.4.1 in a browser.
6. Enable browser voice audio if required.

## Technologies

Embedded C/C++, ESP32, ESP-NOW, Wi-Fi, HTTP, FreeRTOS, GPIO, ultrasonic sensing, parallel TFT interfacing, HTML, CSS and JavaScript.

## Limitations

Educational prototype only. Ultrasonic sensing measures proximity, not object identity, bearing or hostile intent. The radar-style dashboard is a visualization, not actual radar. The knowledge assistant uses predefined rules rather than a generative AI model. ESP-NOW peers are not encrypted in the supplied firmware. Browser speech depends on available device voices. Use suitable level shifting for 5 V sensor outputs and verify TFT supply compatibility.

