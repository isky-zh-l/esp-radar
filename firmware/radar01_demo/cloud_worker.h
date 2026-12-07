#ifndef RADAR01_CLOUD_WORKER_H
#define RADAR01_CLOUD_WORKER_H

#include <time.h>
#include "cloud_data.h"
#include "net.h"

static CloudFrame cloudFrame;
static CloudFrame cloudReplayFrame;
static CloudTimeline cloudTimeline;
static bool cloudLoading, cloudFailed;
static bool cloudReplayFailed;

#if CLOUD_CACHE
#include <SPIFFS.h>
#endif

#if !USE_MOCK_DATA
#include <freertos/queue.h>
#include <freertos/task.h>

static constexpr size_t CLOUD_DOWNLOAD_LIMIT = 64 * 1024;
static constexpr const char *CLOUD_HOST = "www.jma.go.jp";
static constexpr const char *CLOUD_PATH = "/bosai/himawari/data/satimg";
static QueueHandle_t cloudResults;
static uint32_t cloudLastAttempt;
static bool cloudAttempted;
static CloudFrame cloudRequest;
static bool cloudRequestReplay;
static uint32_t cloudReplayLast;
static char cloudReplayLastStamp[15];
static int cloudLastTileX, cloudLastTileY;

struct CloudResult {
  CloudFrame frame;
  CloudTimeline timeline;
  bool ok, replay;
};

class CloudSink : public Stream {
 public:
  explicit CloudSink(uint8_t *p) : bytes(p) {}
  size_t write(uint8_t value) override { return write(&value, 1); }
  size_t write(const uint8_t *p, size_t n) override {
    if (n > CLOUD_DOWNLOAD_LIMIT - used) return 0;
    memcpy(bytes + used, p, n);
    used += n;
    return n;
  }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
  uint8_t *bytes;
  size_t used = 0;
};

static size_t cloudGet(HTTPClient &http, NetworkClientSecure &client, const char *path, uint8_t *bytes) {
  if (!http.begin(client, CLOUD_HOST, 443, path)) return 0;
  http.setReuse(true);
  http.setTimeout(5500);
  http.setConnectTimeout(4500);
  CloudSink sink(bytes);
  int status = http.GET();
  if (status < 0) {
    // A server can close the idle socket between two tiles.
    client.stop();
    http.end();
    if (!http.begin(client, CLOUD_HOST, 443, path)) return 0;
    status = http.GET();
  }
  int size = http.getSize();
  int written = status == HTTP_CODE_OK && size <= (int)CLOUD_DOWNLOAD_LIMIT
                ? http.writeToStream(&sink) : -1;
  if (written < 0)
    Serial.printf("[cloud] HTTP status=%d size=%d written=%d\n", status, size, written);
  if (written < 0) http.setReuse(false);
  http.end();
  bytes[sink.used] = 0;
  return written >= 0 && (size < 0 || sink.used == (size_t)size) ? sink.used : 0;
}

#if CLOUD_CACHE
/* ---------- 断电保留：9 张瓦片进 SPIFFS ---------- */

static bool cloudCacheBegin() {
  static int8_t state = -1;
  if (state < 0) state = SPIFFS.begin(false) ? 1 : 0;
  return state == 1;
}

static int cloudCacheActive = -1;
static unsigned long cloudCacheGeneration;

static void cloudTilePath(int slot, int i, char *buf, size_t n) {
  snprintf(buf, n, "/cloud/s%d/t%d.jpg", slot, i);
}

static void cloudMetaPath(int slot, bool pending, char *buf, size_t n) {
  snprintf(buf, n, "/cloud/s%d/frame.%s", slot, pending ? "tmp" : "txt");
}

static int cloudCacheStart() {
  if (!cloudCacheBegin()) return -1;
  // A slot without a manifest is never eligible for restore.
  int slot = cloudCacheActive == 0 ? 1 : 0;
  char path[32];
  cloudMetaPath(slot, false, path, sizeof(path));
  if (SPIFFS.exists(path) && !SPIFFS.remove(path)) return -1;
  return slot;
}

