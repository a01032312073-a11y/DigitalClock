
#include <Arduino.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <DHT.h>
#include <time.h>
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <DNSServer.h>
#include <ESP8266mDNS.h>

// 핀 설정
#define DHTPIN D5
#define DHTTYPE DHT11
#define BUZZER_PIN D6

// 학교 와이파이
const char* ssid = "403CLASS";
const char* password = "403CLASS";

// 연결 실패 시 사용할 자체 AP 설정
const char* apSSID = "ESP-CLOCK";
const char* apPassword = "12345678";
const byte DNS_PORT = 53;
IPAddress apIP(192, 168, 4, 1);
IPAddress apGateway(192, 168, 4, 1);
IPAddress apSubnet(255, 255, 255, 0);

ESP8266WebServer server(80);
DNSServer dnsServer;
bool isApMode = false;
bool mdnsStarted = false;

LiquidCrystal_I2C lcd(0x27, 16, 2);
DHT dht(DHTPIN, DHTTYPE);

// 시작 날짜와 시간
int startYear = 2026;
int startMonth = 12;
int startDay = 8;
int startHour = 14;
int startMinute = 23;
int startSecond = 0;

// 알람 설정
int alarmHour = 7;
int alarmMinute = 30;
bool alarmEnabled = true;

#define BUZZER_ENABLED 1

bool alarmActive = false;
unsigned long alarmStartTime = 0;
unsigned long lastBeepTime = 0;
bool beepOn = false;
int lastAlarmDay = -1;

// 시간 관련 변수
time_t currentTime;
unsigned long lastSecondTick = 0;
bool ntpSyncStarted = false;
bool ntpTimeApplied = false;
unsigned long lastNtpCheck = 0;

const char* weekdays[] = {
  "SUN", "MON", "TUE", "WED",
  "THU", "FRI", "SAT"
};

// 온도와 습도
float temperature = NAN;
float humidity = NAN;

const int HISTORY_SIZE = 30;
float tempHistory[HISTORY_SIZE];
float humHistory[HISTORY_SIZE];
char timeHistory[HISTORY_SIZE][9];
int historyHead = 0;
int historyCount = 0;

unsigned long lastSensorRead = 0;
unsigned long lastScreenChange = 0;

int screenNumber = 0;
time_t lastDisplayedTime = -1;
bool forceDisplayUpdate = true;

