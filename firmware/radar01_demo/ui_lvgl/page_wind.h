#ifndef RADAR01_PAGE_WIND_H
#define RADAR01_PAGE_WIND_H
/* ============================================================
   page_wind.h —— 风场页（静态风羽 + 短粒子流）
   ------------------------------------------------------------
   数据：open-meteo 8×8 模型风场，双线性插值到 16×16。
   两层视觉：
     1. 风羽（静态）：长度 ∝ 风速，箭头 = 来向 + 180°（风去的方向）
     2. 粒子（动态，B 方案）：56 个点沿风场走，尾巴 3 段递减；
        不做全屏衰减，每帧只画几十条短线段。
   量化：底部 0/2/5/8/11 m/s 色阶 + 站点风速与来向。
   距离：50 km 比例尺 + 覆盖范围（140 km 见方）。
   ============================================================ */

#include <math.h>
#include <stdio.h>
#include "lvgl.h"
#include "ui/ui.h"
#include "ui/style.h"
#include "config.h"
#include "settings.h"
#include "airport_brief.h"

#define WD_BG     COL_BG
#define WD_MUTED  COL_MUTED
#define WD_TEXT   lv_color_hex(0xD8F2E6)
#define WD_AMBER  lv_color_hex(0xF5C478)
#define WD_FLOW   lv_color_hex(0xBFF3FF)

#define WD_PARTICLES 72
#define WD_TIME_SCALE 9000.0f   /* 真实风速在这张图上每秒只走 0.007 px */
#define WD_TAIL 3

struct WdParticle {
  float x, y;
  float px[WD_TAIL], py[WD_TAIL];
  int trail;
  float age;
};

static lv_obj_t *wd_screen, *wd_field, *wd_legend, *wd_stateLabel, *wd_time, *wd_notice, *wd_site;
static lv_obj_t *wd_metar, *wd_metarPanel, *wd_title;
static AirportBrief wd_airport;
static lv_obj_t *wd_you;
static lv_obj_t *wd_scaleLabel, *wd_spanLabel, *wd_midLabel, *wd_maxLabel;
static int wd_drawX, wd_drawY;
static int wd_side, wd_cx, wd_cy, wd_cell;
static const WindField *wd_data;
static WindState wd_state = WindState::Offline;
static WdParticle wd_parts[WD_PARTICLES];
static lv_timer_t *wd_timer;
static uint32_t wd_seed = 0x2F6E2B1u;

static inline float wdRand() {
  wd_seed = wd_seed * 1664525u + 1013904223u;
  return ((wd_seed >> 8) & 0xFFFF) / 65535.0f;
}

static const char *wdStateText(WindState s) {
  switch (s) {
    case WindState::Loading: return uiLang("FETCHING", "获取中");
    case WindState::Ready:   return uiLang("READY", "已更新");
    case WindState::Cached:  return uiLang("CACHED", "缓存");
    case WindState::Error:   return uiLang("FETCH FAILED", "获取失败");
    default:                 return uiLang("NO DATA", "暂无数据");
  }
}

static inline lv_color_t wdColor(float speed) {
  if (speed >= 8.0f) return lv_color_hex(0xF5C478);
  if (speed >= 5.0f) return lv_color_hex(0x7EE7EC);
  if (speed >= 2.0f) return lv_color_hex(0x49E58B);
  if (speed >= 0.6f) return lv_color_hex(0x2F8F66);
  return lv_color_hex(0x1E4A3A);
}

static inline int wdPx(float x) { return wd_cx + wd_drawX - wd_side / 2 + (int)lroundf(x); }
static inline int wdPy(float y) { return wd_cy + wd_drawY - wd_side / 2 + (int)lroundf(y); }

static inline void wdGrid(float x, float y, float &gx, float &gy) {
  gx = (x / wd_side) * (WIND_N - 1);
  gy = (y / wd_side) * (WIND_N - 1);
}

static void wdSpawn(WdParticle &p, bool anywhere) {
  p.x = wdRand() * wd_side;
  p.y = wdRand() * wd_side;
  p.trail = 0;
  p.age = anywhere ? wdRand() * 4.0f : 0.0f;
  for (int i = 0; i < WD_TAIL; i++) { p.px[i] = p.x; p.py[i] = p.y; }
}

