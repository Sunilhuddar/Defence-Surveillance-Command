#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <esp_task_wdt.h>
// Arduino ESP32 core 3.x / ESP-IDF 5.x watchdog configuration.
static void configureWatchdog(uint32_t seconds) {
  esp_task_wdt_config_t cfg = {};
  cfg.timeout_ms = seconds * 1000;
  cfg.idle_core_mask = 0; // Monitor explicitly subscribed tasks only.
  cfg.trigger_panic = true; // Restart on a stuck task when panic reset is enabled.
  esp_err_t err = esp_task_wdt_reconfigure(&cfg);
  if (err == ESP_ERR_INVALID_STATE) err = esp_task_wdt_init(&cfg);
  Serial.printf("Task WDT configuration: %d\n", (int)err);
}


#define WIFI_CHANNEL 1
#define MAGIC 0xDA32
#define TYPE_QUESTION 1
#define TYPE_ANSWER 2
#define TYPE_HEARTBEAT 4
#define CHUNK 200
#define MAX_ANSWER 2400

uint8_t S3_MAC[6]={0xE0,0x72,0xA1,0xD4,0x6D,0x18};

#pragma pack(push,1)
struct Packet {
  uint16_t magic; uint8_t type; uint16_t sequence;
  uint8_t index; uint8_t total; uint16_t length; char text[CHUNK];
};
#pragma pack(pop)

portMUX_TYPE qMux=portMUX_INITIALIZER_UNLOCKED;
char pendingQuestion[CHUNK]={0};
uint16_t pendingSequence=0;
volatile bool questionAvailable=false;
bool peerReady=false;
unsigned long lastHeartbeat=0; uint16_t heartbeatSequence=0;

