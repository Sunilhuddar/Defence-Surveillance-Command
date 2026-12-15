#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <ESP32Servo.h>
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
#define TYPE_SENSOR 3
#define CHUNK 200

uint8_t S3_MAC[6]={0xE0,0x72,0xA1,0xD4,0x6D,0x18};

#define TRIG_PIN 5
#define ECHO_PIN 18
#define BUZZER_PIN 19
#define RED_LED 21
#define GREEN_LED 22
#define SERVO_PIN 23

#define DETECT_CM 30.0
#define SERVO_STOP_US 1500
#define SERVO_ROTATE_US 2000

#pragma pack(push,1)
struct Packet {
  uint16_t magic; uint8_t type; uint16_t sequence;
  uint8_t index; uint8_t total; uint16_t length; char text[CHUNK];
};
#pragma pack(pop)

Servo radarServo;
bool peerReady=false, detected=false, redState=false;
float distanceCm=-1;
uint16_t seqNo=0;
unsigned long lastMeasure=0,lastSend=0,lastBlink=0;
uint8_t nearSamples=0,clearSamples=0;
uint32_t invalidEchoCount=0, validEchoCount=0;
volatile uint8_t sensorFault=0; // 0 OK, 1 consecutive missing echoes, 2 ECHO stuck high
uint8_t invalidStreak=0;
portMUX_TYPE telemetryMux=portMUX_INITIALIZER_UNLOCKED;
float samples[3]={-1,-1,-1}; uint8_t samplePos=0;

float readDistance() {
  digitalWrite(TRIG_PIN,LOW); delayMicroseconds(3);
  digitalWrite(TRIG_PIN,HIGH); delayMicroseconds(10); digitalWrite(TRIG_PIN,LOW);
  if(digitalRead(ECHO_PIN)==HIGH) { sensorFault=2; return -1; }
  unsigned long us=pulseIn(ECHO_PIN,HIGH,25000);
  if(!us) return -1;
  float cm=us*0.0343f/2.0f;
  if(cm<2 || cm>400) return -1;
  return cm;
}

void outputs() {
  if(detected) {
    if(millis()-lastBlink>=250) { lastBlink=millis(); redState=!redState; digitalWrite(RED_LED,redState); }
    digitalWrite(GREEN_LED,LOW);
    digitalWrite(BUZZER_PIN,HIGH);
    radarServo.writeMicroseconds(SERVO_ROTATE_US);
  } else {
    redState=false; digitalWrite(RED_LED,LOW);
    digitalWrite(GREEN_LED,HIGH);
    digitalWrite(BUZZER_PIN,LOW);
    radarServo.writeMicroseconds(SERVO_STOP_US);
  }
}

float median3(float a,float b,float c) {
  if(a>b){float t=a;a=b;b=t;} if(b>c){float t=b;b=c;c=t;} if(a>b){float t=a;a=b;b=t;} return b;
}

void sendTelemetry() {
  if(!peerReady) return;
  Packet p={}; p.magic=MAGIC; p.type=TYPE_SENSOR; p.sequence=++seqNo; p.total=1;
  float d; bool hit; uint8_t fault; uint32_t errors;
  portENTER_CRITICAL(&telemetryMux); d=distanceCm; hit=detected; fault=sensorFault; errors=invalidEchoCount; portEXIT_CRITICAL(&telemetryMux);
  snprintf(p.text,sizeof(p.text),"D=%.1f;S=%d;H=%d;V=%d;E=%lu;F=%u",d,hit?1:0,fault==0?1:0,d>0?1:0,(unsigned long)errors,(unsigned)fault);
  p.length=strlen(p.text);
  esp_err_t e=esp_now_send(S3_MAC,(uint8_t*)&p,sizeof(p));
  if(e!=ESP_OK) { Serial.print("ESP-NOW send error: "); Serial.println(e); }
}

void sensorTask(void*);
void telemetryTask(void*);
void setup() {
  Serial.begin(115200); delay(400);
  pinMode(TRIG_PIN,OUTPUT); pinMode(ECHO_PIN,INPUT);
  pinMode(BUZZER_PIN,OUTPUT); pinMode(RED_LED,OUTPUT); pinMode(GREEN_LED,OUTPUT);
  digitalWrite(TRIG_PIN,LOW); digitalWrite(BUZZER_PIN,LOW);
  digitalWrite(RED_LED,LOW); digitalWrite(GREEN_LED,HIGH);
  radarServo.setPeriodHertz(50);
  radarServo.attach(SERVO_PIN,500,2500);
  radarServo.writeMicroseconds(SERVO_STOP_US);

  WiFi.mode(WIFI_STA); WiFi.disconnect();
  esp_wifi_set_channel(WIFI_CHANNEL,WIFI_SECOND_CHAN_NONE);
  Serial.println("\nULTRASONIC SURVEILLANCE NODE - ADVANCED FIRMWARE");
  Serial.print("Sensor node MAC: "); Serial.println(WiFi.macAddress());
  if(esp_now_init()!=ESP_OK) { Serial.println("ESP-NOW INIT FAILED"); return; }
  esp_now_peer_info_t peer={}; memcpy(peer.peer_addr,S3_MAC,6);
  peer.channel=WIFI_CHANNEL; peer.encrypt=false; peer.ifidx=WIFI_IF_STA;
  peerReady=(esp_now_add_peer(&peer)==ESP_OK);
  Serial.println(peerReady?"S3 peer registered":"S3 peer registration failed");
  configureWatchdog(8);
  xTaskCreatePinnedToCore(sensorTask,"SensorControl",4096,NULL,3,NULL,1);
  xTaskCreatePinnedToCore(telemetryTask,"Telemetry",4096,NULL,2,NULL,0);
}

// Two independent FreeRTOS tasks: sensor/control and radio telemetry.
void sensorTask(void*) {
  esp_task_wdt_add(NULL);
  for(;;) {
    float raw=readDistance();
    if(raw>0) {
      invalidStreak=0; sensorFault=0;
      samples[samplePos]=raw; samplePos=(samplePos+1)%3; validEchoCount++;
    } else {
      invalidEchoCount++; if(invalidStreak<255) invalidStreak++;
      // No echo can also mean an empty/out-of-range scene: report unknown, not a proven hardware failure.
      if(sensorFault!=2 && invalidStreak>=20) sensorFault=1;
      samples[0]=samples[1]=samples[2]=-1; // Never reuse stale valid readings.
    }
    float filtered=(raw>0 && samples[0]>0 && samples[1]>0 && samples[2]>0)
      ? median3(samples[0],samples[1],samples[2]):raw;
    if(filtered>0 && filtered<=DETECT_CM && sensorFault==0) {
      if(nearSamples<3) nearSamples++; clearSamples=0;
      if(nearSamples>=2) detected=true;
    } else {
      nearSamples=0; if(clearSamples<3) clearSamples++;
      if(clearSamples>=2) detected=false;
    }
    portENTER_CRITICAL(&telemetryMux); distanceCm=filtered; portEXIT_CRITICAL(&telemetryMux);
    outputs();
    if(sensorFault) Serial.printf("SENSOR SELF-TEST: RANGE UNAVAILABLE, code=%u, streak=%u\n",sensorFault,invalidStreak);
    esp_task_wdt_reset(); vTaskDelay(pdMS_TO_TICKS(100));
  }
}
void telemetryTask(void*) {
  esp_task_wdt_add(NULL);
  for(;;) { sendTelemetry(); esp_task_wdt_reset(); vTaskDelay(pdMS_TO_TICKS(300)); }
}
void loop() { vTaskDelay(pdMS_TO_TICKS(1000)); }