static void wdStepTimer(lv_timer_t *) {
  if (!wd_data || !wd_data->ok || lv_obj_has_flag(wd_screen, LV_OBJ_FLAG_HIDDEN)) return;
  if (!g_settings.particles) return;      /* 设置页可以关掉粒子 */

  const float kmPerPx = WIND_SPAN_KM / (float)wd_side;
  const float dt = 0.05f;
  const float factor = dt * WD_TIME_SCALE / kmPerPx / 1000.0f;   /* m/s → px/帧 */

  for (int i = 0; i < WD_PARTICLES; i++) {
    WdParticle &p = wd_parts[i];
    float gx, gy, u, v;
    wdGrid(p.x, p.y, gx, gy);
    windVectorAt(*wd_data, gx, gy, u, v);

    if (p.trail < WD_TAIL) { p.px[p.trail] = p.x; p.py[p.trail] = p.y; p.trail++; }
    else {
      for (int k = 1; k < WD_TAIL; k++) { p.px[k - 1] = p.px[k]; p.py[k - 1] = p.py[k]; }
      p.px[WD_TAIL - 1] = p.x; p.py[WD_TAIL - 1] = p.y;
    }

    p.x += u * factor;
    p.y += -v * factor;
    p.age += dt;

    if (p.x < -4 || p.x > wd_side + 4 || p.y < -4 || p.y > wd_side + 4 || p.age > 4.5f)
      wdSpawn(p, false);
  }
  lv_obj_invalidate(wd_field);
}

