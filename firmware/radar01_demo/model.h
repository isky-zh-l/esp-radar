#ifndef RADAR01_MODEL_H
#define RADAR01_MODEL_H
/* ============================================================
   model.h —— 数据模型（纯数据，不依赖屏幕、不依赖网络）
   ============================================================ */

#include <stdint.h>

#define MAX_FLIGHTS 24

/* 一架飞机：只有"事实"，没有任何"怎么画"的信息 */
struct Flight {
  char     cs[9];      /* 呼号，如 "MU1582"，不足 8 字符补 \0 */
  float    lat, lon;   /* 纬度 / 经度 度 */
  int32_t  altFt;      /* 高度，英尺（int16 会在 3 万英尺以上溢出） */
  int16_t  gsKt;       /* 地速，节 */
  int16_t  trackDeg;   /* 航迹角，0=北，顺时针，-1=未知 */
  bool     valid;
};

enum class FlightSource : uint8_t { None, Demo, AdsbLol, AdsbFi };

enum TelemetryField {
  TM_GEOM_ALT, TM_BARO_RATE, TM_GEOM_RATE, TM_IAS, TM_TAS, TM_MACH, TM_TRUE_HEADING,
  TM_MAG_HEADING, TM_TRACK_RATE, TM_ROLL, TM_WIND_DIR, TM_WIND_SPEED, TM_OAT,
  TM_NAV_ALT, TM_FMS_ALT, TM_NAV_HEADING, TM_QNH,
  TM_SEEN_POS, TM_SEEN, TM_RSSI, TM_MESSAGES, TM_NIC, TM_NAC_P, TM_NAC_V, TM_SIL,
  TM_RC, TM_VERSION, TM_SDA, TM_GVA, TM_NIC_BARO, TM_ALERT, TM_SPI, TM_COUNT
};

struct FlightTelemetry {
  char hex[8], registration[12], typeCode[8], squawk[5], emitter[4];
  char messageType[20], emergency[12], description[36], silType[12];
  float values[TM_COUNT];
  uint32_t fields;
  bool hasBaroAlt, hasGroundSpeed, onGround;
};

static inline const char *flightTrackKey(const Flight &f, const FlightTelemetry &t) {
  return t.hex[0] ? t.hex : f.cs;
}

/* 一次抓取的结果 */
struct FlightList {
  Flight   items[MAX_FLIGHTS];
  int      count;
  uint32_t updatedMs;
  bool     ok;         /* false = 这次抓取失败，保留旧数据 */
  FlightSource source;
  FlightTelemetry telemetry[MAX_FLIGHTS]; /* 实时字段，NVS 继续只保存 Flight */
};

struct AirportInfo {
  char code[5], name[64], city[40], country[32];
  char icao[5];
};

struct FlightLookupKey {
  char callsign[9], hex[8];
};

struct FlightLookup {
  FlightLookupKey key;
  char airline[52], flightNumber[12];
  AirportInfo origin, midpoint, destination;
  char registration[16], typeCode[8], model[52], manufacturer[36], owner[56], operatorCode[8];
  bool hasRoute, hasAircraft;
};


/* 一个历史轨迹点（5 分钟窗口内） */
#define TRK_POINTS 24
struct TrkPoint {
  float    lat, lon;
  uint32_t t;
  int32_t  altFt;   /* 记录当时高度，英尺 */
};

#endif /* RADAR01_MODEL_H */
