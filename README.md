# Defence Surveillance System

## Project Overview

An ESP32-based offline monitoring prototype with real-time ultrasonic proximity detection, wireless communication, voice alerts and a rule-based knowledge assistant.

## Key Features

- Three-node embedded architecture using ESP-NOW.
- Real-time proximity monitoring with a 30 cm detection threshold.
- Local Wi-Fi dashboard with event history and system diagnostics.
- 3.5-inch ILI9486 TFT status display.
- LED and buzzer alerts, with servo control in the supplied sensor firmware.
- FreeRTOS tasks and task watchdog monitoring.
- Offline technical Q&A and browser-based voice announcements.

## System Architecture

```mermaid
flowchart LR
  S[ESP32 Sensor Node] -->|ESP-NOW| M[ESP32-S3 Main Controller]
  K[ESP32 Knowledge Engine] <-->|ESP-NOW| M
  M --> T[ILI9486 TFT Display]
  M <-->|Local Wi-Fi HTTP| B[Web Dashboard]
```

| Controller | Function |
| --- | --- |
| ESP32 DevKit V1 | Ultrasonic sensing and local alerts |
| ESP32-S3 N16R8 | Main controller, web dashboard and TFT display |
| ESP32 DevKit V1 | Offline rule-based knowledge engine |

The sensor and knowledge nodes communicate with the main controller through ESP-NOW. A phone or computer connects directly to the ESP32-S3 access point.

## Hardware Components

| Component | Purpose |
|---|---|
| ESP32-S3 N16R8 | Main controller and dashboard |
| ESP32 DevKit V1 x2 | Sensor node and knowledge engine |
| HC-SR04 | Ultrasonic proximity sensing |
| ILI9486 TFT LCD | Local system status |
| LEDs and active buzzer | Local alerts |
| Continuous-rotation servo | Sensor-node motion output |
| Regulated power supplies | Board and peripheral power |

## Working Principle

1. The ultrasonic sensor node measures distance and reports proximity status through ESP-NOW.
2. The main controller updates the TFT display and local web dashboard.
3. Local LEDs and buzzer signal proximity alerts; the supplied sensor firmware also controls a servo.
4. The browser sends technical questions through the main controller to the offline knowledge engine and displays the returned answer.
5. Browser speech synthesis provides optional spoken alerts and answers.

## Firmware and Documentation

| File | Purpose |
| --- | --- |
| [ESP32_S3_Main_Dashboard.ino](firmware/ESP32_S3_Main_Dashboard/ESP32_S3_Main_Dashboard.ino) | Main controller and web interface |
| [LocalTFT.h](firmware/ESP32_S3_Main_Dashboard/LocalTFT.h) | TFT display driver |
| [ESP32_Sensor_Node.ino](firmware/ESP32_Sensor_Node/ESP32_Sensor_Node.ino) | Sensor processing and alerts |
| [ESP32_Knowledge_Engine.ino](firmware/ESP32_Knowledge_Engine/ESP32_Knowledge_Engine.ino) | Offline knowledge assistant |

[Pin connections and electrical precautions](docs/Defence_Surveillance_Pin_Connections.txt)

## Repository Structure

```text
firmware/
  ESP32_S3_Main_Dashboard/
    ESP32_S3_Main_Dashboard.ino
    LocalTFT.h
  ESP32_Sensor_Node/ESP32_Sensor_Node.ino
  ESP32_Knowledge_Engine/ESP32_Knowledge_Engine.ino
docs/
  Defence_Surveillance_Pin_Connections.txt
images/
  hardware/hardware-prototype.jpeg
  web-dashboard/image1.png through image9.png
README.md
```

## Project Images

### Hardware Prototype

<p align="center">
  <img src="images/hardware/hardware-prototype.jpeg" alt="ESP32 surveillance hardware prototype" width="90%">
</p>

### Web Dashboard

### System Architecture and Workflow

![System Architecture and Workflow](images/web-dashboard/image1.png)

### Live Monitoring Dashboard

![Live Monitoring Dashboard](images/web-dashboard/image2.png)

### Dashboard and Diagnostics

![Dashboard and Diagnostics](images/web-dashboard/image3.png)

### Clear Status

![Clear Status](images/web-dashboard/image4.png)

### Proximity Alert Status

![Proximity Alert Status](images/web-dashboard/image5.png)

### Offline Knowledge Centre

![Offline Knowledge Centre](images/web-dashboard/image6.png)

### Technical Assistant Interface

![Technical Assistant Interface](images/web-dashboard/image7.png)

### Query Processing Workflow

![Query Processing Workflow](images/web-dashboard/image8.png)

### Knowledge Assistant Response

![Knowledge Assistant Response](images/web-dashboard/image9.png)

[View all project images](images/)

## Project Output Video

### Hardware Demonstration
https://github.com/user-attachments/assets/040fa887-68af-4d56-b4af-cd562cebe3b0

### Web Dashboard Demonstration

https://github.com/user-attachments/assets/7ae9675f-bd49-45c1-8e6f-5bff9a78f64f

## Development and Setup

1. Install Arduino IDE, Espressif ESP32 board package 3.x and ESP32Servo.
2. Follow the [pin connections](docs/Defence_Surveillance_Pin_Connections.txt), verifying voltage compatibility.
3. Configure ESP-NOW peer MAC addresses for your boards and replace the example AP password in the main sketch.
4. Upload each sketch to its corresponding board. Keep LocalTFT.h in the main sketch folder.
5. Connect to the DEFENCE_AI Wi-Fi access point and open http://192.168.4.1 in a browser.
6. Enable browser voice audio if required.

**Technologies:** Embedded C/C++, ESP32, ESP-NOW, Wi-Fi, HTTP, FreeRTOS, GPIO, ultrasonic sensing, parallel TFT interfacing, HTML, CSS and JavaScript.

## Project Scope

Educational prototype only. Ultrasonic sensing measures proximity, not object identity, bearing or hostile intent. The radar-style dashboard is a visualization, not actual radar. The knowledge assistant uses predefined rules rather than a generative AI model. ESP-NOW peers are not encrypted in the supplied firmware. Browser speech depends on available device voices. Use suitable level shifting for 5 V sensor outputs and verify TFT supply compatibility.