static void wdDrawField(lv_event_t *e) {
  if (!wd_data || !wd_data->ok) return;
  lv_area_t screen;
  lv_obj_get_coords(wd_screen, &screen);
  wd_drawX = screen.x1; wd_drawY = screen.y1;
  int centerX = wd_cx + wd_drawX, centerY = wd_cy + wd_drawY;

  lv_layer_t *layer = lv_event_get_layer(e);
  lv_draw_line_dsc_t line;
  lv_draw_line_dsc_init(&line);
  line.round_start = true;
  line.round_end = true;

  /* ---- 风羽（静态层） ---- */
  line.width = 2;
  for (int j = 0; j < WIND_CELLS; j++) {
    for (int i = 0; i < WIND_CELLS; i++) {
      float gx = (WIND_N - 1) * (float)i / (WIND_CELLS - 1);
      float gy = (WIND_N - 1) * (float)j / (WIND_CELLS - 1);
      float u, v;
      windVectorAt(*wd_data, gx, gy, u, v);
      float speed = sqrtf(u * u + v * v);

      int cx = centerX + (int)lroundf((i - (WIND_CELLS - 1) / 2.0f) * wd_cell);
      int cy = centerY + (int)lroundf((j - (WIND_CELLS - 1) / 2.0f) * wd_cell);
      line.color = wdColor(speed);
      line.opa = LV_OPA_40;

      if (speed < 0.35f) {
        line.p1 = {(lv_coord_t)(cx - 1), (lv_coord_t)cy};
        line.p2 = {(lv_coord_t)(cx + 1), (lv_coord_t)cy};
        lv_draw_line(layer, &line);
        continue;
      }

      float len = 5.0f + speed * 2.4f;
      len = fminf(len, wd_cell);
      float nx = u / speed, ny = -v / speed;

      int x0 = cx - (int)lroundf(nx * len * 0.5f);
      int y0 = cy - (int)lroundf(ny * len * 0.5f);
      int x1 = cx + (int)lroundf(nx * len * 0.5f);
      int y1 = cy + (int)lroundf(ny * len * 0.5f);

      line.p1 = {(lv_coord_t)x0, (lv_coord_t)y0};
      line.p2 = {(lv_coord_t)x1, (lv_coord_t)y1};
      lv_draw_line(layer, &line);

      float head = fminf(5.0f, wd_cell * 0.45f);
      float ax = nx * head, ay = ny * head;
      line.p1 = {(lv_coord_t)x1, (lv_coord_t)y1};
      line.p2 = {(lv_coord_t)(x1 - ax + ay * 0.7f), (lv_coord_t)(y1 - ay - ax * 0.7f)};
      lv_draw_line(layer, &line);
      line.p1 = {(lv_coord_t)x1, (lv_coord_t)y1};
      line.p2 = {(lv_coord_t)(x1 - ax - ay * 0.7f), (lv_coord_t)(y1 - ay + ax * 0.7f)};
      lv_draw_line(layer, &line);
    }
  }

  /* ---- 粒子（B 方案） ---- */
  line.width = 2;
  line.color = WD_FLOW;
  for (int i = 0; i < WD_PARTICLES; i++) {
    const WdParticle &p = wd_parts[i];
    for (int k = 1; k < p.trail; k++) {
      float fade = (float)k / p.trail;
      line.opa = (lv_opa_t)(70 + 170 * fade);
      line.p1 = {(lv_coord_t)wdPx(p.px[k - 1]), (lv_coord_t)wdPy(p.py[k - 1])};
      line.p2 = {(lv_coord_t)wdPx(p.px[k]), (lv_coord_t)wdPy(p.py[k])};
      lv_draw_line(layer, &line);
    }
  }

  /* ---- 站点十字 + 放大的本站风矢 ---- */
  line.color = WD_AMBER;
  line.opa = LV_OPA_COVER;
  line.width = 2;
  line.p1 = {(lv_coord_t)(centerX - 7), (lv_coord_t)centerY};
  line.p2 = {(lv_coord_t)(centerX + 7), (lv_coord_t)centerY};
  lv_draw_line(layer, &line);
  line.p1 = {(lv_coord_t)centerX, (lv_coord_t)(centerY - 7)};
  line.p2 = {(lv_coord_t)centerX, (lv_coord_t)(centerY + 7)};
  lv_draw_line(layer, &line);

  float gx, gy, u0, v0;
  wdGrid(wd_side / 2.0f, wd_side / 2.0f, gx, gy);
  windVectorAt(*wd_data, gx, gy, u0, v0);
  float s0 = sqrtf(u0 * u0 + v0 * v0);
  if (s0 > 0.05f) {
    float nx = u0 / s0, ny = -v0 / s0;
    float len = 16.0f + s0 * 6.0f;
    if (len > 44.0f) len = 44.0f;
    int x1 = centerX + (int)lroundf(nx * len);
    int y1 = centerY + (int)lroundf(ny * len);
    line.width = 3;
    line.p1 = {(lv_coord_t)centerX, (lv_coord_t)centerY};
    line.p2 = {(lv_coord_t)x1, (lv_coord_t)y1};
    lv_draw_line(layer, &line);
    float ax = nx * 9.0f, ay = ny * 9.0f;
    line.p1 = {(lv_coord_t)x1, (lv_coord_t)y1};
    line.p2 = {(lv_coord_t)(x1 - ax + ay * 0.75f), (lv_coord_t)(y1 - ay - ax * 0.75f)};
    lv_draw_line(layer, &line);
    line.p1 = {(lv_coord_t)x1, (lv_coord_t)y1};
    line.p2 = {(lv_coord_t)(x1 - ax - ay * 0.75f), (lv_coord_t)(y1 - ay + ax * 0.75f)};
    lv_draw_line(layer, &line);
  }
}

