/* ============================================================
   radar-01 · 主程序（LVGL 渲染）
   ------------------------------------------------------------
   input.h   输入抽象 → InputEvent
   app.h     页面索引 / 选中状态
   net.h     取数（WiFi + 定位 + ADS-B）
   store.h   缓存 + 兜底
   scene.h   经纬度 → 像素
   track.h   历史轨迹
   lv_port.h LVGL ↔ ILI9341 桥
   ui_lvgl/  四个页面（LVGL）
   ============================================================ */

#include "config.h"
#include "lcd.h"
#include "model.h"
#include "net.h"
#include "store.h"
#include "track.h"
#include "encounters.h"
#include "scene.h"
#include "flight_worker.h"
#include "cloud_worker.h"
#include "wind_worker.h"
#include "metar_worker.h"
#include "station.h"
#include "input.h"
#include "app.h"
#include "lvgl.h"
#include "lv_port.h"
#include "ui/ui.h"
#include "ui_lvgl/ui_lvgl.h"

static FlightList g_list;
static Scene      g_scene;
static Scene      g_recentScene;
static TrkPoint   g_hist[TRK_POINTS];

static float g_lat = HOME_LAT;
static float g_lon = HOME_LON;
static bool  g_stationViaIp;
static OwnPosition g_own, g_ip;
static char g_ipCity[24] = "?";
static char  g_city[24] = "?";
static char  g_clock[9] = "T+00:00";

static uint32_t tPoll = 0;
static uint32_t tShift = 0;
static uint32_t tDim = 0;
static int shiftStep = 0;
static uint32_t tFrame = 0;
static uint32_t tTick = 0;
static int g_wifiBars = 0;
static int g_lastPage = -1;
static uint16_t *g_retiredCloud;

static const Scene &activeScene() {
  return appRecent() ? g_recentScene : g_scene;
}

static const char *selectedIcao() {
  const Station *station = stationFind(g_settings.station);
  return station && station->icao[0] ? station->icao : nullptr;
}

static void applyStation() {
  g_own = g_settings.ownManual ? OwnPosition{g_settings.ownLat, g_settings.ownLon, true, false} : g_ip;
  g_lat = g_own.known ? g_own.lat : HOME_LAT;
  g_lon = g_own.known ? g_own.lon : HOME_LON;
  snprintf(g_city, sizeof(g_city), "%s", g_own.known ? (g_own.viaIp ? g_ipCity : "YOU") : "CENTER");
  g_stationViaIp = g_own.viaIp;
  if (stationApply(g_settings.station, g_lat, g_lon, g_city, sizeof(g_city))) g_stationViaIp = false;
  windSetStation(g_lat, g_lon);
}

/* 夜间降亮度：AMOLED 没有背光，靠面板命令调；对不了时就保持白天的值 */
static void applyBrightness() {
#if NIGHT_DIM
  time_t now = time(nullptr);
  if (now < 1704067200) return;              /* 还没对时 */
  int hour = (int)(((now / 3600) + TZ_OFFSET_H) % 24);
  bool night = g_settings.nightAuto && (hour >= 22 || hour < 7);
  uint8_t base = g_settings.brightness;
  lcdSetBrightness(night ? (uint8_t)(base * 40 / 100) : base);
#endif
}

static void updateClock() {
  uint32_t s = millis() / 1000;
  snprintf(g_clock, sizeof(g_clock), "T+%02u:%02u",
           (unsigned)((s / 60) % 100), (unsigned)(s % 60));
}

static void refreshScene() {
  sceneBuild(g_list, g_lat, g_lon, LCD_W, LCD_H, (float)g_settings.rangeKm, g_scene);
  appRebindSelection(activeScene());
}

