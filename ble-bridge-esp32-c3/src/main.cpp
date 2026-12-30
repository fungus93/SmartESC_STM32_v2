// Transparent BLE <-> UART bridge, so VESC Tool on a phone can talk to the SmartESC.
//
// LED (GPIO8):  fast blinking  no answer from the ESC (check wiring and power)
//               slow blinking  ESC answers, waiting for a phone
//               on             phone connected

#include <Arduino.h>
#include <NimBLEDevice.h>

static const char *DEVICE_NAME = "SmartESC BLE";

static const int PIN_ESC_RX = 3; // from TX of the ESC
static const int PIN_ESC_TX = 4; // to RX of the ESC
static const int PIN_LED = 8;    // active low
static const uint32_t ESC_BAUD = 115200;

// Nordic UART service, the only one VESC Tool accepts
static const char *UUID_SERVICE = "6e400001-b5a3-f393-e0a9-e50e24dcca9e";
static const char *UUID_RX = "6e400002-b5a3-f393-e0a9-e50e24dcca9e"; // phone -> ESC
static const char *UUID_TX = "6e400003-b5a3-f393-e0a9-e50e24dcca9e"; // ESC -> phone

static const uint16_t MAX_CHUNK = 244;

static HardwareSerial esc(1);
static NimBLECharacteristic *txChar;
static volatile bool connected = false;
static volatile uint16_t connHandle = 0;
static volatile uint16_t chunkSize = 20;

class ServerCallbacks : public NimBLEServerCallbacks
{
  void onConnect(NimBLEServer *server, NimBLEConnInfo &info) override
  {
    chunkSize = 20;
    connHandle = info.getConnHandle();
    connected = true;
    // 15-30 ms interval, 4 s supervision timeout
    server->updateConnParams(info.getConnHandle(), 12, 24, 0, 400);
  }

  void onDisconnect(NimBLEServer *, NimBLEConnInfo &, int) override
  {
    connected = false; // the ESC releases the motor by its own timeout
  }

  void onMTUChange(uint16_t mtu, NimBLEConnInfo &) override
  {
    chunkSize = min<uint16_t>(mtu - 3, MAX_CHUNK);
  }
};

class RxCallbacks : public NimBLECharacteristicCallbacks
{
  void onWrite(NimBLECharacteristic *characteristic, NimBLEConnInfo &) override
  {
    NimBLEAttValue value = characteristic->getValue();
    esc.write(value.data(), value.length());
  }
};

static ServerCallbacks serverCallbacks;
static RxCallbacks rxCallbacks;

static void forwardToPhone()
{
  static uint8_t buf[MAX_CHUNK];
  while (connected && esc.available())
  {
    size_t len = esc.read(buf, min<size_t>(esc.available(), chunkSize));
    // Fails while the BLE stack is out of buffers, so retry
    for (int i = 0; i < 200 && connected && !txChar->notify(buf, len, connHandle); i++)
      delay(5);
  }
}

// While no phone is connected, check that the ESC answers a firmware version request
static bool checkEsc()
{
  static const uint8_t request[] = {2, 1, 0, 0, 0, 3};
  static uint32_t lastRequest = 0;
  static bool answered = false;
  static bool ok = false;
  static int matched = 0;

  while (esc.available())
  {
    // Answer: 2, length, 0 (COMM_FW_VERSION), major, minor, ...
    int c = esc.read();
    if (matched == 0)
      matched = c == 2;
    else if (matched == 1)
      matched = c > 3 ? 2 : 0;
    else if (matched == 2)
      matched = c == 0 ? 3 : 0;
    else
    {
      if (!ok)
        Serial.printf("ESC answers, firmware major version %d\n", c);
      answered = true;
      matched = 0;
    }
  }

  if (millis() - lastRequest >= 1000)
  {
    if (lastRequest && !answered)
      Serial.println("No answer from the ESC: check TX/RX, GND and power");
    ok = answered;
    answered = false;
    matched = 0;
    lastRequest = millis();
    esc.write(request, sizeof(request));
  }
  return ok;
}

void setup()
{
  pinMode(PIN_LED, OUTPUT);
  Serial.begin(115200);
  Serial.setTxTimeoutMs(0); // don't wait when no USB is connected

  esc.setRxBufferSize(2048);
  esc.setTxBufferSize(2048);
  esc.begin(ESC_BAUD, SERIAL_8N1, PIN_ESC_RX, PIN_ESC_TX);

  NimBLEDevice::init(DEVICE_NAME);
  NimBLEDevice::setMTU(MAX_CHUNK + 3);

  NimBLEServer *server = NimBLEDevice::createServer();
  server->setCallbacks(&serverCallbacks);
  server->advertiseOnDisconnect(true);

  NimBLEService *service = server->createService(UUID_SERVICE);
  txChar = service->createCharacteristic(UUID_TX, NIMBLE_PROPERTY::NOTIFY);
  service->createCharacteristic(UUID_RX, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR, MAX_CHUNK)
      ->setCallbacks(&rxCallbacks);
  service->start();

  // VESC Tool filters on the service UUID, so it goes into the advertisement
  // itself. The name does not fit next to it and goes into the scan response.
  NimBLEAdvertising *advertising = NimBLEDevice::getAdvertising();
  advertising->enableScanResponse(true);
  advertising->addServiceUUID(UUID_SERVICE);
  advertising->setName(DEVICE_NAME);
  advertising->start();
}

void loop()
{
  if (connected)
  {
    digitalWrite(PIN_LED, LOW);
    forwardToPhone();
  }
  else
  {
    uint32_t halfPeriod = checkEsc() ? 1000 : 100;
    digitalWrite(PIN_LED, (millis() / halfPeriod) % 2);
  }
  delay(1);
}
