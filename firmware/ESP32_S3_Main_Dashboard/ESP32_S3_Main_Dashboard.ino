#include <WiFi.h>
#include <WebServer.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <esp_task_wdt.h>
#include "LocalTFT.h"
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
#define TYPE_SENSOR 3
#define TYPE_HEARTBEAT 4
#define CHUNK 200
#define MAX_CHUNKS 12
#define MAX_ANSWER (CHUNK * MAX_CHUNKS)

const char *AP_SSID = "DEFENCE_AI";
const char *AP_PASS = "ChangeMe123";

uint8_t KNOWLEDGE_MAC[6] = {0x28,0x05,0xA5,0x33,0x05,0x50};
WebServer server(80);

#pragma pack(push,1)
struct Packet {
  uint16_t magic;
  uint8_t type;
  uint16_t sequence;
  uint8_t index;
  uint8_t total;
  uint16_t length;
  char text[CHUNK];
};
#pragma pack(pop)

portMUX_TYPE rxMux = portMUX_INITIALIZER_UNLOCKED;
portMUX_TYPE sensorMux = portMUX_INITIALIZER_UNLOCKED;

char answerBuffer[MAX_ANSWER + 1] = {0};
uint16_t chunkLengths[MAX_CHUNKS] = {0};
volatile uint16_t currentSequence = 0;
volatile uint16_t receivedMask = 0;
volatile uint8_t receivedTotal = 0;
volatile bool answerReady = false;

float distanceCm = -1;
bool objectDetected = false;
bool sensorOnline = false;
uint8_t sensorFaultCode=0;
volatile bool sensorLinkStale=true;
volatile bool knowledgeLinkStale=true;
bool previousDetected = false;
unsigned long lastSensorMs = 0;
unsigned long detectionCount = 0;
unsigned long clearCount = 0;

char eventLog[12][110];
uint8_t eventHead = 0;
uint8_t eventCount = 0;

bool knowledgePeerReady = false;
volatile unsigned long lastKnowledgeMs = 0;
uint16_t lastSensorSequence = 0; bool haveSensorSequence = false;
unsigned long duplicateSensorPackets = 0;
bool alertAcknowledged = false;
unsigned long lastAlertMs = 0;