/* ---- 底部：距离比例尺（左）+ 风速色阶（右） ---- */
static void wdDrawLegend(lv_event_t *e) {
  lv_layer_t *layer = lv_event_get_layer(e);
  lv_area_t area;
  lv_obj_get_coords(wd_legend, &area);
  lv_draw_line_dsc_t line;
  lv_draw_line_dsc_init(&line);
  line.round_start = true;
  line.round_end = true;
  line.width = 2;
  line.color = WD_TEXT;
  line.opa = LV_OPA_COVER;

  /* 50 km 比例尺：pixels = 50 / (140 / side) */
  float distanceKm = g_settings.metricDistance ? 50.0f : nmToKm(25);
  int px50 = (int)lroundf(distanceKm * wd_side / WIND_SPAN_KM);
  if (px50 > 150) px50 = 150;
  int x0 = area.x1 + uiCornerInset(18), y0 = area.y1 + 18;
  line.p1 = {(lv_coord_t)x0, (lv_coord_t)y0};
  line.p2 = {(lv_coord_t)(x0 + px50), (lv_coord_t)y0};
  lv_draw_line(layer, &line);
  line.p1 = {(lv_coord_t)x0, (lv_coord_t)(y0 - 4)};
  line.p2 = {(lv_coord_t)x0, (lv_coord_t)(y0 + 4)};
  lv_draw_line(layer, &line);
  line.p1 = {(lv_coord_t)(x0 + px50), (lv_coord_t)(y0 - 4)};
  line.p2 = {(lv_coord_t)(x0 + px50), (lv_coord_t)(y0 + 4)};
  lv_draw_line(layer, &line);

  /* The scale uses the same speed thresholds as the wind symbols. */
  int width = lv_obj_get_width(wd_legend);
  int bw = width < 360 ? 78 : 150;
  int bx = area.x2 + 1 - bw - uiCornerInset(12), by = area.y1 + 16, bh = 8;
  float maximum = g_settings.metricWind ? 10.0f : 20.0f * 1852 / 3600;
  const float stops[] = {0.0f, 0.6f, 2.0f, 5.0f, 8.0f, maximum};
  for (int i = 0; i < 5; i++) {
    lv_draw_rect_dsc_t r;
    lv_draw_rect_dsc_init(&r);
    r.bg_color = wdColor((stops[i] + stops[i + 1]) * 0.5f);
    r.bg_opa = LV_OPA_COVER;
    r.radius = 0;
    lv_area_t seg = {bx + (int)lroundf(bw * stops[i] / maximum), by,
                     bx + (int)lroundf(bw * stops[i + 1] / maximum) - 1, by + bh};
    lv_draw_rect(layer, &r, &seg);
  }
}

static int wdTop(int h) { return h < 360 ? 26 : 30; }

static lv_obj_t *wdLabel(lv_obj_t *parent, const char *txt, const lv_font_t *font,
                         lv_color_t color, lv_align_t align, int x, int y) {
  lv_obj_t *l = lv_label_create(parent);
  lv_obj_set_style_text_font(l, font, 0);
  lv_obj_set_style_text_color(l, color, 0);
  lv_label_set_text(l, txt);
  lv_obj_align(l, align, x, y);
  return l;
}

