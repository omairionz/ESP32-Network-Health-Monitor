#include <U8g2lib.h>
#include <WiFi.h>
#include <math.h>
#include "secrets.h" // contains WiFi SSID and password
#include <ESPping.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

// ------------ Network Health Calculation declarations ---------------
enum Health {
  UNKNOWN,
  HEALTHY,
  DEGRADED,
  OFFLINE
};

Health targetHealth[3] = {
  UNKNOWN,
  UNKNOWN,
  UNKNOWN
};

Health overallHealth = UNKNOWN;

// -------- OLED 1: Hardware I2C ---------
U8G2_SSD1306_128X64_NONAME_F_HW_I2C oled1(U8G2_R0, /* reset=*/ U8X8_PIN_NONE, /* clock=*/ 22, /* data=*/ 21);

// ------- OLED 2: Software I2C ---------
U8G2_SSD1306_128X64_NONAME_F_SW_I2C oled2(U8G2_R0, 19 /*SCL*/, 18/*SDA*/, U8X8_PIN_NONE);

// ------- OLED 3: Software I2C ---------
U8G2_SSD1306_128X64_NONAME_F_SW_I2C oled3(U8G2_R0, 33 /*SCL*/, 32 /*SDA*/, U8X8_PIN_NONE);

//-------- LED + Button pin declarations ---------
const int BLUE_LED_PIN = 2;
const int GREEN_LED  = 25;
const int YELLOW_LED = 26;
const int RED_LED    = 27;
const int BUTTON     = 13;

// ------------ Blue LED blink ------------
bool blueBlinkActive = false;
unsigned long blueBlinkStartTime = 0;

const unsigned long BLUE_BLINK_DURATION_MS = 80;

// ---------- Button debounce ----------    
const unsigned long DEBOUNCE_MS = 50; 
volatile int pressCount = 0;

// ---------- Timing and thresholds ----------
const unsigned long RECONNECT_INTERVAL_MS = 10000; // retry every 10 s while offline
const unsigned long SCREEN_INTERVAL_MS    = 1000; // redraw screens once per second
const int WEAK_SIGNAL_DBM = -70;  // below this, the signal counts as weak
#define GATEWAY_LATENCY_THRESHOLD 30.0
#define CLOUDFLARE_LATENCY_THRESHOLD 100.0
#define GOOGLE_LATENCY_THRESHOLD 150.0
#define DEBUG_PINGS 0

// ------------ Screen Updates -----------
unsigned long lastScreenUpdate = 0;

// ------------ Page System ---------------
int currentPage = 1;
unsigned long lastPressTime = 0;
const unsigned long AUTO_RETURN_MS = 60000;

// ------------ Health LED state machine --------------
Health lastShownHealth = UNKNOWN;

bool healthLedInitialized = false;
bool healthBlinking = false;

unsigned long blinkStartTime = 0;

const unsigned long LED_BLINK_INTERVAL_MS = 150;
const unsigned long LED_BLINK_DURATION_MS = 900;

// ---------- WiFi tracking ----------
bool wasConnected = false;
unsigned long lastReconnectAttempt = 0;
unsigned long connectedSince = 0;
int disconnectCount = 0;

// ---------- Outage tracking (Page 4, OLED 3) ----------
const int OUTAGE_HISTORY_SIZE = 3;

struct OutageRecord {
  unsigned long duration = 0;
  unsigned long endedAt = 0;
  char cause[12] = "UNKNOWN";
};

OutageRecord outageHistory[OUTAGE_HISTORY_SIZE];

unsigned long totalOutages = 0;
int outageCount = 0;
int nextOutageIndex = 0;

bool outageActive = false;
bool outageTrackingInitialized = false;

unsigned long outageStartTime = 0;
unsigned long lastOutageEndTime = 0;
unsigned long longestOutage = 0;
unsigned long uptimeStartTime = 0;

char currentOutageCause[12] = "UNKNOWN";

// ----------- Mutex protecting targetResults -----------
SemaphoreHandle_t resultsMutex;

// ------------- Ping History ---------------
const int HISTORY_SIZE = 128;
const int WINDOW = 20;

// ------------ Graph Settings ------------
const int GRAPH_SAMPLES = 60;

// ----------- Ping results struct ------------
struct PingResults{
  // Current ping / most recent
  bool pingSuccess = false;
  float latency = 0.0;
  unsigned long measuredAt = 0;

  //Lifetime ping counters
  unsigned int pingsSent = 0;
  unsigned int pingsReceived = 0;

  // HISTORY_SIZE most recent ping tracker
  // values are not shifted; oldest values are overwritten
  float history[HISTORY_SIZE] = {};
  int nextIndex = 0;
  int count = 0;

  // lifetime latency stats
  float lowestLatency = -1.0;
  float highestLatency = -1.0;

  // lifetime latency sum
  float latencySum = 0.0;
}; 

// Ping target indexes
const int GATEWAY = 0;
const int CLOUDFLARE = 1;
const int GOOGLE = 2;

// Shared results for all three targets
PingResults targetResults[3];

// =================================================================
// ======================= HELPER METHODS ==========================
// =================================================================

// --------- Turn on exactly one LED and turn the other two off ---------
void showLed(int which) {
  digitalWrite(GREEN_LED,  which == 0 ? HIGH : LOW);
  digitalWrite(YELLOW_LED, which == 1 ? HIGH : LOW);
  digitalWrite(RED_LED,    which == 2 ? HIGH : LOW);
}

// ------------ Convert WIFI connection status into text -------------
const char* statusText(wl_status_t status){
  switch(status){
    case WL_CONNECTED: return "CONNECTED";
    case WL_NO_SSID_AVAIL: return "NETWORK NOT FOUND";
    case WL_CONNECT_FAILED: return "CONNECT FAILED";
    case WL_CONNECTION_LOST: return "CONNECTION LOST";
    case WL_DISCONNECTED: return "DISCONNECTED";
    case WL_IDLE_STATUS: return "IDLE";

    default: return "UNKNOWN";
  }
}

// ----------- Convert signal strengh into words -------------
const char* signalLabel(int rssi){ // rssi is negative value; closer to zero = better signal strength
  if (rssi >= -50) return "Excellent";
  if (rssi >= -60) return "Good";
  if (rssi >= WEAK_SIGNAL_DBM) return "Fair"; //WEAK_SIGNAL_DBM declared above (-70)
  return "Poor";
}

