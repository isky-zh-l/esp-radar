/* LVGL 三页预览：直接调用 ui_lvgl/ 里的真实页面代码渲染三张图。
   数据是造的，只为看排版与画法。 */

#include "lvgl.h"
#include "ui/ui.h"
#include "ui_lvgl/ui_lvgl.h"
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include <assert.h>
#include <stdlib.h>
#include <time.h>
#ifdef _WIN32
#include <direct.h>
#endif

/* 预览尺寸：默认 480×480（真屏）。加 -DPREVIEW_W=240 -DPREVIEW_H=320 出小屏版，
   用来检查比例制布局和页面的紧凑分支。 */
#ifndef PREVIEW_W
#define PREVIEW_W 480
#endif
#ifndef PREVIEW_H
#define PREVIEW_H PREVIEW_W
#endif
#define W PREVIEW_W
#define H PREVIEW_H

#if PREVIEW_W == 480 && PREVIEW_H == 480
#define OUT_SUFFIX ""
#else
#define OUT_SUFFIX "_small"
#endif

static uint16_t fb[W * H];

static void flush_cb(lv_display_t *disp, const lv_area_t *, uint8_t *) {
  /* DIRECT mode has already drawn into fb, including partial updates. */
  lv_display_flush_ready(disp);
}

static void saveBmp(const char *path) {
  const int rowRaw = W * 3;
  const int pad = (4 - (rowRaw % 4)) % 4;
  const int rowSz = rowRaw + pad;
  const uint32_t dataSz = (uint32_t)rowSz * H;
  FILE *f = fopen(path, "wb");
  if (!f) { perror(path); exit(1); }
  uint8_t hdr[54] = {0};
  hdr[0] = 'B'; hdr[1] = 'M';
  uint32_t fileSz = 54 + dataSz;
  memcpy(&hdr[2], &fileSz, 4);
  uint32_t off = 54; memcpy(&hdr[10], &off, 4);
  uint32_t ih = 40;  memcpy(&hdr[14], &ih, 4);
  int32_t w = W, h = H;
  memcpy(&hdr[18], &w, 4); memcpy(&hdr[22], &h, 4);
  uint16_t planes = 1, bpp = 24;
  memcpy(&hdr[26], &planes, 2); memcpy(&hdr[28], &bpp, 2);
  memcpy(&hdr[34], &dataSz, 4);
  fwrite(hdr, 1, 54, f);
  uint8_t *row = new uint8_t[rowSz];
  memset(row, 0, rowSz);
  for (int y = H - 1; y >= 0; y--) {
    for (int x = 0; x < W; x++) {
      uint16_t c = fb[y * W + x];
      uint8_t r = (c >> 11) & 0x1F, g = (c >> 5) & 0x3F, b = c & 0x1F;
      row[x * 3 + 0] = (uint8_t)((b * 255 + 15) / 31);
      row[x * 3 + 1] = (uint8_t)((g * 255 + 31) / 63);
      row[x * 3 + 2] = (uint8_t)((r * 255 + 15) / 31);
    }
    fwrite(row, 1, rowSz, f);
  }
  delete[] row;
  fclose(f);
}

static void pump(int frames);
static void savePage(const char *name) {
  pump(110); // wait for the transient navigation dots to disappear
  char path[1024];
  const char *directory = getenv("RADAR_SCREENSHOT_DIR");
  snprintf(path, sizeof(path), "%s/%s%s.bmp", directory && directory[0] ? directory : ".", name, OUT_SUFFIX);
  saveBmp(path);
}

/* ---------- 造数据 ---------- */
static Scene S;
static TrkPoint HIST[TRK_POINTS];
static const Blip *FOCUS = nullptr;
static FlightTelemetry DEMO_TELEMETRY;
static FlightLookup DEMO_LOOKUP;

