#include <WiFi.h>
#include <Firebase_ESP_Client.h>
#include <DHT.h>
#include <time.h>

#include "addons/TokenHelper.h"
#include "addons/RTDBHelper.h"

// ======================
// WIFI
// ======================
#define WIFI_SSID "Kantin USM"
#define WIFI_PASSWORD ""

// ======================
// FIREBASE
// ======================
#define API_KEY "AIzaSyBJLf6pJsrwB9CRj3DkSPiFrVWredqY6Jw"
#define DATABASE_URL "crowdcontrolmonitoring-default-rtdb.asia-southeast1.firebasedatabase.app"

// ======================
// SENSOR
// ======================
#define DHTPIN 4
#define DHTTYPE DHT22

#define MQ_PIN 34
#define RELAY_PIN 18

DHT dht(DHTPIN, DHTTYPE);

// ======================
// FIREBASE
// ======================
FirebaseData fbdo;
FirebaseAuth auth;
FirebaseConfig config;

bool signupOK = false;

// ======================
// TIMER
// ======================
unsigned long lastRead = 0;
const unsigned long interval = 300000; // 5 menit

// ======================
// RELAY
// ======================
bool relayState = false;

// ======================
// CHANGE DETECTION
// ======================
float lastSuhu = -999;
int lastMQ = -999;
bool lastRelayState = false;

const float SUHU_THRESHOLD = 1.0;
const int MQ_THRESHOLD = 100;

// ======================
// WIFI RECONNECT
// ======================
void reconnectWiFi()
{
  if (WiFi.status() == WL_CONNECTED)
    return;

  Serial.println();
  Serial.println("WiFi Terputus!");
  Serial.println("Mencoba Reconnect...");

  WiFi.disconnect();
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  unsigned long startAttempt = millis();

  while (WiFi.status() != WL_CONNECTED &&
         millis() - startAttempt < 30000)
  {
    Serial.print(".");
    delay(500);
  }

  if (WiFi.status() == WL_CONNECTED)
  {
    Serial.println();
    Serial.println("WiFi Tersambung Lagi");
    Serial.print("IP: ");
    Serial.println(WiFi.localIP());
  }
  else
  {
    Serial.println();
    Serial.println("Reconnect Gagal");
  }
}

void setup()
{
  Serial.begin(115200);
  delay(3000);

  dht.begin();

  pinMode(RELAY_PIN, OUTPUT);
  digitalWrite(RELAY_PIN, LOW);

  analogReadResolution(12);

  Serial.println();
  Serial.println("================================");
  Serial.println("NODE 1 - MONITORING KANTIN");
  Serial.println("================================");

  // ======================
  // WIFI
  // ======================
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  Serial.print("Menghubungkan WiFi");

  while (WiFi.status() != WL_CONNECTED)
  {
    Serial.print(".");
    delay(500);
  }

  Serial.println();
  Serial.println("WiFi Terhubung");
  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());

  // ======================
  // NTP
  // ======================
  configTime(7 * 3600, 0, "pool.ntp.org");

  Serial.print("Sinkronisasi Waktu");

  time_t now = time(nullptr);

  while (now < 100000)
  {
    Serial.print(".");
    delay(500);
    now = time(nullptr);
  }

  Serial.println();
  Serial.println("Waktu Sinkron");

  // ======================
  // FIREBASE
  // ======================
  config.api_key = API_KEY;
  config.database_url = DATABASE_URL;
  config.timeout.serverResponse = 15000;

  if (Firebase.signUp(&config, &auth, "", ""))
  {
    signupOK = true;
    Serial.println("Firebase SignUp OK");
  }
  else
  {
    Serial.printf("Firebase Error: %s\n",
                  config.signer.signupError.message.c_str());
  }

  Firebase.begin(&config, &auth);
  Firebase.reconnectWiFi(true);
  fbdo.setResponseSize(4096);

  Serial.println("Firebase Ready");
}