// 웹사이트 화면
const char webpage[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="ko">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Digital Clock</title>
<style>
* { box-sizing: border-box; }

body {
  margin: 0;
  padding: 20px;
  background: #eef2f7;
  font-family: Arial, sans-serif;
  color: #222;
}

.container {
  max-width: 430px;
  margin: auto;
}

h1 { text-align: center; }

.card {
  background: white;
  padding: 20px;
  margin: 15px 0;
  border-radius: 15px;
  box-shadow: 0 3px 12px #0001;
}

.clock {
  text-align: center;
  font-size: 38px;
  font-weight: bold;
  margin: 12px 0;
}

.date {
  text-align: center;
  color: #666;
}

input {
  width: 100%;
  padding: 12px;
  margin: 8px 0 15px;
  border: 1px solid #ccc;
  border-radius: 8px;
  font-size: 16px;
}

button {
  width: 100%;
  padding: 13px;
  border: none;
  border-radius: 8px;
  background: #2563eb;
  color: white;
  font-size: 16px;
  cursor: pointer;
}

button.stop { background: #dc2626; }

.sensor {
  display: flex;
  justify-content: space-between;
  padding: 12px 0;
  border-bottom: 1px solid #eee;
}

.status {
  text-align: center;
  color: #16803c;
  font-size: 13px;
}

.chart-box {
  margin-top: 14px;
  padding-top: 12px;
  border-top: 1px solid #eee;
}

.chart-header {
  display: flex;
  justify-content: space-between;
  align-items: baseline;
  margin-bottom: 6px;
  font-size: 13px;
}

.chart-title {
  font-weight: bold;
  color: #333;
}

.chart-range {
  font-size: 12px;
  color: #666;
}

canvas.chart {
  width: 100%;
  height: 125px;
  display: block;
  background: #f8fafc;
  border-radius: 10px;
}

.help details {
  border: 1px solid #e5e7eb;
  border-radius: 10px;
  padding: 12px 14px;
  margin-top: 10px;
  background: #f9fafb;
}

.help summary {
  cursor: pointer;
  font-weight: bold;
  color: #1f2937;
}

.help p {
  margin: 10px 0 0;
  line-height: 1.6;
  color: #4b5563;
  font-size: 14px;
}
</style>
</head>

<body>
<div class="container">

<h1>Digital Clock</h1>
<p class="status" id="connStatus">ESP8266 연결 확인 중...</p>

<div class="card">
  <div class="date" id="date">날짜 확인 중</div>
  <div class="clock" id="clock">00:00:00</div>
</div>

<div class="card">
  <h3>알람 설정</h3>
  <label>알람 시간</label>
  <input type="time" id="alarmTime">
  <label>
    <input type="checkbox" id="alarmEnabled"
      style="width:auto; margin-right:8px;">
    알람 켜기
  </label>
  <button onclick="setAlarm()">알람 저장하기</button>
  <br><br>
  <button class="stop" onclick="stopAlarm()">알람 끄기</button>
  <p id="alarmStatus">알람 상태 확인 중</p>
</div>

<div class="card">
  <h3>온습도 확인</h3>
  <div class="sensor">
    <span>온도</span>
    <strong id="temperature">-- °C</strong>
  </div>
  <div class="sensor">
    <span>습도</span>
    <strong id="humidity">-- %</strong>
  </div>
  <div class="chart-box">
    <div class="chart-header">
      <span class="chart-title" style="color:#dc2626;">온도 변화 (°C)</span>
      <span class="chart-range" id="tempRange">데이터 수집 중</span>
    </div>
    <canvas class="chart" id="tempChart"></canvas>
  </div>
  <div class="chart-box">
    <div class="chart-header">
      <span class="chart-title" style="color:#2563eb;">습도 변화 (%)</span>
      <span class="chart-range" id="humRange">데이터 수집 중</span>
    </div>
    <canvas class="chart" id="humChart"></canvas>
  </div>
  <br>
  <button onclick="resetLcd()">LCD 새로고침</button>
</div>

<div class="card help">
  <h3>사용 설명 및 도움말</h3>

  <details>
    <summary>1. 날짜와 시간은 어떻게 확인하나요?</summary>
    <p>첫 번째 시계 화면에서 현재 날짜와 시간을 확인할 수 있습니다. ESP8266이 Wi-Fi에 연결되면 인터넷 표준시(NTP)를 받아 한국 표준시(KST)에 맞춰 자동으로 동기화합니다. 웹사이트의 날짜와 시간도 자동으로 갱신됩니다.</p>
  </details>

  <details>
    <summary>2. 온도와 습도는 어떻게 확인하나요?</summary>
    <p>온습도 확인 영역에서 현재 온도(°C)와 습도(%)를 볼 수 있습니다. 아래 그래프는 측정값의 변화를 보여주며, 최저·최고 값도 함께 표시합니다. 센서가 처음 측정하는 동안에는 데이터 수집 중으로 표시될 수 있습니다.</p>
  </details>

  <details>
    <summary>3. 알람은 어떻게 설정하나요?</summary>
    <p>알람 시간 입력 칸에서 원하는 시간을 선택하고 '알람 켜기'에 체크한 뒤 '알람 저장하기'를 누릅니다. 저장이 완료되면 설정한 시간에 부저가 울립니다. 알람을 사용하지 않으려면 체크를 해제한 뒤 저장하세요.</p>
  </details>

  <details>
    <summary>4. 울리는 알람은 어떻게 끄나요?</summary>
    <p>알람이 울릴 때 '알람 끄기' 버튼을 누르면 부저 소리가 멈춥니다. 별도로 끄지 않아도 알람은 약 10초 후 자동으로 종료됩니다.</p>
  </details>

  <details>
    <summary>5. LCD 새로고침은 언제 사용하나요?</summary>
    <p>LCD 화면이 정상적으로 표시되지 않을 때 'LCD 새로고침' 버튼을 누르면 LCD를 다시 초기화합니다. 이 기능은 LCD 표시를 다시 시작하는 기능이며, 시계나 알람 설정을 새로 입력하는 기능은 아닙니다.</p>
  </details>

  <details>
    <summary>6. 웹사이트 정보는 자동으로 바뀌나요?</summary>
    <p>네. 웹사이트는 ESP8266의 상태 정보를 약 1초 간격으로 확인하여 날짜, 시간, 온도, 습도 및 알람 상태를 자동으로 갱신합니다. 휴대전화에서 접속할 때는 ESP8266과 같은 네트워크에 연결되어 있어야 합니다.</p>
  </details>

  <details>
    <summary>7. 연결이 되지 않거나 값이 표시되지 않아요.</summary>
    <p>ESP8266의 전원이 켜져 있는지, Wi-Fi 연결이 정상인지 먼저 확인하세요. 온도와 습도가 '--'로 표시되면 DHT11 센서 연결 상태를 확인하고 잠시 기다려 주세요. 웹사이트가 갱신되지 않으면 페이지를 다시 열어 연결을 확인하세요.</p>
  </details>
</div>

</div>

<script>
let isRefreshing = false;
let alarmSynced = false;
let sensorHistory = [];
let lastSampleMs = 0;

function drawChart(canvasId, key, color, fillColor, unit, minSpan, rangeId) {
  const canvas = document.getElementById(canvasId);
  if (!canvas) return;
  const ctx = canvas.getContext('2d');
  const dpr = window.devicePixelRatio || 1;
  const width = canvas.clientWidth || 350;
  const height = canvas.clientHeight || 125;
  const targetW = Math.round(width * dpr);
  const targetH = Math.round(height * dpr);
  if (canvas.width !== targetW || canvas.height !== targetH) {
    canvas.width = targetW;
    canvas.height = targetH;
  }
  ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
  ctx.clearRect(0, 0, width, height);

  const rangeEl = document.getElementById(rangeId);
  if (sensorHistory.length === 0) {
    if (rangeEl) rangeEl.textContent = '데이터 수집 중';
    ctx.fillStyle = '#94a3b8';
    ctx.font = '12px Arial, sans-serif';
    ctx.textAlign = 'center';
    ctx.fillText('온습도 데이터를 기다리는 중...', width / 2, height / 2);
    return;
  }

  const values = sensorHistory.map(p => p[key]);
  const rawMin = Math.min(...values);
  const rawMax = Math.max(...values);
  const diff = rawMax - rawMin;
  const pad = Math.max((minSpan - diff) / 2, diff * 0.25, 0.2);
  const yMin = rawMin - pad;
  const yMax = rawMax + pad;
  const span = yMax - yMin || 1;

  if (rangeEl) {
    rangeEl.textContent =
      '최저 ' + rawMin.toFixed(1) + unit + ' · 최고 ' + rawMax.toFixed(1) + unit;
  }

  const padL = 40;
  const padR = 12;
  const padT = 12;
  const padB = 22;
  const plotW = width - padL - padR;
  const plotH = height - padT - padB;

  ctx.strokeStyle = '#e2e8f0';
  ctx.lineWidth = 1;
  ctx.fillStyle = '#64748b';
  ctx.font = '11px Arial, sans-serif';
  ctx.textAlign = 'right';
  ctx.textBaseline = 'middle';

  for (let i = 0; i <= 2; i++) {
    const ratio = i / 2;
    const y = padT + plotH * ratio;
    const val = yMax - span * ratio;
    ctx.beginPath();
    ctx.moveTo(padL, y);
    ctx.lineTo(width - padR, y);
    ctx.stroke();
    ctx.fillText(val.toFixed(1), padL - 6, y);
  }

  const pts = sensorHistory.map((p, idx) => {
    const x = sensorHistory.length === 1
      ? padL + plotW / 2
      : padL + (plotW * idx) / (sensorHistory.length - 1);
    const y = padT + plotH - ((p[key] - yMin) / span) * plotH;
    return { x, y, val: p[key], time: p.time };
  });

  if (pts.length >= 2) {
    ctx.beginPath();
    ctx.moveTo(pts[0].x, padT + plotH);
    for (const pt of pts) ctx.lineTo(pt.x, pt.y);
    ctx.lineTo(pts[pts.length - 1].x, padT + plotH);
    ctx.closePath();
    ctx.fillStyle = fillColor;
    ctx.fill();

    ctx.beginPath();
    ctx.moveTo(pts[0].x, pts[0].y);
    for (let i = 1; i < pts.length; i++) {
      ctx.lineTo(pts[i].x, pts[i].y);
    }
    ctx.strokeStyle = color;
    ctx.lineWidth = 2.2;
    ctx.lineJoin = 'round';
    ctx.lineCap = 'round';
    ctx.stroke();
  }

  for (let i = 0; i < pts.length; i++) {
    const isLast = (i === pts.length - 1);
    if (!isLast && pts.length > 25 && i % 2 !== 0) continue;
    ctx.beginPath();
    ctx.arc(pts[i].x, pts[i].y, isLast ? 3.5 : 2, 0, Math.PI * 2);
    ctx.fillStyle = isLast ? color : '#ffffff';
    ctx.fill();
    ctx.strokeStyle = color;
    ctx.lineWidth = 1.5;
    ctx.stroke();
  }

  ctx.fillStyle = '#64748b';
  ctx.font = '10px Arial, sans-serif';
  ctx.textBaseline = 'top';
  const labelY = padT + plotH + 6;
  if (pts.length === 1) {
    ctx.textAlign = 'center';
    ctx.fillText(pts[0].time, pts[0].x, labelY);
  } else {
    ctx.textAlign = 'left';
    ctx.fillText(pts[0].time, padL, labelY);
    if (pts.length >= 4) {
      const mid = pts[Math.floor(pts.length / 2)];
      ctx.textAlign = 'center';
      ctx.fillText(mid.time, mid.x, labelY);
    }
    ctx.textAlign = 'right';
    ctx.fillText(pts[pts.length - 1].time, width - padR, labelY);
  }
}

function drawAllCharts() {
  drawChart('tempChart', 't', '#dc2626', 'rgba(220, 38, 38, 0.12)', '°C', 2.0, 'tempRange');
  drawChart('humChart', 'h', '#2563eb', 'rgba(37, 99, 235, 0.12)', '%', 4.0, 'humRange');
}

async function loadHistory() {
  try {
    const response = await fetch('/history', { cache: 'no-store' });
    const list = await response.json();
    if (Array.isArray(list) && list.length > 0) {
      sensorHistory = list.slice(-60);
      drawAllCharts();
    }
  } catch (e) {}
}

async function refresh() {
  if (isRefreshing) return;
  isRefreshing = true;
  const controller = new AbortController();
  const timer = setTimeout(() => controller.abort(), 2500);
  try {
    const response = await fetch('/status', {
      cache: 'no-store',
      signal: controller.signal
    });
    const data = await response.json();

    document.getElementById('connStatus').textContent = 'ESP8266 연결됨';
    document.getElementById('connStatus').style.color = '#16803c';
    document.getElementById('date').textContent = data.date;
    document.getElementById('clock').textContent = data.time;

    document.getElementById('temperature').textContent =
      data.temperature + ' °C';

    document.getElementById('humidity').textContent =
      data.humidity + ' %';

    const tVal = parseFloat(data.temperature);
    const hVal = parseFloat(data.humidity);
    if (!Number.isNaN(tVal) && !Number.isNaN(hVal)) {
      const nowMs = Date.now();
      const last = sensorHistory[sensorHistory.length - 1];
      const changed = !last || last.t !== tVal || last.h !== hVal;
      if (!last || changed || nowMs - lastSampleMs >= 2500) {
        if (last && last.time === data.time) {
          last.t = tVal;
          last.h = hVal;
        } else {
          sensorHistory.push({ time: data.time, t: tVal, h: hVal });
          if (sensorHistory.length > 60) sensorHistory.shift();
        }
        lastSampleMs = nowMs;
        drawAllCharts();
      }
    }

    document.getElementById('alarmStatus').textContent =
      '알람: ' + data.alarm +
      (data.alarmActive ? ' / 울리는 중!' : '');

    const alarmEnabledEl = document.getElementById('alarmEnabled');
    const alarmTimeEl = document.getElementById('alarmTime');
    if (!alarmSynced || (document.activeElement !== alarmTimeEl && document.activeElement !== alarmEnabledEl)) {
      alarmEnabledEl.checked = data.enabled;
      alarmTimeEl.value = data.alarmTime;
      alarmSynced = true;
    }

  } catch (error) {
    document.getElementById('connStatus').textContent = '연결 확인 중...';
    document.getElementById('connStatus').style.color = '#dc2626';
  } finally {
    clearTimeout(timer);
    isRefreshing = false;
  }
}

async function setAlarm() {
  const time = document.getElementById('alarmTime').value;
  const enabled =
    document.getElementById('alarmEnabled').checked ? 1 : 0;

  if (!time) {
    alert('알람 시간을 입력해 주세요.');
    return;
  }

  const response = await fetch(
    '/setalarm?time=' + time + '&enabled=' + enabled
  );

  alert(await response.text());
  refresh();
}

async function stopAlarm() {
  const response = await fetch('/stopalarm');
  alert(await response.text());
  refresh();
}

async function resetLcd() {
  const response = await fetch('/resetlcd');
  alert(await response.text());
}

window.addEventListener('resize', drawAllCharts);
loadHistory().then(refresh);
setInterval(refresh, 1000);
</script>

</body>
</html>
)rawliteral";

// 시간 초기화
void initializeClock() {
  struct tm initialTime = {};

  initialTime.tm_year = startYear - 1900;
  initialTime.tm_mon = startMonth - 1;
  initialTime.tm_mday = startDay;
  initialTime.tm_hour = startHour;
  initialTime.tm_min = startMinute;
  initialTime.tm_sec = startSecond;
  initialTime.tm_isdst = -1;

  currentTime = mktime(&initialTime);
  lastSecondTick = millis();
}

// 시간 계속 증가
void updateClock() {
  while (millis() - lastSecondTick >= 1000) {
    currentTime++;
    lastSecondTick += 1000;
  }
}

// 인터넷 표준시(NTP)를 확인해 내부 시계에 반영합니다. 시간대는 한국 표준시(KST)입니다.
void updateNtpClock() {
  if (!ntpSyncStarted || millis() - lastNtpCheck < 1000) {
    return;
  }
  lastNtpCheck = millis();

  time_t ntpTime = time(nullptr);
  if (ntpTime >= 1577836800) { // 2020-01-01 이후의 유효한 시각인지 확인
    if (!ntpTimeApplied || labs((long)(ntpTime - currentTime)) > 2) {
      currentTime = ntpTime;
      lastSecondTick = millis();
      lastAlarmDay = -1;
      forceDisplayUpdate = true;
      Serial.println("Clock synchronized with NTP (KST).");
    }
    ntpTimeApplied = true;
  }
}

// 온도와 습도 읽기
void readSensor() {
  if (millis() - lastSensorRead >= 2500) {
    lastSensorRead = millis();

    float h = dht.readHumidity();
    float t = dht.readTemperature();

    if (!isnan(h) && !isnan(t)) {
      humidity = h;
      temperature = t;
      if (screenNumber == 1) {
        forceDisplayUpdate = true;
      }

      struct tm timeInfo;
      localtime_r(&currentTime, &timeInfo);
      tempHistory[historyHead] = temperature;
      humHistory[historyHead] = humidity;
      snprintf(timeHistory[historyHead], sizeof(timeHistory[historyHead]),
        "%02d:%02d:%02d", timeInfo.tm_hour, timeInfo.tm_min, timeInfo.tm_sec);
      historyHead = (historyHead + 1) % HISTORY_SIZE;
      if (historyCount < HISTORY_SIZE) {
        historyCount++;
      }

      Serial.print("Temperature: ");
      Serial.println(temperature);

      Serial.print("Humidity: ");
      Serial.println(humidity);
    }
  }
}

// LCD 시계 표시
void displayClock() {
  struct tm timeInfo;
  localtime_r(&currentTime, &timeInfo);

  char dateBuffer[17];
  char timeBuffer[17];
  char line1[17];
  char line2[17];

  snprintf(dateBuffer, sizeof(dateBuffer),
    "%04d/%02d/%02d %s",
    timeInfo.tm_year + 1900,
    timeInfo.tm_mon + 1,
    timeInfo.tm_mday,
    weekdays[timeInfo.tm_wday]);

  snprintf(timeBuffer, sizeof(timeBuffer),
    "TIME %02d:%02d:%02d",
    timeInfo.tm_hour,
    timeInfo.tm_min,
    timeInfo.tm_sec);

  snprintf(line1, sizeof(line1), "%-16s", dateBuffer);
  snprintf(line2, sizeof(line2), "%-16s", timeBuffer);

  lcd.setCursor(0, 0);
  lcd.print(line1);

  lcd.setCursor(0, 1);
  lcd.print(line2);
}

// LCD 온습도 표시
void displaySensor() {
  lcd.setCursor(0, 0);

  if (isnan(temperature)) {
    lcd.print("TEMP: No Data   ");
  } else {
    char tempRaw[17];
    char line1[17];
    snprintf(tempRaw, sizeof(tempRaw), "TEMP: %4.1f C", temperature);
    snprintf(line1, sizeof(line1), "%-16s", tempRaw);
    lcd.print(line1);
  }

  lcd.setCursor(0, 1);

  if (isnan(humidity)) {
    lcd.print("HUMI: No Data   ");
  } else {
    char humRaw[17];
    char line2[17];
    snprintf(humRaw, sizeof(humRaw), "HUMI: %4.1f %%", humidity);
    snprintf(line2, sizeof(line2), "%-16s", humRaw);
    lcd.print(line2);
  }
}

// 알람 끄기
void stopAlarmNow() {
  alarmActive = false;
  beepOn = false;

#if BUZZER_ENABLED
  noTone(BUZZER_PIN);
#endif
}

// 알람 확인
void checkAlarm() {
  struct tm timeInfo;
  localtime_r(&currentTime, &timeInfo);

  int today = timeInfo.tm_year * 1000 + timeInfo.tm_yday;

  if (alarmEnabled &&
      !alarmActive &&
      timeInfo.tm_hour == alarmHour &&
      timeInfo.tm_min == alarmMinute &&
      lastAlarmDay != today) {

    alarmActive = true;
    alarmStartTime = millis();
    lastBeepTime = 0;
    beepOn = false;
    lastAlarmDay = today;

    Serial.println("ALARM START!");
  }

  if (alarmActive) {
    // 웹사이트에서 끄지 않아도 10초 후 자동 종료
    if (millis() - alarmStartTime >= 10000) {
      stopAlarmNow();
      Serial.println("ALARM AUTO STOP (10s)!");
      return;
    }

#if BUZZER_ENABLED
    if (millis() - lastBeepTime >= 300) {
      lastBeepTime = millis();
      beepOn = !beepOn;

      if (beepOn) {
        tone(BUZZER_PIN, 2000);
      } else {
        noTone(BUZZER_PIN);
      }
    }
#endif
  }
}

// 웹사이트 첫 화면
void handleRoot() {
  server.sendHeader("Cache-Control", "no-cache, no-store, must-revalidate");
  server.sendHeader("Pragma", "no-cache");
  server.sendHeader("Expires", "0");
  server.send_P(200, PSTR("text/html; charset=utf-8"), webpage);
}

// 온습도 최근 기록 JSON
void handleHistory() {
  String json = "[";
  int startIdx = (historyHead - historyCount + HISTORY_SIZE) % HISTORY_SIZE;
  for (int i = 0; i < historyCount; i++) {
    int idx = (startIdx + i) % HISTORY_SIZE;
    if (i > 0) json += ",";
    json += "{\"time\":\"";
    json += timeHistory[idx];
    json += "\",\"t\":";
    json += String(tempHistory[idx], 1);
    json += ",\"h\":";
    json += String(humHistory[idx], 1);
    json += "}";
  }
  json += "]";

  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", json);
}

// 캡티브 포털 / 미등록 경로 처리
void handleNotFound() {
  if (isApMode) {
    server.sendHeader("Location", String("http://") + WiFi.softAPIP().toString() + "/", true);
    server.send(302, "text/plain", "");
    return;
  }
  server.send(404, "text/plain; charset=utf-8", "Not Found");
}

// 웹사이트 상태 정보
void handleStatus() {
  struct tm timeInfo;
  localtime_r(&currentTime, &timeInfo);

  char dateBuffer[20];
  char timeBuffer[12];
  char alarmBuffer[8];

  snprintf(dateBuffer, sizeof(dateBuffer),
    "%04d-%02d-%02d",
    timeInfo.tm_year + 1900,
    timeInfo.tm_mon + 1,
    timeInfo.tm_mday);

  snprintf(timeBuffer, sizeof(timeBuffer),
    "%02d:%02d:%02d",
    timeInfo.tm_hour,
    timeInfo.tm_min,
    timeInfo.tm_sec);

  snprintf(alarmBuffer, sizeof(alarmBuffer),
    "%02d:%02d", alarmHour, alarmMinute);

  String tempText = isnan(temperature)
    ? "--" : String(temperature, 1);

  String humText = isnan(humidity)
    ? "--" : String(humidity, 1);

  String json = "{";
  json += "\"date\":\"" + String(dateBuffer) + "\",";
  json += "\"time\":\"" + String(timeBuffer) + "\",";
  json += "\"temperature\":\"" + tempText + "\",";
  json += "\"humidity\":\"" + humText + "\",";
  json += "\"alarmTime\":\"" + String(alarmBuffer) + "\",";
  json += "\"alarm\":\"" +
          String(alarmEnabled ? "ON" : "OFF") + "\",";
  json += "\"enabled\":";
  json += (alarmEnabled ? "true" : "false");
  json += ",";
  json += "\"alarmActive\":";
  json += (alarmActive ? "true" : "false");
  json += "}";

  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", json);
}

// 웹사이트에서 알람 변경
void handleSetAlarm() {
  if (!server.hasArg("time") || !server.hasArg("enabled")) {
    server.send(400, "text/plain; charset=utf-8",
      "알람 정보를 확인해 주세요.");
    return;
  }

  int hour, minute;
  String alarm = server.arg("time");

  if (sscanf(alarm.c_str(), "%d:%d",
      &hour, &minute) != 2 ||
      hour < 0 || hour > 23 ||
      minute < 0 || minute > 59) {
    server.send(400, "text/plain; charset=utf-8",
      "알람 시간 형식이 잘못되었습니다.");
    return;
  }

  bool newEnabled = (server.arg("enabled") == "1");
  if (alarmHour != hour || alarmMinute != minute || alarmEnabled != newEnabled) {
    lastAlarmDay = -1;
  }

  alarmHour = hour;
  alarmMinute = minute;
  alarmEnabled = newEnabled;

  stopAlarmNow();

  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "text/plain; charset=utf-8",
    "알람 설정이 저장되었습니다!");
}

