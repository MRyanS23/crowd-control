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
#define PIR_PIN 32

DHT dht(DHTPIN, DHTTYPE);

// ======================
// FIREBASE OBJECT
// ======================
FirebaseData fbdo;
FirebaseAuth auth;
FirebaseConfig config;

bool signupOK = false;

// ======================
// PIR
// ======================
int motionCount = 0;
int lastPirState = LOW;

// ======================
// TIMER
// ======================
unsigned long lastRead = 0;
const unsigned long interval = 30000; // 30 detik

void setup()
{
  Serial.begin(115200);
  delay(3000);

  Serial.println("MASUK SETUP");
  dht.begin();

  pinMode(PIR_PIN, INPUT);

  analogReadResolution(12);

  Serial.println();
  Serial.println("================================");
  Serial.println("MONITORING KANTIN");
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

  if (Firebase.signUp(&config, &auth, "", ""))
  {
    Serial.println("Firebase SignUp OK");
    signupOK = true;
  }
  else
  {
    Serial.printf("Firebase SignUp Error: %s\n",
                  config.signer.signupError.message.c_str());
  }

  Firebase.begin(&config, &auth);
  Firebase.reconnectWiFi(true);

  Serial.println("Firebase Ready");
}

void loop()
{
  // ======================
  // PIR
  // ======================
  int currentPirState = digitalRead(PIR_PIN);

  if (currentPirState == HIGH && lastPirState == LOW)
  {
    motionCount++;
    Serial.println(">> Gerakan Terdeteksi");
  }

  lastPirState = currentPirState;

  // ======================
  // KIRIM DATA
  // ======================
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
    // Kualitas Udara
    // ======================
    String kualitasUdara;

    if (mqValue < 2500)
      kualitasUdara = "Baik";
    else if (mqValue < 2700)
      kualitasUdara = "Sedang";
    else
      kualitasUdara = "Buruk";

    // ======================
    // Aktivitas
    // ======================
    String aktivitas;

    if (motionCount <= 2)
      aktivitas = "Sepi";
    else if (motionCount <= 5)
      aktivitas = "Sedang";
    else
      aktivitas = "Ramai";

    // ======================
    // SERIAL MONITOR
    // ======================
    Serial.println();
    Serial.println("==============================");

    Serial.print("Suhu       : ");
    Serial.println(suhu);

    Serial.print("Kelembaban : ");
    Serial.println(kelembaban);

    Serial.print("MQ Value   : ");
    Serial.println(mqValue);

    Serial.print("Udara      : ");
    Serial.println(kualitasUdara);

    Serial.print("Gerakan    : ");
    Serial.println(motionCount);

    Serial.print("Aktivitas  : ");
    Serial.println(aktivitas);

    // ======================
    // FIREBASE JSON
    // ======================
    FirebaseJson json;

    json.set("suhu", suhu);
    json.set("kelembaban", kelembaban);

    json.set("mq_value", mqValue);
    json.set("kualitas_udara", kualitasUdara);

    json.set("jumlah_gerakan", motionCount);
    json.set("aktivitas", aktivitas);

    time_t now = time(nullptr);

    struct tm *timeinfo = localtime(&now);

    char timestamp[25];

    strftime(timestamp,
         sizeof(timestamp),
         "%Y-%m-%d %H:%M:%S",
         timeinfo);

    json.set("node_id", "node2"); 
    json.set("sensor_gas", "MQ135");
    json.set("timestamp", timestamp);

    // ======================
    // DATA TERBARU
    // ======================
    if (Firebase.ready() && signupOK)
    {
      if (Firebase.RTDB.setJSON(&fbdo,
                                "/kantin/node2/latest",
                                &json))
      {
        Serial.println("Latest data terkirim");
      }
      else
      {
        Serial.print("Firebase Error: ");
        Serial.println(fbdo.errorReason());
      }

      // ======================
      // SIMPAN HISTORI
      // ======================
      if (Firebase.RTDB.pushJSON(&fbdo,
                                 "/kantin/node2/log",
                                 &json))
      {
        Serial.println("History tersimpan");
      }
      else
      {
        Serial.print("History Error: ");
        Serial.println(fbdo.errorReason());
      }
    }

    Serial.println("==============================");

    motionCount = 0;
  }
}