// ----------- Convert target index into a name -----------
const char* targetName(int target) {
  switch (target) {
    case GATEWAY: return "GATEWAY";
    case CLOUDFLARE: return "CLOUDFLARE";
    case GOOGLE: return "GOOGLE";
    default: return "UNKNOWN";
  }
}

// ----------- Convert health state into text -----------
const char* healthText(Health health) {
  switch (health) {
    case HEALTHY: return "HEALTHY";
    case DEGRADED: return "DEGRADED";
    case OFFLINE: return "OFFLINE";
    case UNKNOWN:
    default: return "UNKNOWN";
  }
}

// ----------- Turn milliseconds into text like "1h 05m 09s" ------------
String formatDuration(unsigned long ms) {
  unsigned long totalSeconds = ms / 1000;
  unsigned long hours = totalSeconds / 3600;
  unsigned long minutes = (totalSeconds % 3600) / 60;
  unsigned long seconds = totalSeconds % 60;
  char buffer[20];
  snprintf(buffer, sizeof(buffer), "%luh %02lum %02lus", hours, minutes, seconds);

  return String(buffer);
}

// ----------- Compact duration formatter for Page 4 -----------
void formatCompactDuration(
  unsigned long ms,
  char* buffer,
  size_t bufferSize
) {
  unsigned long totalSeconds = ms / 1000;

  unsigned long hours = totalSeconds / 3600;
  unsigned long minutes = (totalSeconds % 3600) / 60;
  unsigned long seconds = totalSeconds % 60;

  if (hours > 0) {
    snprintf(buffer, bufferSize, "%luh %lum", hours, minutes);
  }
  else if (minutes > 0) {
    snprintf(buffer, bufferSize, "%lum %lus", minutes, seconds);
  }
  else {
    snprintf(buffer, bufferSize, "%lus", seconds);
  }
}

// ----------- Track overall network outages -----------
void updateOutageTracker() {

  Health healthSnapshot;
  Health targetSnapshot[3];

  // Safely read health information shared with pingTask
  if (xSemaphoreTake(resultsMutex, pdMS_TO_TICKS(10)) != pdTRUE) {
    return;
  }

  healthSnapshot = overallHealth;

  for (int i = 0; i < 3; i++) {
    targetSnapshot[i] = targetHealth[i];
  }

  xSemaphoreGive(resultsMutex);

  // Wait until Wi-Fi has connected at least once
  // and health has been evaluated for the first time
  if (!outageTrackingInitialized) {

    if (!wasConnected || healthSnapshot == UNKNOWN) {
      return;
    }

    outageTrackingInitialized = true;
    uptimeStartTime = millis();
  }

  // Start a new outage when health transitions to OFFLINE
  if (healthSnapshot == OFFLINE && !outageActive) {

    outageActive = true;
    outageStartTime = millis();

    const char* diagnosis = getNetworkDiagnosis(
      targetSnapshot[GATEWAY],
      targetSnapshot[CLOUDFLARE],
      targetSnapshot[GOOGLE]
    );

    if (strcmp(diagnosis, "WIFI DISCONNECTED") == 0) {
      strcpy(currentOutageCause, "WIFI");
    }
    else if (strcmp(diagnosis, "LOCAL NETWORK") == 0) {
      strcpy(currentOutageCause, "LOCAL");
    }
    else {
      strcpy(currentOutageCause, "NET");
    }
  }

  // Close the outage when health recovers
  else if (healthSnapshot != OFFLINE && outageActive) {

    unsigned long now = millis();
    unsigned long duration = now - outageStartTime;

    outageHistory[nextOutageIndex].duration = duration;
    outageHistory[nextOutageIndex].endedAt = now;

    strncpy(
      outageHistory[nextOutageIndex].cause,
      currentOutageCause,
      sizeof(outageHistory[nextOutageIndex].cause) - 1
    );

    outageHistory[nextOutageIndex].cause[
      sizeof(outageHistory[nextOutageIndex].cause) - 1
    ] = '\0';

    nextOutageIndex = (nextOutageIndex + 1) % OUTAGE_HISTORY_SIZE;

    if (outageCount < OUTAGE_HISTORY_SIZE) {
      outageCount++;
    }
    totalOutages++;

    if (duration > longestOutage) {
      longestOutage = duration;
    }

    lastOutageEndTime = now;
    outageActive = false;
  }
}

// ------------------- Calculate Rolling Stats ----------------------
void calculateStats(
  const PingResults& result,
  float& lossPercent,
  float& averageLatency,
  float& minLatency,
  float& maxLatency,
  float& jitter,
  int& consecutiveLosses,
  int& consecutiveSuccesses
) {

  //we only want samples within the graph WINDOW
  int samples = min(result.count, WINDOW);
  int lost = 0;
  int successful = 0;

  float latencySum = 0.0;
  float jitterSum = 0.0;

  int jitterPairs = 0;

  minLatency = -1.0;
  maxLatency = -1.0;
  averageLatency = -1.0;
  jitter = -1.0;

  lossPercent = 0.0;

  consecutiveLosses = 0;
  consecutiveSuccesses = 0;

  float previousLatency = -1.0;
  bool foundPrevious = false;

  // Calculate statistics over newest WINDOW samples
  for (int k = 0; k < samples; k++) {

    int idx = (result.nextIndex - 1 - k + HISTORY_SIZE)
              % HISTORY_SIZE;

    float value = result.history[idx];

    if (value < 0.0) {
      lost++;
      continue;
    }

    successful++;
    latencySum += value;

    if (minLatency < 0.0 || value < minLatency) {
      minLatency = value;
    }

    if (maxLatency < 0.0 || value > maxLatency) {
      maxLatency = value;
    }

    if (foundPrevious) {
      jitterSum += fabsf(value - previousLatency);
      jitterPairs++;
    }

    previousLatency = value;
    foundPrevious = true;
  }

  // Packet loss
  if (samples > 0) {
    lossPercent = (lost * 100.0) / samples;
  }

  // Average latency
  if (successful > 0) {
    averageLatency = latencySum / successful;
  }

  // Jitter
  if (jitterPairs > 0) {
    jitter = jitterSum / jitterPairs;
  }

  // Consecutive losses
  for (int k = 0; k < samples; k++) {

    int idx = (result.nextIndex - 1 - k + HISTORY_SIZE)
              % HISTORY_SIZE;

    if (result.history[idx] < 0.0) {
      consecutiveLosses++;
    } else {
      break;
    }
  }

  // Consecutive successes
  for (int k = 0; k < samples; k++) {

    int idx = (result.nextIndex - 1 - k + HISTORY_SIZE)
              % HISTORY_SIZE;

    if (result.history[idx] >= 0.0) {
      consecutiveSuccesses++;
    } else {
      break;
    }
  }

}