static bool cloudCachePutTile(int slot, int index, const uint8_t *data, size_t len) {
  char path[32];
  cloudTilePath(slot, index, path, sizeof(path));
  File f = SPIFFS.open(path, FILE_WRITE);
  if (!f) return false;
  bool ok = f.write(data, len) == len;
  f.close();
  return ok;
}

static void cloudCacheCommit(int slot, const CloudFrame &frame) {
  char pending[32], manifest[32], line[64];
  cloudMetaPath(slot, true, pending, sizeof(pending));
  cloudMetaPath(slot, false, manifest, sizeof(manifest));
  File f = SPIFFS.open(pending, FILE_WRITE);
  if (!f) return;
  unsigned long generation = cloudCacheGeneration + 1;
  int len = snprintf(line, sizeof(line), "%lu %s %d %d\n", generation,
                     frame.observed, frame.tileX, frame.tileY);
  bool ok = f.write(reinterpret_cast<const uint8_t *>(line), len) == (size_t)len;
  f.close();
  if (ok && SPIFFS.rename(pending, manifest)) {
    cloudCacheActive = slot;
    cloudCacheGeneration = generation;
  }
}

static bool cloudCacheReadMeta(int slot, CloudFrame &frame, unsigned long &generation) {
  char path[32];
  cloudMetaPath(slot, false, path, sizeof(path));
  File f = SPIFFS.open(path, FILE_READ);
  if (!f) return false;
  char line[64] = {};
  size_t len = f.size();
  bool complete = len > 0 && len < sizeof(line) && f.readBytes(line, len) == len;
  f.close();
  return complete && line[len - 1] == '\n' &&
         sscanf(line, "%lu %14s %d %d", &generation, frame.observed, &frame.tileX, &frame.tileY) == 4 &&
         generation && cloudEpoch(frame.observed) &&
         frame.tileX >= -1 && frame.tileX < (1 << CLOUD_ZOOM) &&
         frame.tileY >= 0 && frame.tileY <= (1 << CLOUD_ZOOM) - 3;
}

static bool cloudCacheLoadTiles(int slot, CloudFrame &frame) {
  auto *pixels = static_cast<uint16_t *>(heap_caps_malloc(CLOUD_BYTES, MALLOC_CAP_SPIRAM));
  auto *bytes = static_cast<uint8_t *>(heap_caps_malloc(CLOUD_DOWNLOAD_LIMIT, MALLOC_CAP_SPIRAM));
  if (!pixels || !bytes) {
    free(pixels);
    free(bytes);
    return false;
  }

  uint16_t palette[256];
  cloudPalette(palette);
  alignas(4) uint8_t work[4096];
  bool ok = true;
  for (int i = 0; i < 9 && ok; ++i) {
    char path[32];
    cloudTilePath(slot, i, path, sizeof(path));
    File tf = SPIFFS.open(path, FILE_READ);
    if (!tf) { ok = false; break; }
    size_t len = tf.size();
    uint16_t *dest = pixels + (i / 3) * CLOUD_TILE * CLOUD_SIDE + (i % 3) * CLOUD_TILE;
    ok = len && len <= CLOUD_DOWNLOAD_LIMIT && tf.read(bytes, len) == len &&
         cloudDecodeTile(bytes, len, dest, palette, work);
    tf.close();
  }
  free(bytes);
  if (!ok) {
    free(pixels);
    return false;
  }
  frame.pixels = pixels;
  return true;
}

static bool cloudCacheLoad(CloudFrame &out) {
  if (!cloudCacheBegin()) return false;
  CloudFrame frames[2] = {};
  unsigned long generations[2] = {};
  bool valid[2] = {cloudCacheReadMeta(0, frames[0], generations[0]),
                   cloudCacheReadMeta(1, frames[1], generations[1])};
  int newest = valid[1] && (!valid[0] || generations[1] > generations[0]) ? 1 : 0;
  for (int i = 0; i < 2; ++i) {
    int slot = (newest + i) % 2;
    if (!valid[slot] || !cloudCacheLoadTiles(slot, frames[slot])) continue;
    cloudCacheActive = slot;
    cloudCacheGeneration = generations[slot];
    out = frames[slot];
    Serial.printf("[cloud] cache %s\n", out.observed);
    return true;
  }
  return false;
}
#endif