static UiModel makeModel() {
  UiModel m = {};
  m.recentMode = appRecent();
  if (m.recentMode) {
    recentScene(g_recentScene, g_lat, g_lon, millis());
    appRebindSelection(g_recentScene);
    m.recentRows = recentRows;
  }
  m.scene    = &activeScene();
  m.city     = g_city;
  m.clock    = g_clock;
  m.wifiBars = g_wifiBars;
  m.frameMs  = millis();
  m.stationLat = g_lat;
  m.stationLon = g_lon;
  m.stationViaIp = g_stationViaIp;
  m.own = g_own;
  time_t utc = time(nullptr);
  m.utcNow = utc >= 1704067200 ? (uint32_t)utc : 0;
  m.stationIcao = selectedIcao();
  m.source = g_list.source;
  m.cloud = &cloudFrame;
  m.cloudTimeline = &cloudTimeline;
  const char *wanted = cloudReplayWanted();
  m.cloudReplay = wanted[0];
  if (m.cloudReplay && cloudReplayFrame.pixels && strcmp(cloudReplayFrame.observed, wanted) == 0)
    m.cloud = &cloudReplayFrame;
  m.cloudReplayFailed = m.cloudReplay && (cloudReplayError(wanted) || !wifiOk());
  m.wind = &windField;
  m.windState = windStatus();
  m.stationCode = g_settings.station[0] ? g_settings.station : nullptr;
  m.cloudState = cloudStatus();
  m.snapshotAge = (g_list.source == FlightSource::AdsbLol || g_list.source == FlightSource::AdsbFi)
                  ? (m.frameMs - g_list.updatedMs) / 1000.0f : -1;
  m.live = g_list.ok && m.snapshotAge >= 0 && m.snapshotAge <= 45 && !m.recentMode;
  if (m.live && appPage() == PAGE_RADAR) m.approach = findApproach(g_scene, g_own, m.snapshotAge);

  m.sel = appSel();
  m.focus = (m.sel >= 0 && m.sel < m.scene->orderCount)
              ? &m.scene->blips[m.scene->order[m.sel]]
              : nullptr;

#if !USE_MOCK_DATA
  if (appPage() == PAGE_DETAIL && m.focus && !m.recentMode && m.source != FlightSource::Demo)
    m.lookup = flightLookupFor(*m.focus, m.frameMs, m.lookupPending);
#endif
  if (m.lookup && m.lookup->hasRoute) {
    const auto &airport = m.lookup->destination;
    if (airportIcaoValid(airport.icao)) m.destinationIcao = airport.icao;
    else if (airportIcaoValid(airport.code)) m.destinationIcao = airport.code;
    else {
      const auto *layout = airportLayoutFind(airport.code);
      if (layout && layout->icao[0]) m.destinationIcao = layout->icao;
    }
  }
  if (m.recentMode && m.focus) m.recent = recentFind(m.focus->key);
  m.histCount = m.recent ? m.recent->count : m.focus ? trackGet(m.focus->key, g_hist, TRK_POINTS) : 0;
  m.hist = m.recent ? m.recent->history : g_hist;
  return m;
}

static void render() {
  int page = appPage();
  if (page != g_lastPage) {
    uiLvShow(page);
    g_lastPage = page;
  }
  UiModel m = makeModel();
  const char *weatherIcao = page == PAGE_WIND ? m.stationIcao :
                           page == PAGE_DETAIL ? m.destinationIcao : nullptr;
  metarTick(m.frameMs, weatherIcao);
  m.metar = metarFor(weatherIcao);
  m.metarLoading = metarPendingFor(weatherIcao);
  uiLvUpdate(m, page);
  if (page == PAGE_CLOUD && g_retiredCloud) {
    free(g_retiredCloud);
    g_retiredCloud = nullptr;
  }
}

static void acceptSnapshot() {
  if (g_list.count) storeSave(g_list);
  refreshScene();
  uint32_t now = millis();
  time_t utc = time(nullptr);
  encounterUpdate(g_scene, g_own, now, utc >= 1704067200 ? (uint32_t)utc : 0);
  trackUpdate(g_list, now);
}