String answerFor(String input) {
  String q=input; q.toLowerCase();

  if(q=="mcq" || q.indexOf("training mcq")>=0) {
    return "DEFENCE & EMBEDDED TRAINING - MCQ\n\nQ1. Which protocol uses SDA and SCL?\nA) UART  B) SPI  C) I2C  D) CAN\n\nCorrect answer: C) I2C\n\nQ2. What does RADAR stand for?\nA) Radio Detection and Ranging  B) Radio Data Routing  C) Range Data Radio  D) Radar Detection Receiver\n\nCorrect answer: A\n\nQ3. True CAN communication requires:\nA) UART only  B) CAN-capable controller and CAN transceiver  C) Wi-Fi only  D) GPIO only\n\nCorrect answer: B\n\nAsk 'Explain I2C', 'Explain radar' or 'Explain CAN bus' for details.";
  }
  if(q.indexOf("workflow")>=0 || q.indexOf("working principle")>=0 || q.indexOf("how does this project work")>=0)
    return "PROJECT WORKFLOW\n1. ESP32-S3 starts the offline Wi-Fi dashboard and ESP-NOW coordinator.\n2. Sensor node triggers the ultrasonic module and measures echo time.\n3. Firmware validates the distance and applies the configured 30 cm threshold with consecutive-reading filtering.\n4. Sensor node controls local red/green LEDs, buzzer and continuous-rotation servo.\n5. Sensor node sends distance, detection and health data over ESP-NOW.\n6. ESP32-S3 updates the dashboard, event counters and diagnostics.\n7. User questions are answered by S3 live-status rules or this offline knowledge database.\n8. Operator verifies alerts independently and acknowledges them.\nThis is a proximity-monitoring prototype, not a target-identification or true radar system.";
  if(q.indexOf("block diagram")>=0 || q.indexOf("block diagram explanation")>=0)
    return "PROJECT BLOCK DIAGRAM EXPLANATION\n1. SENSING: the ultrasonic module measures echo travel time.\n2. SENSOR PROCESSING: the sensor ESP32 validates range, applies the 30 cm threshold and filters repeated readings.\n3. LOCAL OUTPUTS: the sensor node controls red/green LEDs, active buzzer and continuous-rotation servo.\n4. WIRELESS LINK: ESP-NOW carries telemetry from the sensor node to the S3.\n5. MAIN CONTROLLER: ESP32-S3 receives data, updates event counters and serves the web dashboard.\n6. KNOWLEDGE ENGINE: ESP32 DevKit V1 answers general technical questions from its offline knowledge base.\n7. OPERATOR: reviews dashboard information and independently verifies alerts.\nData path: Ultrasonic sensor -> Sensor ESP32 -> ESP-NOW -> ESP32-S3 -> Web dashboard. Knowledge path: Browser question -> ESP32-S3 -> ESP-NOW -> DevKit knowledge engine -> ESP32-S3 -> Browser response.";
  if(q.indexOf("three esp32")>=0 || q.indexOf("role of each")>=0 || q.indexOf("board roles")>=0)
    return "THREE ESP32 NODE ROLES\nESP32-S3 N16R8: main controller, local Wi-Fi access point, web server, live telemetry display, event history and local status responses.\nESP32 DevKit V1: offline rule-based technical knowledge engine. It receives questions from the S3 and returns segmented answers.\nESP32 sensor node: reads the ultrasonic sensor, validates distance, applies the detection filter and controls the LED, buzzer and servo.\nThe nodes exchange messages using ESP-NOW on channel 1. Each board has a separate responsibility to keep the design modular.";
  if(q.indexOf("false detection")>=0 || q.indexOf("false alert")>=0 || q.indexOf("unstable reading")>=0)
    return "FALSE OR UNSTABLE READING CHECKLIST\n1. Confirm the sensor is firmly mounted and aimed at a suitable reflecting surface.\n2. Check TRIG and ECHO wiring and sensor supply voltage.\n3. Ensure the ECHO signal is limited to 3.3 V at the ESP32 GPIO.\n4. Keep a common ground between the sensor and controller.\n5. Avoid placing the sensor close to vibrating surfaces or other ultrasonic sources.\n6. Review the valid measurement range and consecutive-reading filter.\n7. Treat no echo as invalid data, not as a distance estimate.\nThe sensor cannot classify objects or confirm an intrusion.";
  if(q.indexOf("improvement")>=0 || q.indexOf("upgrade")>=0 || q.indexOf("future scope")>=0)
    return "SAFE PROJECT IMPROVEMENT IDEAS\n- Add a second independent sensing modality and compare its status with ultrasonic readings.\n- Add authenticated ESP-NOW peers and validate sender MAC addresses.\n- Add timestamped non-volatile event logging with clear privacy and retention rules.\n- Add sensor self-test, watchdog recovery and communication-loss indicators.\n- Add configurable thresholds and a calibration page with access control.\n- Add a supervised test mode and an operator checklist.\n- Improve the knowledge base with structured topics, examples and training quizzes.\nAny new sensor requires suitable electrical interfacing, calibration and validation before use.";
  if(q.indexOf("features")>=0 || q.indexOf("capabilities")>=0)
    return "PROJECT FEATURES\n- Three ESP32 nodes with dedicated controller, knowledge and sensor roles.\n- Offline Wi-Fi dashboard hosted by ESP32-S3.\n- ESP-NOW local telemetry and knowledge messaging.\n- Ultrasonic distance measurement with invalid-echo handling.\n- Configurable 30 cm proximity alert and consecutive-reading filter.\n- Red/green LEDs, active buzzer and servo alert output.\n- Live status, event history, counters and diagnostics.\n- Offline technical knowledge assistant and training prompts.\n- Operator acknowledgement and modular expansion.\nThe system does not identify an object or determine hostile intent.";
  if(q.indexOf("limitation")>=0 || q.indexOf("accuracy")>=0 || q.indexOf("identify")>=0)
    return "SYSTEM LIMITATIONS\nThe ultrasonic module measures distance from reflected sound. It does not identify a person, classify an object, determine hostile intent or measure target direction. A single fixed sensor is not a true radar. Readings can be affected by target angle, surface, size, environment and sensor placement. Treat alerts as prompts for independent verification, not as confirmed threats.";
  if(q.indexOf("esp-now")>=0 || q.indexOf("communication")>=0 || q.indexOf("wireless link")>=0)
    return "ESP-NOW COMMUNICATION IN THIS PROJECT\nESP-NOW is a connectionless, low-latency communication feature supported by Espressif devices. The sensor node sends a compact telemetry packet to the ESP32-S3. The S3 sends user questions to this knowledge-engine ESP32 and receives segmented answer packets. Both links are configured for Wi-Fi channel 1. This project does not require internet or a Wi-Fi router. Reliable operation depends on matching channel, MAC addresses, packet structure and adequate power.";
  if(q.indexOf("ultrasonic")>=0 || q.indexOf("distance sensor")>=0 || q.indexOf("echo")>=0)
    return "ULTRASONIC MEASUREMENT\nThe controller sends a short TRIG pulse. The module emits ultrasonic sound and raises ECHO for the return travel time. Firmware estimates distance using speed of sound and divides the round-trip path by two. Valid range in this firmware is 2 to 400 cm. No echo or an out-of-range value must be treated as invalid, never replaced with a random distance. Detection is filtered across consecutive readings. Surface angle and material can affect the echo.";
  if(q.indexOf("buzzer")>=0 || q.indexOf("led")>=0 || q.indexOf("servo")>=0 || q.indexOf("actuator")>=0)
    return "LOCAL ALERT OUTPUTS\nWhen the filtered sensor state changes to detected, the sensor node activates the red LED and active buzzer and commands the continuous-rotation servo. When the area is clear, the green LED is on, the buzzer is off and the servo receives its stop pulse. A continuous-rotation servo controls speed/direction rather than an exact angular position. Use a regulated supply suitable for the servo and connect grounds together. Confirm buzzer module polarity and calibrate the servo stop pulse.";
  if(q.indexOf("project status")>=0 || q.indexOf("three esp32")>=0 || q.indexOf("architecture")>=0)
    return "SYSTEM ARCHITECTURE\nESP32-S3 N16R8: hosts the DEFENCE_AI access point, web dashboard, event counters and live-status assistant.\nESP32 DevKit V1: stores the offline rule-based technical knowledge base and answers questions.\nESP32 sensor node: reads ultrasonic distance and controls LEDs, buzzer and servo.\nESP-NOW channel 1 links the nodes. The dashboard is available at 192.168.4.1 after connecting to DEFENCE_AI. No cloud service is required.";
  if(q.indexOf("radar")>=0)
    return "RADAR SYSTEM\nRADAR means Radio Detection and Ranging. It transmits radio-frequency energy and processes reflected signals to estimate range and, in suitable systems, direction and motion. Applications include airspace monitoring, weather observation, navigation and maritime surveillance. Your ultrasonic prototype is a proximity demonstration, not an RF radar.";
  if(q.indexOf("sonar")>=0)
    return "SONAR SYSTEM\nSONAR means Sound Navigation and Ranging. It uses sound in water. Active sonar transmits a signal and listens for echoes; passive sonar listens without transmitting. Applications include underwater navigation, depth measurement and marine research.";
  if(q.indexOf("drdo")>=0)
    return "DRDO\nThe Defence Research and Development Organisation is India's defence R&D organisation. Its broad work includes defence electronics, sensors, aerospace systems, materials, communication and autonomous technologies. Embedded engineering relevance includes firmware, control electronics, testing and system integration.";
  if(q.indexOf("isro")>=0)
    return "ISRO\nThe Indian Space Research Organisation develops India's space programme. Major areas include launch vehicles, satellites, navigation, communication, Earth observation and space science. Embedded engineering relevance includes telemetry, sensors, real-time software and reliable electronics.";
  if(q.indexOf("bel")>=0)
    return "BEL\nBharat Electronics Limited is an Indian defence electronics company. Its broad areas include radar, communication equipment, electronic systems, naval electronics and electro-optics. Engineering roles can involve embedded firmware, digital electronics, testing and system integration.";
  if(q.indexOf("hal")>=0)
    return "HAL\nHindustan Aeronautics Limited is an Indian aerospace and defence company. Its activities include aircraft and helicopter manufacturing, maintenance, aerospace structures and avionics-related systems. Embedded engineering topics include real-time control, sensors, avionics and system reliability.";
  if(q.indexOf("brahmos")>=0)
    return "BRAHMOS\nBrahMos is a supersonic cruise missile programme developed through an India-Russia joint venture. A high-level study can cover aerospace engineering, propulsion concepts, guidance concepts, control electronics and system integration.";
  if(q.indexOf("agni")>=0)
    return "AGNI SERIES\nThe Agni series is a family of Indian strategic ballistic missile systems. High-level study areas include aerospace engineering, navigation concepts, control systems, reliability and safety engineering.";
  if(q.indexOf("akash")>=0)
    return "AKASH\nAkash is an Indian surface-to-air missile system associated with air-defence applications. Related high-level engineering topics include radar, tracking concepts, command systems and system integration.";
  if(q.indexOf("tejas")>=0)
    return "TEJAS\nTejas is an Indian light combat aircraft developed by HAL. Relevant engineering topics include avionics, flight-control concepts, embedded computing, sensors, communication and system reliability.";
  if(q.indexOf("uav")>=0 || q.indexOf("drone")>=0)
    return "UAV\nAn unmanned aerial vehicle operates without an onboard pilot. Typical system blocks include flight controller, navigation sensors, communication link, power management and payload sensors. Applications include inspection, mapping, research and authorised observation.";
  if(q.indexOf("electronic warfare")>=0)
    return "ELECTRONIC WARFARE\nElectronic warfare concerns the use and protection of the electromagnetic spectrum. Broad categories are electronic support, electronic protection and electronic attack. Related engineering areas include RF systems, antennas, signal processing and electromagnetic compatibility.";
  if(q.indexOf("embedded")>=0 || q.indexOf("microcontroller")>=0)
    return "EMBEDDED SYSTEMS\nAn embedded system is a computer designed for a dedicated function. Main elements include a microcontroller or processor, firmware, sensors, communication interfaces, power supply and input/output devices. Applications include automotive, industrial, medical and defence electronics.";
  if(q.indexOf("can")>=0)
    return "CAN BUS\nController Area Network is a message-based serial bus used in distributed control systems. Features include multi-node communication, arbitration and error detection. True CAN requires BOTH a CAN-capable controller and a CAN transceiver.";
  if(q.indexOf("uart")>=0)
    return "UART\nUniversal Asynchronous Receiver/Transmitter provides asynchronous serial communication, commonly using TX and RX. Configuration includes baud rate, data bits, parity and stop bits.";
  if(q.indexOf("spi")>=0)
    return "SPI\nSerial Peripheral Interface is a synchronous serial bus. Common signals are MOSI, MISO, SCLK and chip select. It is used with displays, memory and sensors.";
  if(q.indexOf("i2c")>=0)
    return "I2C\nInter-Integrated Circuit is a two-wire synchronous bus using SDA and SCL. Devices use addresses; pull-up resistors are normally required.";
  if(q.indexOf("stm32")>=0)
    return "STM32\nSTM32 is a family of 32-bit microcontrollers from STMicroelectronics. Common peripherals include GPIO, timers, ADC, UART, SPI and I2C. Some models support CAN or FDCAN.";
  if(q.indexOf("esp32")>=0)
    return "ESP32\nESP32 is a family of Espressif microcontrollers and SoCs. Depending on the model, features include Wi-Fi, Bluetooth/BLE, GPIO, ADC, timers, UART, SPI and I2C. ESP-NOW supports connectionless local communication between compatible Espressif devices.";
  if(q.indexOf("ultrasonic")>=0 || q.indexOf("distance sensor")>=0)
    return "ULTRASONIC SENSOR\nAn ultrasonic sensor sends a sound pulse and measures the echo travel time. Distance is estimated from time of flight. No echo must be treated as an invalid measurement, not a fabricated distance. It cannot identify an object or determine hostile intent.";
  if(q.indexOf("project")>=0 || q.indexOf("surveillance")>=0 || q.indexOf("intrusion")>=0)
    return "PROJECT OVERVIEW\nThe ESP32-S3 hosts the dashboard and coordinates data. A second ESP32 provides the offline knowledge database. A third ESP32 reads the ultrasonic sensor and controls local indicators. ESP-NOW transports telemetry. This is an educational perimeter-monitoring prototype, not a certified defence or threat-identification system.";
  return "QUERY NOT MATCHED IN OFFLINE KNOWLEDGE BASE\nTry a focused question or choose: project block diagram, workflow, role of each ESP32, project features, live status, ultrasonic measurement, false detection checks, ESP-NOW communication, LED/buzzer/servo operation, diagnostics, improvement ideas, system limitations, radar, sonar, DRDO, ISRO, BEL, HAL, UAV, electronic warfare, embedded systems, CAN, UART, SPI, I2C, STM32 or ESP32.\nThis assistant uses a curated offline knowledge database; it does not generate unrestricted answers like a cloud-based language model.";
}