// ---------------- Target Network Health Evaluations ---------------------

Health evaluateTargetHealth(
    const PingResults& result,
    float lossPercent,
    float averageLatency,
    int consecutiveLosses,
    int consecutiveSuccesses,
    Health previousHealth,
    float latencyThreshold
) {
    if (result.count < 3 ||
        result.measuredAt == 0 ||
        millis() - result.measuredAt > 10000UL) {

      return UNKNOWN;
    }

    // Hysteresis: remain offline until 3 successes
    if (previousHealth == OFFLINE) {

      if (consecutiveSuccesses < 3) {
        return OFFLINE;
      }
    }

    // Enter offline after 3 consecutive losses
    else if (consecutiveLosses >= 3) {
      return OFFLINE;
    }

    // Degraded performance
    if (lossPercent >= 10.0 ||
        (averageLatency >= 0.0 &&
        averageLatency > latencyThreshold)) {

      return DEGRADED;
    }

    return HEALTHY;
}

// ---------------- Overall Network Health Evaluations ---------------------
const char* getNetworkDiagnosis(Health gateway, Health cloudflare, Health google);

void evaluateOverallHealth() {

  const char* diagnosis = getNetworkDiagnosis(
    targetHealth[GATEWAY],
    targetHealth[CLOUDFLARE],
    targetHealth[GOOGLE]
  );

  if (strcmp(diagnosis, "WIFI DISCONNECTED") == 0 ||
      strcmp(diagnosis, "LOCAL NETWORK") == 0 ||
      strcmp(diagnosis, "INTERNET DOWN") == 0) {

    overallHealth = OFFLINE;
  }

  else if (strcmp(diagnosis, "CHECKING") == 0) {
    overallHealth = UNKNOWN;
  }

  else if (strcmp(diagnosis, "DEGRADED") == 0 ||
           strcmp(diagnosis, "CLOUDFLARE UNREACHABLE") == 0 ||
           strcmp(diagnosis, "GOOGLE UNREACHABLE") == 0) {

    overallHealth = DEGRADED;
  }

  else {
    overallHealth = HEALTHY;
  }
}

// ----------- Overall Network Diagnosis -----------
const char* getNetworkDiagnosis(
  Health gateway,
  Health cloudflare,
  Health google
) {

  if (WiFi.status() != WL_CONNECTED) {
    return "WIFI DISCONNECTED";
  }

  if (gateway == OFFLINE) {
    return "LOCAL NETWORK";
  }

  if (cloudflare == OFFLINE && google == OFFLINE) {
    return "INTERNET DOWN";
  }

  if (gateway == UNKNOWN ||
      cloudflare == UNKNOWN ||
      google == UNKNOWN) {

    return "CHECKING";
  }

  if (cloudflare == OFFLINE) {
    return "CLOUDFLARE UNREACHABLE";
  }

  if (google == OFFLINE) {
    return "GOOGLE UNREACHABLE";
  }

  if (gateway == DEGRADED ||
      cloudflare == DEGRADED ||
      google == DEGRADED ||
      WiFi.RSSI() < WEAK_SIGNAL_DBM) {

    return "DEGRADED";
  }

  return "INTERNET OK";
}

// Print everything we know about the connection to the Serial Monitor
void printNetworkReport() {
  bool pingSuccess;
  float latency;
  unsigned long measuredAt;

  Serial.println("----- Network report -----");
  Serial.printf("Status:  %s\n", statusText(WiFi.status()));
  Serial.printf("SSID:    %s\n", WIFI_SSID);
  Serial.printf("MAC:     %s\n", WiFi.macAddress().c_str());
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("IP:      %s\n", WiFi.localIP().toString().c_str());
    Serial.printf("Gateway: %s\n", WiFi.gatewayIP().toString().c_str());
    Serial.printf("Subnet:  %s\n", WiFi.subnetMask().toString().c_str());
    Serial.printf("DNS:     %s\n", WiFi.dnsIP(0).toString().c_str());
    Serial.printf("RSSI:    %d dBm (%s)\n", (int)WiFi.RSSI(), signalLabel(WiFi.RSSI()));
    if (xSemaphoreTake(resultsMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
      pingSuccess = targetResults[GATEWAY].pingSuccess;
      latency = targetResults[GATEWAY].latency;
      measuredAt = targetResults[GATEWAY].measuredAt;

      xSemaphoreGive(resultsMutex);

      if (measuredAt == 0) {
        Serial.println("Ping:    Not measured yet");
      } else if (pingSuccess) {
        Serial.printf("Ping:    %.1f ms\n", latency);
      } else {
        Serial.println("Ping:    TIMEOUT");
      }
    }
    Serial.printf("Channel: %d\n", (int)WiFi.channel());
    Serial.printf("Connected for: %s\n", formatDuration(millis() - connectedSince).c_str());
  }
  Serial.printf("Drops:   %d\n", disconnectCount);
  Serial.println("--------------------------");
}

// ================ WIFI ===================
void startWiFi(){
  WiFi.setHostname("omair-esp-32");
  WiFi.mode(WIFI_STA); //station mode: only join network; DO NOT create one
  WiFi.setSleep(false);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  lastReconnectAttempt = millis();
  Serial.printf("Connecting to %s...\n", WIFI_SSID);
}