// 웹사이트에서 알람 끄기
void handleStopAlarm() {
  stopAlarmNow();

  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "text/plain; charset=utf-8",
    "알람을 껐습니다.");
}

// Wi-Fi 상태 코드 설명
const char* getWiFiStatusText(wl_status_t status) {
  switch (status) {
    case WL_CONNECTED: return "CONNECTED";
    case WL_NO_SSID_AVAIL: return "SSID_NOT_FOUND (check SSID or 2.4GHz)";
    case WL_CONNECT_FAILED: return "CONNECT_FAILED";
    case WL_CONNECTION_LOST: return "CONNECTION_LOST";
#ifdef WL_WRONG_PASSWORD
    case WL_WRONG_PASSWORD: return "WRONG_PASSWORD";
#endif
    case WL_DISCONNECTED: return "DISCONNECTED";
    case WL_IDLE_STATUS: return "IDLE";
    default: return "UNKNOWN";
  }
}

// LCD I2C 초기화 및 복구
void initLcdBus() {
  Wire.begin(D2, D1);
  lcd.init();
  lcd.backlight();
  lcd.display();
}

// I2C 연결 장치 스캔 (시리얼 모니터 진단용)
void scanI2C() {
  Serial.println("I2C scan start (SDA=D2, SCL=D1)...");
  int found = 0;
  for (byte addr = 1; addr < 127; addr++) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) {
      Serial.print("I2C device found at 0x");
      if (addr < 16) Serial.print("0");
      Serial.println(addr, HEX);
      found++;
    }
  }
  if (found == 0) {
    Serial.println("No I2C device found! Check SDA(D2), SCL(D1), VCC(5V/VIN), GND.");
  }
}

