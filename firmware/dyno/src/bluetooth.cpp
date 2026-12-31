#include "bluetooth.h"

#include <NimBLEDevice.h>
#include <esp_mac.h>

// The Racing Club offers devices whose names start like this.
#define NAME "Dyno-%02X%02X"
// Lap timers use …CCA9A, the race display …CCA9D, readers and lap counters …CCA9E, the starting light …CCA9F.
#define SERVICE_UUID "6E400001-B5A3-F393-E0A9-E50E24DCCA9C"
#define RX_UUID "6E400002-B5A3-F393-E0A9-E50E24DCCA9C"
#define TX_UUID "6E400003-B5A3-F393-E0A9-E50E24DCCA9C"
#define WAITING_MAX 8

static QueueHandle_t commands;
static NimBLECharacteristic *tx;
static volatile bool connected;
static volatile uint16_t peer;

class ServerEvents : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer *, NimBLEConnInfo &info) override {
    peer = info.getConnHandle();
    connected = true;
  }
  void onDisconnect(NimBLEServer *, NimBLEConnInfo &, int) override { connected = false; }
};

// Only stores the command; the loop carries it out.
class RxEvents : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic *characteristic, NimBLEConnInfo &) override {
    NimBLEAttValue value = characteristic->getValue();
    char command[COMMAND_MAX + 1];
    if (value.size() == 0 || value.size() > COMMAND_MAX) return;
    memcpy(command, value.data(), value.size());
    command[value.size()] = 0;
    xQueueSend(commands, command, 0);
  }
};

static ServerEvents serverEvents;
static RxEvents rxEvents;

void bluetoothStart() {
  uint8_t mac[6];
  char name[16];
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  snprintf(name, sizeof name, NAME, mac[4], mac[5]);
  if (!commands) commands = xQueueCreate(WAITING_MAX, COMMAND_MAX + 1);
  NimBLEDevice::init(name);
  NimBLEDevice::setMTU(MESSAGE_MAX + 3);
  NimBLEServer *server = NimBLEDevice::createServer();
  server->setCallbacks(&serverEvents, false);
  server->advertiseOnDisconnect(true);
  NimBLEService *service = server->createService(SERVICE_UUID);
  service->createCharacteristic(RX_UUID, NIMBLE_PROPERTY::WRITE)->setCallbacks(&rxEvents);
  tx = service->createCharacteristic(TX_UUID, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY);
  server->start();
  NimBLEAdvertising *advertising = NimBLEDevice::getAdvertising();
  advertising->enableScanResponse(true);
  advertising->addServiceUUID(SERVICE_UUID);
  advertising->setName(name);
  printf("bluetooth: %s\r\n", advertising->start() ? name : "failed");
}

void bluetoothStop() {
  tx = nullptr;
  NimBLEDevice::deinit(true);
  connected = false;
}

bool bluetoothConnected() { return connected; }

bool bluetoothTake(char (&command)[COMMAND_MAX + 1]) { return xQueueReceive(commands, command, 0) == pdTRUE; }

size_t bluetoothRoom() {
  if (!connected || !tx) return 0;
  uint16_t mtu = NimBLEDevice::getServer()->getPeerMTU(peer);
  return mtu < 3 ? 0 : min<size_t>(mtu - 3, MESSAGE_MAX);
}

bool bluetoothSend(const char *message) {
  return connected && tx && tx->notify((const uint8_t *)message, strlen(message));
}
