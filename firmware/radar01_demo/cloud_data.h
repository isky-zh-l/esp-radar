#ifndef RADAR01_CLOUD_DATA_H
#define RADAR01_CLOUD_DATA_H

#include <math.h>
#include <stdint.h>
#include "jsonlite.h"
#include "src/lvgl/src/libs/tjpgd/tjpgd.h"

static constexpr int CLOUD_ZOOM = 5;
static constexpr int CLOUD_TILE = 256;
static constexpr int CLOUD_SIDE = 3 * CLOUD_TILE;
static constexpr int CLOUD_WORLD = CLOUD_TILE << CLOUD_ZOOM;
static constexpr size_t CLOUD_BYTES = CLOUD_SIDE * CLOUD_SIDE * sizeof(uint16_t);
static constexpr float CLOUD_RAD = 0.01745329252f;

struct CloudFrame {
  uint16_t *pixels;
  int tileX, tileY;
  char observed[15]; // YYYYMMDDhhmmss UTC
};

enum class CloudState { Offline, Clock, Loading, Ready, Cached, Error };
static constexpr int CLOUD_TIME_COUNT = 7;
struct CloudTimeline {
  char stamps[CLOUD_TIME_COUNT][15]; // newest first, at most one hour
  int count;
};

static inline float cloudX(float lon) {
  return (lon + 180.0f) * (CLOUD_WORLD / 360.0f);
}

static inline float cloudY(float lat) {
  float r = fmaxf(-85.0f, fminf(85.0f, lat)) * CLOUD_RAD;
  return (0.5f - asinhf(tanf(r)) / 6.283185307f) * CLOUD_WORLD;
}

static inline void cloudRegion(CloudFrame &frame, float lat, float lon) {
  frame.tileX = (int)floorf(cloudX(lon) / CLOUD_TILE) - 1;
  int y = (int)floorf(cloudY(lat) / CLOUD_TILE) - 1;
  frame.tileY = y < 0 ? 0 : y > (1 << CLOUD_ZOOM) - 3 ? (1 << CLOUD_ZOOM) - 3 : y;
}

static inline int64_t cloudEpoch(const char *stamp) {
  if (strlen(stamp) != 14) return 0;
  for (int i = 0; i < 14; ++i) if (stamp[i] < '0' || stamp[i] > '9') return 0;
  auto pair = [&](int i) { return (stamp[i] - '0') * 10 + (stamp[i + 1] - '0'); };
  int year = pair(0) * 100 + pair(2), month = pair(4), day = pair(6);
  int hour = pair(8), minute = pair(10), second = pair(12);
  if (year < 2020 || year > 2099 || month < 1 || month > 12 ||
      hour > 23 || minute > 59 || second > 59) return 0;
  static const int days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
  bool leap = year % 4 == 0;
  if (day < 1 || day > days[month - 1] + (month == 2 && leap)) return 0;
  int date = (year - 1970) * 365 + (year - 1969) / 4;
  for (int i = 1; i < month; ++i) date += days[i - 1] + (i == 2 && leap);
  return ((int64_t)(date + day - 1) * 24 + hour) * 3600 + minute * 60 + second;
}

static inline bool cloudLatest(const char *json, size_t len, char (&latest)[15], char (&prior)[15],
                               CloudTimeline *timeline = nullptr) {
  const char *end = json + len;
  const char *p = jSkipWs(json);
  if (p >= end || *p++ != '[') return false;
  for (p = jSkipWs(p); p < end && *p == '{';) {
    const char *next = jMatchBrace(p, end);
    if (next == end) break;
    char base[16], valid[16];
    if (jStr(p, next, "basetime", base, sizeof(base)) &&
        jStr(p, next, "validtime", valid, sizeof(valid)) &&
        strcmp(base, valid) == 0 && cloudEpoch(base)) {
      if (strcmp(base, latest) > 0) {
        strcpy(prior, latest);
        strcpy(latest, base);
      } else if (strcmp(base, latest) < 0 && strcmp(base, prior) > 0) {
        strcpy(prior, base);
      }
      if (timeline) {
        int i = 0;
        while (i < timeline->count && strcmp(timeline->stamps[i], base) > 0) ++i;
        if (i < CLOUD_TIME_COUNT && (i == timeline->count || strcmp(timeline->stamps[i], base) != 0)) {
          if (timeline->count < CLOUD_TIME_COUNT) ++timeline->count;
          for (int j = timeline->count - 1; j > i; --j)
            strcpy(timeline->stamps[j], timeline->stamps[j - 1]);
          strcpy(timeline->stamps[i], base);
        }
      }
    }
    p = jSkipWs(next + 1);
    if (p == end || *p != ',') break;
    p = jSkipWs(p + 1);
  }
  if (timeline) {
    while (timeline->count && cloudEpoch(latest) - cloudEpoch(timeline->stamps[timeline->count - 1]) > 3600)
      --timeline->count;
  }
  return p < end && *p == ']' && latest[0];
}

static inline uint16_t cloudRgb(unsigned r, unsigned g, unsigned b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

static inline void cloudPalette(uint16_t (&palette)[256]) {
  // Display palette for the provider's rendered IR grayscale, not a temperature scale.
  static const struct { int l, r, g, b; } stops[] = {
    {0, 8, 16, 34}, {42, 15, 39, 70}, {68, 31, 72, 111},
    {95, 60, 141, 173}, {126, 162, 220, 223}, {149, 246, 237, 193},
    {185, 250, 186, 119}, {255, 251, 126, 119}
  };
  for (unsigned i = 1; i < sizeof(stops) / sizeof(stops[0]); ++i) {
    const auto &a = stops[i - 1];
    const auto &b = stops[i];
    for (int l = a.l; l <= b.l; ++l) {
      auto mix = [&](int x, int y) { return x + (y - x) * (l - a.l) / (b.l - a.l); };
      palette[l] = cloudRgb(mix(a.r, b.r), mix(a.g, b.g), mix(a.b, b.b));
    }
  }
}

struct CloudJpeg {
  const uint8_t *source;
  size_t left;
  uint16_t *dest;
  const uint16_t *palette;
};

static inline size_t cloudJpegRead(JDEC *jd, uint8_t *dest, size_t count) {
  auto &io = *static_cast<CloudJpeg *>(jd->device);
  if (count > io.left) count = io.left;
  if (dest) memcpy(dest, io.source, count);
  io.source += count;
  io.left -= count;
  return count;
}

static inline int cloudJpegWrite(JDEC *jd, void *block, JRECT *rect) {
  auto &io = *static_cast<CloudJpeg *>(jd->device);
  const auto *rgb = static_cast<const uint8_t *>(block);
  for (unsigned y = rect->top; y <= rect->bottom; ++y) {
    auto *dest = io.dest + y * CLOUD_SIDE + rect->left;
    for (unsigned x = rect->left; x <= rect->right; ++x) {
      *dest++ = io.palette[(rgb[0] * 77 + rgb[1] * 150 + rgb[2] * 29) >> 8];
      rgb += 3;
    }
  }
  return 1;
}

static inline bool cloudDecodeTile(const uint8_t *src, size_t len, uint16_t *dest,
                                   const uint16_t *palette, void *work) {
  CloudJpeg io = {src, len, dest, palette};
  JDEC decoder;
  return jd_prepare(&decoder, cloudJpegRead, work, 4096, &io) == JDR_OK &&
         decoder.width == CLOUD_TILE && decoder.height == CLOUD_TILE &&
         jd_decomp(&decoder, cloudJpegWrite, 0) == JDR_OK;
}

#endif
