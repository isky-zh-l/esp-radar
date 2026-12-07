#ifndef RADAR01_PAGE_SETTINGS_H
#define RADAR01_PAGE_SETTINGS_H
/* ============================================================
   page_settings.h —— 设置页（第 6 页，最右）
   ------------------------------------------------------------
   WiFi（扫描/连接/手机配网）、数据源、量程、亮度、
   风粒子、夜间自动亮度、清除凭据。
   改完立刻生效并写 NVS，不需要重启。
   ============================================================ */

#include <stdio.h>
#include <string.h>
#include "lvgl.h"
#include "language.h"
#include "ui/ui.h"
#include "ui/style.h"
#include "config.h"
#include "settings.h"
#include "wifi_manager.h"
#include "station.h"

#define ST_BG     COL_BG
#define ST_ROW    COL_PANEL
#define ST_LINE   lv_color_hex(0x254554)
#define ST_TEXT   lv_color_hex(0xE8FFF2)
#define ST_MUTED  COL_MUTED
#define ST_GREEN  lv_color_hex(0x49E58B)
#define ST_AMBER  lv_color_hex(0xF5C478)
#define ST_CYAN   lv_color_hex(0x7EE7EC)

#define ST_ROWS 15

static lv_obj_t *st_screen, *st_row[ST_ROWS], *st_val[ST_ROWS], *st_ip;
static lv_obj_t *st_back;
static const char *const st_names[ST_ROWS] = {"WIFI", "AIRPORT / CENTER", "SOURCE", "RANGE", "BRIGHT",
    "WIND FX", "NIGHT DIM", "RESET WIFI", "MY POSITION", "LANGUAGE",
    "UNITS", "DISTANCE", "AIRCRAFT SPEED", "ALTITUDE", "WIND SPEED"};
static const char *const st_namesZh[ST_ROWS] = {"无线网络", "机场 / 中心", "数据源", "量程", "亮度",
    "风场粒子", "夜间调光", "清除网络", "我的位置", "语言",
    "显示单位", "距离", "飞机速度", "高度", "风速"};
static lv_obj_t *st_panel, *st_panelList, *st_scanBtn;
static lv_obj_t *st_kbPanel, *st_ta, *st_kb, *st_kbTitle;
static char st_pendingSsid[33];
static int st_kbMode;       /* 0 密码 · 1 机场代码 · 2 纬度 · 3 经度 */
static float st_ownLat;
static float st_ownRefLat = HOME_LAT, st_ownRefLon = HOME_LON;

static const char *stSourceName(uint8_t s) { return s == 1 ? "ADSB.FI" : "ADSB.LOL"; }

static const char *stWifiText() {
  switch (wifiStateNow) {
    case WifiState::Online:     return wifiCurrent[0] ? wifiCurrent : uiLang("CONNECTED", "已连接");
    case WifiState::Connecting: return uiLang("CONNECTING", "连接中");
    case WifiState::Portal:     return uiLang("SETUP AP", "配网热点");
    case WifiState::Failed:     return uiLang("NO NET", "网络不可用");
    default:                    return uiLang("NOT SET", "未设置");
  }
}

static inline void stApplyBrightness() {
#if defined(ARDUINO)
  lcdSetBrightness(g_settings.brightness);
#endif
}

static void stSaveAndApply() {
  settingsSave();
  stApplyBrightness();
}

/* 站点面板 */
static lv_obj_t *st_stPanel, *st_stList;
static bool stStationDirty;

static inline bool settingsTakeStationDirty() {
  bool v = stStationDirty;
  stStationDirty = false;
  return v;
}

static void stStationPick(const char *code) {
  snprintf(g_settings.station, sizeof(g_settings.station), "%s", code ? code : "");
  settingsSave();
  stStationDirty = true;
  lv_obj_add_flag(st_stPanel, LV_OBJ_FLAG_HIDDEN);
}

/* 让主循环知道场景要重建（量程变了） */
static bool stSceneDirty;
static inline bool settingsTakeSceneDirty() {
  bool v = stSceneDirty;
  stSceneDirty = false;
  return v;
}

/* ---------- 行为 ---------- */

