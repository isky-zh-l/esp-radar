#include <Arduino.h>
#include <WiFi.h>
#include <esp_heap_caps.h>

static const size_t TEST_BYTES = 256 * 1024;
static bool memoryPassed;
static bool scanCompleted;

static bool testPsram() {
  if (!psramFound()) {
    Serial.println("[FAIL] PSRAM unavailable. Build with PSRAM=opi.");
    return false;
  }
  void *allocation = heap_caps_malloc(TEST_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!allocation) {
    Serial.println("[FAIL] PSRAM test allocation");
    return false;
  }
  volatile uint32_t *buffer = (volatile uint32_t *)allocation;
  bool passed = true;
  const uint32_t patterns[] = {0xA55A1234, 0x5AA5EDCB};
  for (uint32_t pattern : patterns) {
    for (size_t i = 0; i < TEST_BYTES / sizeof(uint32_t); ++i)
      buffer[i] = pattern ^ (uint32_t)i;
    for (size_t i = 0; i < TEST_BYTES / sizeof(uint32_t); ++i) {
      if (buffer[i] != (pattern ^ (uint32_t)i)) {
        Serial.printf("[FAIL] PSRAM mismatch at byte %u\n", (unsigned)(i * sizeof(uint32_t)));
        passed = false;
        break;
      }
    }
    if (!passed) break;
  }
  heap_caps_free(allocation);
  Serial.printf("[%s] PSRAM 256 KiB read/write, two address-dependent patterns\n",
                passed ? "PASS" : "FAIL");
  return passed;
}

static void runTests() {
  Serial.println("\n--- Radar 01 / XIAO ESP32S3 board self-test ---");
  Serial.printf("Chip %s rev %u, cores %u, CPU %u MHz\n",
                ESP.getChipModel(), ESP.getChipRevision(), ESP.getChipCores(), ESP.getCpuFreqMHz());
  Serial.printf("Flash %u bytes, PSRAM %u bytes, free heap %u bytes\n",
                ESP.getFlashChipSize(), ESP.getPsramSize(), ESP.getFreeHeap());
  memoryPassed = testPsram();

  Serial.println("Scanning 2.4 GHz Wi-Fi...");
  WiFi.mode(WIFI_STA);
  int count = WiFi.scanNetworks();
  scanCompleted = count >= 0;
  if (count >= 0)
    Serial.printf("[PASS] Wi-Fi scan completed, %d networks found\n", count);
  else Serial.printf("[FAIL] Wi-Fi scan returned %d\n", count);
  WiFi.scanDelete();
  WiFi.mode(WIFI_OFF);
  Serial.println("LED blinks each second. Send r to repeat tests.");
}

void setup() {
  pinMode(LED_BUILTIN, OUTPUT);
  digitalWrite(LED_BUILTIN, HIGH);
  Serial.begin(115200);
  uint32_t began = millis();
  while (!Serial && millis() - began < 5000) delay(10);
  runTests();
}

void loop() {
  static uint32_t lastBlink, lastReport;
  static bool ledOn;
  uint32_t now = millis();
  if (now - lastBlink >= 1000) {
    lastBlink = now;
    ledOn = !ledOn;
    digitalWrite(LED_BUILTIN, ledOn ? LOW : HIGH);
  }
  if (now - lastReport >= 10000) {
    lastReport = now;
    Serial.printf("[ALIVE] uptime %us, heap %u, PSRAM test %s, Wi-Fi scan %s\n",
                  now / 1000, ESP.getFreeHeap(), memoryPassed ? "PASS" : "FAIL",
                  scanCompleted ? "PASS" : "FAIL");
  }
  if (Serial.available() && Serial.read() == 'r') runTests();
  delay(10);
}
