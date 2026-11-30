#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include <AS5600.h>
#include <Adafruit_MLX90614.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>

// Pines de conexión según tu placa NodeMCU ESP-32S
#define SD_CS_PIN      5   // Pin P5 -> CS MicroSD
#define BRAKE_PIN      4   // Pin P4 -> Sensor digital freno (opcional)
#define I2C_SDA       21   // Pin P21 -> SDA compartido (AS5600 y MLX90614)
#define I2C_SCL       22   // Pin P22 -> SCL compartido (AS5600 y MLX90614)

// UUIDs Bluetooth BLE para GPS desde el teléfono Android
#define SERVICE_UUID        "4fafc201-1fb5-459e-8fcc-c5c9c331914b"
#define CHARACTERISTIC_UUID "beb5483e-36e1-4688-b7f5-ea07361b26a8"

AS5600 as5600;
Adafruit_MLX90614 mlx = Adafruit_MLX90614();

String gpsTimestamp = "00:00:00.000";
String gpsLat = "0.00000";
String gpsLon = "0.00000";
String gpsSpeed = "0.0";

unsigned long lastLogTime = 0;
const unsigned long logInterval = 100; // Guarda datos cada 100 ms (10 Hz)
const char* csvFileName = "/datos_conduccion.csv";

class MyCallbacks: public BLECharacteristicCallbacks {
    void onWrite(BLECharacteristic *pCharacteristic) {
      String rxValue = pCharacteristic->getValue().c_str();
      if (rxValue.length() > 0) {
        int c1 = rxValue.indexOf(',');
        int c2 = rxValue.indexOf(',', c1 + 1);
        int c3 = rxValue.indexOf(',', c2 + 1);
        if (c1 > 0 && c2 > c1 && c3 > c2) {
          gpsTimestamp = rxValue.substring(0, c1);
          gpsLat       = rxValue.substring(c1 + 1, c2);
          gpsLon       = rxValue.substring(c2 + 1, c3);
          gpsSpeed     = rxValue.substring(c3 + 1);
        }
      }
    }
};

void setup() {
  Serial.begin(115200);
  delay(1000);
  pinMode(BRAKE_PIN, INPUT_PULLDOWN);

  Wire.begin(I2C_SDA, I2C_SCL);

  // Iniciar Sensor Angular AS5600
  as5600.begin();
  if (as5600.isConnected()) {
    Serial.println("[OK] AS5600 detectado.");
  } else {
    Serial.println("[ERROR] AS5600 no responde en P21/P22.");
  }

  // Iniciar Sensor Temperatura IR MLX90614
  if (mlx.begin()) {
    Serial.println("[OK] MLX90614 detectado.");
  } else {
    Serial.println("[ERROR] MLX90614 no responde en P21/P22.");
  }

  // Iniciar MicroSD
  if (!SD.begin(SD_CS_PIN)) {
    Serial.println("[ERROR] MicroSD no detectada (revisa formato FAT32 y cables).");
    while (1);
  }
  Serial.println("[OK] MicroSD lista.");

  // Crear archivo CSV con encabezados
  if (!SD.exists(csvFileName)) {
    File file = SD.open(csvFileName, FILE_WRITE);
    if (file) {
      file.println("Timestamp,Latitude,Longitude,Speed_kmh,SteeringAngle_deg,BrakeTemp_C,BrakeStatus");
      file.close();
    }
  }

  // Iniciar Bluetooth BLE
  BLEDevice::init("ESP32_Autotronica_Logger");
  BLEServer *pServer = BLEDevice::createServer();
  BLEService *pService = pServer->createService(SERVICE_UUID);
  BLECharacteristic *pCharacteristic = pService->createCharacteristic(
                                         CHARACTERISTIC_UUID,
                                         BLECharacteristic::PROPERTY_WRITE
                                       );
  pCharacteristic->setCallbacks(new MyCallbacks());
  pService->start();
  BLEAdvertising *pAdvertising = BLEDevice::getAdvertising();
  pAdvertising->start();
  Serial.println("[OK] Bluetooth BLE activo.");
}

void loop() {
  unsigned long currentMillis = millis();

  if (currentMillis - lastLogTime >= logInterval) {
    lastLogTime = currentMillis;

    String currentTime = (gpsTimestamp == "00:00:00.000") ? String(currentMillis / 1000.0, 3) : gpsTimestamp;

    float steeringAngle = as5600.rawAngle() * AS5600_RAW_TO_DEGREES;
    float brakeTemp = mlx.readObjectTempC();
    int brakeStatus = digitalRead(BRAKE_PIN);

    String dataRow = currentTime + "," +
                     gpsLat + "," +
                     gpsLon + "," +
                     gpsSpeed + "," +
                     String(steeringAngle, 1) + "," +
                     String(brakeTemp, 1) + "," +
                     String(brakeStatus);

    File file = SD.open(csvFileName, FILE_APPEND);
    if (file) {
      file.println(dataRow);
      file.close();
      Serial.println(dataRow);
    } else {
      Serial.println("[ERROR] No se pudo escribir en la SD.");
    }
  }
}