// 웹사이트에서 LCD 새로고침
void handleResetLcd() {
  initLcdBus();
  lcd.clear();
  delay(5);
  lastDisplayedTime = -1;
  forceDisplayUpdate = true;

  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "text/plain; charset=utf-8", "LCD를 새로고침했습니다.");
}

// 처음 실행
void setup() {
  Serial.begin(115200);
  delay(100);

  // 수동 입력 및 NTP 시간 모두 한국 시간 기준으로 처리
  setenv("TZ", "KST-9", 1);
  tzset();

  // LCD 시작
  initLcdBus();
  scanI2C();
  lcd.clear();
  delay(5);

  lcd.setCursor(0, 0);
  lcd.print("Digital Clock");
  lcd.setCursor(0, 1);
  lcd.print("Starting...");

  // 센서 시작
  dht.begin();

#if BUZZER_ENABLED
  pinMode(BUZZER_PIN, OUTPUT);
  noTone(BUZZER_PIN);
#endif

  // 시계 시작
  initializeClock();

  // Wi-Fi 초기화 (이전 플래시 AP/STA 설정 충돌 제거)
  WiFi.persistent(false);
  WiFi.mode(WIFI_OFF);
  delay(100);
  WiFi.mode(WIFI_STA);
  WiFi.disconnect(false);
  delay(100);
  WiFi.setSleepMode(WIFI_NONE_SLEEP);
  WiFi.setAutoReconnect(true);

  Serial.println();
  Serial.println("WiFi scan start");
  int n = WiFi.scanNetworks();
  Serial.println("WiFi scan complete");

  bool targetFound = false;
  if (n >= 0) {
    for (int i = 0; i < n; i++) {
      Serial.print("SSID: ");
      Serial.print(WiFi.SSID(i));
      Serial.print(" / Signal: ");
      Serial.print(WiFi.RSSI(i));
      Serial.print(" / Ch: ");
      Serial.print(WiFi.channel(i));
      Serial.print(" / Enc: ");
      Serial.println(WiFi.encryptionType(i));
      if (WiFi.SSID(i) == ssid) {
        targetFound = true;
      }
    }
  } else {
    Serial.print("WiFi scan failed: ");
    Serial.println(n);
  }
  WiFi.scanDelete();
  delay(200);

  if (!targetFound) {
    Serial.print("Target SSID not found in 2.4GHz scan: ");
    Serial.println(ssid);
  }

  // 학교 와이파이 연결 시도 (최대 15초 대기)
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("WiFi Connecting");
  lcd.setCursor(0, 1);
  lcd.print(ssid);

  Serial.print("Connecting to ");
  Serial.println(ssid);
  WiFi.begin(ssid, password);

  unsigned long wifiStart = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - wifiStart < 15000) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    isApMode = false;
    Serial.println("WiFi Connected!");
    Serial.print("Website: http://");
    Serial.println(WiFi.localIP());

    // ESP8266 SNTP가 인터넷에서 시간을 가져옵니다. 동기화는 비동기로 진행됩니다.
    configTime(9 * 3600, 0, "pool.ntp.org", "time.google.com", "time.nist.gov");
    ntpSyncStarted = true;
    Serial.println("NTP time sync started (KST, UTC+9).");

    if (MDNS.begin("esp-clock")) {
      mdnsStarted = true;
      Serial.println("mDNS: http://esp-clock.local");
    }

    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("WiFi Connected!");
    lcd.setCursor(0, 1);
    lcd.print(WiFi.localIP());
    delay(3000);
  } else {
    Serial.print("WiFi Failed! Status=");
    Serial.print(WiFi.status());
    Serial.print(" (");
    Serial.print(getWiFiStatusText(WiFi.status()));
    Serial.println(")");

    // 연결 실패 시 자체 AP 모드로 자동 전환
    WiFi.disconnect(false);
    WiFi.mode(WIFI_OFF);
    delay(100);
    WiFi.mode(WIFI_AP);
    delay(100);
    WiFi.setSleepMode(WIFI_NONE_SLEEP);
    WiFi.softAPConfig(apIP, apGateway, apSubnet);
    bool apOk = WiFi.softAP(apSSID, apPassword, 1, 0, 4);
    isApMode = true;

    dnsServer.setErrorReplyCode(DNSReplyCode::NoError);
    dnsServer.start(DNS_PORT, "*", apIP);

    Serial.print("Fallback AP Mode: ");
    Serial.println(apOk ? "Started" : "Failed");
    Serial.print("AP SSID: ");
    Serial.println(apSSID);
    Serial.print("Website: http://");
    Serial.println(WiFi.softAPIP());

    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("AP:");
    lcd.print(apSSID);
    lcd.setCursor(0, 1);
    lcd.print(WiFi.softAPIP());
    delay(3000);
  }

  // 웹사이트 주소 설정
  server.on("/", HTTP_GET, handleRoot);
  server.on("/status", HTTP_GET, handleStatus);
  server.on("/history", HTTP_GET, handleHistory);
  server.on("/setalarm", HTTP_GET, handleSetAlarm);
  server.on("/stopalarm", HTTP_GET, handleStopAlarm);
  server.on("/resetlcd", HTTP_GET, handleResetLcd);
  server.onNotFound(handleNotFound);

  server.begin();

  // Wi-Fi 초기화 후 LCD 상태 점검 및 복구
  Wire.beginTransmission(0x27);
  if (Wire.endTransmission() != 0) {
    initLcdBus();
  } else {
    lcd.backlight();
    lcd.display();
  }
  lcd.clear();
  delay(5);
  screenNumber = 0;
  lastScreenChange = millis();
  lastDisplayedTime = -1;
  forceDisplayUpdate = true;
  Serial.println("Digital Clock Ready!");
}