static void buildScene() {
  memset(&S, 0, sizeof(S));
  S.cx = W / 2; S.cy = H / 2;
  S.radiusPx = scopeRadiusPx(W, H);
  S.rangeKm = nmToKm(25);
  S.count = 6;

  struct { const char *cs; int x, y; int alt, gs, hdg; } A[] = {
    {"MU1582", 300, 190, 33100, 469,  37},
    {"CZ6131", 180, 300, 33500, 461, 250},
    {"MU3230", 150, 160, 20900, 280, 118},
    {"CZ8549", 340, 330, 29000, 421, 305},
    {"HU7725", 380, 120, 36000, 478,  15},
    {"3U8888", 120, 380, 11500, 240, 200},
  };
  for (int i = 0; i < 6; i++) {
    Blip &b = S.blips[i];
    /* 坐标写在 480×480 的设计稿里，按预览尺寸等比缩放，小屏才不会跑出画布 */
    b.x = S.cx + (A[i].x - 240) * S.radiusPx / 228;
    b.y = S.cy + (A[i].y - 240) * S.radiusPx / 228;
    b.heading = A[i].hdg; b.altFt = A[i].alt; b.gsKt = A[i].gs;
    b.label = A[i].cs;
    b.key = b.label;
    b.lat = 28.19f - (b.y - S.cy) * S.rangeKm / S.radiusPx / 110.574f;
    b.lon = 112.97f + (b.x - S.cx) * S.rangeKm / S.radiusPx / (111.32f * cosf(28.19f * 0.0174532925f));
    float east, north;
    geoOffsetKm(b.lat, b.lon, 28.19f, 112.97f, &east, &north);
    b.distKm = hypotf(east, north);
    S.order[i] = i;
  }
  S.orderCount = 6;
  S.empty = false;

  /* 给 MU1582 造一条带缓转的 5 分钟航迹，检查实测航迹和直线投影的区别。 */
  S.blips[0].lat = 28.245f;
  S.blips[0].lon = 113.17f;
  float east, north;
  geoOffsetKm(S.blips[0].lat, S.blips[0].lon, 28.19f, 112.97f, &east, &north);
  S.blips[0].distKm = hypotf(east, north);
  S.blips[0].x = S.cx + (int)lroundf(east * S.radiusPx / S.rangeKm);
  S.blips[0].y = S.cy - (int)lroundf(north * S.radiusPx / S.rangeKm);
  FOCUS = &S.blips[0];
  for (int i = 0; i < S.orderCount; ++i)
    for (int j = i + 1; j < S.orderCount; ++j)
      if (S.blips[S.order[j]].distKm < S.blips[S.order[i]].distKm) {
        int temporary = S.order[i]; S.order[i] = S.order[j]; S.order[j] = temporary;
      }
  float hd = FOCUS->heading * 0.0174533f;
  float range = FOCUS->gsKt * (1.852f / 12.0f);
  float kmPerDegLon = 111.32f * cosf(FOCUS->lat * 0.0174533f);
  for (int i = 0; i < TRK_POINTS; i++) {
    float age = 1.0f - (float)i / (TRK_POINTS - 1);
    float back = range * age;
    float drift = 14.0f * age * age;
    float north = -back * cosf(hd) + drift * sinf(hd);
    float east = -back * sinf(hd) - drift * cosf(hd);
    HIST[i].lat = FOCUS->lat + north / 110.57f;
    HIST[i].lon = FOCUS->lon + east / kmPerDegLon;
    HIST[i].t = (uint32_t)(1000 + i * 300000 / (TRK_POINTS - 1));
    HIST[i].altFt = FOCUS->altFt;
  }
}

