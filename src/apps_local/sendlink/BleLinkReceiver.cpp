#include "BleLinkReceiver.h"

#if __has_include(<NimBLEDevice.h>) && defined(FREEINK_CAP_BLE_HID_HOST)
#include <NimBLEDevice.h>
#endif

#if defined(CONFIG_BT_NIMBLE_ROLE_PERIPHERAL) && CONFIG_BT_NIMBLE_ROLE_PERIPHERAL && defined(FREEINK_CAP_BLE_HID_HOST)
#include <BlePageTurner.h>
#include <Logging.h>
#include <freertos/FreeRTOS.h>

namespace blelink {
namespace {

portMUX_TYPE g_lock = portMUX_INITIALIZER_UNLOCKED;
Assembler g_assembler;
std::string g_ready;
bool g_running = false;

class LinkWrites final : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* characteristic, NimBLEConnInfo&) override {
    const NimBLEAttValue value = characteristic->getValue();
    // The NimBLE host task: only the assembler and the hand-over slot.
    if (g_assembler.feed(reinterpret_cast<const char*>(value.data()), value.size())) {
      portENTER_CRITICAL(&g_lock);
      g_ready = g_assembler.link();
      portEXIT_CRITICAL(&g_lock);
    }
  }
};

class Restart final : public NimBLEServerCallbacks {
  // A phone that sent its link and went is followed by the next one.
  void onDisconnect(NimBLEServer*, NimBLEConnInfo&, int) override { NimBLEDevice::startAdvertising(); }
};

LinkWrites g_writes;
Restart g_restart;

}  // namespace

bool start() {
  if (g_running) return true;
  // The page turner and the Game Boy's gamepad own the radio everywhere else
  // (docs/crossretro/agents.md, rule 4). Outside a book their radio is already
  // off; this makes sure, and a held gamepad lease means somebody is using it.
  if (bleturner::gamepadLeaseHeld()) {
    LOG_ERR("LINK", "a gamepad holds Bluetooth");
    return false;
  }
  if (!bleturner::stopNow(3000)) {
    LOG_ERR("LINK", "the page turner's radio did not stop");
    return false;
  }
  if (NimBLEDevice::isInitialized()) {
    LOG_ERR("LINK", "Bluetooth is in use by something else");
    return false;
  }
  if (!NimBLEDevice::init(kDeviceName)) {
    LOG_ERR("LINK", "Bluetooth would not start");
    return false;
  }
  g_assembler = Assembler{};
  {
    portENTER_CRITICAL(&g_lock);
    g_ready.clear();
    portEXIT_CRITICAL(&g_lock);
  }
  NimBLEServer* server = NimBLEDevice::createServer();
  server->setCallbacks(&g_restart, false);
  NimBLEService* service = server->createService(kServiceUuid);
  NimBLECharacteristic* link =
      service->createCharacteristic(kLinkUuid, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
  link->setCallbacks(&g_writes);
  service->start();
  NimBLEAdvertising* advertising = NimBLEDevice::getAdvertising();
  advertising->setName(kDeviceName);
  advertising->addServiceUUID(kServiceUuid);
  advertising->enableScanResponse(true);
  if (!advertising->start()) {
    LOG_ERR("LINK", "Bluetooth would not advertise");
    NimBLEDevice::deinit(true);
    return false;
  }
  g_running = true;
  LOG_INF("LINK", "waiting for a link over Bluetooth");
  return true;
}

void stop() {
  if (!g_running) return;
  g_running = false;
  NimBLEDevice::stopAdvertising();
  NimBLEDevice::deinit(true);
  LOG_INF("LINK", "Bluetooth off");
}

bool running() { return g_running; }

bool take(std::string& out) {
  portENTER_CRITICAL(&g_lock);
  const bool have = !g_ready.empty();
  if (have) {
    out.swap(g_ready);
    g_ready.clear();
  }
  portEXIT_CRITICAL(&g_lock);
  return have;
}

}  // namespace blelink

#else

// No Bluetooth peripheral in this build: the screen says so.
namespace blelink {
bool start() { return false; }
void stop() {}
bool running() { return false; }
bool take(std::string&) { return false; }
}  // namespace blelink

#endif