// 반복 실행
void loop() {
  if (isApMode) {
    dnsServer.processNextRequest();
  } else if (mdnsStarted) {
    MDNS.update();
  }
  server.handleClient();

  // 와이파이 연결 상태 확인 (5초마다)
  static unsigned long lastWiFiPrint = 0;
  if (!isApMode && millis() - lastWiFiPrint >= 5000) {
    lastWiFiPrint = millis();
    if (WiFi.status() == WL_CONNECTED) {
      Serial.print("Website: http://");
      Serial.println(WiFi.localIP());
    } else {
      Serial.print("WiFi disconnected. Status=");
      Serial.print(WiFi.status());
      Serial.print(" (");
      Serial.print(getWiFiStatusText(WiFi.status()));
      Serial.println(")");
    }
  }

  updateClock();
  updateNtpClock();
  readSensor();
  checkAlarm();

  // 3초마다 LCD 화면 변경 (I2C 상태 점검 및 시리얼 진단 출력)
  if (millis() - lastScreenChange >= 3000) {
    lastScreenChange = millis();
    screenNumber = 1 - screenNumber;

    Wire.beginTransmission(0x27);
    byte i2cErr = Wire.endTransmission();
    Serial.print("[LCD] screen=");
    Serial.print(screenNumber);
    Serial.print(" i2c=");
    Serial.println(i2cErr);
    if (i2cErr != 0) {
      initLcdBus();
    }

    forceDisplayUpdate = true;
  }

  // 500ms마다 LCD 갱신 (즉시 갱신 플래그 포함)
  static unsigned long lastLcdUpdate = 0;
  if (forceDisplayUpdate || millis() - lastLcdUpdate >= 500) {
    lastLcdUpdate = millis();
    if (screenNumber == 0) {
      displayClock();
      lastDisplayedTime = currentTime;
    } else {
      displaySensor();
    }
    forceDisplayUpdate = false;
  }

  delay(10);
}