void loop()
{
  reconnectWiFi();

  if (millis() - lastRead >= interval)
  {
    lastRead = millis();

    float suhu = dht.readTemperature();
    float kelembaban = dht.readHumidity();

    if (isnan(suhu) || isnan(kelembaban))
    {
      Serial.println("DHT22 Gagal Dibaca");
      return;
    }

    int mqValue = analogRead(MQ_PIN);

    // ======================
    // KUALITAS UDARA
    // ======================
    String kualitasUdara;

    if (mqValue < 2500)
      kualitasUdara = "Baik";
    else if (mqValue < 3000)
      kualitasUdara = "Sedang";
    else
      kualitasUdara = "Buruk";

    // ======================
    // FUZZY SEDERHANA
    // ======================
    if ((suhu > 32 && mqValue > 2500) ||
        suhu > 35 ||
        mqValue > 3000)
    {
      relayState = true;
      digitalWrite(RELAY_PIN, HIGH);
    }
    else
    {
      relayState = false;
      digitalWrite(RELAY_PIN, LOW);
    }

    // ======================
    // CHANGE DETECTION
    // ======================
    bool significantChange =
        abs(suhu - lastSuhu) >= SUHU_THRESHOLD ||
        abs(mqValue - lastMQ) >= MQ_THRESHOLD ||
        relayState != lastRelayState;

    // ======================
    // TIMESTAMP
    // ======================
    time_t now = time(nullptr);

    struct tm *timeinfo = localtime(&now);

    char timestamp[25];

    strftime(timestamp,
             sizeof(timestamp),
             "%Y-%m-%d %H:%M:%S",
             timeinfo);

    // ======================
    // UPTIME
    // ======================
    float uptimeJam = millis() / 3600000.0;

    // ======================
    // SERIAL MONITOR
    // ======================
    Serial.println();
    Serial.println("==============================");

    Serial.print("Uptime Jam : ");
    Serial.println(uptimeJam, 2);

    Serial.print("RSSI       : ");
    Serial.println(WiFi.RSSI());

    Serial.print("Suhu       : ");
    Serial.println(suhu);

    Serial.print("Kelembaban : ");
    Serial.println(kelembaban);

    Serial.print("MQ135      : ");
    Serial.println(mqValue);

    Serial.print("Udara      : ");
    Serial.println(kualitasUdara);

    Serial.print("Relay      : ");
    Serial.println(relayState ? "ON" : "OFF");

    // ======================
    // JSON
    // ======================
    FirebaseJson json;

    json.set("node_id", "node1");
    json.set("sensor_gas", "MQ135");

    json.set("suhu", suhu);
    json.set("kelembaban", kelembaban);

    json.set("mq_value", mqValue);
    json.set("kualitas_udara", kualitasUdara);

    json.set("relay", relayState ? "ON" : "OFF");

    json.set("uptime_jam", uptimeJam);

    json.set("timestamp", timestamp);

    // ======================
    // FIREBASE
    // ======================
    if (WiFi.status() != WL_CONNECTED)
    {
      Serial.println("WiFi Tidak Terhubung");
      return;
    }

    Serial.print("Firebase Ready : ");
    Serial.println(Firebase.ready());

    Serial.print("WiFi Status    : ");
    Serial.println(WiFi.status());
    
    if (Firebase.ready() && signupOK)
    {
      // LATEST SELALU UPDATE
      if (Firebase.RTDB.setJSON(
              &fbdo,
              "/kantin/node1/latest",
              &json))
      {
        Serial.println("Latest data terkirim");
      }
      else
      {
        Serial.print("Firebase Error: ");
        Serial.println(fbdo.errorReason());
      }

      // LOG HANYA JIKA BERUBAH
      if (significantChange)
      {
        if (Firebase.RTDB.pushJSON(
                &fbdo,
                "/kantin/node1/log",
                &json))
        {
          Serial.println("History tersimpan");
        }
        else
        {
          Serial.print("History Error: ");
          Serial.println(fbdo.errorReason());
        }

        lastSuhu = suhu;
        lastMQ = mqValue;
        lastRelayState = relayState;
      }
      else
      {
        Serial.println("Tidak ada perubahan signifikan");
      }
    }
    else
    {
      Serial.println("Firebase Tidak Ready");
    }

    Serial.println("==============================");
  }
}