void sendAnswer(String answer,uint16_t seq) {
  if(!peerReady) return;
  if(answer.length()>MAX_ANSWER) answer.remove(MAX_ANSWER);
  uint8_t total=(answer.length()+CHUNK-1)/CHUNK; if(!total) total=1;
  for(uint8_t i=0;i<total;i++) {
    Packet p={}; p.magic=MAGIC; p.type=TYPE_ANSWER; p.sequence=seq; p.index=i; p.total=total;
    int off=i*CHUNK, n=min((int)CHUNK,(int)answer.length()-off);
    if(n>0) memcpy(p.text,answer.c_str()+off,n);
    p.length=max(0,n);
    esp_err_t e=ESP_FAIL;
    for(int tries=0;tries<3;tries++) { e=esp_now_send(S3_MAC,(uint8_t*)&p,sizeof(p)); if(e==ESP_OK) break; delay(25); }
    if(e!=ESP_OK) { Serial.println("Answer send queue failed"); return; }
    delay(60);
  }
  Serial.println("Answer queued to S3");
}

void OnDataRecv(const esp_now_recv_info_t *info,const uint8_t *data,int len) {
  if(len!=(int)sizeof(Packet) || memcmp(info->src_addr,S3_MAC,6)!=0) return;
  Packet p; memcpy(&p,data,sizeof(p));
  if(p.magic!=MAGIC || p.type!=TYPE_QUESTION || p.length>=CHUNK) return;
  portENTER_CRITICAL(&qMux);
  memcpy(pendingQuestion,p.text,p.length); pendingQuestion[p.length]=0;
  pendingSequence=p.sequence; questionAvailable=true;
  portEXIT_CRITICAL(&qMux);
}