const char PAGE[] PROGMEM = R"HTML(
<!doctype html><html><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Defence Surveillance Command</title>
<style>
*{box-sizing:border-box}body{margin:0;background:#08100b;color:#e7eee8;font-family:Arial,sans-serif}
header{padding:17px;background:linear-gradient(100deg,#14251a,#293b2b);border-bottom:2px solid #b99a46;display:flex;align-items:center;gap:14px}
.flag{width:38px;height:25px;display:flex;flex-direction:column}.flag i{flex:1}.s{background:#ff9933}.w{background:#fff;position:relative}.g{background:#138808}
.chakra{position:absolute;width:11px;height:11px;border:2px solid #174a9c;border-radius:50%;left:50%;top:50%;transform:translate(-50%,-50%)}
h1{font-size:17px;color:#e2c36e;margin:0;letter-spacing:1px}header small{color:#aebcaf;font-size:10px;letter-spacing:1px}
main{max-width:1200px;margin:auto;padding:14px}.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(280px,1fr));gap:14px}
.card{background:linear-gradient(145deg,#17251b,#101912);border:1px solid #344b38;border-radius:9px;padding:15px;margin-bottom:14px}
h2{font-size:13px;color:#dfbd62;letter-spacing:1px;margin:0 0 12px}
.status{padding:12px;border-radius:5px;text-align:center;font-weight:bold;font-size:12px;letter-spacing:.7px}
.safe{background:#10271a;color:#69e895;border:1px solid #286c41}.warn{background:#301616;color:#ff7777;border:1px solid #a43b3b}.muted{background:#282315;color:#e3c16c;border:1px solid #806c37}
.big{font-size:32px;font-weight:bold;margin:12px 0}.small{font-size:11px;color:#9eafa1;line-height:1.6}
canvas{width:100%;height:auto;background:#050a07;border:1px solid #29402e;border-radius:5px}
button{background:#c4a34f;color:#111;border:1px solid #9b803c;padding:10px 13px;border-radius:4px;font-weight:bold;font-size:11px;margin:3px;cursor:pointer}
button.alt{background:#1b2d20;color:#dce8dd;border-color:#4c694f}
button:disabled{opacity:.5}.nav{display:flex;gap:7px;flex-wrap:wrap;margin:12px 0}.nav button{min-width:125px}.page{display:none}.page.active{display:block}.flow{display:grid;grid-template-columns:1fr;gap:8px}.step{border:1px solid #526b50;background:#101c13;padding:12px;border-radius:6px;text-align:center}.step b{color:#e2c36e}.arrow{text-align:center;color:#d3b35f;font-size:20px;line-height:1}.featureGrid{display:grid;grid-template-columns:repeat(auto-fit,minmax(210px,1fr));gap:10px}.feature{background:#101c13;border:1px solid #344b38;border-radius:7px;padding:12px}.feature b{color:#e2c36e;font-size:12px}.feature p{font-size:11px;color:#aebcaf;line-height:1.5;margin:7px 0 0}.blockGrid{display:grid;grid-template-columns:repeat(auto-fit,minmax(190px,1fr));gap:9px;align-items:stretch}.block{border:1px solid #58705a;background:#0d1911;border-radius:7px;padding:13px;text-align:center;min-height:112px}.block b{color:#e2c36e;font-size:12px}.block span{display:block;color:#aebcaf;font-size:11px;line-height:1.5;margin-top:7px}.blockArrow{display:flex;align-items:center;justify-content:center;color:#e2c36e;font-size:22px}.explainGrid{display:grid;grid-template-columns:repeat(auto-fit,minmax(230px,1fr));gap:9px}.explain{background:#101c13;border-left:3px solid #b99a46;padding:11px;border-radius:4px}.explain b{font-size:11px;color:#e2c36e}.explain p{font-size:11px;color:#b7c5b9;line-height:1.55;margin:6px 0 0}textarea{width:100%;min-height:82px;padding:12px;background:#0a140d;color:white;border:1px solid #536b57;border-radius:5px;margin-top:8px;font:13px Arial}input{width:100%;padding:12px;background:#0a140d;color:white;border:1px solid #536b57;border-radius:5px;margin-top:8px}
#answer,#aiAnswer{white-space:pre-wrap;line-height:1.6;background:#0a140d;border:1px solid #344b38;padding:13px;border-radius:5px;min-height:75px;font-size:13px}
#alertBox{display:none;border-left:4px solid #f33;background:#301616;padding:12px;margin-top:10px;border-radius:4px}
ul{padding-left:18px}.event{padding:7px 0;border-bottom:1px solid #26392a;font-size:11px;color:#cbd8cd}
footer{text-align:center;color:#788b7b;font-size:10px;padding:18px}
.archGrid{display:flex;align-items:stretch;justify-content:center;gap:10px;flex-wrap:wrap}.archNode{flex:1;min-width:175px;border:2px solid #3bcf64;background:linear-gradient(135deg,#07180d,#13251a);border-radius:10px;padding:20px 12px;text-align:center}.archNode b,.archNode strong,.archNode span{display:block;margin:7px 0}.archNode b{color:#70ee93;font-size:12px}.archNode strong{font-size:17px;color:white}.archNode span{font-size:11px;color:#a9bfb0}.mainNode{border-color:#e9b83d}.mainNode b{color:#f5d16c}.archLink{align-self:center;text-align:center;color:#5ee885;font-weight:bold;font-size:12px}.workflowRow{display:flex;align-items:center;justify-content:center;gap:7px;flex-wrap:wrap;padding:18px 0}.wfBox{border:1px solid #4bdc77;background:#11261a;padding:13px 10px;border-radius:6px;text-align:center;font-weight:bold;font-size:11px;min-width:100px}.wfBox.accent{border-color:#e6b84d;color:#f4d272}.wfArrow{color:#6df28e;font-size:22px}.branchGrid{display:grid;grid-template-columns:repeat(auto-fit,minmax(190px,1fr));gap:10px}.branch{padding:15px;border:1px solid #b99642;border-radius:8px;background:#252011}.branch b,.branch span{display:block;margin:6px 0}.branch span{font-size:11px;color:#bec9bf}.clearBranch{border-color:#39b66d;background:#0d2318}.alertBranch{border-color:#ed5555;background:#2a1515}.voicePanel{margin:12px 0;padding:14px;border:1px solid #507b59;border-radius:7px;background:#0b1a10}.voicePanel label{font-size:12px;display:inline-block;margin:8px}.voicePanel input[type=checkbox]{width:auto;margin:0 6px 0 0}.voicePanel select{background:#102018;color:white;padding:8px;border:1px solid #56765d}.voiceState{font-size:11px;color:#c1d6c5}
</style></head><body>
<header><div class="flag"><i class="s"></i><i class="w"><b class="chakra"></b></i><i class="g"></i></div>
<div><h1>DEFENCE SURVEILLANCE COMMAND</h1><small>OFFLINE MONITORING & KNOWLEDGE SYSTEM</small></div></header>
<main>
<div class="nav">
<button onclick="showPage('monitor')">COMMAND DASHBOARD</button>
<button class="alt" onclick="showPage('workflow')">SYSTEM WORKFLOW</button>

<button class="alt" onclick="showPage('ai')">AI KNOWLEDGE CENTRE</button>
</div>
<section id="monitorPage" class="page active"><div class="card"><h2>VOICE ANNOUNCEMENTS</h2><button type="button" onclick="enableVoice()">ENABLE VOICE AUDIO</button><button type="button" class="alt" onclick="showPage('ai')">VOICE SETTINGS</button><p class="small">Browser audio announces proximity, clear and sensor offline transitions after activation.</p></div>
<div class="card"><h2>OPERATIONAL STATUS</h2><div id="overall" class="status muted">INITIALISING</div>
<p class="small">KNOWLEDGE ENGINE: <span id="knowledge">CHECKING</span> &nbsp;|&nbsp; SENSOR NODE: <span id="sensor">CHECKING</span></p></div>
<div class="grid">
<div class="card"><h2>PERIMETER SURVEILLANCE RADAR</h2><canvas id="radar" width="700" height="390"></canvas>
<p class="small">Range display is based on ultrasonic distance. A single fixed sensor does not measure target bearing.</p></div>
<div class="card"><h2>LIVE DETECTION MONITOR</h2><div id="detect" class="status muted">WAITING FOR DATA</div>
<div id="distance" class="big">NO TARGET</div><p class="small">Detection threshold: 30 cm</p>
<div id="alertBox"><b>PERIMETER PROXIMITY ALERT</b><p id="alertText" class="small"></p>
<p class="small">Recommendation: verify using an independent observation method, maintain a safe distance and follow authorised site procedures. Ultrasonic range does not identify an object or establish hostile intent.</p>
<button onclick="ackAlert()">ACKNOWLEDGE ALERT</button></div>
</div></div>
<div class="grid">
<div class="card"><h2>EVENT & DETECTION HISTORY</h2><p class="small">Detections: <b id="dc">0</b> | Clear events: <b id="cc">0</b></p><div id="events"><p class="small">No events recorded.</p></div></div>
<div class="card"><h2>SYSTEM DIAGNOSTICS</h2><div id="diag" class="small">Waiting for telemetry...</div>
<p class="small">ESP-NOW link: local wireless | Dashboard: 192.168.4.1</p></div></div>
<div class="card"><h2>OFFLINE DEFENCE KNOWLEDGE ASSISTANT</h2>
<p class="small">Offline technical assistant for live project status, system architecture, sensor operation, ESP-NOW communication, diagnostics and defence/embedded learning. Answers come from a curated local knowledge base.</p>
<div>
<button class="alt" onclick="ask('Explain radar')">RADAR</button><button class="alt" onclick="ask('Explain sonar')">SONAR</button>
<button class="alt" onclick="ask('Explain DRDO')">DRDO</button><button class="alt" onclick="ask('Explain ISRO')">ISRO</button>
<button class="alt" onclick="ask('Explain BEL')">BEL</button><button class="alt" onclick="ask('Explain HAL')">HAL</button>
<button class="alt" onclick="ask('Explain UAV')">UAV</button><button class="alt" onclick="ask('Explain electronic warfare')">ELECTRONIC WARFARE</button>
<button class="alt" onclick="ask('Explain CAN bus')">CAN BUS</button><button class="alt" onclick="ask('Explain STM32')">STM32</button>
<button class="alt" onclick="ask('Explain ESP32')">ESP32</button><button class="alt" onclick="ask('MCQ')">TRAINING MCQ</button>
<button class="alt" onclick="ask('DIAGNOSTICS')">DIAGNOSTICS</button>
<button class="alt" onclick="ask('Explain project workflow')">PROJECT WORKFLOW</button>
<button class="alt" onclick="ask('List project features')">PROJECT FEATURES</button>
<button class="alt" onclick="ask('How does ESP-NOW work in this project?')">ESP-NOW LINK</button>
<button class="alt" onclick="ask('What are the system limitations?')">LIMITATIONS</button>
<button class="alt" onclick="ask('How does the ultrasonic sensor work?')">SENSOR PRINCIPLE</button>
</div>
<form id="form"><input id="q" maxlength="199" placeholder="Ask about project status, workflow, sensors, ESP32, defence technology..." required>
<button id="send">SUBMIT QUERY</button></form>
<h2 style="margin-top:17px">KNOWLEDGE ENGINE RESPONSE</h2><div id="answer">Select a topic or enter a question.</div></div>
<div class="card"><h2>SYSTEM CONFIGURATION</h2><p class="small">MAIN CONTROLLER: ESP32-S3 N16R8</p>
<p class="small">KNOWLEDGE ENGINE: ESP32 DEVKIT V1</p><p class="small">SURVEILLANCE NODE: ESP32 DEV MODULE</p>
<p class="small">COMMUNICATION: ESP-NOW | OPERATION: OFFLINE</p></div>
</section>
<section id="workflowPage" class="page">
<div class="card"><h2>SYSTEM ARCHITECTURE - THREE ESP32 NODES</h2>
<p class="small">Text-only controller blocks. All wireless board-to-board links use ESP-NOW.</p>
<div class="archGrid">
<div class="archNode"><b>SENSOR NODE - A</b><strong>ESP32 DEVKIT V1</strong><span>Ultrasonic | Servo | LEDs | Buzzer</span></div>
<div class="archLink">ESP-NOW<br>&#8596;</div>
<div class="archNode mainNode"><b>MAIN CONTROLLER</b><strong>ESP32-S3 N16R8</strong><span>Dashboard | Telemetry | Events | Voice UI</span><span>WIRED TFT: ILI9486 3.5-INCH LCD</span></div>
<div class="archLink">ESP-NOW<br>&#8596;</div>
<div class="archNode"><b>OFFLINE AI ENGINE</b><strong>ESP32 DEVKIT V1</strong><span>Technical Q&A | Knowledge Database</span></div>
</div><div class="workflowRow"><div class="wfBox accent">ESP32-S3 N16R8</div><div class="wfArrow">&#8595;</div><div class="wfBox">ILI9486 TFT LCD</div><div class="wfBox">LOCAL STATUS | RANGE | SENSOR | AI</div></div></div>
<div class="card"><h2>SYSTEM WORKFLOW - BLOCK DIAGRAM</h2>
<div class="workflowRow"><div class="wfBox">POWER ON</div><div class="wfArrow">&#8594;</div><div class="wfBox">SENSOR SCAN</div><div class="wfArrow">&#8594;</div><div class="wfBox">VALIDATE RANGE</div><div class="wfArrow">&#8594;</div><div class="wfBox">ESP-NOW</div><div class="wfArrow">&#8594;</div><div class="wfBox accent">ESP32-S3</div><div class="wfArrow">&#8594;</div><div class="wfBox">DASHBOARD + VOICE</div></div>
<div class="branchGrid"><div class="branch clearBranch"><b>SECTOR CLEAR</b><span>Green LED | Monitoring continues</span></div><div class="branch alertBranch"><b>PROXIMITY DETECTED</b><span>Red LED | Buzzer | Servo | Voice alert</span></div><div class="branch"><b>NO VALID ECHO / OFFLINE</b><span>Sensor fault or communication warning</span></div></div>
<p class="small">Detection threshold: 30 cm. A valid proximity measurement is not proof of hostile activity. The browser speaks alerts after voice is enabled by the operator.</p>
</div></section>
<section id="aiPage" class="page">
<div class="card"><h2>OFFLINE AI KNOWLEDGE CENTRE</h2>
<p class="small">A dedicated technical assistant page for project understanding, system status, embedded systems and defence-technology learning. Questions are processed locally by the ESP32-S3 rules or the ESP32 DevKit V1 knowledge database. No internet or cloud API is used.</p>
<div class="grid">
<div class="feature"><b>PROJECT ENGINEERING</b><p>Ask about the block diagram, workflow, three-node architecture, sensor logic, ESP-NOW packet flow and hardware connections.</p></div>
<div class="feature"><b>LIVE SYSTEM SUPPORT</b><p>Ask for current status, sensor health, detection count, diagnostics and safe troubleshooting steps.</p></div>
<div class="feature"><b>TECHNICAL LEARNING</b><p>Explore radar, sonar, UAV, DRDO, ISRO, BEL, HAL, embedded C, STM32, ESP32, CAN, UART, SPI and I2C.</p></div>
</div></div>
<div class="voicePanel"><h2>AI VOICE ALERT & ASSISTANT SETTINGS</h2>
<button type="button" onclick="enableVoice()">ENABLE VOICE AUDIO</button><button type="button" class="alt" onclick="testVoice()">TEST VOICE</button><button type="button" class="alt" onclick="stopVoice()">STOP SPEECH</button>
<label><input type="checkbox" id="voiceAlerts" checked>Automatic status alerts</label>
<label><input type="checkbox" id="voiceAnswers" checked>Speak AI answers</label>
<label>Language <select id="voiceLanguage"><option value="en-IN">English (India)</option><option value="en-US">English (US)</option><option value="hi-IN">Hindi (device voice required)</option></select></label>
<div class="voiceState" id="voiceState">Voice disabled. Select ENABLE VOICE AUDIO on your phone or laptop.</div>
</div>
<div class="card"><h2>ASK THE OFFLINE ASSISTANT</h2>
<p class="small">Select a topic or enter a focused technical question. The answer appears below.</p>
<div class="featureGrid">
<button class="alt" onclick="askAI('Explain the complete project block diagram')">BLOCK DIAGRAM</button>
<button class="alt" onclick="askAI('Explain the complete project workflow step by step')">SYSTEM WORKFLOW</button>
<button class="alt" onclick="askAI('Explain the role of each of the three ESP32 boards')">THREE ESP32 ROLES</button>
<button class="alt" onclick="askAI('Show current system status')">LIVE SYSTEM STATUS</button>
<button class="alt" onclick="askAI('Run system diagnostics and explain checks')">SYSTEM DIAGNOSTICS</button>
<button class="alt" onclick="askAI('Explain ultrasonic sensor measurement and invalid echo')">SENSOR PRINCIPLE</button>
<button class="alt" onclick="askAI('Explain ESP-NOW communication in this project')">ESP-NOW COMMUNICATION</button>
<button class="alt" onclick="askAI('Give me an embedded systems training MCQ')">TRAINING MCQ</button>
<button class="alt" onclick="askAI('Explain project limitations and improvement ideas')">LIMITATIONS & UPGRADES</button>
</div>
<form id="aiForm"><textarea id="aiQ" maxlength="199" placeholder="Example: Explain how sensor data reaches the dashboard..."></textarea><button id="aiSend">ASK ASSISTANT</button><button type="button" class="alt" onclick="document.getElementById('aiQ').value='';document.getElementById('aiAnswer').textContent='Enter a question or select a topic.'">CLEAR</button></form>
<h2 style="margin-top:17px">ASSISTANT RESPONSE</h2><div id="aiAnswer" class="answer">Enter a question or select a topic.</div>
<p class="small">Knowledge mode: offline curated responses. It does not independently identify objects, infer hostile intent or make operational decisions.</p>
</div>
<div class="card"><h2>HOW THE ASSISTANT PROCESSES A QUESTION</h2><div class="flow">
<div class="step"><b>1. USER QUERY</b><br><span class="small">Question entered on the local website</span></div><div class="arrow">&#8595;</div>
<div class="step"><b>2. ESP32-S3 QUERY HANDLER</b><br><span class="small">Checks live status and project-specific rules first</span></div><div class="arrow">&#8595;</div>
<div class="step"><b>3. OFFLINE KNOWLEDGE ENGINE</b><br><span class="small">Forwards general technical questions to the DevKit V1 over ESP-NOW</span></div><div class="arrow">&#8595;</div>
<div class="step"><b>4. RESPONSE TO DASHBOARD</b><br><span class="small">Answer is returned to the browser for operator or learner review</span></div>
</div></div>
</section>
</main><footer>EDUCATIONAL PROTOTYPE · NOT A CERTIFIED SECURITY OR THREAT-IDENTIFICATION SYSTEM</footer>
<script>
function showPage(name){document.querySelectorAll('.page').forEach(p=>p.classList.remove('active'));document.getElementById(name+'Page').classList.add('active');window.scrollTo({top:0,behavior:'smooth'});}
let voiceEnabled=false,previousAlertState=null,previousFault=-1,voiceQueue=[],speaking=false;
function speak(text,priority=false){if(!voiceEnabled||!('speechSynthesis' in window))return;if(priority){window.speechSynthesis.cancel();voiceQueue=[];speaking=false}voiceQueue.push(text);nextSpeech()}
function nextSpeech(){if(speaking||!voiceQueue.length)return;let t=voiceQueue.shift();let u=new SpeechSynthesisUtterance(t);u.lang=document.querySelector('#voiceLanguage').value;u.rate=.94;u.pitch=1;u.volume=1;speaking=true;u.onend=u.onerror=()=>{speaking=false;nextSpeech()};window.speechSynthesis.speak(u)}
function enableVoice(){if(!('speechSynthesis' in window)){document.querySelectorAll('.voiceState').forEach(e=>e.textContent='Speech synthesis is unavailable in this browser.');return}voiceEnabled=true;document.querySelectorAll('.voiceState').forEach(e=>e.textContent='Voice enabled on this browser. Keep the page open for spoken alerts.');speak('Defence surveillance command. Voice assistant enabled.',true)}
function testVoice(){if(!voiceEnabled){enableVoice();return}speak('Command systems check. Voice annunciator operational. Surveillance monitoring active.',true)}
function stopVoice(){voiceQueue=[];speaking=false;if('speechSynthesis' in window)window.speechSynthesis.cancel()}
function announceState(state,d){if(previousAlertState===null){previousAlertState=state;return}if(state===previousAlertState)return;previousAlertState=state;if(!document.getElementById('voiceAlerts').checked)return;
if(state==='detected')speak('Command advisory. Perimeter sector proximity contact registered. Range '+d.toFixed(1)+' centimetres. Identification unconfirmed. Operator verification required. Maintain observation and follow authorised procedures.',true);
else if(state==='offline')speak('Command warning. Surveillance telemetry link lost. Sensor node status unavailable. Initiate communications diagnostic.',true);
else if(state==='clear')speak('Command update. Proximity contact cleared. Sector monitoring remains active.',true)}
const c=document.getElementById('radar'),x=c.getContext('2d');let sweep=0,dist=-1,hit=false,pulse=0;
function radar(){let w=c.width,h=c.height,cx=w/2,cy=h-30,R=Math.min(w/2-35,h-60);x.clearRect(0,0,w,h);x.fillStyle='#050a07';x.fillRect(0,0,w,h);
for(let i=1;i<=4;i++){let r=R*i/4;x.beginPath();x.arc(cx,cy,r,Math.PI,2*Math.PI);x.strokeStyle='#31563a';x.stroke();x.fillStyle='#8cae91';x.font='12px Arial';x.fillText(i*50+' cm',cx-r+5,cy-8)}
for(let a=0;a<=180;a+=30){let z=Math.PI*a/180;x.beginPath();x.moveTo(cx,cy);x.lineTo(cx+R*Math.cos(z),cy-R*Math.sin(z));x.strokeStyle='#294631';x.stroke();x.fillStyle='#9ab99d';x.fillText(a+'°',cx+(R-18)*Math.cos(z),cy-(R-18)*Math.sin(z)-5)}
for(let i=0;i<25;i++){let a=(sweep-i*1.5)*Math.PI/180;if(a<0)continue;x.beginPath();x.moveTo(cx,cy);x.lineTo(cx+R*Math.cos(a),cy-R*Math.sin(a));x.strokeStyle='rgba(0,255,90,'+(0.18*(1-i/25))+')';x.stroke()}
let a=sweep*Math.PI/180;x.beginPath();x.moveTo(cx,cy);x.lineTo(cx+R*Math.cos(a),cy-R*Math.sin(a));x.strokeStyle='#00ff65';x.lineWidth=3;x.stroke();x.lineWidth=1;
if(hit&&dist>0){let rr=Math.min(dist,200)/200*R,yy=cy-rr;pulse+=.12;x.beginPath();x.arc(cx,yy,12+Math.sin(pulse)*4,0,7);x.strokeStyle='#ff4545';x.stroke();x.beginPath();x.arc(cx,yy,7,0,7);x.fillStyle='#ff3030';x.fill();x.fillStyle='#ff7777';x.fillText(dist.toFixed(1)+' cm',cx+14,yy-10)}
sweep=(sweep+1.2)%181;requestAnimationFrame(radar)}radar();
async function refresh(){try{let s=await(await fetch('/status')).json();let online=s.online;hit=online&&s.detected;dist=hit?s.distance:-1;announceState(!online?'offline':hit?'detected':'clear',dist);
if(previousFault!==-1 && s.fault!==previousFault && online && document.getElementById('voiceAlerts').checked){
 if(s.fault===1)speak('Command caution. Ultrasonic range returns unavailable. Inspect sensor field of view and wiring.',true);
 if(s.fault===2)speak('Command warning. Ultrasonic echo signal abnormal. Sensor hardware inspection required.',true);
 if(s.fault===0 && previousFault>0)speak('Command update. Ultrasonic range measurement restored.',true);
}previousFault=s.fault;
document.getElementById('sensor').textContent=online?'ONLINE':'OFFLINE';document.getElementById('knowledge').textContent=s.knowledge?'ONLINE':'OFFLINE';
document.getElementById('distance').textContent=hit?dist.toFixed(1)+' cm':'NO TARGET';
let d=document.getElementById('detect'),o=document.getElementById('overall'),a=document.getElementById('alertBox');
if(online && s.fault>0){d.className='status muted';d.textContent='SENSOR SELF-TEST WARNING';o.className='status muted';o.textContent='RANGE DATA UNAVAILABLE';a.style.display='none'}
else if(!online){d.className='status muted';d.textContent='SENSOR DATA UNAVAILABLE';o.className='status muted';o.textContent='SURVEILLANCE NODE OFFLINE';a.style.display='none'}
else if(hit){d.className='status warn';d.textContent='PERIMETER PROXIMITY ALERT';o.className='status warn';o.textContent='PERIMETER SECURITY ALERT';a.style.display='block';document.getElementById('alertText').textContent='Measured distance: '+dist.toFixed(1)+' cm';}
else{d.className='status safe';d.textContent='SECTOR CLEAR';o.className='status safe';o.textContent='SURVEILLANCE ACTIVE - SECTOR CLEAR';a.style.display='none'}
document.getElementById('dc').textContent=s.detections;document.getElementById('cc').textContent=s.clears;
document.getElementById('diag').textContent='Sensor telemetry: '+(online?'CURRENT':'STALE / MISSING')+'\nMeasured range: '+(s.valid?'VALID':'NO VALID ECHO')+'\nAI knowledge engine: '+(s.knowledge?'ONLINE (heartbeat OK)':'OFFLINE / NO HEARTBEAT')+'\nSensor self-test: '+(['PASS','NO VALID ECHO','ECHO STUCK HIGH','NODE OFFLINE'][s.fault]||'UNKNOWN')+'\nLast sensor packet: '+s.age+' ms ago\nController uptime: '+s.uptime+' s\nDuplicate sensor packets ignored: '+s.duplicates;
document.getElementById('events').innerHTML=s.events.map(e=>'<div class="event">'+e+'</div>').join('')||'<p class="small">No events recorded.</p>';
}catch(e){document.getElementById('sensor').textContent='DASHBOARD LINK ERROR'}}
async function ackAlert(){await fetch('/ack',{method:'POST'});document.getElementById('answer').textContent='Alert acknowledgement recorded by operator.'}
setInterval(refresh,500);refresh();
async function ask(q){document.getElementById('q').value=q;return sendQ(q)}
async function sendQ(q){let b=document.getElementById('send'),a=document.getElementById('answer');if(!q.trim())return;b.disabled=true;b.textContent='PROCESSING...';a.textContent='Processing request using the offline knowledge engine...';
try{let r=await fetch('/ask',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:'q='+encodeURIComponent(q)});a.textContent=await r.text()}catch(e){a.textContent='Communication error: check the knowledge-engine node.'}
if(document.getElementById('voiceAnswers').checked)speak(a.textContent);b.disabled=false;b.textContent='SUBMIT QUERY'}
document.getElementById('form').addEventListener('submit',e=>{e.preventDefault();sendQ(document.getElementById('q').value.trim())});
async function askAI(q){document.getElementById('aiQ').value=q;return sendAIQ(q)}
async function sendAIQ(q){let b=document.getElementById('aiSend'),a=document.getElementById('aiAnswer');if(!q.trim())return;b.disabled=true;b.textContent='PROCESSING...';a.textContent='Processing with the offline assistant...';try{let r=await fetch('/ask',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:'q='+encodeURIComponent(q)});a.textContent=await r.text()}catch(e){a.textContent='Communication error. Check the ESP32-S3 and knowledge-engine link.'}if(document.getElementById('voiceAnswers').checked)speak(a.textContent);b.disabled=false;b.textContent='ASK ASSISTANT'}
document.getElementById('aiForm').addEventListener('submit',e=>{e.preventDefault();sendAIQ(document.getElementById('aiQ').value.trim())});
</script></body></html>
)HTML";

void addEvent(const char *message) {
  char line[110];
  snprintf(line,sizeof(line),"%lus - %s",millis()/1000,message);
  strncpy(eventLog[eventHead],line,sizeof(eventLog[0])-1);
  eventLog[eventHead][sizeof(eventLog[0])-1]=0;
  eventHead=(eventHead+1)%12;
  if(eventCount<12) eventCount++;
}

void OnDataRecv(const esp_now_recv_info_t *info,const uint8_t *data,int len) {
  if(len!=(int)sizeof(Packet)) return;
  Packet p; memcpy(&p,data,sizeof(p));
  if(p.magic!=MAGIC || p.length>CHUNK) return;

  if(p.type==TYPE_HEARTBEAT && memcmp(info->src_addr,KNOWLEDGE_MAC,6)==0) {
    lastKnowledgeMs=millis();
    return;
  }

  if(p.type==TYPE_SENSOR) {
    // The sensor MAC must be configured as a trusted peer for authenticated deployment.
    if(haveSensorSequence && p.sequence==lastSensorSequence) { duplicateSensorPackets++; return; }
    lastSensorSequence=p.sequence; haveSensorSequence=true;
    float d=-1; int detected=0,health=0,fault=0;
    if(sscanf(p.text,"D=%f;S=%d;H=%d",&d,&detected,&health)!=3) return;
    if(d < -1 || d>400 || (detected!=0 && detected!=1)) return;
    const char *fptr=strstr(p.text,";F="); if(fptr) fault=atoi(fptr+3);
    if(fault<0 || fault>2) return;
    bool valid=(d>=2 && d<=400);
    bool newDetected=(health==1 && valid && detected==1);
    portENTER_CRITICAL(&sensorMux);
    distanceCm=valid?d:-1;
    objectDetected=newDetected;
    sensorOnline=true; sensorFaultCode=(uint8_t)fault;
    lastSensorMs=millis();
    if(sensorOnline && health==1 && newDetected!=previousDetected) {
      if(newDetected) { detectionCount++; addEvent("PERIMETER PROXIMITY ALERT"); alertAcknowledged=false; lastAlertMs=millis(); }
      else { clearCount++; addEvent("SECTOR CLEAR - detection ended"); }
      previousDetected=newDetected;
    }
    portEXIT_CRITICAL(&sensorMux);
    return;
  }

  if(p.type!=TYPE_ANSWER || memcmp(info->src_addr,KNOWLEDGE_MAC,6)!=0) return;
  lastKnowledgeMs=millis();
  if(p.total==0 || p.total>MAX_CHUNKS || p.index>=p.total) return;
  portENTER_CRITICAL(&rxMux);
  if(p.sequence==currentSequence) {
    if(receivedTotal==0) receivedTotal=p.total;
    if(receivedTotal==p.total) {
      uint16_t offset=p.index*CHUNK;
      if(offset+p.length<=MAX_ANSWER) {
        memcpy(answerBuffer+offset,p.text,p.length);
        chunkLengths[p.index]=p.length;
        receivedMask|=(1U<<p.index);
        uint16_t needed=(1U<<p.total)-1U;
        if(receivedMask==needed) {
          uint16_t n=0; for(int i=0;i<p.total;i++) n+=chunkLengths[i];
          if(n<=MAX_ANSWER) { answerBuffer[n]=0; answerReady=true; }
        }
      }
    }
  }
  portEXIT_CRITICAL(&rxMux);
}

String localAnswer(String q) {
  q.toLowerCase();
  if(q.indexOf("current situation")>=0 || q.indexOf("system status")>=0 || q=="status" || q.indexOf("what is happening")>=0) {
    return "LIVE SURVEILLANCE STATUS\nSensor: "+String(sensorOnline?"ONLINE":"OFFLINE")+
      "\nDetection: "+String(objectDetected?"OBJECT DETECTED":"NO OBJECT DETECTED")+
      "\nDistance: "+String(distanceCm>0?String(distanceCm,1)+" cm":"NO VALID ECHO")+
      "\nSensor self-test code: "+String(sensorFaultCode)+" (0=normal, 1=no echoes, 2=echo stuck high)"+
      "\nDetection events: "+String(detectionCount)+"\nClear events: "+String(clearCount)+
      "\nInterpretation: ultrasonic sensing reports range only; it cannot identify an object or determine hostile intent.";
  }
  if(q.indexOf("how many detection")>=0 || q.indexOf("detection count")>=0)
    return "Recorded detection events: "+String(detectionCount)+". Recorded clear events: "+String(clearCount)+". Counts are maintained since the controller was powered on.";
  if(q.indexOf("diagnostic")>=0 || q.indexOf("troubleshoot")>=0 || q.indexOf("sensor fault")>=0) {
    return "SYSTEM DIAGNOSTICS\nSensor node: "+String(sensorOnline?"ONLINE":"OFFLINE")+
      "\nEcho measurement: "+String(distanceCm>0?"VALID":"NO VALID ECHO")+
      "\nKnowledge engine peer: "+String(knowledgePeerReady?"REGISTERED":"NOT REGISTERED")+
      "\nRecommended checks: verify common ground, regulated 5 V supply, trigger/echo wiring and ESP-NOW channel 1. Use a voltage divider or level shifter if the ultrasonic ECHO output is 5 V.";
  }
  if(q.indexOf("recommendation")>=0 || q.indexOf("what should i do")>=0) {
    if(objectDetected) return "OPERATOR RECOMMENDATION\nAn unidentified object is within the configured detection threshold. Verify the area with an independent observation method, maintain a safe distance and follow authorised site procedures. Do not infer hostile intent from this sensor reading.";
    return "OPERATOR RECOMMENDATION\nNo object is currently reported within the configured threshold. Keep the sensor node online, monitor telemetry and follow normal site procedures.";
  }
  return "";
}

void handleStatus() {
  float d; bool hit,online; unsigned long age;
  unsigned long dc,cc; bool valid; 
  portENTER_CRITICAL(&sensorMux);
  d=distanceCm; hit=objectDetected; online=sensorOnline; age=millis()-lastSensorMs;
  dc=detectionCount; cc=clearCount; valid=(d>=2 && d<=400);
  portEXIT_CRITICAL(&sensorMux);
  if(age>2500) online=false;
  uint8_t fault=sensorFaultCode;
  bool knowledgeOnline=knowledgePeerReady && (millis()-lastKnowledgeMs<3500);
  if(!online) { d=-1; hit=false; valid=false; }
  String j="{\"distance\":"+String(d,1)+",\"detected\":"+(hit?"true":"false")+
    ",\"online\":"+(online?"true":"false")+",\"valid\":"+(valid?"true":"false")+
    ",\"age\":"+String(age)+",\"detections\":"+String(dc)+",\"clears\":"+String(cc)+
    ",\"knowledge\":"+(knowledgeOnline?"true":"false")+
    ",\"uptime\":"+String(millis()/1000)+",\"duplicates\":"+String(duplicateSensorPackets)+
    ",\"fault\":"+String(online?fault:3)+
    ",\"acknowledged\":"+(alertAcknowledged?"true":"false")+",\"events\":[";
  for(int i=0;i<eventCount;i++) {
    int idx=(eventHead-1-i+12)%12;
    if(i) j+=",";
    String e=eventLog[idx]; e.replace("\\","\\\\"); e.replace("\"","\\\"");
    j+="\""+e+"\"";
  }
  j+="]}";
  server.send(200,"application/json",j);
}

void handleAsk() {
  if(!server.hasArg("q")) { server.send(400,"text/plain","Question missing."); return; }
  String q=server.arg("q"); q.trim();
  if(!q.length() || q.length()>=CHUNK) { server.send(400,"text/plain","Question must be 1-199 characters."); return; }
  String local=localAnswer(q);
  if(local.length()) { server.send(200,"text/plain; charset=utf-8",local); return; }
  if(!knowledgePeerReady || millis()-lastKnowledgeMs>3500) { server.send(503,"text/plain","Knowledge engine offline: heartbeat not received. Check AI-engine power, channel and MAC address."); return; }

  uint16_t seq;
  portENTER_CRITICAL(&rxMux);
  currentSequence++; if(!currentSequence) currentSequence=1; seq=currentSequence;
  memset(answerBuffer,0,sizeof(answerBuffer)); memset(chunkLengths,0,sizeof(chunkLengths));
  receivedMask=0; receivedTotal=0; answerReady=false;
  portEXIT_CRITICAL(&rxMux);

  Packet p={}; p.magic=MAGIC; p.type=TYPE_QUESTION; p.sequence=seq;
  p.total=1; p.length=q.length(); memcpy(p.text,q.c_str(),p.length);
  if(esp_now_send(KNOWLEDGE_MAC,(uint8_t*)&p,sizeof(p))!=ESP_OK) {
    server.send(500,"text/plain","Question transmission failed."); return;
  }
  unsigned long start=millis(); bool ready=false;
  while(millis()-start<18000) {
    portENTER_CRITICAL(&rxMux); ready=answerReady; portEXIT_CRITICAL(&rxMux);
    if(ready) break;
    delay(5);
  }
  if(ready) {
    char out[MAX_ANSWER+1];
    portENTER_CRITICAL(&rxMux); memcpy(out,answerBuffer,sizeof(out)); portEXIT_CRITICAL(&rxMux);
    server.send(200,"text/plain; charset=utf-8",out); memset(out,0,sizeof(out));
  } else server.send(504,"text/plain","Knowledge engine timed out. Check its Serial Monitor and ESP-NOW link.");
  portENTER_CRITICAL(&rxMux);
  memset(answerBuffer,0,sizeof(answerBuffer)); memset(chunkLengths,0,sizeof(chunkLengths));
  receivedMask=0; receivedTotal=0; answerReady=false;
  portEXIT_CRITICAL(&rxMux);
}

void webTask(void*);
void supervisorTask(void*);
void LocalTFT::task(void*);
void setup() {
  Serial.begin(115200); delay(400);
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(AP_SSID,AP_PASS,WIFI_CHANNEL,false,4);
  Serial.println("\nDEFENCE SURVEILLANCE COMMAND - ESP32-S3");
  Serial.print("Dashboard IP: "); Serial.println(WiFi.softAPIP());
  Serial.print("S3 STA MAC: "); Serial.println(WiFi.macAddress());
  if(esp_now_init()!=ESP_OK) { Serial.println("ESP-NOW INIT FAILED"); return; }
  esp_now_register_recv_cb(OnDataRecv);
  esp_now_peer_info_t peer={}; memcpy(peer.peer_addr,KNOWLEDGE_MAC,6);
  peer.channel=WIFI_CHANNEL; peer.encrypt=false; peer.ifidx=WIFI_IF_STA;
  knowledgePeerReady=(esp_now_add_peer(&peer)==ESP_OK);
  Serial.println(knowledgePeerReady?"Knowledge peer registered - waiting for heartbeat":"Knowledge peer registration failed");
  server.on("/",HTTP_GET,[]{server.send_P(200,"text/html; charset=utf-8",PAGE);});
  server.on("/status",HTTP_GET,handleStatus);
  server.on("/ask",HTTP_POST,handleAsk);
  server.on("/ack",HTTP_POST,[]{alertAcknowledged=true; addEvent("Operator acknowledged alert"); server.send(200,"text/plain","Acknowledged");});
  server.begin();
  addEvent("System started");
  LocalTFT::init();
  configureWatchdog(25); // AI request can wait up to 18 seconds; keep this above request timeout.
  xTaskCreatePinnedToCore(webTask,"WebServer",12288,NULL,2,NULL,1);
  xTaskCreatePinnedToCore(supervisorTask,"Supervisor",4096,NULL,2,NULL,0);
  xTaskCreatePinnedToCore(LocalTFT::task,"TFT_UI",6144,NULL,1,NULL,0);
}
void webTask(void*) {
  esp_task_wdt_add(NULL);
  for(;;) { server.handleClient(); esp_task_wdt_reset(); vTaskDelay(pdMS_TO_TICKS(5)); }
}
void supervisorTask(void*) {
  esp_task_wdt_add(NULL);
  bool oldSensor=true,oldKnowledge=true; uint8_t oldFault=255;
  for(;;) {
    bool link=(millis()-lastSensorMs<=2500);
    bool ai=(millis()-lastKnowledgeMs<=3500);
    uint8_t fault=sensorFaultCode;
    sensorLinkStale=!link; knowledgeLinkStale=!ai;
    if(link!=oldSensor) addEvent(link?"SENSOR LINK RESTORED":"SENSOR NODE LINK LOST");
    if(ai!=oldKnowledge) addEvent(ai?"KNOWLEDGE LINK RESTORED":"KNOWLEDGE ENGINE LINK LOST");
    if(link && fault!=oldFault) {
      if(fault==1) addEvent("SENSOR SELF-TEST: NO VALID ECHO - CHECK RANGE / WIRING");
      if(fault==2) addEvent("SENSOR SELF-TEST: ECHO LINE STUCK HIGH");
      if(fault==0 && oldFault!=255) addEvent("SENSOR SELF-TEST: RANGE RECOVERED");
    }
    oldSensor=link; oldKnowledge=ai; oldFault=fault;
    esp_task_wdt_reset(); vTaskDelay(pdMS_TO_TICKS(500));
  }
}
void loop() { vTaskDelay(pdMS_TO_TICKS(1000)); }

// TFT runs independently of the Wi-Fi/ESP-NOW web server. It mirrors live telemetry;
// it does NOT embed a browser or run JavaScript on the LCD controller.
void LocalTFT::task(void*) {
  esp_task_wdt_add(NULL);
  for(;;){
    int x,y;
    if(touchEnabled && millis()-lastTouch>350 && touch(x,y)) {
      lastTouch=millis();
      if(y>=281){page=constrain(x/120,0,3);needsPaint=true;}
      else if(page==3 && y>=65 && y<=150){
        // Same acknowledgement state used by HTTP /ack; not a security action.
        alertAcknowledged=true; addEvent("Operator acknowledged alert on TFT");
        needsPaint=true;
      }
    }
    float d;bool hit,online;uint8_t fault;
    uint32_t count;
    portENTER_CRITICAL(&sensorMux);
    d=distanceCm;hit=objectDetected;online=sensorOnline;
    fault=sensorFaultCode;count=detectionCount;
    portEXIT_CRITICAL(&sensorMux);
    online=online && (millis()-lastSensorMs<2500);
    if(!online){hit=false;d=-1;fault=3;}
    bool ai=knowledgePeerReady && (millis()-lastKnowledgeMs<3500);
    int r=d>=0?(int)(d*10):-1;
    if(needsPaint||(abs(r-lastRange)>=10 && millis()-lastPaint>1500)||hit!=lastHit||online!=lastSensor||ai!=lastAI||fault!=lastHealth){
      render(d,hit,online,ai,fault,count,millis()/1000,alertAcknowledged);
      needsPaint=false;lastPaint=millis();lastRange=r;lastHit=hit;lastSensor=online;
      lastAI=ai;lastHealth=fault;lastClock=millis();
    }
    esp_task_wdt_reset();vTaskDelay(pdMS_TO_TICKS(100));
  }
}