static void buildDetailSample() {
  DEMO_TELEMETRY = {"780D21", "B-6128", "A321", "2451", "A3", "adsb_icao", "none",
                    "AIRBUS A321", "perhour", {}, 0, true, true, false};
  const struct { TelemetryField field; float value; } values[] = {
    {TM_GEOM_ALT, 33725}, {TM_BARO_RATE, -384}, {TM_IAS, 275}, {TM_TAS, 447},
    {TM_MACH, .773f}, {TM_TRUE_HEADING, 34}, {TM_WIND_DIR, 231}, {TM_WIND_SPEED, 28},
    {TM_NAV_ALT, 31000}, {TM_QNH, 1013.2f}, {TM_SEEN_POS, 0.7f}, {TM_RSSI, -17.9f},
    {TM_NIC, 8}, {TM_NAC_P, 9}, {TM_SIL, 3}, {TM_RC, 186}
  };
  for (const auto &value : values) {
    DEMO_TELEMETRY.values[value.field] = value.value;
    DEMO_TELEMETRY.fields |= 1UL << value.field;
  }
  DEMO_LOOKUP = {{"MU1582", "780D21"}, "China Eastern Airlines", "MU1582",
                 {"CSX", "Huanghua International Airport", "Changsha", "China", "ZGHA"}, {},
                 {"PKX", "Daxing International Airport", "Beijing", "China", "ZBAD"},
                 "B-6128", "A321", "A321-211", "Airbus", "China Eastern Airlines", "CES", true, true};
  S.blips[0].telemetry = &DEMO_TELEMETRY;
}

static void pump(int frames) {
  for (int i = 0; i < frames; i++) {
    lv_tick_inc(16);
    lv_timer_handler();
    lv_refr_now(NULL);
  }
}

static bool loadMetarPreview(const char *file, const char *icao, Metar &report) {
  FILE *input = fopen(file, "rb");
  if (!input) return false;
  char data[8193];
  size_t n = fread(data, 1, sizeof(data), input);
  fclose(input);
  return n <= 8192 && metarParse(data, n, icao, report);
}

static lv_indev_data_t pointerSample;
static void previewPointer(lv_indev_t *, lv_indev_data_t *data) {
  data->point = pointerSample.point;
  data->state = pointerSample.state;
}

/* Optional directory with time.txt (UTC frame ID) and the nine x-y.jpg JMA tiles. */
static bool loadCloudPreview(const char *dir, float lat, float lon, CloudFrame &frame, uint16_t *pixels) {
  if (!dir || !dir[0]) return false;
  char path[1024];
  snprintf(path, sizeof(path), "%s/time.txt", dir);
  FILE *file = fopen(path, "rb");
  if (!file) return false;
  bool valid = fscanf(file, "%14s", frame.observed) == 1 && cloudEpoch(frame.observed);
  fclose(file);
  if (!valid) return false;
  cloudRegion(frame, lat, lon);
  static uint8_t bytes[64 * 1024];
  uint16_t palette[256];
  alignas(4) uint8_t work[4096];
  cloudPalette(palette);
  for (int y = 0; y < 3; ++y) {
    for (int x = 0; x < 3; ++x) {
      snprintf(path, sizeof(path), "%s/%d-%d.jpg", dir, frame.tileX + x, frame.tileY + y);
      file = fopen(path, "rb");
      if (!file) return false;
      size_t n = fread(bytes, 1, sizeof(bytes), file);
      fclose(file);
      if (!cloudDecodeTile(bytes, n, pixels + y * CLOUD_TILE * CLOUD_SIDE + x * CLOUD_TILE,
                           palette, work)) return false;
    }
  }
  frame.pixels = pixels;
  return true;
}