static void stToggleSource(lv_event_t *) {
  g_settings.source = g_settings.source ? 0 : 1;
  stSaveAndApply();
}

static void stCycleRange(lv_event_t *) {
  float current = uiDistanceValue(g_settings.rangeKm);
  float next = g_settings.metricDistance ? (current < 24.99f ? 25 : current < 49.99f ? 50 :
               current < 99.99f ? 100 : current < 199.99f ? 200 : 25) :
               (current < 9.99f ? 10 : current < 24.99f ? 25 : current < 49.99f ? 50 : current < 99.99f ? 100 : 10);
  g_settings.rangeKm = g_settings.metricDistance ? next : nmToKm(next);
  stSceneDirty = true;
  stSaveAndApply();
}

static void stBright(lv_event_t *e) {
  int delta = (int)(intptr_t)lv_event_get_user_data(e);
  int v = (int)g_settings.brightness + delta;
  if (v < 20) v = 20;
  if (v > 255) v = 255;
  g_settings.brightness = (uint8_t)v;
  stSaveAndApply();
}

static void stToggleParticles(lv_event_t *) {
  g_settings.particles = !g_settings.particles;
  stSaveAndApply();
}

static void stToggleNight(lv_event_t *) {
  g_settings.nightAuto = !g_settings.nightAuto;
  stSaveAndApply();
}

static void stForgetWifi(lv_event_t *) {
  wifiForgetAll();
  wifiStateNow = WifiState::NoCred;
  wifiPortalStart();
}