static void cloudRestore() {
#if CLOUD_CACHE
  if (!cloudFrame.pixels) cloudCacheLoad(cloudFrame);
#endif
}

static bool cloudLoadTiles(HTTPClient &http, NetworkClientSecure &client, CloudFrame &frame,
                           uint8_t *bytes, bool cache) {
  uint16_t palette[256];
  cloudPalette(palette);
  alignas(4) uint8_t work[4096];
#if CLOUD_CACHE
  int cacheSlot = cache ? cloudCacheStart() : -1;
#endif
  for (int y = 0; y < 3; ++y) {
    for (int x = 0; x < 3; ++x) {
      char path[128];
      int tileX = (frame.tileX + x + (1 << CLOUD_ZOOM)) % (1 << CLOUD_ZOOM);
      snprintf(path, sizeof(path), "%s/%s/fd/%s/B13/TBB/%d/%d/%d.jpg", CLOUD_PATH,
               frame.observed, frame.observed, CLOUD_ZOOM, tileX, frame.tileY + y);
      size_t len = cloudGet(http, client, path, bytes);
      uint16_t *dest = frame.pixels + y * CLOUD_TILE * CLOUD_SIDE + x * CLOUD_TILE;
      if (!len || !cloudDecodeTile(bytes, len, dest, palette, work)) return false;
#if CLOUD_CACHE
      if (cacheSlot >= 0 && !cloudCachePutTile(cacheSlot, y * 3 + x, bytes, len))
        cacheSlot = -1;
#endif
      vTaskDelay(1);
    }
  }
#if CLOUD_CACHE
  if (cacheSlot >= 0) cloudCacheCommit(cacheSlot, frame);
#endif
  return true;
}

static CloudResult cloudFetch(CloudFrame region, bool replay) {
  CloudResult result = {};
  result.replay = replay;
  auto *bytes = static_cast<uint8_t *>(heap_caps_malloc(CLOUD_DOWNLOAD_LIMIT + 1, MALLOC_CAP_SPIRAM));
  if (!bytes) return result;

  NetworkClientSecure client;
  HTTPClient http;
  client.useBuiltinCACertBundle();
  client.setHandshakeTimeout(6);
  if (replay) {
    result.frame = region;
    result.frame.pixels = static_cast<uint16_t *>(heap_caps_malloc(CLOUD_BYTES, MALLOC_CAP_SPIRAM));
    result.ok = result.frame.pixels && cloudLoadTiles(http, client, result.frame, bytes, false);
    if (!result.ok) {
      free(result.frame.pixels);
      result.frame.pixels = nullptr;
    }
    free(bytes);
    return result;
  }
  size_t len = cloudGet(http, client, "/bosai/himawari/data/satimg/targetTimes_fd.json", bytes);
  char latest[15] = {}, prior[15] = {};
  if (len && cloudLatest(reinterpret_cast<const char *>(bytes), len, latest, prior, &result.timeline) &&
      cloudEpoch(latest) <= (int64_t)time(nullptr) + 120) {
    if (strcmp(latest, region.observed) <= 0) {
      result.ok = true; // the last published image is already displayed
    } else {
      result.frame = region;
      result.frame.pixels = static_cast<uint16_t *>(heap_caps_malloc(CLOUD_BYTES, MALLOC_CAP_SPIRAM));
      if (result.frame.pixels) {
        strcpy(result.frame.observed, latest);
        result.ok = cloudLoadTiles(http, client, result.frame, bytes, true);
        if (!result.ok && !region.observed[0] && prior[0]) {
          strcpy(result.frame.observed, prior);
          result.ok = cloudLoadTiles(http, client, result.frame, bytes, true);
        }
        if (!result.ok) {
          free(result.frame.pixels);
          result.frame.pixels = nullptr;
        }
      }
    }
  } else result.timeline = {};
  free(bytes);
  return result;
}

