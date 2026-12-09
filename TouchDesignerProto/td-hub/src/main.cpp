#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_arduino_version.h>
#include "packet.h"


#define SIMULATE_IR   false   
#define SIMULATE_ATOM false  

#define BOOT_BTN_PIN     0   // Built-in BOOT button
#define IR_PIN           13  // HC-SR501 OUT pin
#define IR_INTERVAL_MS   40  // 25 Hz
#define ATOM_INTERVAL_MS 20  // 50 Hz

#define MAX_NODES 6
ImuPacket incomingPackets[MAX_NODES];
volatile bool packetReady[MAX_NODES] = {false};
portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

unsigned long lastIrSend = 0;
unsigned long lastSimAtomSend = 0;

#if ESP_ARDUINO_VERSION_MAJOR >= 3
void onRecv(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
#else
void onRecv(const uint8_t *mac, const uint8_t *data, int len) {
#endif
  if (len != sizeof(ImuPacket)) return;

  ImuPacket temp;
  memcpy(&temp, data, sizeof(temp));

  if (temp.nodeId < MAX_NODES) {
    portENTER_CRITICAL(&mux);
    incomingPackets[temp.nodeId] = temp;
    packetReady[temp.nodeId] = true;
    portEXIT_CRITICAL(&mux);
  }
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  pinMode(BOOT_BTN_PIN, INPUT_PULLUP);
  pinMode(IR_PIN, INPUT);

  WiFi.mode(WIFI_STA);
  WiFi.disconnect();

  if (esp_now_init() != ESP_OK) {
    Serial.println("ESP-NOW init failed");
    return;
  }
  esp_now_register_recv_cb(onRecv);
  Serial.println("Hub ready");
}

void loop() {
  unsigned long now = millis();

  // 1. Wireless AtomS3 IMU data (8-column CSV -> partner's 'nodes' table + shake check)
  if (SIMULATE_ATOM) {
    if (now - lastSimAtomSend >= ATOM_INTERVAL_MS) {
      lastSimAtomSend = now;
      float t = now / 1000.0f;
      // Gentle motion so sunlight moves without falsely firing shake detection
      float ax = sinf(t * 1.2f) * 0.3f;
      float ay = cosf(t * 0.9f) * 0.3f;
      float az = 1.0f;
      float gx = sinf(t * 2.0f) * 30.0f;

      Serial.printf("1,%lu,%.3f,%.3f,%.3f,%.3f,0.000,0.000\n", now, ax, ay, az, gx);
    }
  } else {
    for (int i = 0; i < MAX_NODES; i++) {
      if (packetReady[i]) {
        ImuPacket p;
        portENTER_CRITICAL(&mux);
        p = incomingPackets[i];
        packetReady[i] = false;
        portEXIT_CRITICAL(&mux);

        Serial.printf("%u,%lu,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f\n",
                      p.nodeId, (unsigned long)p.timestamp,
                      p.accel[0], p.accel[1], p.accel[2],
                      p.gyro[0], p.gyro[1], p.gyro[2]);
      }
    }
  }

  // 2. Hub PIR motion sensor (2-column CSV: IR,0 or IR,1)
  if (now - lastIrSend >= IR_INTERVAL_MS) {
    lastIrSend = now;
    int proxVal = SIMULATE_IR
      ? ((digitalRead(BOOT_BTN_PIN) == LOW) ? 1 : 0)
      : ((digitalRead(IR_PIN) == HIGH) ? 1 : 0);

    Serial.printf("IR,%d\n", proxVal);
  }
}