void heartbeatTask(void*);
void knowledgeTask(void*);
void setup() {
  Serial.begin(115200); delay(400);
  WiFi.mode(WIFI_STA); WiFi.disconnect();
  esp_wifi_set_channel(WIFI_CHANNEL,WIFI_SECOND_CHAN_NONE);
  Serial.println("\nOFFLINE DEFENCE KNOWLEDGE ENGINE - HEARTBEAT ENABLED");
  Serial.print("Knowledge ESP32 MAC: "); Serial.println(WiFi.macAddress());
  if(esp_now_init()!=ESP_OK) { Serial.println("ESP-NOW INIT FAILED"); return; }
  esp_now_register_recv_cb(OnDataRecv);
  esp_now_peer_info_t peer={}; memcpy(peer.peer_addr,S3_MAC,6);
  peer.channel=WIFI_CHANNEL; peer.encrypt=false; peer.ifidx=WIFI_IF_STA;
  peerReady=(esp_now_add_peer(&peer)==ESP_OK);
  Serial.println(peerReady?"S3 peer registered":"S3 peer registration failed");
  configureWatchdog(12);
  xTaskCreatePinnedToCore(heartbeatTask,"AIHeartbeat",3072,NULL,2,NULL,0);
  xTaskCreatePinnedToCore(knowledgeTask,"AIQueries",8192,NULL,2,NULL,1);
}