static void cloudTask(void *) {
  CloudResult result = cloudFetch(cloudRequest, cloudRequestReplay);
  xQueueOverwrite(cloudResults, &result);
  vTaskDelete(nullptr);
}

static bool cloudClockReady() {
  return time(nullptr) >= 1704067200; // 2024-01-01, reject the unset RTC before HTTPS
}

static void cloudSchedule(uint32_t now, float lat, float lon, const char *wanted) {
  uint32_t interval = cloudFailed ? 45000 : 300000;
  if (cloudLoading || !wifiOk() || !cloudClockReady()) return;
  CloudFrame region = {};
  cloudRegion(region, lat, lon);
  bool replay = wanted && wanted[0];
  if (replay) {
    if ((cloudReplayFrame.pixels && cloudReplayFrame.tileX == region.tileX &&
         cloudReplayFrame.tileY == region.tileY && !strcmp(cloudReplayFrame.observed, wanted)) ||
        (!strcmp(cloudReplayLastStamp, wanted) && cloudReplayFailed && now - cloudReplayLast < 30000))
      return;
    snprintf(region.observed, sizeof(region.observed), "%s", wanted);
    strcpy(cloudReplayLastStamp, wanted);
    cloudReplayLast = now;
  } else {
    if (cloudAttempted && region.tileX == cloudLastTileX && region.tileY == cloudLastTileY &&
        now - cloudLastAttempt < interval) return;
    cloudAttempted = true;
    cloudLastAttempt = now;
    cloudLastTileX = region.tileX;
    cloudLastTileY = region.tileY;
    if (region.tileX == cloudFrame.tileX && region.tileY == cloudFrame.tileY)
      strcpy(region.observed, cloudFrame.observed);
  }
  if (!cloudResults) cloudResults = xQueueCreate(1, sizeof(CloudResult));
  cloudRequest = region;
  cloudRequestReplay = replay;
  cloudLoading = cloudResults &&
    xTaskCreate(cloudTask, "jma-cloud", 14336, nullptr, 1, nullptr) == pdPASS;
  if (replay) cloudReplayFailed = !cloudLoading;
  else cloudFailed = !cloudLoading;
}

// The caller redraws on the UI thread before releasing the previous image.
static bool cloudReceive(uint16_t *&previous) {
  CloudResult result;
  if (!cloudResults || xQueueReceive(cloudResults, &result, 0) != pdTRUE) return false;
  Serial.printf("[cloud] %s %s frame=%s pixels=%d timeline=%d\n",
                result.replay ? "replay" : "live", result.ok ? "OK" : "FAILED",
                result.frame.observed, result.frame.pixels != nullptr, result.timeline.count);
  cloudLoading = false;
  if (result.replay) cloudReplayFailed = !result.ok;
  else {
    cloudFailed = !result.ok;
    if (result.timeline.count) cloudTimeline = result.timeline;
  }
  previous = nullptr;
  if (result.ok && result.frame.pixels) {
    CloudFrame &target = result.replay ? cloudReplayFrame : cloudFrame;
    previous = target.pixels;
    target = result.frame;
  }
  return true;
}
#endif

#if USE_MOCK_DATA
static void cloudRestore() {}
#endif

static CloudState cloudStatus() {
#if !USE_MOCK_DATA
  if (cloudFrame.pixels && (!wifiOk() || !cloudClockReady() || cloudFailed ||
      (int64_t)time(nullptr) - cloudEpoch(cloudFrame.observed) > 2700)) return CloudState::Cached;
  if (cloudLoading) return CloudState::Loading;
  if (cloudFrame.pixels) return CloudState::Ready;
  if (wifiOk() && !cloudClockReady()) return CloudState::Clock;
  if (wifiOk() && cloudFailed) return CloudState::Error;
#endif
  return CloudState::Offline;
}

static bool cloudReplayError(const char *wanted) {
#if !USE_MOCK_DATA
  return cloudReplayFailed && strcmp(cloudReplayLastStamp, wanted) == 0;
#else
  (void)wanted;
  return false;
#endif
}

#endif
