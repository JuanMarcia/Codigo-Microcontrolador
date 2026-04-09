#include <ModbusMaster.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>

// --- CONFIGURACIÓN BLE ---
#define SERVICE_UUID        "4fafc201-1fb5-459e-8fcc-c5c9c331914b"
#define CHARACTERISTIC_UUID "beb5483e-36e1-4688-b7f5-ea07361b26a8"

BLECharacteristic *pCharacteristic;
BLEServer *pServer; 
bool deviceConnected = false;
bool oldDeviceConnected = false;

class MyServerCallbacks: public BLEServerCallbacks {
    void onConnect(BLEServer* pServer) {
      deviceConnected = true;
      Serial.println(">>> App Conectada");
    };
    void onDisconnect(BLEServer* pServer) {
      deviceConnected = false;
      Serial.println(">>> App Desconectada");
    }
};

// --- CONFIGURACIÓN MODBUS ---
static const int RXD2 = 16;
static const int TXD2 = 17;
HardwareSerial RS485Serial(2);
ModbusMaster node;

bool readReg(uint16_t reg, uint8_t qty) {
  uint8_t r = node.readHoldingRegisters(reg, qty);
  return (r == node.ku8MBSuccess);
}

void setup() {
  Serial.begin(115200);
  RS485Serial.begin(9600, SERIAL_8N1, RXD2, TXD2);
  node.begin(1, RS485Serial);

  BLEDevice::init("ESP32_Soil_Sensor"); 
  pServer = BLEDevice::createServer();
  pServer->setCallbacks(new MyServerCallbacks());
  
  BLEService *pService = pServer->createService(SERVICE_UUID);
  pCharacteristic = pService->createCharacteristic(
                      CHARACTERISTIC_UUID,
                      BLECharacteristic::PROPERTY_READ   |
                      BLECharacteristic::PROPERTY_NOTIFY |
                      BLECharacteristic::PROPERTY_INDICATE
                    );

  pCharacteristic->addDescriptor(new BLE2902());
  pService->start();

  BLEAdvertising *pAdvertising = BLEDevice::getAdvertising();
  pAdvertising->addServiceUUID(SERVICE_UUID);
  pAdvertising->setScanResponse(true);
  pAdvertising->setMinPreferred(0x06);  
  pAdvertising->setMinPreferred(0x12);
  BLEDevice::startAdvertising();

  Serial.println("Sistema listo con Humedad Calibrada.");
}

void loop() {
  if (!deviceConnected && oldDeviceConnected) {
      delay(500);
      pServer->startAdvertising();
      oldDeviceConnected = deviceConnected;
  }
  
  if (deviceConnected && !oldDeviceConnected) {
      oldDeviceConnected = deviceConnected;
  }

  float hum = 0, temp = 0, ec = 0, ph = 0;
  int n = 0, p = 0, k = 0;

  if (readReg(0x0012, 2)) {
    float valorCrudo = node.getResponseBuffer(0) / 10.0;
    
    if (valorCrudo <= 22.5) {
      hum = valorCrudo * 2.2; 
    } 
    else {
      hum = 49.5 + (valorCrudo - 22.5) * (50.5 / 77.5);
    }

    if (hum > 100.0) hum = 100.0;
    if (hum < 0.0) hum = 0.0;

    temp = (int16_t)node.getResponseBuffer(1) / 10.0;
  }

  if (readReg(0x0015, 1)) ec = (float)node.getResponseBuffer(0);
  if (readReg(0x0006, 1)) ph = node.getResponseBuffer(0) / 100.0;
  if (readReg(0x001E, 3)) {
    n = node.getResponseBuffer(0);
    p = node.getResponseBuffer(1);
    k = node.getResponseBuffer(2);
  }

  String dataString = String(hum, 1) + "," + String(temp, 1) + "," + 
                      String(ec, 0) + "," + String(ph, 2) + "," + 
                      String(n) + "," + String(p) + "," + String(k);

  if (deviceConnected) {
    pCharacteristic->setValue(dataString.c_str());
    pCharacteristic->notify();
    Serial.println("Enviado (Calibrado): " + dataString);
  } else {
    Serial.println("Local (Ajuste Hum): " + String(hum, 1) + "% | Original: " + String(node.getResponseBuffer(0)/10.0, 1) + "%");
  }

  delay(2000); 
}