static bool pull() {
  if (!netFetch(g_lat, g_lon, g_list)) { g_list.ok = false; return false; }
  acceptSnapshot();
  return true;
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.printf("[boot] radar main / PSRAM=%u bytes\n", (unsigned)ESP.getPsramSize());

  lcdInit();
  lvPortInit();
  lv_tick_set_cb((lv_tick_get_cb_t)millis);

  uiLvInit(lv_screen_active());
  lv_mem_monitor_t uiMemory;
  lv_mem_monitor(&uiMemory);
  Serial.printf("[lv] six pages ready / pool=%u used=%u%%\n",
                (unsigned)uiMemory.total_size, (unsigned)uiMemory.used_pct);
  inputBegin();
  appBegin();

  bool haveCache = storeLoad(g_list);
  if (!haveCache) {
#if USE_MOCK_DATA
    demoData(g_lat, g_lon, g_list);
#endif
  } else {
    Serial.printf("[store] 缓存 %d 架\n", g_list.count);
  }

  settingsLoad();
  lcdSetBrightness(g_settings.brightness);
  applyStation();

  Serial.println("[wifi] starting (non-blocking)");
  wifiBegin();                 /* 有凭据就开始连；没有就进配网 AP */
  g_wifiBars = wifiBars();

#if !USE_MOCK_DATA
  flightWorkerBegin();
#endif

  cloudRestore();          /* 有断电前的云图就先解出来，首屏直接有图 */

  updateClock();
  refreshScene();

  render();
  lv_timer_handler();

  tPoll = millis();
  tFrame = millis();
  tTick = millis();
  Serial.printf("[boot] ready / heap=%u psramFree=%u\n",
                (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getFreePsram());
}

#if !USE_MOCK_DATA
struct StartupLocation {
  OwnPosition position;
  char city[24];
};

static void startupLocationTask(void *context) {
  StartupLocation result = {};
  result.position.known = result.position.viaIp =
      netLocate(&result.position.lat, &result.position.lon, result.city, sizeof(result.city));
  xQueueOverwrite((QueueHandle_t)context, &result);
  vTaskDelete(nullptr);
}
#endif

/* 对时和 IP 定位并行，位置查询期间仍然处理触控和界面。 */
static void networkBootstrap() {
#if !USE_MOCK_DATA
  static bool started, firstPoll;
  static QueueHandle_t locationResults;
  if (!started && wifiOk()) {
    started = true;
    configTime(0, 0, "ntp.aliyun.com", "ntp.tencent.com", "pool.ntp.org");
    if (USE_IP_LOCATION) {
      locationResults = xQueueCreate(1, sizeof(StartupLocation));
      if (locationResults &&
          xTaskCreate(startupLocationTask, "ip-location", 6144, locationResults, 1, nullptr) != pdPASS) {
        vQueueDelete(locationResults);
        locationResults = nullptr;
      }
    }
  }
  StartupLocation result;
  if (locationResults && xQueueReceive(locationResults, &result, 0) == pdTRUE) {
    vQueueDelete(locationResults);
    locationResults = nullptr;
    if (result.position.known) {
      g_ip = result.position;
      snprintf(g_ipCity, sizeof(g_ipCity), "%s", result.city);
      applyStation();
      refreshScene();
    }
  }
  if (firstPoll || !wifiOk() || !netClockReady() ||
      (locationResults && !g_settings.station[0] && !g_own.known)) return;
  firstPoll = true;
  tPoll = millis();
  if (flightRequests) flightSchedulePoll(g_lat, g_lon);
  else pull();
#endif
}

void loop() {
  uint32_t now = millis();

  wifiTick();                  /* WiFi 状态机：连接/重连/配网，不阻塞 */
  static uint32_t tHealth = 0;
  if (now - tHealth >= 30000) {
    tHealth = now;
    Serial.printf("[health] uptime=%us page=%d wifi=%d flights=%d heap=%u psramFree=%u cloud=%d wind=%d utc=%lu\n",
                  (unsigned)(now / 1000), appPage(), wifiOk(), g_list.count,
                  (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getFreePsram(),
                  (int)cloudStatus(), (int)windStatus(), (unsigned long)time(nullptr));
  }
  if (settingsTakeSceneDirty()) { encounterReset(false); refreshScene(); }
  if (settingsTakeStationDirty()) {                 /* 设置页换了站点 */
    float oldLat = g_lat, oldLon = g_lon;
    OwnPosition oldOwn = g_own;
    applyStation();
    if (oldLat != g_lat || oldLon != g_lon || oldOwn.lat != g_own.lat ||
        oldOwn.lon != g_own.lon || oldOwn.known != g_own.known) encounterReset();
    g_list.ok = false;
    cloudStopReplay();
    refreshScene();
    tPoll = now - POLL_MS;
  }
  g_wifiBars = wifiBars();
  networkBootstrap();

  /* LVGL 心跳 */
  lv_tick_inc(now - tTick);
  tTick = now;

  InputEvent e = inputPoll();
  if (e == EV_NONE) e = uiLvTakeInput(activeScene());
  if (e != EV_NONE) {
    uiLvNavigation(e);
    int previousPage = appPage();
    if (previousPage == PAGE_DETAIL && (e == EV_UP || e == EV_DOWN))
      detailScroll(e == EV_DOWN ? 1 : -1);
    bool wasRecent = appRecent();
    appHandle(e, activeScene());
    if (wasRecent != appRecent()) appRebindSelection(activeScene());
    render();
    lv_timer_handler();
    tFrame = now;
  }

#if USE_MOCK_DATA
  static uint32_t tDemo = 0;
  if (now - tDemo >= 2000) {
    tDemo = now;
    demoAdvance(g_list, 2.0f);
    refreshScene();
    trackUpdate(g_list, now);
  }
#endif

  if (now - tPoll >= POLL_MS) {
    tPoll = now;
#if !USE_MOCK_DATA
    if (netClockReady()) {
      if (flightRequests) flightSchedulePoll(g_lat, g_lon);
      else if (!pull()) g_list.ok = false;
    }
#endif
  }
#if !USE_MOCK_DATA
  static FlightList next;
  if (flightReceivePoll(next, g_lat, g_lon)) {
    if (next.ok) {
      g_list = next;
      acceptSnapshot();
    } else {
      g_list.ok = false;
    }
  }
  flightReceiveLookup(now);
  windReceive();
  if (appPage() == PAGE_WIND) windSchedule(now);
  bool cloudChanged = cloudReceive(g_retiredCloud);
  if (appPage() == PAGE_CLOUD) {
    cloudSchedule(now, g_lat, g_lon, cloudReplayWanted());
    if (cloudChanged) render();
  }
#endif

  /* 防烧屏：每 5 分钟挪 1 px，五个位置轮换 */
  if (now - tShift >= BURN_IN_MS) {
    tShift = now;
    static const int8_t OFFSETS[5][2] = {{0, 0}, {1, 1}, {0, -1}, {-1, 1}, {1, 0}};
    shiftStep = (shiftStep + 1) % 5;
    uiLvShift(OFFSETS[shiftStep][0], OFFSETS[shiftStep][1]);
  }
  if (now - tDim >= 60000) {
    tDim = now;
    applyBrightness();
  }

  if (now - tFrame >= FRAME_MS) {
    tFrame = now;
    updateClock();
    render();
  }

  lv_timer_handler();
}
