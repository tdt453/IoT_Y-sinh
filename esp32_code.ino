#include <WiFi.h>
#include <HTTPClient.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

const char* ssid = "Hi";
const char* password = "12345678";
const char* discord_webhook = "https://discord.com/api/webhooks/1490929338131152898/Lt99nQufRf65L0lbzyOPMF7VzglANHHjLJRFQxA8b3D_ECjfJv_nANIGcVVhZOG-Xkha";
const char* mqtt_server = "thingsboard.cloud";
const char* token = "DVgFhQL20Q8HOiCSxFUo";

#define RX_PIN 7
#define TX_PIN 6
HardwareSerial STM32_Serial(1);
Adafruit_SSD1306 display(128, 64, &Wire, -1);
WiFiClient espClient;
PubSubClient client(espClient);

float bpm = 0, sys = 0, dia = 0;
int alert = 0;
unsigned long lastDiscordTime = 0;

void updateOLED(float b, float s, float d, int a) {
  display.clearDisplay();
  display.setTextSize(1); display.setTextColor(WHITE);
  display.setCursor(15, 0); display.print("KMA SMART HOSPITAL");
  display.drawLine(0, 10, 128, 10, WHITE);
  display.setTextSize(2); display.setCursor(0, 16); display.printf("TIM:%3.0f", b);
  display.setCursor(0, 36);
  if (s > 0) display.printf("HA :%3.0f/%2.0f", s, d);
  else { display.setTextSize(1); display.print("HA : DAT TAY DE DO"); display.setTextSize(2); }
  display.setTextSize(1); display.setCursor(0, 56);
  if (a == 1) { display.fillRect(0, 55, 128, 9, WHITE); display.setTextColor(BLACK, WHITE); display.print("  !!! NGUY HIEM !!!  "); }
  else if (s == 0) { display.setTextColor(WHITE); display.print("  DANG GIAM SAT TIM  "); }
  else { display.setTextColor(WHITE); display.print("   TINH TRANG: TOT   "); }
  display.display();
}

void setup() {
  Serial.begin(115200);
  STM32_Serial.begin(115200, SERIAL_8N1, RX_PIN, TX_PIN);
  Wire.begin(8, 9);
  display.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) delay(500);
  client.setServer(mqtt_server, 1883);
}

void loop() {
  if (!client.connected()) client.connect("ESP32_Medical", token, NULL);
  client.loop();
  if (STM32_Serial.available()) {
    String data = STM32_Serial.readStringUntil('\n');
    if (data.startsWith("*") && data.endsWith("#")) {
      String clean = data.substring(1, data.length() - 1);
      int c1 = clean.indexOf(','), c2 = clean.indexOf(',', c1 + 1), c3 = clean.indexOf(',', c2 + 1);
      bpm = clean.substring(0, c1).toFloat();
      sys = clean.substring(c1+1, c2).toFloat();
      dia = clean.substring(c2+1, c3).toFloat();
      alert = clean.substring(c3+1).toInt();
      updateOLED(bpm, sys, dia, alert);
      
      JsonDocument doc; doc["bpm"] = bpm; doc["sys"] = sys; doc["dia"] = dia; doc["alert"] = alert;
      char buf[128]; serializeJson(doc, buf);
      client.publish("v1/devices/me/telemetry", buf);

      // --- LOGIC GỬI DISCORD THÔNG MINH ---
      if (alert == 1 && (millis() - lastDiscordTime > 60000)) {
        String msg = "🚨 **CANH BAO SUC KHOE** 🚨\\n";
        if (bpm > 135 || bpm < 45) msg += "🫀 TIM BAT THUONG: `" + String(bpm, 1) + " BPM`\\n";
        else msg += "🫀 TIM: `" + String(bpm, 1) + " BPM` (On dinh)\\n";

        if (sys > 0) {
            msg += "🩸 HA: `" + String(sys, 1) + "/" + String(dia, 1) + " mmHg`";
            if (sys > 150 || sys < 80) msg += " (NGUY HIEM)";
        } else msg += "🩸 HA: `Chua do (Chua cham tay)`";

        HTTPClient http; http.begin(discord_webhook); http.addHeader("Content-Type", "application/json");
        http.POST("{\"content\": \"" + msg + "\"}"); http.end();
        lastDiscordTime = millis();
      }
    }
  }
}