/* ---------- WiFi 面板 ---------- */
static void stPanelClose(lv_event_t *) {
  lv_obj_add_flag(st_panel, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(st_kbPanel, LV_OBJ_FLAG_HIDDEN);
}

static void stKbCancel(lv_event_t *) {
  lv_obj_add_flag(st_kbPanel, LV_OBJ_FLAG_HIDDEN);
}

static void stKbOk(lv_event_t *) {
  const char *val = lv_textarea_get_text(st_ta);
  if (st_kbMode >= 2) {
    if (st_kbMode == 2 && !val[0]) {
      g_settings.ownManual = false;
    } else {
      char *end;
      float coord = strtof(val, &end);
      int limit = st_kbMode == 2 ? 90 : 180;
      if (end == val || *end || !(coord >= -limit && coord <= limit)) {
        uiLocal(st_kbTitle, "INVALID COORDINATE", "坐标无效", fontM());
        return;
      }
      if (st_kbMode == 2) {
        st_ownLat = coord;
        st_kbMode = 3;
        uiLocal(st_kbTitle, "LONGITUDE  (-180..180)", "经度 (-180..180)", fontM());
        lv_textarea_set_text(st_ta, "");
        return;
      }
      g_settings.ownLat = st_ownLat;
      g_settings.ownLon = coord;
      g_settings.ownManual = true;
    }
    settingsSave();
    stStationDirty = true;
    lv_obj_add_flag(st_kbPanel, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  if (st_kbMode == 1) {            /* 输入的是 IATA 代码 */
    if (stationFind(val)) stStationPick(val);
    lv_obj_add_flag(st_kbPanel, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  const char *pass = val;
  wifiRemember(st_pendingSsid, pass);
  wifiCredIndex = 0;
  wifiStateNow = WifiState::Connecting;
  lv_obj_add_flag(st_kbPanel, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(st_panel, LV_OBJ_FLAG_HIDDEN);
#if defined(ARDUINO) && !USE_MOCK_DATA
  wifiPortalStop();
  wifiStartAttempt();
#endif
}

static void stKbReady(lv_event_t *) {   /* 键盘对勾 */
  stKbOk(nullptr);
}

static void stPickAp(lv_event_t *e) {
  st_kbMode = 0;
  lv_keyboard_set_mode(st_kb, LV_KEYBOARD_MODE_TEXT_LOWER);
  const char *ssid = (const char *)lv_event_get_user_data(e);
  snprintf(st_pendingSsid, sizeof(st_pendingSsid), "%s", ssid ? ssid : "");
  uiCopy(st_kbTitle, st_pendingSsid, fontM());
  lv_textarea_set_text(st_ta, "");
  lv_obj_clear_flag(st_kbPanel, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_state(st_ta, LV_STATE_FOCUSED);
}

static void stScan(lv_event_t *) {
  lv_obj_clean(st_panelList);
  lv_obj_t *hint = lv_label_create(st_panelList);
  lv_obj_set_style_text_font(hint, fontS(), 0);
  lv_obj_set_style_text_color(hint, ST_MUTED, 0);
  lv_label_set_text(hint, "SCANNING 2.4G ...");
  lv_refr_now(nullptr);

#if defined(ARDUINO) && !USE_MOCK_DATA
  wifiScan();
  lv_obj_clean(st_panelList);
  for (int i = 0; i < wifiScanCount; i++) {
    lv_obj_t *row = lv_obj_create(st_panelList);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, lv_pct(100), 38);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(row, ST_ROW, 0);
    lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(row, 6, 0);

    lv_obj_t *l = lv_label_create(row);
    lv_obj_set_style_text_font(l, fontS(), 0);
    lv_obj_set_style_text_color(l, ST_TEXT, 0);
    lv_label_set_text(l, wifiScanList[i].ssid);
    lv_obj_align(l, LV_ALIGN_LEFT_MID, 10, 0);

    lv_obj_t *r = lv_label_create(row);
    lv_obj_set_style_text_font(r, fontS(), 0);
    lv_obj_set_style_text_color(r, wifiScanList[i].enc ? ST_MUTED : ST_AMBER, 0);
    char buf[16];
    snprintf(buf, sizeof(buf), "%d%s", wifiScanList[i].rssi, wifiScanList[i].enc ? "" : " OPEN");
    lv_label_set_text(r, buf);
    lv_obj_align(r, LV_ALIGN_RIGHT_MID, -10, 0);

    static char ssids[WIFI_SCAN_MAX][33];
    snprintf(ssids[i], sizeof(ssids[i]), "%s", wifiScanList[i].ssid);
    lv_obj_add_event_cb(row, stPickAp, LV_EVENT_CLICKED, ssids[i]);
  }
  if (wifiScanCount == 0) {
    lv_obj_t *none = lv_label_create(st_panelList);
    lv_obj_set_style_text_font(none, fontS(), 0);
    lv_obj_set_style_text_color(none, ST_MUTED, 0);
    lv_label_set_text(none, "no 2.4G network found");
  }
#endif
}

static void stOpenStations(lv_event_t *) {
  lv_obj_clear_flag(st_stPanel, LV_OBJ_FLAG_HIDDEN);
  lv_obj_clean(st_stList);

  auto addRow = [&](const char *left, const char *right, const char *code) {
    lv_obj_t *row = lv_obj_create(st_stList);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, lv_pct(100), 40);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(row, ST_ROW, 0);
    lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(row, 6, 0);
    lv_obj_t *l = lv_label_create(row);
    lv_obj_set_style_text_font(l, fontS(), 0);
    lv_obj_set_style_text_color(l, ST_TEXT, 0);
    lv_label_set_text(l, left);
    lv_obj_align(l, LV_ALIGN_LEFT_MID, 10, 0);
    if (right) {
      lv_obj_t *r = lv_label_create(row);
      lv_obj_set_style_text_font(r, fontS(), 0);
      lv_obj_set_style_text_color(r, ST_MUTED, 0);
      lv_label_set_text(r, right);
      lv_obj_align(r, LV_ALIGN_RIGHT_MID, -10, 0);
    }
    static char codes[16][5];
    static int slot = 0;
    char *keep = codes[slot++ % 16];
    snprintf(keep, 5, "%s", code ? code : "");
    lv_obj_add_event_cb(row, [](lv_event_t *e) {
      stStationPick((const char *)lv_event_get_user_data(e));
    }, LV_EVENT_CLICKED, keep);
  };

  addRow("MY LOCATION", "center on me", "");
  int idx[8];
  float dist[8];
  int n = stationNearest(st_ownRefLat, st_ownRefLon, idx, dist, 8);
  for (int i = 0; i < n; i++) {
    char right[12];
    snprintf(right, sizeof(right), "%.0f %s", uiDistanceValue(dist[i]), uiDistanceUnit());
    addRow(STATIONS[idx[i]].code, right, STATIONS[idx[i]].code);
  }

  lv_obj_t *type = lv_obj_create(st_stList);
  lv_obj_remove_style_all(type);
  lv_obj_set_size(type, lv_pct(100), 40);
  lv_obj_set_style_bg_color(type, ST_ROW, 0);
  lv_obj_set_style_bg_opa(type, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(type, 6, 0);
  lv_obj_t *tl = lv_label_create(type);
  lv_obj_set_style_text_font(tl, fontS(), 0);
  lv_obj_set_style_text_color(tl, ST_CYAN, 0);
  lv_label_set_text(tl, "TYPE CODE (e.g. PEK)");
  lv_obj_align(tl, LV_ALIGN_LEFT_MID, 10, 0);
  lv_obj_add_event_cb(type, [](lv_event_t *) {
    st_kbMode = 1;
    lv_keyboard_set_mode(st_kb, LV_KEYBOARD_MODE_TEXT_UPPER);
    uiLocal(st_kbTitle, "STATION CODE", "机场代码", fontM());
    lv_textarea_set_text(st_ta, "");
    lv_obj_clear_flag(st_kbPanel, LV_OBJ_FLAG_HIDDEN);
  }, LV_EVENT_CLICKED, nullptr);
}

static void stOpenOwnPosition(lv_event_t *) {
  st_kbMode = 2;
  lv_keyboard_set_mode(st_kb, LV_KEYBOARD_MODE_NUMBER);
  uiLocal(st_kbTitle, "LATITUDE  (BLANK = AUTO IP)", "纬度（留空用 IP）", fontM());
  lv_textarea_set_text(st_ta, "");
  lv_obj_clear_flag(st_kbPanel, LV_OBJ_FLAG_HIDDEN);
}

static void stOpenPanel(lv_event_t *) {
  lv_obj_clear_flag(st_panel, LV_OBJ_FLAG_HIDDEN);
  stScan(nullptr);
}

static void stPortal(lv_event_t *) {
#if defined(ARDUINO) && !USE_MOCK_DATA
  wifiPortalStart();
#endif
}

/* ---------- 布局 ---------- */

static lv_obj_t *stMakeRow(lv_obj_t *parent, int index, const char *name) {
  lv_obj_t *row = lv_obj_create(parent);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, lv_pct(100), 38);
  lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(row, ST_ROW, 0);
  lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(row, 8, 0);

  lv_obj_t *l = lv_label_create(row);
  lv_obj_set_style_text_font(l, fontS(), 0);
  lv_obj_set_style_text_color(l, ST_MUTED, 0);
  lv_label_set_text(l, name);
  lv_obj_align(l, LV_ALIGN_LEFT_MID, 12, 0);

  st_val[index] = lv_label_create(row);
  lv_obj_set_style_text_font(st_val[index], fontS(), 0);
  lv_obj_set_style_text_color(st_val[index], ST_TEXT, 0);
  lv_obj_align(st_val[index], LV_ALIGN_RIGHT_MID, -12, 0);

  lv_obj_add_event_cb(row, [](lv_event_t *e) {
    lv_obj_t *r = lv_event_get_target_obj(e);
    (void)r;
  }, LV_EVENT_PRESSED, nullptr);
  return row;
}

static void stHeader(lv_obj_t *parent, const char *kicker, const char *title) {
  lv_obj_t *a = lv_label_create(parent);
  lv_obj_set_style_text_font(a, fontS(), 0);
  lv_obj_set_style_text_color(a, ST_CYAN, 0);
  lv_label_set_text(a, kicker);
  lv_obj_align(a, LV_ALIGN_TOP_LEFT, uiCornerInset(14), 10);

  lv_obj_t *b = lv_label_create(parent);
  lv_obj_set_style_text_font(b, fontL(), 0);
  lv_obj_set_style_text_color(b, ST_TEXT, 0);
  lv_label_set_text(b, title);
  lv_obj_align(b, LV_ALIGN_TOP_LEFT, uiCornerInset(14), 32);
}

static void settingsCreate(lv_obj_t *parent) {
  int w = lv_display_get_horizontal_resolution(lv_display_get_default());
  int h = lv_display_get_vertical_resolution(lv_display_get_default());

  st_screen = lv_obj_create(parent);
  lv_obj_remove_style_all(st_screen);
  lv_obj_set_size(st_screen, w, h);
  lv_obj_set_style_bg_color(st_screen, ST_BG, 0);
  lv_obj_set_style_bg_opa(st_screen, LV_OPA_COVER, 0);
  lv_obj_clear_flag(st_screen, LV_OBJ_FLAG_SCROLLABLE);

  stHeader(st_screen, "SYSTEM", "SETTINGS");

  lv_obj_t *list = lv_obj_create(st_screen);
  lv_obj_remove_style_all(list);
  lv_obj_set_size(list, w - 28, h - 138);
  lv_obj_align(list, LV_ALIGN_TOP_MID, 0, 74);
  lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(list, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(list, 4, 0);
  lv_obj_set_scroll_dir(list, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_AUTO);

  for (int i = 0; i < ST_ROWS; i++) {
    st_row[i] = stMakeRow(list, i, st_names[i]);
    uiPressFeedback(st_row[i]);
  }
  lv_obj_move_to_index(st_row[8], 2);
  lv_obj_move_to_index(st_row[9], 0);
  for (int i = 10; i < ST_ROWS; ++i) lv_obj_move_to_index(st_row[i], i - 9);
  for (int i = 10; i < ST_ROWS; ++i) {
    lv_obj_add_event_cb(st_row[i], [](lv_event_t *e) {
      int row = (int)(intptr_t)lv_event_get_user_data(e);
      if (row == 10) {
        bool metric = !(g_settings.metricDistance && g_settings.metricSpeed &&
                        g_settings.metricAltitude && g_settings.metricWind);
        g_settings.metricDistance = g_settings.metricSpeed = g_settings.metricAltitude = g_settings.metricWind = metric;
      } else {
        bool *value = row == 11 ? &g_settings.metricDistance : row == 12 ? &g_settings.metricSpeed :
                      row == 13 ? &g_settings.metricAltitude : &g_settings.metricWind;
        *value = !*value;
      }
      stSaveAndApply();
    }, LV_EVENT_CLICKED, (void *)(intptr_t)i);
  }
  lv_obj_set_style_border_width(st_row[9], 1, 0);
  lv_obj_set_style_border_color(st_row[9], ST_LINE, 0);
  lv_obj_add_event_cb(st_row[9], [](lv_event_t *) {
    g_settings.chinese = !g_settings.chinese;
    settingsSave();
  }, LV_EVENT_CLICKED, nullptr);

  lv_obj_add_event_cb(st_row[0], stOpenPanel, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_event_cb(st_row[1], stOpenStations, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_event_cb(st_row[2], stToggleSource, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_event_cb(st_row[3], stCycleRange, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_event_cb(st_row[5], stToggleParticles, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_event_cb(st_row[6], stToggleNight, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_event_cb(st_row[7], stForgetWifi, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_event_cb(st_row[8], stOpenOwnPosition, LV_EVENT_CLICKED, nullptr);

  /* 亮度：行内两个按钮 */
  lv_obj_t *minus = lv_label_create(st_row[4]);
  lv_obj_set_style_text_font(minus, fontM(), 0);
  lv_obj_set_style_text_color(minus, ST_CYAN, 0);
  lv_label_set_text(minus, LV_SYMBOL_MINUS);
  lv_obj_align(minus, LV_ALIGN_RIGHT_MID, -96, 0);
  lv_obj_add_flag(minus, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(minus, stBright, LV_EVENT_CLICKED, (void *)(intptr_t)-30);

  lv_obj_t *plus = lv_label_create(st_row[4]);
  lv_obj_set_style_text_font(plus, fontM(), 0);
  lv_obj_set_style_text_color(plus, ST_CYAN, 0);
  lv_label_set_text(plus, LV_SYMBOL_PLUS);
  lv_obj_align(plus, LV_ALIGN_RIGHT_MID, -64, 0);
  lv_obj_add_flag(plus, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(plus, stBright, LV_EVENT_CLICKED, (void *)(intptr_t)+30);

  st_ip = lv_label_create(st_screen);
  lv_obj_set_style_text_font(st_ip, fontS(), 0);
  lv_obj_set_style_text_color(st_ip, ST_MUTED, 0);
  lv_obj_align(st_ip, LV_ALIGN_BOTTOM_LEFT, uiCornerInset(14), -12);

  lv_obj_t *back = st_back = lv_label_create(st_screen);
  lv_obj_set_style_text_font(back, fontS(), 0);
  lv_obj_set_style_text_color(back, ST_CYAN, 0);
  lv_label_set_text(back, "WIND " LV_SYMBOL_RIGHT);
  lv_obj_align(back, LV_ALIGN_BOTTOM_RIGHT, -uiCornerInset(14), -12);

  /* ---- WiFi 面板 ---- */
  st_panel = lv_obj_create(st_screen);
  lv_obj_remove_style_all(st_panel);
  lv_obj_set_size(st_panel, w, h);
  lv_obj_set_style_bg_color(st_panel, ST_BG, 0);
  lv_obj_set_style_bg_opa(st_panel, LV_OPA_90, 0);
  lv_obj_clear_flag(st_panel, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(st_panel, LV_OBJ_FLAG_HIDDEN);

  stHeader(st_panel, "WIFI", "SELECT NETWORK");

  lv_obj_t *close = lv_label_create(st_panel);
  lv_obj_set_style_text_font(close, fontS(), 0);
  lv_obj_set_style_text_color(close, ST_CYAN, 0);
  lv_label_set_text(close, "CLOSE");
  lv_obj_align(close, LV_ALIGN_TOP_RIGHT, -uiCornerInset(14), 14);
  lv_obj_add_flag(close, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(close, stPanelClose, LV_EVENT_CLICKED, nullptr);

  st_scanBtn = lv_label_create(st_panel);
  lv_obj_set_style_text_font(st_scanBtn, fontS(), 0);
  lv_obj_set_style_text_color(st_scanBtn, ST_AMBER, 0);
  lv_label_set_text(st_scanBtn, "RESCAN");
  lv_obj_align(st_scanBtn, LV_ALIGN_TOP_RIGHT, -uiCornerInset(14) - 70, 14);
  lv_obj_add_flag(st_scanBtn, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(st_scanBtn, stScan, LV_EVENT_CLICKED, nullptr);

  st_panelList = lv_obj_create(st_panel);
  lv_obj_remove_style_all(st_panelList);
  lv_obj_set_size(st_panelList, w - 28, h - 150);
  lv_obj_align(st_panelList, LV_ALIGN_TOP_MID, 0, 84);
  lv_obj_set_flex_flow(st_panelList, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(st_panelList, 5, 0);
  lv_obj_set_scroll_dir(st_panelList, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(st_panelList, LV_SCROLLBAR_MODE_AUTO);

  lv_obj_t *portal = lv_label_create(st_panel);
  lv_obj_set_style_text_font(portal, fontS(), 0);
  lv_obj_set_style_text_color(portal, ST_GREEN, 0);
  lv_label_set_text(portal, "USE PHONE: AP radar01-setup -> 192.168.4.1");
  lv_obj_align(portal, LV_ALIGN_BOTTOM_LEFT, 14, -16);
  lv_obj_add_flag(portal, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(portal, stPortal, LV_EVENT_CLICKED, nullptr);

  /* ---- 站点面板 ---- */
  st_stPanel = lv_obj_create(st_screen);
  lv_obj_remove_style_all(st_stPanel);
  lv_obj_set_size(st_stPanel, w, h);
  lv_obj_set_style_bg_color(st_stPanel, ST_BG, 0);
  lv_obj_set_style_bg_opa(st_stPanel, LV_OPA_90, 0);
  lv_obj_clear_flag(st_stPanel, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(st_stPanel, LV_OBJ_FLAG_HIDDEN);

  stHeader(st_stPanel, "STATION", "SELECT SITE");

  lv_obj_t *stClose = lv_label_create(st_stPanel);
  lv_obj_set_style_text_font(stClose, fontS(), 0);
  lv_obj_set_style_text_color(stClose, ST_CYAN, 0);
  lv_label_set_text(stClose, "CLOSE");
  lv_obj_align(stClose, LV_ALIGN_TOP_RIGHT, -uiCornerInset(14), 14);
  lv_obj_add_flag(stClose, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(stClose, [](lv_event_t *) {
    lv_obj_add_flag(st_stPanel, LV_OBJ_FLAG_HIDDEN);
  }, LV_EVENT_CLICKED, nullptr);

  st_stList = lv_obj_create(st_stPanel);
  lv_obj_remove_style_all(st_stList);
  lv_obj_set_size(st_stList, w - 28, h - 150);
  lv_obj_align(st_stList, LV_ALIGN_TOP_MID, 0, 84);
  lv_obj_set_flex_flow(st_stList, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(st_stList, 5, 0);
  lv_obj_set_scroll_dir(st_stList, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(st_stList, LV_SCROLLBAR_MODE_AUTO);

  /* ---- 密码键盘 ---- */
  st_kbPanel = lv_obj_create(st_screen);
  lv_obj_remove_style_all(st_kbPanel);
  lv_obj_set_size(st_kbPanel, w, h);
  lv_obj_set_style_bg_color(st_kbPanel, ST_BG, 0);
  lv_obj_set_style_bg_opa(st_kbPanel, LV_OPA_COVER, 0);
  lv_obj_clear_flag(st_kbPanel, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(st_kbPanel, LV_OBJ_FLAG_HIDDEN);

  st_kbTitle = lv_label_create(st_kbPanel);
  lv_obj_set_style_text_font(st_kbTitle, fontM(), 0);
  lv_obj_set_style_text_color(st_kbTitle, ST_TEXT, 0);
  lv_obj_align(st_kbTitle, LV_ALIGN_TOP_LEFT, 14, 14);

  st_ta = lv_textarea_create(st_kbPanel);
  lv_obj_set_size(st_ta, w - 28, 46);
  lv_obj_align(st_ta, LV_ALIGN_TOP_MID, 0, 48);
  lv_textarea_set_password_mode(st_ta, false);
  lv_textarea_set_one_line(st_ta, true);
  lv_textarea_set_max_length(st_ta, 63);
  lv_obj_set_style_text_font(st_ta, fontS(), 0);

  st_kb = lv_keyboard_create(st_kbPanel);
  lv_obj_set_size(st_kb, w, 210);
  lv_obj_align(st_kb, LV_ALIGN_BOTTOM_MID, 0, 0);
  lv_keyboard_set_textarea(st_kb, st_ta);
  lv_obj_add_event_cb(st_kb, stKbReady, LV_EVENT_READY, nullptr);
  lv_obj_add_event_cb(st_kb, stKbCancel, LV_EVENT_CANCEL, nullptr);
}

static void settingsUpdate(const UiModel &m) {
  char buf[32];
  uiLocal(lv_obj_get_child(st_screen, 0), "SYSTEM", "系统");
  uiLocal(lv_obj_get_child(st_screen, 1), "SETTINGS", "设置", fontL());
  uiLocal(st_back, "WIND " LV_SYMBOL_RIGHT, "风场 " LV_SYMBOL_RIGHT);
  for (int i = 0; i < ST_ROWS; ++i)
    uiLocal(lv_obj_get_child(st_row[i], 0), st_names[i], st_namesZh[i]);
  bool compact = lv_obj_get_width(st_screen) < 360;
  if (compact) uiLocal(lv_obj_get_child(st_row[12], 0), "AIR SPEED", "地速");
  uiLocal(st_val[9], "English  " LV_SYMBOL_REFRESH, "简体中文  " LV_SYMBOL_REFRESH);
  lv_obj_set_style_text_color(st_val[9], ST_CYAN, 0);
  uiLocal(lv_obj_get_child(st_panel, 1), "SELECT NETWORK", "选择网络", fontL());
  uiLocal(lv_obj_get_child(st_panel, 2), "CLOSE", "关闭");
  uiLocal(st_scanBtn, "RESCAN", "重新扫描");
  uiLocal(lv_obj_get_child(st_stPanel, 0), "STATION", "站点");
  uiLocal(lv_obj_get_child(st_stPanel, 1), "SELECT SITE", "选择站点", fontL());
  uiLocal(lv_obj_get_child(st_stPanel, 2), "CLOSE", "关闭");

  uiCopy(st_val[0], stWifiText());
  lv_obj_set_style_text_color(st_val[0],
      wifiOk() ? ST_GREEN : (wifiStateNow == WifiState::Portal ? ST_AMBER : ST_MUTED), 0);

  uiCopy(st_val[1], g_settings.station[0] ? g_settings.station : uiLang("MY LOCATION", "我的位置"));
  lv_obj_set_style_text_color(st_val[1],
      g_settings.station[0] ? ST_GREEN : ST_MUTED, 0);
  lv_label_set_text(st_val[2], stSourceName(g_settings.source));

  uiRange(buf, sizeof(buf), g_settings.rangeKm);
  lv_label_set_text(st_val[3], buf);
  bool metric = g_settings.metricDistance && g_settings.metricSpeed && g_settings.metricAltitude && g_settings.metricWind;
  bool aviation = !g_settings.metricDistance && !g_settings.metricSpeed && !g_settings.metricAltitude && !g_settings.metricWind;
  uiCopy(st_val[10], metric ? uiLang("METRIC", "公制") : aviation ? uiLang("AVIATION", "航空") : uiLang("CUSTOM", "自定义"));
  uiCopy(st_val[11], compact ? uiDistanceUnit() : g_settings.metricDistance ? uiLang("km / KILOMETRES", "km / 公里") : uiLang("NM / NAUTICAL MILES", "NM / 海里"));
  uiCopy(st_val[12], g_settings.metricSpeed ? "km/h" : uiLang("kt / KNOTS", "kt / 节"));
  uiCopy(st_val[13], compact ? uiAltitudeUnit() : g_settings.metricAltitude ? uiLang("m / METRES", "m / 米") : uiLang("ft / FEET", "ft / 英尺"));
  uiCopy(st_val[14], g_settings.metricWind ? "m/s" : uiLang("kt / KNOTS", "kt / 节"));

  snprintf(buf, sizeof(buf), "%d%%", (int)g_settings.brightness * 100 / 255);
  lv_label_set_text(st_val[4], buf);

  uiCopy(st_val[5], g_settings.particles ? uiLang("ON", "开启") : uiLang("OFF", "关闭"));
  lv_obj_set_style_text_color(st_val[5], g_settings.particles ? ST_GREEN : ST_MUTED, 0);

  uiCopy(st_val[6], g_settings.nightAuto ? uiLang("AUTO", "自动") : uiLang("OFF", "关闭"));
  lv_obj_set_style_text_color(st_val[6], g_settings.nightAuto ? ST_GREEN : ST_MUTED, 0);

  uiLocal(st_val[7], "CLEAR", "清除");
  lv_obj_set_style_text_color(st_val[7], ST_AMBER, 0);
  if (m.own.known) { st_ownRefLat = m.own.lat; st_ownRefLon = m.own.lon; }
  uiCopy(st_val[8], g_settings.ownManual ? uiLang("MANUAL", "手动") : m.own.known ? "AUTO / IP" : uiLang("NOT LOCATED", "未定位"));

#if defined(ARDUINO) && !USE_MOCK_DATA
  char ip[24] = "--";
  if (wifiOk()) {
    IPAddress a = WiFi.localIP();
    snprintf(ip, sizeof(ip), "%u.%u.%u.%u", a[0], a[1], a[2], a[3]);
  }
  snprintf(buf, sizeof(buf), "v1.1  %s", ip);
#else
  snprintf(buf, sizeof(buf), "v1.1  preview");
#endif
  lv_label_set_text(st_ip, buf);
}

#endif /* RADAR01_PAGE_SETTINGS_H */