static void windCreate(lv_obj_t *parent) {
  int w = lv_display_get_horizontal_resolution(lv_display_get_default());
  int h = lv_display_get_vertical_resolution(lv_display_get_default());
  bool compact = w < 360;

  wd_screen = lv_obj_create(parent);
  lv_obj_remove_style_all(wd_screen);
  lv_obj_set_size(wd_screen, w, h);
  lv_obj_set_style_bg_color(wd_screen, WD_BG, 0);
  lv_obj_set_style_bg_opa(wd_screen, LV_OPA_COVER, 0);
  lv_obj_clear_flag(wd_screen, LV_OBJ_FLAG_SCROLLABLE);

  const int edge = uiCornerInset(14);
  wdLabel(wd_screen, compact ? "OPEN-METEO" : "OPEN-METEO / MODEL", fontS(),
          lv_color_hex(0x7EE7EC), LV_ALIGN_TOP_LEFT, edge, 10);
  wd_title = wdLabel(wd_screen, "WIND 10 m", compact ? fontM() : fontL(), WD_TEXT, LV_ALIGN_TOP_LEFT, edge, wdTop(h) + 20);
  wd_stateLabel = wdLabel(wd_screen, "NO DATA", fontS(), WD_MUTED, LV_ALIGN_TOP_RIGHT, -edge, 10);
  wd_time = wdLabel(wd_screen, "", fontS(), WD_TEXT, LV_ALIGN_TOP_RIGHT, -edge, wdTop(h) + 2);

  wd_side = compact ? LV_MIN(w - 48, h - 160) : LV_MIN(w, h) - 180;
  wd_cell = wd_side / (WIND_CELLS + 1);
  wd_cx = w / 2;
  int offset = compact ? -6 : 4;
  wd_cy = h / 2 + offset;

  wd_field = lv_obj_create(wd_screen);
  lv_obj_remove_style_all(wd_field);
  lv_obj_set_size(wd_field, wd_side, wd_side);
  lv_obj_align(wd_field, LV_ALIGN_CENTER, 0, offset);
  lv_obj_clear_flag(wd_field, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_clear_flag(wd_field, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_bg_color(wd_field, COL_PANEL, 0);
  lv_obj_set_style_bg_opa(wd_field, LV_OPA_COVER, 0);
  lv_obj_set_style_border_color(wd_field, COL_GRID_DIM, 0);
  lv_obj_set_style_border_width(wd_field, 1, 0);
  lv_obj_set_style_radius(wd_field, 12, 0);
  lv_obj_add_event_cb(wd_field, wdDrawField, LV_EVENT_DRAW_MAIN, nullptr);

  /* 方位：N 贴在场地上方，E/W 贴在两侧 */
  wdLabel(wd_screen, "N", fontS(), WD_MUTED, LV_ALIGN_CENTER, 0,
          offset - wd_side / 2 + (compact ? 5 : -10));
  wdLabel(wd_screen, "W", fontS(), WD_MUTED, LV_ALIGN_CENTER, -wd_side / 2 - 12, offset);
  wdLabel(wd_screen, "E", fontS(), WD_MUTED, LV_ALIGN_CENTER, wd_side / 2 + 10, offset);

  wd_site = wdLabel(wd_screen, "", fontS(), WD_AMBER, LV_ALIGN_BOTTOM_LEFT, edge, -34);

  wd_legend = lv_obj_create(wd_screen);
  lv_obj_remove_style_all(wd_legend);
  lv_obj_set_size(wd_legend, w, 40);
  lv_obj_align(wd_legend, LV_ALIGN_BOTTOM_LEFT, 0, -6);
  lv_obj_clear_flag(wd_legend, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_clear_flag(wd_legend, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(wd_legend, wdDrawLegend, LV_EVENT_DRAW_MAIN, nullptr);

  wd_scaleLabel = wdLabel(wd_screen, "", fontS(), WD_TEXT, LV_ALIGN_BOTTOM_LEFT, uiCornerInset(18), -8);
  if (!compact) wd_spanLabel = wdLabel(wd_screen, "", fontS(), WD_MUTED, LV_ALIGN_BOTTOM_LEFT, edge + 63, -8);
  if (!compact) wdLabel(wd_screen, "0", fontS(), WD_MUTED, LV_ALIGN_BOTTOM_LEFT, w - edge - 150, -8);
  if (!compact) wd_midLabel = wdLabel(wd_screen, "", fontS(), WD_MUTED, LV_ALIGN_BOTTOM_LEFT, w - edge - 79, -8);
  wd_maxLabel = wdLabel(wd_screen, "", fontS(), WD_MUTED, LV_ALIGN_BOTTOM_RIGHT, -uiCornerInset(12), -8);
  if (compact) wdLabel(wd_screen, LV_SYMBOL_LEFT, fontS(), lv_color_hex(0x7EE7EC), LV_ALIGN_BOTTOM_LEFT, 6, -8);

  wd_notice = wdLabel(wd_screen, "NO DATA", fontM(), WD_MUTED, LV_ALIGN_CENTER, 0, 4);
  wd_you = wdLabel(wd_screen, "", fontS(), COL_VALUE, LV_ALIGN_TOP_LEFT, 0, 0);
  lv_obj_set_style_bg_color(wd_you, WD_BG, 0);
  lv_obj_set_style_bg_opa(wd_you, LV_OPA_80, 0);
  lv_obj_add_flag(wd_you, LV_OBJ_FLAG_HIDDEN);
  wd_metar = wdLabel(wd_screen, "METAR", fontS(), lv_color_hex(0x7EE7EC), LV_ALIGN_BOTTOM_LEFT, 16, -61);
  lv_obj_add_flag(wd_metar, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_ext_click_area(wd_metar, 6);
  lv_obj_add_event_cb(wd_metar, [](lv_event_t *) {
    lv_obj_clear_flag(wd_metarPanel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_scroll_to_y(wd_metarPanel, 0, LV_ANIM_OFF);
  }, LV_EVENT_CLICKED, nullptr);

  wd_metarPanel = lv_obj_create(wd_screen);
  lv_obj_remove_style_all(wd_metarPanel);
  lv_obj_set_size(wd_metarPanel, w, h);
  lv_obj_set_style_bg_color(wd_metarPanel, lv_color_hex(0x07151A), 0);
  lv_obj_set_style_bg_opa(wd_metarPanel, LV_OPA_COVER, 0);
  lv_obj_clear_flag(wd_metarPanel, LV_OBJ_FLAG_GESTURE_BUBBLE);
  lv_obj_set_scroll_dir(wd_metarPanel, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(wd_metarPanel, LV_SCROLLBAR_MODE_AUTO);
  lv_obj_set_style_width(wd_metarPanel, 3, LV_PART_SCROLLBAR);
  lv_obj_set_style_bg_color(wd_metarPanel, lv_color_hex(0x396268), LV_PART_SCROLLBAR);
  lv_obj_set_style_bg_opa(wd_metarPanel, LV_OPA_COVER, LV_PART_SCROLLBAR);
  lv_obj_t *brief = abCreate(wd_airport, wd_metarPanel, w);
  lv_obj_set_pos(brief, edge, 14);
  lv_obj_set_width(brief, w - 2 * edge);
  lv_obj_set_style_pad_bottom(brief, 16, 0);
  lv_obj_t *close = wdLabel(wd_metarPanel, LV_SYMBOL_CLOSE, fontM(), COL_VALUE, LV_ALIGN_TOP_RIGHT, -edge, 20);
  lv_obj_add_flag(close, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_flag(close, LV_OBJ_FLAG_FLOATING);
  lv_obj_set_style_bg_color(close, lv_color_hex(0x07151A), 0);
  lv_obj_set_style_bg_opa(close, LV_OPA_COVER, 0);
  lv_obj_set_ext_click_area(close, 8);
  lv_obj_add_event_cb(close, [](lv_event_t *) { lv_obj_add_flag(wd_metarPanel, LV_OBJ_FLAG_HIDDEN); },
                      LV_EVENT_CLICKED, nullptr);
  lv_obj_add_flag(wd_metarPanel, LV_OBJ_FLAG_HIDDEN);

  wd_timer = lv_timer_create(wdStepTimer, 50, nullptr);
  for (int i = 0; i < WD_PARTICLES; i++) wdSpawn(wd_parts[i], true);
}

static void windUpdate(const UiModel &m) {
  uiCopy(wd_scaleLabel, g_settings.metricDistance ? "50 km" : "25 NM");
  char coverage[24];
  snprintf(coverage, sizeof(coverage), "%.0fx%.0f %s", uiDistanceValue(WIND_SPAN_KM), uiDistanceValue(WIND_SPAN_KM), uiDistanceUnit());
  if (wd_spanLabel) uiCopy(wd_spanLabel, coverage);
  if (wd_midLabel) uiCopy(wd_midLabel, g_settings.metricWind ? "5" : "10");
  bool compact = lv_obj_get_width(wd_screen) < 360;
  uiCopy(wd_maxLabel, g_settings.metricWind ? (compact ? "0-10 m/s" : "10 m/s") : (compact ? "0-20 kt" : "20 kt"));
  uiLocal(wd_title, "WIND 10 m", "地面风场 10 m",
          lv_display_get_horizontal_resolution(lv_display_get_default()) < 360 ? fontM() : fontL());
  wd_state = m.windState;
  wd_data = wd_state == WindState::Offline || wd_state == WindState::Error ? nullptr : m.wind;
  if (m.own.known && m.stationCode) {
    float east, north;
    geoOffsetKm(m.own.lat, m.own.lon, m.stationLat, m.stationLon, &east, &north);
    bool inside = fabsf(east) <= WIND_SPAN_KM / 2 && fabsf(north) <= WIND_SPAN_KM / 2;
    lv_label_set_text(wd_you, inside ? (m.own.viaIp ? LV_SYMBOL_GPS " ~YOU" : LV_SYMBOL_GPS " YOU") : "YOU OFF GRID");
    if (inside) {
      int x = wd_cx + (int)lroundf(east * wd_side / WIND_SPAN_KM);
      int y = wd_cy - (int)lroundf(north * wd_side / WIND_SPAN_KM);
      lv_obj_update_layout(wd_you);
      lv_obj_set_pos(wd_you, LV_CLAMP(4, x - 6, lv_obj_get_width(wd_screen) - lv_obj_get_width(wd_you) - 4),
                     LV_CLAMP(77, y - 8, wd_cy + wd_side / 2 - 18));
    } else {
      lv_obj_update_layout(wd_you);
      lv_obj_set_pos(wd_you, lv_obj_get_width(wd_screen) - lv_obj_get_width(wd_you) - 12, 49);
    }
    lv_obj_clear_flag(wd_you, LV_OBJ_FLAG_HIDDEN);
  } else lv_obj_add_flag(wd_you, LV_OBJ_FLAG_HIDDEN);
  char metar[192];
  bool briefOpen = !lv_obj_has_flag(wd_metarPanel, LV_OBJ_FLAG_HIDDEN);
  const Metar *obs = m.metar;
  if (obs && obs->utc && m.stationIcao && strcmp(obs->icao, m.stationIcao) == 0) {
    bool old = m.utcNow && !abFresh(obs, m.utcNow);
    char windShort[24] = "--";
    if (obs->windKt >= 0) snprintf(windShort, sizeof(windShort), "%s/%.0f%s",
                                  obs->windDir[0] ? obs->windDir : "--", uiWindValue(obs->windKt * 1852.0f / 3600), uiWindUnit());
    if (lv_obj_get_width(wd_screen) < 360)
      snprintf(metar, sizeof(metar), "%s  %s  %s  " LV_SYMBOL_RIGHT, obs->icao, windShort,
               old ? "OLD" : obs->visibility[0] ? obs->visibility : "--");
    else snprintf(metar, sizeof(metar), "METAR %s  %s  VIS %s  %02u:%02uZ%s  " LV_SYMBOL_RIGHT,
                  obs->icao, windShort, obs->visibility[0] ? obs->visibility : "--",
                  (unsigned)(obs->utc / 3600 % 24), (unsigned)(obs->utc / 60 % 60), old ? " / OLD" : "");
    lv_label_set_text(wd_metar, metar);
  } else {
    snprintf(metar, sizeof(metar), "METAR / %s  " LV_SYMBOL_RIGHT,
             abReportStatus(m.stationIcao, m.metarLoading));
    uiCopy(wd_metar, metar);
  }
  if (briefOpen)
    abUpdate(wd_airport, m.stationCode, m.stationIcao, nullptr, false, obs, m.utcNow, m.metarLoading);

  uiCopy(wd_stateLabel, m.source == FlightSource::Demo && wd_data && wd_data->ok ? uiLang("SAMPLE", "样本") : wdStateText(wd_state));
  uiLocal(wd_notice, "NO DATA", "暂无数据", fontM());
  lv_obj_set_style_text_color(wd_stateLabel,
      wd_state == WindState::Ready ? lv_color_hex(0x49E58B) : WD_MUTED, 0);

  if (wd_data && wd_data->ok && wd_data->time[0]) {
    char buf[24];
    snprintf(buf, sizeof(buf), compact ? "%.2s:%.2sZ" : "VALID %.2s:%.2sZ", wd_data->time + 11, wd_data->time + 14);
    lv_label_set_text(wd_time, buf);
    lv_obj_add_flag(wd_notice, LV_OBJ_FLAG_HIDDEN);

    float gx, gy, u, v;
    wdGrid(wd_side / 2.0f, wd_side / 2.0f, gx, gy);
    windVectorAt(*wd_data, gx, gy, u, v);
    float spd = sqrtf(u * u + v * v);
    float to = atan2f(u, v) * 57.29578f;
    if (to < 0) to += 360.0f;
    float from = to + 180.0f;
    if (from >= 360.0f) from -= 360.0f;

    char buf2[56];
    const char *site = m.stationCode ? m.stationCode : m.own.known ? (m.own.viaIp ? "~YOU" : "YOU") : "CENTER";
    if (lv_obj_get_width(wd_screen) < 360)
      snprintf(buf2, sizeof(buf2), "%s  %.1f %s  %03d°T", site, uiWindValue(spd), uiWindUnit(), (int)lroundf(from) % 360);
    else snprintf(buf2, sizeof(buf2), "%s  %.1f %s / FROM %03d°T", site, uiWindValue(spd), uiWindUnit(), (int)lroundf(from) % 360);
    lv_label_set_text(wd_site, buf2);
  } else {
    lv_label_set_text(wd_time, "");
    lv_label_set_text(wd_site, "");
    lv_obj_clear_flag(wd_notice, LV_OBJ_FLAG_HIDDEN);
  }
  lv_obj_invalidate(wd_field);
  lv_obj_invalidate(wd_legend);
}

#endif /* RADAR01_PAGE_WIND_H */