int main(void) {
  lv_init();

  lv_display_t *disp = lv_display_create(W, H);
  lv_display_set_flush_cb(disp, flush_cb);
  lv_display_set_buffers(disp, fb, NULL, sizeof(fb), LV_DISPLAY_RENDER_MODE_DIRECT);

  lv_obj_t *scr = lv_screen_active();
  lv_obj_set_style_bg_color(scr, lv_color_hex(0x000000), 0);

  uiLvInit(scr);
  buildScene();

  UiModel m;
  memset(&m, 0, sizeof(m));
  m.scene    = &S;
  m.city     = "CHANGSHA";
  m.clock    = "T+00:02";
  m.wifiBars = 3;
  m.source   = FlightSource::Demo;
  m.frameMs  = 6020;
  m.utcNow = 1793986200;
  m.snapshotAge = -1;
  m.sel      = 0;
  m.focus    = FOCUS;
  for (int i = 0; i < S.orderCount; ++i) if (&S.blips[S.order[i]] == FOCUS) m.sel = i;
  const Station *airport = stationFind("CSX");
  m.stationLat = airport ? airport->lat100 / 100.0f : 28.19f;
  m.stationLon = airport ? airport->lon100 / 100.0f : 112.97f;
  m.stationCode = "CSX";
  m.stationIcao = airport ? airport->icao : nullptr;
  m.own = {28.12f, 113.12f, true, false};
  m.hist     = HIST;
  m.histCount = TRK_POINTS;

  uiLvShow(0); uiLvUpdate(m, 0); pump(3); savePage("lvgl_radar");
  uiLvShow(1); uiLvUpdate(m, 1); pump(3); savePage("lvgl_list");
  buildDetailSample();
  m.live = false;
  m.source = FlightSource::Demo;
  m.snapshotAge = -1;
  m.lookup = &DEMO_LOOKUP;
  m.destinationIcao = DEMO_LOOKUP.destination.icao;
  Metar arrival = {};
  if (const char *file = getenv("RADAR_DESTINATION_METAR_FIXTURE")) {
    if (!loadMetarPreview(file, m.destinationIcao, arrival)) return 1;
    m.metar = &arrival;
    m.utcNow = arrival.utc + 60;
  }
  uiLvShow(2); uiLvUpdate(m, 2); pump(3); savePage("lvgl_detail");

  /* Drag over the scope through LVGL's pointer input, just like the touch backend. */
  lv_indev_t *pointer = lv_indev_create();
  lv_indev_set_type(pointer, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(pointer, previewPointer);
  pointerSample.state = LV_INDEV_STATE_PRESSED;
  for (int i = 0; i <= 12; ++i) {
    pointerSample.point = {W / 2, H * 9 / 10 - i * (H / 16)};
    pump(3);
  }
  pointerSample.state = LV_INDEV_STATE_RELEASED;
  pump(25);
  assert(lv_obj_get_scroll_y(dt_scroll) > 0);
  lv_obj_scroll_to_y(dt_scroll, H - 25, LV_ANIM_OFF);
  pump(3);
  savePage("lvgl_detail_info");
  assert(dt_arrival.layout && strcmp(dt_arrival.layout->iata, "PKX") == 0);
  assert(strcmp(m.stationCode, dt_arrival.layout->iata) != 0);
  lv_area_t cardArea, scrollArea;
  lv_obj_get_coords(dt_arrivalCard, &cardArea);
  lv_obj_get_coords(dt_scroll, &scrollArea);
  lv_obj_scroll_to_y(dt_scroll, lv_obj_get_scroll_y(dt_scroll) + cardArea.y1 - scrollArea.y1 - 4,
                     LV_ANIM_OFF);
  g_settings.chinese = true;
  uiLvUpdate(m, UI_PAGE_DETAIL);
  pump(3);
  savePage("lvgl_destination");
  g_settings.chinese = false;
  Metar otherAirport = arrival;
  strcpy(otherAirport.icao, m.stationIcao);
  m.metar = &otherAirport;
  uiLvUpdate(m, UI_PAGE_DETAIL);
  assert(dt_arrival.windTrue == -1 && lv_obj_has_flag(dt_arrival.raw, LV_OBJ_FLAG_HIDDEN));
  m.metar = nullptr;
  m.lookup = nullptr;
  m.destinationIcao = nullptr;
  uiLvUpdate(m, UI_PAGE_DETAIL);
  assert(lv_obj_has_flag(dt_arrivalCard, LV_OBJ_FLAG_HIDDEN));
  uiLvShow(1);
  uiLvShow(2);
  pump(3);
  assert(lv_obj_get_scroll_y(dt_scroll) == 0);
  RecentFlight recent = {};
  recent.fix.seenUtc = 1793965320;
  recent.fix.nearest = 3.2f;
  m.recentMode = true;
  m.recent = &recent;
  uiLvUpdate(m, UI_PAGE_DETAIL);
  pump(3);
  assert(dt_track.recent && !dt_track.hasForecast);
  savePage("lvgl_recent");
  m.recentMode = false;
  m.recent = nullptr;

  CloudFrame cloud = {};
  static uint16_t cloudPixels[CLOUD_SIDE * CLOUD_SIDE];
  const char *fixture = getenv("RADAR_CLOUD_FIXTURE");
  if (fixture && !loadCloudPreview(fixture, m.stationLat, m.stationLon, cloud, cloudPixels)) {
    fprintf(stderr, "[lvgl] satellite fixture is missing or unreadable\n");
    return 1;
  }
  m.cloud = &cloud;
  m.cloudState = cloud.pixels ? CloudState::Ready : CloudState::Offline;
  CloudTimeline timeline = {};
  CloudFrame earlierFrame = {};
  if (cloud.pixels) {
    strcpy(timeline.stamps[0], cloud.observed);
    // Only the supplied frame is rendered. A second slot exercises the scrub controls.
    time_t earlier = (time_t)(cloudEpoch(cloud.observed) - 600);
    const struct tm *utc = gmtime(&earlier);
    timeline.count = utc && strftime(timeline.stamps[1], sizeof(timeline.stamps[1]),
                                      "%Y%m%d%H%M%S", utc) ? 2 : 1;
    if (const char *past = getenv("RADAR_CLOUD_HISTORY_FIXTURE")) {
      static uint16_t earlierPixels[CLOUD_SIDE * CLOUD_SIDE];
      if (!loadCloudPreview(past, m.stationLat, m.stationLon, earlierFrame, earlierPixels)) return 1;
      if (cloudEpoch(earlierFrame.observed) >= cloudEpoch(cloud.observed)) return 1;
      strcpy(timeline.stamps[1], earlierFrame.observed);
      timeline.count = 2;
    }
  }
  m.cloudTimeline = &timeline;
  uiLvShow(UI_PAGE_CLOUD);
  uiLvUpdate(m, UI_PAGE_CLOUD);
  pump(3);
  savePage("lvgl_cloud");
  if (cloud.pixels) {
    lv_area_t map;
    lv_obj_get_coords(cl_map, &map);
    int midX = W / 2, midY = (map.y1 + map.y2) / 2;
    lv_point_t p[2] = {{midX - 32, midY}, {midX + 32, midY}};
    cloudContacts(nullptr, 0);
    float base = cl_scale;
    cloudContacts(p, 2);
    p[0].x -= 28;
    p[1].x += 28;
    cloudContacts(p, 2);
    assert(cl_scale > base * 1.5f);
    cloudContacts(nullptr, 0);
    p[0] = {2, midY};
    cloudContacts(p, 1);
    p[0].x += W / 4;
    assert(cloudContacts(p, 1) == CloudTouch::Back);
    cloudContacts(nullptr, 0);
    p[0] = {W - 2, midY};
    cloudContacts(p, 1);
    p[0].x -= W / 4;
    assert(cloudContacts(p, 1) == CloudTouch::Next);
    cloudPickTime(0);
    assert(strcmp(cloudReplayWanted(), timeline.stamps[1]) == 0);
    m.cloudReplay = true;
    if (earlierFrame.pixels) m.cloud = &earlierFrame;
    uiLvUpdate(m, UI_PAGE_CLOUD);
    assert(lv_obj_has_flag(cl_blip, LV_OBJ_FLAG_HIDDEN));
    if (earlierFrame.pixels) assert(cl_imageSrc.data == reinterpret_cast<const uint8_t *>(earlierFrame.pixels));
    cloudStopReplay();
    assert(!cloudReplayWanted()[0]);
    m.cloudReplay = false;
    m.cloud = &cloud;
  }
  /* 风场页：读一份真实的 open-meteo 返回（RADAR_WIND_FIXTURE 指向 wind.json） */
  WindField wind = {};
  /* 没设环境变量就用仓库里那份真实抓取的风场样本 */
  const char *windFixture = getenv("RADAR_WIND_FIXTURE");
  if (!windFixture || !windFixture[0]) windFixture = ".wind/wind.json";
  bool windOk = false;
  if (windFixture && windFixture[0]) {
    FILE *wf = fopen(windFixture, "rb");
    if (wf) {
      static char wbuf[64 * 1024];
      size_t n = fread(wbuf, 1, sizeof(wbuf) - 1, wf);
      fclose(wf);
      wbuf[n] = 0;
      windOk = windParse(wbuf, n, wind);
    }
  }
  if (!windOk) fprintf(stderr, "[lvgl] wind fixture missing: %s\n", windFixture ? windFixture : "(unset)");
  m.wind = &wind;
  m.windState = windOk ? WindState::Ready : WindState::Offline;
  Metar metar = {};
  if (const char *file = getenv("RADAR_METAR_FIXTURE")) {
    if (!m.stationIcao || !loadMetarPreview(file, m.stationIcao, metar)) return 1;
    m.metar = &metar;
    m.utcNow = metar.utc + 60;
  }
  uiLvShow(UI_PAGE_WIND);
  uiLvUpdate(m, UI_PAGE_WIND);
  pump(140);  /* 粒子跑够 20 步，尾巴才看得出来 */
  savePage("lvgl_wind");
  lv_obj_send_event(wd_metar, LV_EVENT_CLICKED, nullptr);
  uiLvUpdate(m, UI_PAGE_WIND);
  pump(3);
  savePage("lvgl_airport");
  g_settings.chinese = true;
  uiLvUpdate(m, UI_PAGE_WIND);
  pump(3);
  savePage("lvgl_airport_zh");
  lv_obj_update_layout(wd_metarPanel);
  lv_obj_scroll_to_y(wd_metarPanel, 1000, LV_ANIM_OFF);
  pump(3);
  savePage("lvgl_airport_metar_zh");
  g_settings.chinese = false;
  lv_obj_add_flag(wd_metarPanel, LV_OBJ_FLAG_HIDDEN);

  /* 设置页（第 6 页）：PC 上用示意值渲染 */
  snprintf(wifiCurrent, sizeof(wifiCurrent), "RADAR-DEMO-2.4G");
  wifiStateNow = WifiState::Online;
  g_settings.brightness = 230;
  g_settings.source = 0;
  g_settings.rangeKm = nmToKm(25);
  g_settings.particles = true;
  g_settings.nightAuto = true;
  g_settings.ownManual = true;
  snprintf(g_settings.station, sizeof(g_settings.station), "%s", m.stationCode);
  uiLvShow(UI_PAGE_SETTINGS);
  uiLvUpdate(m, UI_PAGE_SETTINGS);
  pump(3);
  savePage("lvgl_settings");
  lv_obj_send_event(st_row[9], LV_EVENT_CLICKED, nullptr);
  assert(g_settings.chinese);
  uiLvUpdate(m, UI_PAGE_SETTINGS);
  pump(3);
  savePage("lvgl_settings_zh");
  lv_obj_send_event(st_row[9], LV_EVENT_CLICKED, nullptr);
  assert(!g_settings.chinese);

  // A displayed unit never changes the underlying range or source values.
  float physicalRange = g_settings.rangeKm;
  float trackRange = detailProject(m).rangeKm;
  lv_obj_send_event(st_row[10], LV_EVENT_CLICKED, nullptr);
  assert(g_settings.metricDistance && g_settings.metricSpeed && g_settings.metricAltitude && g_settings.metricWind);
  assert(g_settings.rangeKm == physicalRange);
  assert(detailProject(m).rangeKm == trackRange);
  assert(fabsf(uiSpeedValue(100) - 185.2f) < .01f);
  assert(fabsf(uiAltitudeValue(1000) - 304.8f) < .01f);
  assert(fabsf(uiWindValue(10) - 10) < .01f);
  uiLvUpdate(m, UI_PAGE_SETTINGS);
  assert(strcmp(lv_label_get_text(st_val[10]), "METRIC") == 0);
  savePage("lvgl_settings_metric");
  float viewScale = cl_scale;
  cloudUpdate(m);
  assert(strstr(lv_label_get_text(cl_scaleLabel), "km"));
  assert(cl_scale == viewScale);
  m.lookup = &DEMO_LOOKUP;
  m.destinationIcao = DEMO_LOOKUP.destination.icao;
  m.metar = &arrival;
  uiLvShow(UI_PAGE_DETAIL); uiLvUpdate(m, UI_PAGE_DETAIL);
  assert(strstr(lv_label_get_text(dt_dist), "km"));
  assert(strstr(lv_label_get_text(dt_speed), "km/h"));
  assert(strstr(lv_label_get_text(dt_alt), " m"));
  assert(strstr(lv_label_get_text(dt_arrival.summary), "m/s"));
  assert(strcmp(lv_label_get_text(dt_arrival.raw), arrival.raw) == 0);
  savePage("lvgl_detail_metric");
  m.metar = &metar;
  uiLvShow(UI_PAGE_WIND); uiLvUpdate(m, UI_PAGE_WIND);
  assert(strstr(lv_label_get_text(wd_site), "m/s"));
  savePage("lvgl_wind_metric");
  lv_obj_send_event(st_row[14], LV_EVENT_CLICKED, nullptr);
  settingsUpdate(m);
  assert(strcmp(lv_label_get_text(st_val[10]), "CUSTOM") == 0);
  assert(strcmp(uiWindUnit(), "kt") == 0 && strcmp(uiDistanceUnit(), "km") == 0);
  lv_obj_send_event(st_row[14], LV_EVENT_CLICKED, nullptr);
  lv_obj_send_event(st_row[10], LV_EVENT_CLICKED, nullptr);
  assert(!g_settings.metricDistance && !g_settings.metricSpeed && !g_settings.metricAltitude && !g_settings.metricWind);
  cloudUpdate(m);
  assert(strstr(lv_label_get_text(cl_scaleLabel), "NM"));

  // Interrupted navigation and burn-in shifts must settle without displaced pages.
  uiLvShow(UI_PAGE_RADAR); uiLvUpdate(m, UI_PAGE_RADAR); pump(20);
  uiLvShow(UI_PAGE_LIST); uiLvUpdate(m, UI_PAGE_LIST); pump(5);
  assert(uiLvAnimating());
  assert(lv_obj_get_x(ls_screen) < 0 && lv_obj_get_x(ls_screen) > -W);
  uiLvShift(1, -1);
  uiLvShow(UI_PAGE_RADAR); uiLvUpdate(m, UI_PAGE_RADAR); pump(20);
  assert(!uiLvAnimating());
  for (int i = 0; i < UI_PAGE_COUNT; ++i) {
    assert(lv_obj_get_x(ui_pg[i]) == 1 && lv_obj_get_y(ui_pg[i]) == -1);
    assert(lv_obj_has_flag(ui_pg[i], LV_OBJ_FLAG_HIDDEN) == (i != UI_PAGE_RADAR));
  }
  uiLvShift(0, 0); pump(100);
  for (auto *dot : ui_nav) if (dot) assert(lv_obj_has_flag(dot, LV_OBJ_FLAG_HIDDEN));

#if PREVIEW_W == 480 && PREVIEW_H == 480
  const char *directory = getenv("RADAR_SCREENSHOT_DIR");
  char motionDir[1024];
  snprintf(motionDir, sizeof(motionDir), "%s/motion", directory ? directory : ".");
  _mkdir(motionDir);
  cloudCenter();
  const int pages[] = {UI_PAGE_LIST, UI_PAGE_RADAR, UI_PAGE_CLOUD, UI_PAGE_RADAR};
  int frameNumber = 0;
  for (int page : pages) {
    uiLvShow(page); uiLvUpdate(m, page);
    for (int frame = 0; frame < 18; ++frame) {
      lv_tick_inc(20); lv_timer_handler(); lv_refr_now(nullptr);
      char path[1100];
      snprintf(path, sizeof(path), "%s/frame_%03d.bmp", motionDir, frameNumber++);
      saveBmp(path);
    }
  }
#endif

  printf("[lvgl] saved 16 pages; units, interrupted navigation and transient indicators passed\n");
  return 0;
}