// check connections and disconnections and reattmpt connection if failure is present
void checkWiFi(){
  bool connected = (WiFi.status() == WL_CONNECTED);

  //connecting for the first time
  if(connected && !wasConnected){
    connectedSince = millis();
    Serial.println("WiFi connected successfully!");
    printNetworkReport();
  }

  //just disconnected
  if(!connected && wasConnected){
    disconnectCount++;
    lastReconnectAttempt = millis();
    Serial.println("WiFi connection lost!");
  }

  wasConnected = connected;

  //continues to remain disconnected. Will retry wifi connection attempt
  if(!connected && (millis() - lastReconnectAttempt) >= RECONNECT_INTERVAL_MS){
    Serial.println("Still offline. Attempting to reconnect...");
    WiFi.disconnect();
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    lastReconnectAttempt = millis();
  }
}

// Green = connected with good signal, yellow = weak signal, red = offline
void showHealthColor(Health health) {

  switch(health){

    case HEALTHY:
      showLed(0);
      break;
    
    case DEGRADED:
      showLed(1);
      break;
    
    case OFFLINE:
      showLed(2);
      break;
    
    case UNKNOWN:
    default:
      showLed(1);
      break;
  }
}

// Non-blocking health LED state machine
void updateHealthLed() {

  Health currentHealth;

  // Safely read shared health state
  if (xSemaphoreTake(resultsMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
    currentHealth = overallHealth;
    xSemaphoreGive(resultsMutex);

  } 
  else {
    return;
  }

  // First initialization: show current color without blinking
  if (!healthLedInitialized) {

    lastShownHealth = currentHealth;
    healthLedInitialized = true;
    showHealthColor(currentHealth);

    return;
  }


  // Detect a health state change
  if (currentHealth != lastShownHealth) {

      lastShownHealth = currentHealth;
      blinkStartTime = millis();
      healthBlinking = true;
  }

  // If a blink sequence is active
  if (healthBlinking) {
    unsigned long elapsed = millis() - blinkStartTime;

    // Stop blinking after three complete cycles
    if (elapsed >= LED_BLINK_DURATION_MS) {

      healthBlinking = false;
      showHealthColor(lastShownHealth);
      return;
    }

    // Alternate ON and OFF every 150 ms
    bool ledOn = ((elapsed / LED_BLINK_INTERVAL_MS) % 2) == 0;
    
    if (ledOn) {
      showHealthColor(lastShownHealth);
    } 
    else {
      // Turn all three health LEDs off
      digitalWrite(GREEN_LED, LOW);
      digitalWrite(YELLOW_LED, LOW);
      digitalWrite(RED_LED, LOW);
    }
  }
}

// ------------------ Screens ----------------------

// PAGE 1 - OLED 1: Wi-Fi connection and signal strength
void drawWifiScreen(U8G2 &d) {
  d.clearBuffer();

  // Title
  d.setFont(u8g2_font_ncenB14_tr);
  d.setCursor(0, 14);
  d.print("WI-FI");

  // Information
  d.setFont(u8g2_font_6x10_tf);

  d.setCursor(0, 27);
  d.print("Status: ");
  d.print(statusText(WiFi.status()));

  d.setCursor(0, 38);
  d.print("SSID: ");
  d.print(WIFI_SSID);

  if (WiFi.status() == WL_CONNECTED) {
    int rssi = WiFi.RSSI();

    d.setCursor(0, 49);
    d.print("Signal: ");
    d.print(rssi);
    d.print(" dBm");

    d.setCursor(0, 60);
    d.print("Quality: ");
    d.print(signalLabel(rssi));

  } else {
    d.setCursor(0, 60);
    d.print("Retrying every 10s");
  }

  d.sendBuffer();
}


// PAGE 1 - OLED 2: Network information
void drawNetworkScreen(U8G2 &d) {
  d.clearBuffer();
  
  d.setFont(u8g2_font_ncenB14_tr);
  d.setCursor(0, 14);
  d.print("NETWORK");

  d.setFont(u8g2_font_6x10_tf);

  if (WiFi.status() == WL_CONNECTED) {

    d.setCursor(0, 27);
    d.print("IP: ");
    d.print(WiFi.localIP().toString());

    d.setCursor(0, 38);
    d.print("GW: ");
    d.print(WiFi.gatewayIP().toString());

    PingResults snapshot;

    if (xSemaphoreTake(resultsMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
      snapshot = targetResults[GATEWAY];
      xSemaphoreGive(resultsMutex);

      d.setCursor(0, 49);
      d.print("Ping: ");

      if (snapshot.measuredAt == 0) {
        d.print("--");
      }
      else if (!snapshot.pingSuccess) {
        d.print("TIMEOUT");
      }
      else {
        d.print(snapshot.latency, 1);
        d.print(" ms");
      }

    } else {
      d.setCursor(0, 49);
      d.print("Ping: busy");
    }

    d.setCursor(0, 60);
    d.print("DNS: ");
    d.print(WiFi.dnsIP(0).toString());

  } else {
    d.setCursor(0, 27);
    d.print("No WiFi");

    d.setCursor(0, 49);
    d.print("Ping: no WiFi");
  }

  d.sendBuffer();
}


// PAGE 1 - OLED 3: Device information
void drawDeviceScreen(U8G2 &d) {
  d.clearBuffer();

  d.setFont(u8g2_font_ncenB14_tr);
  d.setCursor(0, 14);
  d.print("DEVICE");

  d.setFont(u8g2_font_6x10_tf);

  d.setCursor(0, 27);
  d.print(WiFi.macAddress());

  if (WiFi.status() == WL_CONNECTED) {

    d.setCursor(0, 38);
    d.print("Channel: ");
    d.print(WiFi.channel());

    d.setCursor(0, 49);
    d.print("Up Time: ");
    d.print(formatDuration(millis() - connectedSince));

  } else {

    d.setCursor(0, 38);
    d.print("Not connected");
  }

  d.setCursor(0, 60);
  d.print("Drops: ");
  d.print(disconnectCount);

  d.sendBuffer();
}

// ------------------ PAGE 2: LATENCY ------------------

void drawLatencyScreen(U8G2 &d, int target) {

  d.clearBuffer();

  // ----------- Get a safe snapshot of shared data -----------

  PingResults snapshot;
  Health healthSnapshot[3];

  if (xSemaphoreTake(resultsMutex, pdMS_TO_TICKS(10)) == pdTRUE) {

    snapshot = targetResults[target];

    for (int i = 0; i < 3; i++) {
      healthSnapshot[i] = targetHealth[i];
    }

    xSemaphoreGive(resultsMutex);

  } else {
    d.setFont(u8g2_font_6x10_tf);
    d.drawStr(0, 32, "DATA BUSY");
    d.sendBuffer();
    return;
  }

  // ----------- Calculate rolling statistics -----------

  float lossPercent;
  float averageLatency;
  float minLatency;
  float maxLatency;
  float jitter;

  int consecutiveLosses;
  int consecutiveSuccesses;

  calculateStats(
    snapshot,
    lossPercent,
    averageLatency,
    minLatency,
    maxLatency,
    jitter,
    consecutiveLosses,
    consecutiveSuccesses
  );

  // ----------- Target-specific threshold -----------

  float threshold;

  switch (target) {
    case GATEWAY:
      threshold = GATEWAY_LATENCY_THRESHOLD;
      break;

    case CLOUDFLARE:
      threshold = CLOUDFLARE_LATENCY_THRESHOLD;
      break;

    case GOOGLE:
      threshold = GOOGLE_LATENCY_THRESHOLD;
      break;

    default:
      threshold = GATEWAY_LATENCY_THRESHOLD;
      break;
  }

  // ----------- Health and diagnosis -----------

  const char* state = healthText(healthSnapshot[target]);

  const char* diagnosis = getNetworkDiagnosis(
    healthSnapshot[GATEWAY],
    healthSnapshot[CLOUDFLARE],
    healthSnapshot[GOOGLE]
  );

  // ----------- HEADER -----------

  d.setFont(u8g2_font_6x10_tf);

  d.drawStr(0, 9, targetName(target));

  int stateWidth = d.getStrWidth(state);
  d.drawStr(128 - stateWidth, 9, state);

  // ----------- LEFT: LATENCY -----------

  d.setFont(u8g2_font_logisoso20_tn);

  char latencyText[12];

  if (healthSnapshot[target] == OFFLINE) {
    strcpy(latencyText, "LOST");
  }
  else if (averageLatency >= 0.0) {
    dtostrf(averageLatency, 0, 1, latencyText);
  }
  else {
    strcpy(latencyText, "--");
  }

  int latencyWidth = d.getStrWidth(latencyText);

  d.drawStr((64 - latencyWidth) / 2, 41, latencyText);

  d.setFont(u8g2_font_6x10_tf);

  int msWidth = d.getStrWidth("ms");
  d.drawStr((64 - msWidth) / 2, 51, "ms");

  // ----------- RIGHT: STATISTICS -----------

  d.setFont(u8g2_font_5x7_tf);

  char jitterText[20];
  char lossText[20];
  char limitText[20];

  if (jitter >= 0.0) {
    snprintf(jitterText, sizeof(jitterText),
             "JIT: %.1fms", jitter);
  } else {
    snprintf(jitterText, sizeof(jitterText), "JIT: --");
  }

  snprintf(lossText, sizeof(lossText),
           "LOSS: %.0f%%", lossPercent);

  snprintf(limitText, sizeof(limitText),
           "LIMIT: %.0fms", threshold);

  d.drawStr(67, 25, jitterText);
  d.drawStr(67, 37, lossText);
  d.drawStr(67, 49, limitText);

  // ----------- FOOTER -----------

  d.setFont(u8g2_font_5x7_tf);

  int diagnosisWidth = d.getStrWidth(diagnosis);

  d.drawStr((128 - diagnosisWidth) / 2, 63, diagnosis);

  // ----------- Display -----------

  d.sendBuffer();
}

// ------------------ PAGE 3: LATENCY GRAPH ------------------

void drawGraphScreen(U8G2 &d, int target) {

  d.clearBuffer();

  // ----------- Safely copy ping history -----------
  PingResults snapshot;
  Health healthSnapshot;

  if (xSemaphoreTake(resultsMutex, pdMS_TO_TICKS(10)) == pdTRUE) {

    snapshot = targetResults[target];
    healthSnapshot = targetHealth[target];

    xSemaphoreGive(resultsMutex);

  } else {

    d.setFont(u8g2_font_6x10_tf);
    d.drawStr(0, 32, "DATA BUSY");
    d.sendBuffer();
    return;
  }

  // ----------- Target-specific latency threshold -----------
  float threshold;

  switch (target) {
    case GATEWAY:
      threshold = GATEWAY_LATENCY_THRESHOLD;
      break;

    case CLOUDFLARE:
      threshold = CLOUDFLARE_LATENCY_THRESHOLD;
      break;

    case GOOGLE:
      threshold = GOOGLE_LATENCY_THRESHOLD;
      break;

    default:
      threshold = GATEWAY_LATENCY_THRESHOLD;
      break;
  }

  // ----------- Determine displayed sample count -----------
  int samples = min(snapshot.count, GRAPH_SAMPLES);

// ----------- Find maximum successful latency -----------
  float maximumLatency = threshold;
  float recentMax = -1.0;

  for (int i = 0; i < samples; i++) {

    int index = (snapshot.nextIndex - samples + i + HISTORY_SIZE)
                % HISTORY_SIZE;

    float value = snapshot.history[index];

    if (value >= 0.0) {

      // Actual highest measured latency in displayed samples
      if (recentMax < 0.0 || value > recentMax) {
        recentMax = value;
      }

      // Used to determine graph scaling
      if (value > maximumLatency) {
        maximumLatency = value;
      }
    }
  }

  // Add headroom so the highest point isn't against the top edge
  float rawScale = maximumLatency * 1.2;

  // Round scale to a readable value
  float scaleStep;

  if (rawScale <= 50.0) {
    scaleStep = 10.0;
  }
  else if (rawScale <= 150.0) {
    scaleStep = 25.0;
  }
  else {
    scaleStep = 50.0;
  }

  float graphScale = ceilf(rawScale / scaleStep) * scaleStep;

  // ----------- Header -----------
  d.setFont(u8g2_font_6x10_tf);

  d.drawStr(0, 9, targetName(target));

  const char* state = healthText(healthSnapshot);
  int stateWidth = d.getStrWidth(state);

  d.drawStr(128 - stateWidth, 9, state);

  // ----------- Graph boundaries -----------
  const int graphLeft = 18;
  const int graphRight = 126;
  const int graphTop = 19;
  const int graphBottom = 51;

  int graphWidth = graphRight - graphLeft;
  int graphHeight = graphBottom - graphTop;

  // ----------- Horizontal grid lines and scale labels -----------
  d.setFont(u8g2_font_5x7_tf);

  // Top line
  d.drawHLine(graphLeft, graphTop, graphWidth);

  char label[12];

  snprintf(label, sizeof(label), "%.0f", graphScale);
  d.drawStr(0, graphTop + 3, label);

  // Middle line
  int middleY = graphTop + graphHeight / 2;
  d.drawHLine(graphLeft, middleY, graphWidth);

  snprintf(label, sizeof(label), "%.0f", graphScale / 2.0);
  d.drawStr(0, middleY + 3, label);

  // Bottom line
  d.drawHLine(graphLeft, graphBottom, graphWidth);
  d.drawStr(0, graphBottom + 3, "0");

  // ----------- Threshold reference line -----------
  int thresholdY = graphBottom -
      (int)((threshold / graphScale) * graphHeight);

  // Draw a dashed reference line
  for (int x = graphLeft; x < graphRight; x += 6) {
    d.drawHLine(x, thresholdY, 3);
  }

  // ----------- Draw latency history -----------
  if (samples > 0) {

    int previousX = 0;
    int previousY = 0;
    bool previousValid = false;

    for (int i = 0; i < samples; i++) {

      int index = (snapshot.nextIndex - samples + i + HISTORY_SIZE)
                  % HISTORY_SIZE;

      float value = snapshot.history[index];

      // Spread samples across the graph width
      int x;

      if (samples == 1) {
        x = graphRight;
      }
      else {
        x = graphLeft +
            (i * graphWidth) / (samples - 1);
      }

      // A negative value represents a lost ping
      if (value < 0.0) {
        previousValid = false;
        continue;
      }

      // Convert latency into a vertical pixel position
      float boundedValue = min(value, graphScale);

      int y = graphBottom -
          (int)((boundedValue / graphScale) * graphHeight);

      // Connect only adjacent successful samples.
      // A lost ping breaks the line.
      if (previousValid) {
        d.drawLine(previousX, previousY, x, y);
      }

      // Mark the sample
      d.drawPixel(x, y);

      previousX = x;
      previousY = y;
      previousValid = true;
    }
  }

  // ----------- Footer information -----------
  d.setFont(u8g2_font_5x7_tf);

  char footer[32];

  if (samples == 0 || recentMax < 0.0) {

    snprintf(footer, sizeof(footer), "Waiting for samples...");

  }
  else if (snapshot.pingSuccess) {

    snprintf(
      footer,
      sizeof(footer),
      "Now: %.1f  Max: %.1f",
      snapshot.latency,
      recentMax
    );

  }
  else {

    snprintf(
      footer,
      sizeof(footer),
      "Now: LOST  Max: %.1f",
      recentMax
    );
  }

  d.drawStr(0, 63, footer);

  d.sendBuffer();
}

// ------------------ PAGE 4: LIFETIME LATENCY ------------------

void drawLifetimeLatencyScreen(U8G2 &d) {

  d.clearBuffer();

  PingResults snapshots[3];

  // Safely copy lifetime statistics
  if (xSemaphoreTake(resultsMutex, pdMS_TO_TICKS(10)) == pdTRUE) {

    for (int i = 0; i < 3; i++) {
      snapshots[i] = targetResults[i];
    }

    xSemaphoreGive(resultsMutex);

  } else {

    d.setFont(u8g2_font_6x10_tf);
    d.drawStr(0, 32, "DATA BUSY");
    d.sendBuffer();
    return;
  }

  // Header
  d.setFont(u8g2_font_ncenB14_tr);
  d.drawStr(0, 14, "LATENCY");

  // Column labels
  d.setFont(u8g2_font_5x7_tf);
  d.drawStr(0, 27, "     MIN  AVG  MAX");

  char row[32];

  const char* names[3] = {
    "GW",
    "CF",
    "GG"
  };

  for (int i = 0; i < 3; i++) {

    float minValue = snapshots[i].lowestLatency;

    float avgValue = -1.0;
    float maxValue = snapshots[i].highestLatency;

    if (snapshots[i].pingsReceived > 0) {
      avgValue =
        snapshots[i].latencySum /
        snapshots[i].pingsReceived;
    }

    if (snapshots[i].pingsReceived == 0) {

      snprintf(row, sizeof(row),
               "%s    --    --    --", names[i]);

    } else {

      snprintf(row, sizeof(row),
               "%s  %4.1f %4.1f %4.1f",
               names[i],
               minValue,
               avgValue,
               maxValue);
    }

    d.drawStr(0, 39 + (i * 10), row);
  }

  d.sendBuffer();
}

// ------------------ PAGE 4: RELIABILITY ------------------

void drawReliabilityScreen(U8G2 &d) {

  d.clearBuffer();

  PingResults snapshots[3];

  // Safely copy ping results
  if (xSemaphoreTake(resultsMutex, pdMS_TO_TICKS(10)) == pdTRUE) {

    for (int i = 0; i < 3; i++) {
      snapshots[i] = targetResults[i];
    }

    xSemaphoreGive(resultsMutex);

  } else {

    d.setFont(u8g2_font_6x10_tf);
    d.drawStr(0, 32, "DATA BUSY");
    d.sendBuffer();
    return;
  }

  d.setFont(u8g2_font_ncenB14_tr);

  d.drawStr(0, 14, "STABILITY");

  for (int i = 0; i < 3; i++) {

    float lossPercent = 0.0;
    float average;
    float minimum;
    float maximum;
    float jitter;

    int losses;
    int successes;

    calculateStats(
      snapshots[i],
      lossPercent,
      average,
      minimum,
      maximum,
      jitter,
      losses,
      successes
    );

    // Lifetime packet loss
    if (snapshots[i].pingsSent > 0) {

      lossPercent =
        ((float)(snapshots[i].pingsSent -
                 snapshots[i].pingsReceived) /
         snapshots[i].pingsSent) * 100.0;
    }

    d.setFont(u8g2_font_5x7_tf);

    char row[32];
    char jitterText[8];

    if (jitter >= 0.0) {
      snprintf(jitterText, sizeof(jitterText),
               "%.1f", jitter);
    } else {
      strcpy(jitterText, "--");
    }

    if (snapshots[i].pingsSent == 0) {
      snprintf(row, sizeof(row),
               "%s   LOSS:--%%   JIT:--", 
               i == 0 ? "GW" : i == 1 ? "CF" : "GG");

    } else {
      snprintf(row, sizeof(row),
               "%s   LOSS:%.1f%%   JIT:%s",
               i == 0 ? "GW" : i == 1 ? "CF" : "GG",
               lossPercent,
               jitterText);
    }

    d.drawStr(0, 27 + (i * 12), row);
  }

  d.sendBuffer();
}

// ------------------ PAGE 4: OUTAGE HISTORY ------------------

void drawOutageHistoryScreen(U8G2 &d) {

  d.clearBuffer();

  unsigned long now = millis();

  d.setFont(u8g2_font_ncenB14_tr);

  d.drawStr(0, 14, "OUTAGES");

  // Current uptime
  unsigned long uptime;

  if (outageActive) {
    uptime = 0;
  }
  else if (lastOutageEndTime > 0) {
    uptime = now - lastOutageEndTime;
  }
  else if (outageTrackingInitialized) {
    uptime = now - uptimeStartTime;
  }
  else {
    uptime = 0;
  }

  d.setFont(u8g2_font_5x7_tf);

  char uptimeText[20];

  formatCompactDuration(
    uptime,
    uptimeText,
    sizeof(uptimeText)
  );

  char topRow[32];

  snprintf(topRow, sizeof(topRow),
           "UP TIME: %s", uptimeText);

  d.drawStr(0, 27, topRow);

  // Total outages and longest outage
  char longestText[20];

  formatCompactDuration(
    longestOutage,
    longestText,
    sizeof(longestText)
  );

  char statsRow[32];

  snprintf(statsRow, sizeof(statsRow),
           "TOTAL:%lu    LONG:%s",
           totalOutages,
           longestOutage > 0 ? longestText : "--");

  d.drawStr(0, 37, statsRow);

  // Divider above outage history
  d.drawHLine(0, 41, 128);

  // Most recent completed outages first
  for (int i = 0; i < OUTAGE_HISTORY_SIZE; i++) {

    if (i >= outageCount) {
      break;
    }

    int index =
      (nextOutageIndex - 1 - i + OUTAGE_HISTORY_SIZE)
      % OUTAGE_HISTORY_SIZE;

    OutageRecord record = outageHistory[index];

    unsigned long ago = now - record.endedAt;

    char agoText[16];
    char durationText[16];
    char row[32];

    formatCompactDuration(
      ago,
      agoText,
      sizeof(agoText)
    );

    formatCompactDuration(
      record.duration,
      durationText,
      sizeof(durationText)
    );

    snprintf(row, sizeof(row),
             "%s  |  %s  |  %s",
             agoText,
             durationText,
             record.cause);

    d.drawStr(0, 49 + (i * 6), row);
  }

  if (outageCount == 0) {
    d.drawStr(0, 53, "NO OUTAGES RECORDED");
  }

  d.sendBuffer();
}

// ------------------ Page Dispatcher ------------------

// One function controls what all three OLEDs display
void drawPage(int page) {

  switch (page) {

    // PAGE 1: Existing Wi-Fi information
    case 1:
      drawWifiScreen(oled1);
      drawNetworkScreen(oled2);
      drawDeviceScreen(oled3);
      break;

    // PAGE 2: Latency dashboard
    case 2:
      drawLatencyScreen(oled1, GATEWAY);
      drawLatencyScreen(oled2, CLOUDFLARE);
      drawLatencyScreen(oled3, GOOGLE);
      break;

    // PAGE 3: Live latency graphs
    case 3:
      drawGraphScreen(oled1, GATEWAY);
      drawGraphScreen(oled2, CLOUDFLARE);
      drawGraphScreen(oled3, GOOGLE);
      break;

    // PAGE 4: Lifetime statistics and outage history
    case 4:
      drawLifetimeLatencyScreen(oled1);
      drawReliabilityScreen(oled2);
      drawOutageHistoryScreen(oled3);
      break;
  }
}



// ----------------- Button ---------------------

void buttonTask(void *parameter){

  bool lastButtonReading = HIGH;  
  bool buttonState = HIGH;        
  unsigned long lastDebounceTime = 0;

  for(;;){

    bool reading = digitalRead(BUTTON);

    if (reading != lastButtonReading) {
      lastDebounceTime = millis();
      lastButtonReading = reading;
    }

    if (millis() - lastDebounceTime >= DEBOUNCE_MS && reading != buttonState) {
      buttonState = reading;
      if (buttonState == LOW) {
        pressCount++;
      }
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  } 
}

// ---------------- Ping Task -----------------
void pingTask(void *parameter) {  

  TickType_t lastWake = xTaskGetTickCount();

  for (;;) {

    // Skip pinging if Wi-Fi is disconnected
    if (WiFi.status() != WL_CONNECTED) {

      if (xSemaphoreTake(resultsMutex, portMAX_DELAY) == pdTRUE) {

        evaluateOverallHealth();

        xSemaphoreGive(resultsMutex);
      }

      vTaskDelay(pdMS_TO_TICKS(1000));

      lastWake = xTaskGetTickCount();

      continue;
    }

    #if DEBUG_PINGS
    Serial.printf("\nPing round started at: %lu ms\n", millis());
    #endif

    // Ping each target one after another

    for(int i = 0; i < 3; i++){
      bool ok = false;
      float ms = 0.0;

      switch(i){

        case GATEWAY:
          ok = Ping.ping(WiFi.gatewayIP(), 1);
          break;
        case CLOUDFLARE:
          ok = Ping.ping(IPAddress(1,1,1,1), 1);
          break;
        case GOOGLE:
          ok = Ping.ping("google.com", 1);
          break;
      }

      if(ok) {
        ms = Ping.averageTime();
      }
      
      if(xSemaphoreTake(resultsMutex, portMAX_DELAY) == pdTRUE){

        //update most recent ping
        targetResults[i].pingSuccess = ok;
        targetResults[i].measuredAt = millis();
        targetResults[i].pingsSent++;

        //store result in history
        if(ok){

          targetResults[i].latency = ms;
          targetResults[i].pingsReceived++;

          // +++++++++ update lifetime stats +++++++++++
          //min
          if (targetResults[i].pingsReceived == 1 ||
              ms < targetResults[i].lowestLatency) {
            targetResults[i].lowestLatency = ms;
          }

          //max
          if (targetResults[i].pingsReceived == 1 ||
              ms > targetResults[i].highestLatency) {
            targetResults[i].highestLatency = ms;
          }

          targetResults[i].latencySum += ms;

          // store successful latency number in history
          targetResults[i].history[targetResults[i].nextIndex] = ms;


        } else{ //if ping was not successful

          // store -1.0 to represent packet loss
          targetResults[i].history[targetResults[i].nextIndex] = -1.0;
        }

        //advance history
        targetResults[i].nextIndex = (targetResults[i].nextIndex + 1) % HISTORY_SIZE;

        //track valid entries
        if(targetResults[i].count < HISTORY_SIZE){
          targetResults[i].count++;
        }

        xSemaphoreGive(resultsMutex);
      }
    }

    // ++++++++++++++ Calculate rolling statistics and update target health ++++++++++++++

    // Temporary variables for rolling statistics
    float loss;
    float average;
    float minimum;
    float maximum;
    float jitter;

    int losses;
    int successes;
    if (xSemaphoreTake(resultsMutex, portMAX_DELAY) == pdTRUE) {

      // +++++++++++ GATEWAY Calculations +++++++++++++
      calculateStats(
        targetResults[GATEWAY],
        loss,
        average,
        minimum,
        maximum,
        jitter,
        losses,
        successes
      );

      targetHealth[GATEWAY] = evaluateTargetHealth(
        targetResults[GATEWAY],
        loss,
        average,
        losses,
        successes,
        targetHealth[GATEWAY],
        GATEWAY_LATENCY_THRESHOLD
      );

      // +++++++++++ CLOUDFLARE Calculations +++++++++++
      calculateStats(
        targetResults[CLOUDFLARE],
        loss,
        average,
        minimum,
        maximum,
        jitter,
        losses,
        successes
      );

      targetHealth[CLOUDFLARE] = evaluateTargetHealth(
        targetResults[CLOUDFLARE],
        loss,
        average,
        losses,
        successes,
        targetHealth[CLOUDFLARE],
        CLOUDFLARE_LATENCY_THRESHOLD
      );

      // +++++++++++ GOOGLE Calculations +++++++++++
      calculateStats(
        targetResults[GOOGLE],
        loss,
        average,
        minimum,
        maximum,
        jitter,
        losses,
        successes
      );

      targetHealth[GOOGLE] = evaluateTargetHealth(
        targetResults[GOOGLE],
        loss,
        average,
        losses,
        successes,
        targetHealth[GOOGLE],
        GOOGLE_LATENCY_THRESHOLD
      );

      evaluateOverallHealth();

      xSemaphoreGive(resultsMutex);
    }
    
    // 2 second delay before starting next round
    vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(2000));
  }
}

// ========================================
// =============== SETUP ==================
// ========================================

void setup() {
  Serial.begin(115200);

  //Initialize LED Pins
  pinMode(GREEN_LED, OUTPUT);
  pinMode(YELLOW_LED, OUTPUT);
  pinMode(RED_LED, OUTPUT);
  pinMode(BUTTON, INPUT_PULLUP);
  pinMode(BLUE_LED_PIN, OUTPUT);

  //create button task on core 1, priority 2
  xTaskCreatePinnedToCore(buttonTask, "button", 2048, NULL, 2, NULL, 1);

  // Self-test: light each LED for half a second
  for (int i = 0; i < 3; i++) {
    showLed(i);
    delay(500);
  }

  // ------------ Initialize OLED 1 --------------
  oled1.setBusClock(400000);
  oled1.begin();

  // ------------- Initialize OLED 2 ---------------
  oled2.begin();

  // ------------ Initialize OLED 3; software I2C -------------
  oled3.begin();

  // ----------- Start WiFi -------------
  startWiFi();

  // Ping mutex
  resultsMutex = xSemaphoreCreateMutex();

  if (resultsMutex == NULL){
    Serial.println("ERROR: Failed to create results mutex!");
    
    //delay 1 second after NULL
    while(true){
      delay(1000);
    }
  }

  // Create ping task on core 0, priority 1
  xTaskCreatePinnedToCore(pingTask, "ping", 8192, NULL, 1, NULL, 0);
}


// ============================================
// =================== LOOP ===================
// ============================================

void loop() {

  static int handledPresses = 0;

  // ----------- Handle button presses -----------
  while (pressCount > handledPresses) {

    // Cycle through pages: 1 -> 2 -> 3 -> 4 -> 1
    currentPage = currentPage % 4 + 1;

    // Record the time of this press
    lastPressTime = millis();

    // Start blue LED pulse
    digitalWrite(BLUE_LED_PIN, HIGH);
    blueBlinkStartTime = millis();
    blueBlinkActive = true;

    // Redraw all three screens immediately
    drawPage(currentPage);

    // Reset the normal screen refresh timer
    lastScreenUpdate = millis();

    handledPresses++;
  }

  // ----------- Blue LED pulse -----------
  if (blueBlinkActive && millis() - blueBlinkStartTime >= BLUE_BLINK_DURATION_MS) {
    digitalWrite(BLUE_LED_PIN, LOW);
    blueBlinkActive = false;
  }

  // ----------- Wi-Fi and health monitoring -----------
  checkWiFi();
  updateHealthLed();
  updateOutageTracker();

  // ----------- Auto-return to Page 1 -----------
  if (currentPage != 1 && millis() - lastPressTime >= AUTO_RETURN_MS) {
    currentPage = 1;
    drawPage(currentPage);
    lastScreenUpdate = millis();
  }

  // ----------- Normal screen refresh -----------
  if (millis() - lastScreenUpdate >= SCREEN_INTERVAL_MS) {
    lastScreenUpdate = millis();
    drawPage(currentPage);
  }

  delay(1);
}