void sendHeartbeat() {
  if(!peerReady || millis()-lastHeartbeat<1000) return;
  lastHeartbeat=millis();
  Packet p={}; p.magic=MAGIC; p.type=TYPE_HEARTBEAT; p.sequence=++heartbeatSequence;
  p.total=1; p.length=2; memcpy(p.text,"HB",2);
  esp_now_send(S3_MAC,(uint8_t*)&p,sizeof(p));
}

void heartbeatTask(void*) {
  esp_task_wdt_add(NULL);
  for(;;) { sendHeartbeat(); esp_task_wdt_reset(); vTaskDelay(pdMS_TO_TICKS(200)); }
}
void knowledgeTask(void*) {
  esp_task_wdt_add(NULL);
  for(;;) {
  bool ready=false; char q[CHUNK]={0}; uint16_t seq=0;
  portENTER_CRITICAL(&qMux);
  if(questionAvailable) {
    memcpy(q,pendingQuestion,sizeof(q)); seq=pendingSequence;
    memset(pendingQuestion,0,sizeof(pendingQuestion)); questionAvailable=false; ready=true;
  }
  portEXIT_CRITICAL(&qMux);
  if(ready) {
    Serial.print("Question: "); Serial.println(q);
    String answer=answerFor(String(q));
    sendAnswer(answer,seq);
    memset(q,0,sizeof(q)); answer="";
  }
  esp_task_wdt_reset(); vTaskDelay(pdMS_TO_TICKS(10));
  }
}
void loop() { vTaskDelay(pdMS_TO_TICKS(1000)); }
