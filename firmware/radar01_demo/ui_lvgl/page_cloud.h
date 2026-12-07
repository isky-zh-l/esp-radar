#ifndef RADAR01_PAGE_CLOUD_H
#define RADAR01_PAGE_CLOUD_H
/* ============================================================
   page_cloud.h —— 云图页（LVGL）
   ------------------------------------------------------------
   JMA 向日葵红外瓦片铺底，上面压三层矢量：海岸线 / 国界 / 湖岸，
   再叠机场、我的位置、比例尺和选中航班。回放只显示卫星图层与地标。
   双指缩放、单指平移、左缘右滑返回雷达。
   ============================================================ */

#include <stdio.h>
#include <initializer_list>
#include <math.h>
#include "lvgl.h"
#include "language.h"
#include "ui/ui.h"
#include "ui/style.h"
#include "cloud_coast.h"

#define CL_CITY_MAX ((int)(sizeof(cloudCities) / sizeof(cloudCities[0])))

static lv_obj_t *cl_screen, *cl_map, *cl_image, *cl_overlay, *cl_back, *cl_next, *cl_title, *cl_center;
static lv_obj_t *cl_time, *cl_state, *cl_notice, *cl_scaleLabel, *cl_zoomLabel;
static lv_obj_t *cl_timelineSlider, *cl_play, *cl_playText, *cl_timeTarget;
static CloudTimeline cl_timeline;
static char cl_wanted[15];
static bool cl_playing;
static uint32_t cl_frameSince;

static const char *cloudReplayWanted() { return cl_wanted; }

static void cloudPickTime(int index) {
  if (index < 0 || index >= cl_timeline.count - 1) cl_wanted[0] = 0;
  else strcpy(cl_wanted, cl_timeline.stamps[cl_timeline.count - 1 - index]);
  cl_frameSince = 0;
}

static void cloudStopReplay() {
  cl_playing = false;
  cl_wanted[0] = 0;
  cl_frameSince = 0;
  if (cl_timelineSlider) lv_slider_set_value(cl_timelineSlider, cl_timeline.count - 1, LV_ANIM_OFF);
}
static lv_image_dsc_t cl_imageSrc;
static int cl_w, cl_h, cl_left, cl_top, cl_tileX, cl_tileY, cl_bar;
static float cl_scale, cl_baseScale, cl_siteLat, cl_siteLon;
static int cl_rangePx;                 /* 本站雷达覆盖圈，按当前比例换算成像素 */
static bool cl_hasFrame;

/* 地图上的飞机：方块 + 速度矢量 + 呼号标签，和雷达页同一套配色 */
static lv_obj_t *cl_blip, *cl_tag;
static lv_obj_t *cl_cityLabel[CL_CITY_MAX];
static const Blip *cl_focus;
static OwnPosition cl_own;
static lv_obj_t *cl_airport, *cl_you;
static char cl_airportCode[8];
static float cl_rangeKm = 25.0f;
static bool cl_metricDistance;

static const lv_color_t CL_BG = lv_color_hex(0x081224);
static const lv_color_t CL_PANEL = lv_color_hex(0x13253D);
static const lv_color_t CL_MUTED = lv_color_hex(0x9BB4CF);
static const lv_color_t CL_ACCENT = lv_color_hex(0x7EE7EC);
static const lv_color_t CL_GOLD = lv_color_hex(0xFFD180);

static void cloudText(lv_obj_t *obj, const char *text) {
  if (strcmp(lv_label_get_text(obj), text) != 0) lv_label_set_text(obj, text);
}

static lv_obj_t *cloudLabel(lv_obj_t *parent, const char *text, const lv_font_t *font,
                            lv_color_t color, lv_align_t align, int x, int y) {
  lv_obj_t *label = lv_label_create(parent);
  lv_obj_set_style_text_font(label, font, 0);
  lv_obj_set_style_text_color(label, color, 0);
  lv_label_set_text(label, text);
  lv_obj_align(label, align, x, y);
  return label;
}

static float cloudLocalX(float lon) {
  float x = cloudX(lon) - cl_tileX * CLOUD_TILE;
  return x + CLOUD_WORLD * roundf((CLOUD_SIDE / 2.0f - x) / CLOUD_WORLD);
}

static float cloudLocalY(float lat) {
  return cloudY(lat) - cl_tileY * CLOUD_TILE;
}

/* 世界像素 → 屏幕坐标 */
static int cloudScreenX(float worldX) {
  return cl_left + (int)lroundf((worldX - cl_tileX * CLOUD_TILE) * cl_scale);
}
static int cloudScreenY(float worldY) {
  return cl_top + (int)lroundf((worldY - cl_tileY * CLOUD_TILE) * cl_scale);
}

/* ---------- 矢量图层 ---------- */

static void cloudLine(lv_layer_t *layer, const lv_area_t &area, lv_draw_line_dsc_t &stroke,
                      int x0, int y0, int x1, int y1) {
  if (x0 == x1 && y0 == y1) return;
  const lv_area_t &clip = layer->_clip_area;
  if ((x0 < clip.x1 && x1 < clip.x1) || (x0 > clip.x2 && x1 > clip.x2) ||
      (y0 < clip.y1 && y1 < clip.y1) || (y0 > clip.y2 && y1 > clip.y2)) return;
  stroke.p1 = {area.x1 + x0, area.y1 + y0};
  stroke.p2 = {area.x1 + x1, area.y1 + y1};
  lv_draw_line(layer, &stroke);
}

static void cloudLayer(lv_layer_t *layer, const lv_area_t &area, lv_draw_line_dsc_t &stroke,
                       const int16_t (*pts)[2], int n) {
  int lastX = 0, lastY = 0;
  bool connected = false;
  for (int i = 0; i < n; ++i) {
    if (pts[i][0] == 32767) { connected = false; continue; }
    int x = cloudScreenX(pts[i][0]);
    int y = cloudScreenY(pts[i][1]);
    if (connected) cloudLine(layer, area, stroke, lastX, lastY, x, y);
    lastX = x;
    lastY = y;
    connected = true;
  }
}

static void cloudDraw(lv_event_t *e) {
  if (!cl_hasFrame) return;
  lv_area_t area;
  lv_obj_get_coords(cl_overlay, &area);
  lv_layer_t *layer = lv_event_get_layer(e);
  lv_draw_line_dsc_t stroke;
  lv_draw_line_dsc_init(&stroke);
  stroke.width = 1;

  /* 瓦片只带亮温，不带任何地理参考，所以这几层是唯一的定位依据。
     由淡到浓：省界 → 河网 → 湖岸 → 国界 → 海岸线。
     华中离海岸上千公里，只有省界和长江能提供"这是哪儿"的信息。 */
  stroke.color = lv_color_hex(0x3F6B8F);
  stroke.opa = LV_OPA_20;
  cloudLayer(layer, area, stroke, cloudProvince, (int)(sizeof(cloudProvince) / sizeof(cloudProvince[0])));

  stroke.color = lv_color_hex(0x4F93B8);
  stroke.opa = LV_OPA_30;
  cloudLayer(layer, area, stroke, cloudRiver, (int)(sizeof(cloudRiver) / sizeof(cloudRiver[0])));

  stroke.color = lv_color_hex(0x82B4D6);
  stroke.opa = LV_OPA_30;
  cloudLayer(layer, area, stroke, cloudLake, (int)(sizeof(cloudLake) / sizeof(cloudLake[0])));

  stroke.color = lv_color_hex(0x7FA8CC);
  stroke.opa = LV_OPA_40;
  cloudLayer(layer, area, stroke, cloudBorder, (int)(sizeof(cloudBorder) / sizeof(cloudBorder[0])));

  stroke.color = lv_color_hex(0x9BC9EA);
  stroke.opa = LV_OPA_50;
  cloudLayer(layer, area, stroke, cloudCoast, (int)(sizeof(cloudCoast) / sizeof(cloudCoast[0])));

  /* 城市点：2×2 的方块，缩放到位时另起标签（label 在 cloudPlace 里摆） */
  lv_draw_rect_dsc_t dot;
  lv_draw_rect_dsc_init(&dot);
  dot.bg_color = lv_color_hex(0xC7DDF0);
  dot.bg_opa = LV_OPA_70;
  dot.radius = 1;
  if (cl_scale / cl_baseScale >= 1.65f) for (const auto &c : cloudCities) {
    int x = cloudScreenX(c.x), y = cloudScreenY(c.y);
    if (x < 2 || x > cl_w - 2 || y < 2 || y > cl_h - 2) continue;
    dot.bg_color = lv_color_hex(0xC7DDF0);
    lv_area_t r = {area.x1 + x - 1, area.y1 + y - 1, area.x1 + x + 1, area.y1 + y + 1};
    lv_draw_rect(layer, &dot, &r);
  }

  /* 本站：金色圆环 + 十字 */
  int sx = cloudScreenX(cloudX(cl_siteLon));
  int sy = cloudScreenY(cloudY(cl_siteLat));
  if (sx > -20 && sx < cl_w + 20 && sy > -20 && sy < cl_h + 20) {
    /* 雷达覆盖圈：告诉人"这一圈里的飞机才是雷达页能看到的" */
    if (cl_rangePx >= 8 && cl_rangePx < cl_w * 2) {
      lv_draw_arc_dsc_t cov;
      lv_draw_arc_dsc_init(&cov);
      cov.center = {area.x1 + sx, area.y1 + sy};
      cov.radius = cl_rangePx;
      cov.width = 1;
      cov.end_angle = 360;
      cov.color = lv_color_hex(0x39D98A);
      cov.opa = LV_OPA_40;
      lv_draw_arc(layer, &cov);
    }
    lv_draw_arc_dsc_t ring;
    lv_draw_arc_dsc_init(&ring);
    ring.center = {area.x1 + sx, area.y1 + sy};
    ring.radius = 9;
    ring.width = 2;
    ring.end_angle = 360;
    ring.color = cl_airportCode[0] ? CL_GOLD : CL_ACCENT;
    lv_draw_arc(layer, &ring);
    stroke.width = 2;
    stroke.color = ring.color;
    stroke.opa = LV_OPA_COVER;
    cloudLine(layer, area, stroke, sx - 5, sy, sx + 5, sy);
    cloudLine(layer, area, stroke, sx, sy - 5, sx, sy + 5);
  }
  if (cl_own.known) {
    int x = cloudScreenX(cloudX(cl_own.lon)), y = cloudScreenY(cloudY(cl_own.lat));
    if (x >= 0 && x < cl_w && y >= 0 && y < cl_h && (x != sx || y != sy)) {
      stroke.width = 2;
      stroke.color = CL_ACCENT;
      stroke.opa = LV_OPA_COVER;
      cloudLine(layer, area, stroke, x - 5, y, x, y - 5);
      cloudLine(layer, area, stroke, x, y - 5, x + 5, y);
      cloudLine(layer, area, stroke, x + 5, y, x, y + 5);
      cloudLine(layer, area, stroke, x, y + 5, x - 5, y);
    }
  }

  /* 比例尺 */
  stroke.width = 2;
  stroke.color = lv_color_hex(0xEDF7FF);
  stroke.opa = LV_OPA_COVER;
  int yBar = cl_h - 14;
  cloudLine(layer, area, stroke, 14, yBar, 14 + cl_bar, yBar);
  cloudLine(layer, area, stroke, 14, yBar - 4, 14, yBar + 3);
  cloudLine(layer, area, stroke, 14 + cl_bar, yBar - 4, 14 + cl_bar, yBar + 3);
}

/* ---------- 视图 ---------- */

static void cloudPlace();

static void cloudSetView(float scale, float left, float top) {
  if (!cl_hasFrame) return;
  unsigned zoom = (unsigned)lroundf(fmaxf(cl_baseScale, fminf(cl_baseScale * 3.5f, scale)) * 256);
  cl_scale = zoom / 256.0f;
  cl_left = (int)lroundf(fminf(0, fmaxf(cl_w - CLOUD_SIDE * cl_scale, left)));
  cl_top = (int)lroundf(fminf(0, fmaxf(cl_h - CLOUD_SIDE * cl_scale, top)));
  lv_image_set_scale(cl_image, zoom);
  lv_obj_set_pos(cl_image, cl_left, cl_top);

  float kmPerPx = 40075.0f * cosf(cl_siteLat * CLOUD_RAD) / (CLOUD_WORLD * cl_scale);
  kmPerPx = fmaxf(kmPerPx, 0.01f);
  float target = uiDistanceValue(cl_w * kmPerPx / 5);
  float base = powf(10.0f, floorf(log10f(target)));
  float units = target / base;
  int distance = (int)fmaxf(1, base * (units >= 5 ? 5 : units >= 2 ? 2 : 1));
  cl_bar = (int)lroundf((g_settings.metricDistance ? distance : nmToKm(distance)) / kmPerPx);
  char text[24];
  snprintf(text, sizeof(text), "%d %s", distance, uiDistanceUnit());
  cloudText(cl_scaleLabel, text);
  snprintf(text, sizeof(text), "%.1fx", cl_scale / cl_baseScale);
  cloudText(cl_zoomLabel, text);
  lv_obj_invalidate(cl_overlay);
  cloudPlace();
}

static void cloudZoomAt(float scale, float x, float y, float imageX, float imageY) {
  scale = fmaxf(cl_baseScale, fminf(cl_baseScale * 3.5f, scale));
  cloudSetView(scale, x - imageX * scale, y - imageY * scale);
}

static void cloudZoom(float factor) {
  if (!cl_hasFrame) return;
  float x = cl_w / 2.0f, y = cl_h / 2.0f;
  cloudZoomAt(cl_scale * factor, x, y, (x - cl_left) / cl_scale, (y - cl_top) / cl_scale);
}

static void cloudCenter() {
  cloudZoomAt(cl_baseScale, cl_w / 2.0f, cl_h / 2.0f,
              cloudLocalX(cl_siteLon), cloudLocalY(cl_siteLat));
}

/* 把城市标签和飞机摆到当前投影位置；缩放、平移、换帧都要调 */
static void cloudPlace() {
  if (!cl_hasFrame) return;
  float zoomFactor = cl_scale / cl_baseScale;

  for (int i = 0; i < CL_CITY_MAX; ++i) {
    const CloudCity &c = cloudCities[i];
    int x = cloudScreenX(c.x), y = cloudScreenY(c.y);
    bool show = zoomFactor >= 1.65f && x > 6 && x < cl_w - 6 && y > 6 && y < cl_h - 6;
    if (!show) {
      if (cl_cityLabel[i]) lv_obj_add_flag(cl_cityLabel[i], LV_OBJ_FLAG_HIDDEN);
      continue;
    }
    lv_obj_clear_flag(cl_cityLabel[i], LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_pos(cl_cityLabel[i], x + 4, y - 7);
  }

  float kmPerPx = 40075.0f * cosf(cl_siteLat * CLOUD_RAD) / (CLOUD_WORLD * cl_scale);
  cl_rangePx = (int)lroundf(cl_rangeKm / fmaxf(kmPerPx, 0.01f));

  auto placeSite = [&](lv_obj_t *label, float lat, float lon, const char *text, int dy) {
    int x = cloudScreenX(cloudX(lon)), y = cloudScreenY(cloudY(lat));
    if (!text[0] || x < 4 || x > cl_w - 4 || y < 8 || y > cl_h - 8) {
      lv_obj_add_flag(label, LV_OBJ_FLAG_HIDDEN);
      return;
    }
    cloudText(label, text);
    lv_obj_update_layout(label);
    int width = lv_obj_get_width(label);
    x = x + width + 12 < cl_w ? x + 12 : x - width - 12;
    lv_obj_set_pos(label, x, LV_CLAMP(28, y + dy, cl_h - 24));
    lv_obj_clear_flag(label, LV_OBJ_FLAG_HIDDEN);
  };
  placeSite(cl_airport, cl_siteLat, cl_siteLon, cl_airportCode, 3);
  placeSite(cl_you, cl_own.lat, cl_own.lon,
            cl_own.known ? (cl_own.viaIp ? "~YOU" : "YOU") : "", -21);
  if (cl_own.known && lv_obj_has_flag(cl_you, LV_OBJ_FLAG_HIDDEN)) {
    cloudText(cl_you, "YOU OFF MAP");
    lv_obj_clear_flag(cl_you, LV_OBJ_FLAG_HIDDEN);
    lv_obj_update_layout(cl_you);
    lv_obj_set_pos(cl_you, cl_w - lv_obj_get_width(cl_you) - 8, 35);
  }

  lv_obj_add_flag(cl_blip, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(cl_tag, LV_OBJ_FLAG_HIDDEN);
  if (!cl_focus) return;
  int x = cloudScreenX(cloudX(cl_focus->lon));
  int y = cloudScreenY(cloudY(cl_focus->lat));
  if (x < 4 || x > cl_w - 4 || y < 8 || y > cl_h - 8) return;
  lv_obj_set_pos(cl_blip, x - 3, y - 3);
  lv_obj_clear_flag(cl_blip, LV_OBJ_FLAG_HIDDEN);
  placeSite(cl_tag, cl_focus->lat, cl_focus->lon, cl_focus->label ? cl_focus->label : "AC", 13);
}

/* ---------- 控件 ---------- */

static lv_obj_t *cloudButton(int x, int y, int w, int h, const char *text) {
  lv_obj_t *o = lv_obj_create(cl_screen);
  lv_obj_remove_style_all(o);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, w, h);
  lv_obj_set_style_radius(o, 6, 0);
  lv_obj_set_style_bg_color(o, CL_PANEL, 0);
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(o, lv_color_hex(0x254763), LV_STATE_PRESSED);
  lv_obj_set_style_border_width(o, 1, 0);
  lv_obj_set_style_border_color(o, lv_color_hex(0x284456), 0);
  uiPressFeedback(o);
  cloudLabel(o, text, fontS(), CL_ACCENT, LV_ALIGN_CENTER, 0, 0);
  return o;
}

static void cloudCreate(lv_obj_t *parent) {
  int w = lv_display_get_horizontal_resolution(lv_display_get_default());
  int h = lv_display_get_vertical_resolution(lv_display_get_default());
  bool compact = w < 360;
  int header = compact ? 55 : 70;
  int footer = compact ? 46 : 54;
  int timeline = 34;
  cl_w = w;
  cl_h = h - header - footer - timeline;
  cl_baseScale = fmaxf(1.55f * w / 480, (float)cl_h / CLOUD_SIDE + 0.05f);

  cl_screen = lv_obj_create(parent);
  lv_obj_remove_style_all(cl_screen);
  lv_obj_set_size(cl_screen, w, h);
  lv_obj_set_style_bg_color(cl_screen, CL_BG, 0);
  lv_obj_set_style_bg_opa(cl_screen, LV_OPA_COVER, 0);
  lv_obj_clear_flag(cl_screen, LV_OBJ_FLAG_SCROLLABLE);
  const int edge = uiCornerInset(14);
  cloudLabel(cl_screen, "HIMAWARI / JMA", fontS(), CL_ACCENT, LV_ALIGN_TOP_LEFT, edge, 10);
  cl_title = cloudLabel(cl_screen, compact ? "CLOUDS" : "SATELLITE", compact ? fontM() : fontL(),
             COL_TEXT, LV_ALIGN_TOP_LEFT, edge, compact ? 27 : 28);
  cl_state = cloudLabel(cl_screen, "NO DATA", fontS(), CL_MUTED, LV_ALIGN_TOP_RIGHT, -edge, 10);
  cl_time = cloudLabel(cl_screen, "", fontS(), COL_TEXT, LV_ALIGN_TOP_RIGHT, -edge, compact ? 31 : 35);

  cl_map = lv_obj_create(cl_screen);
  lv_obj_remove_style_all(cl_map);
  lv_obj_set_pos(cl_map, 0, header);
  lv_obj_set_size(cl_map, cl_w, cl_h);
  lv_obj_clear_flag(cl_map, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(cl_map, lv_color_hex(0x0D1D34), 0);
  lv_obj_set_style_bg_opa(cl_map, LV_OPA_COVER, 0);

  cl_image = lv_image_create(cl_map);
  lv_obj_clear_flag(cl_image, LV_OBJ_FLAG_CLICKABLE);
  lv_image_set_pivot(cl_image, 0, 0);
  lv_image_set_antialias(cl_image, false);

  /* 矢量层在最底（贴着底图），城市标签和飞机在它上面，点按落到底图上 */
  cl_overlay = lv_obj_create(cl_map);
  lv_obj_remove_style_all(cl_overlay);
  lv_obj_set_size(cl_overlay, cl_w, cl_h);
  lv_obj_clear_flag(cl_overlay, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_clear_flag(cl_overlay, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(cl_overlay, cloudDraw, LV_EVENT_DRAW_MAIN, nullptr);

  for (int i = 0; i < CL_CITY_MAX; ++i) {
    cl_cityLabel[i] = lv_label_create(cl_map);
    lv_obj_set_style_text_font(cl_cityLabel[i], fontS(), 0);
    lv_obj_set_style_text_color(cl_cityLabel[i], lv_color_hex(0xA9C6DE), 0);
    lv_obj_set_style_bg_color(cl_cityLabel[i], CL_BG, 0);
    lv_obj_set_style_bg_opa(cl_cityLabel[i], LV_OPA_40, 0);
    lv_obj_set_style_pad_hor(cl_cityLabel[i], 2, 0);
    lv_label_set_text(cl_cityLabel[i], cloudCities[i].name);
    lv_obj_add_flag(cl_cityLabel[i], LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(cl_cityLabel[i], LV_OBJ_FLAG_CLICKABLE);
  }

  cl_blip = lv_obj_create(cl_map);
  lv_obj_remove_style_all(cl_blip);
  lv_obj_set_size(cl_blip, 7, 7);
  lv_obj_set_style_bg_color(cl_blip, lv_color_hex(0xFAFFF4), 0);
  lv_obj_set_style_bg_opa(cl_blip, LV_OPA_COVER, 0);
  lv_obj_clear_flag(cl_blip, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(cl_blip, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(cl_blip, LV_OBJ_FLAG_HIDDEN);

  auto badge = [&](const char *text, lv_align_t align, int x, int y) {
    lv_obj_t *label = cloudLabel(cl_map, text, fontS(), COL_TEXT, align, x, y);
    lv_obj_set_style_pad_hor(label, 6, 0);
    lv_obj_set_style_pad_ver(label, 3, 0);
    lv_obj_set_style_bg_color(label, CL_BG, 0);
    lv_obj_set_style_bg_opa(label, LV_OPA_80, 0);
    lv_obj_set_style_radius(label, 4, 0);
    lv_obj_clear_flag(label, LV_OBJ_FLAG_CLICKABLE);
    return label;
  };
  badge("IR / FALSE COLOR", LV_ALIGN_TOP_LEFT, 8, 8);
  cl_airport = badge("", LV_ALIGN_TOP_LEFT, 0, 0);
  cl_you = badge("", LV_ALIGN_TOP_LEFT, 0, 0);
  cl_tag = badge("", LV_ALIGN_TOP_LEFT, 0, 0);
  lv_obj_set_style_text_color(cl_airport, CL_GOLD, 0);
  lv_obj_set_style_text_color(cl_you, CL_ACCENT, 0);
  cl_zoomLabel = badge("", LV_ALIGN_TOP_RIGHT, -8, 8);
  cl_scaleLabel = badge("", LV_ALIGN_BOTTOM_LEFT, 8, -22);
  cl_notice = cloudLabel(cl_map, "NO SATELLITE IMAGE", fontS(), CL_MUTED, LV_ALIGN_CENTER, 0, 0);

  int margin = 8;
  int width = (w - 6 * margin) / 5;
  int y = h - footer + 6;
  int height = footer - 12;
  cl_back = cloudButton(margin, y, width, height, compact ? LV_SYMBOL_LEFT : LV_SYMBOL_LEFT "  RADAR");
  lv_obj_t *minus = cloudButton(2 * margin + width, y, width, height, LV_SYMBOL_MINUS);
  lv_obj_t *plus = cloudButton(3 * margin + 2 * width, y, width, height, LV_SYMBOL_PLUS);
  lv_obj_t *site = cl_center = cloudButton(4 * margin + 3 * width, y, width, height, "SITE");
  cl_next = cloudButton(5 * margin + 4 * width, y, width, height,
                        compact ? LV_SYMBOL_RIGHT : "WIND  " LV_SYMBOL_RIGHT);
  lv_obj_add_event_cb(minus, [](lv_event_t *) { cloudZoom(0.75f); }, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_event_cb(plus, [](lv_event_t *) { cloudZoom(1.33f); }, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_event_cb(site, [](lv_event_t *) { if (cl_hasFrame) cloudCenter(); }, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_flag(cl_zoomLabel, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(cl_scaleLabel, LV_OBJ_FLAG_HIDDEN);

  int timelineY = h - footer - timeline;
  cl_play = cloudButton(8, timelineY + 3, 46, 28, "");
  cl_playText = lv_obj_get_child(cl_play, 0);
  lv_obj_add_event_cb(cl_play, [](lv_event_t *) {
    if (cl_playing) { cl_playing = false; return; }
    if (cl_timeline.count < 2) return;
    cl_playing = true;
    int index = cl_wanted[0] ? lv_slider_get_value(cl_timelineSlider) : 0;
    lv_slider_set_value(cl_timelineSlider, index, LV_ANIM_OFF);
    cloudPickTime(index);
  }, LV_EVENT_CLICKED, nullptr);
  cl_timelineSlider = lv_slider_create(cl_screen);
  lv_obj_set_pos(cl_timelineSlider, 66, timelineY + 13);
  lv_obj_set_size(cl_timelineSlider, w - 150, 7);
  lv_obj_set_style_bg_color(cl_timelineSlider, CL_PANEL, 0);
  lv_obj_set_style_bg_color(cl_timelineSlider, CL_ACCENT, LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(cl_timelineSlider, CL_ACCENT, LV_PART_KNOB);
  lv_obj_set_ext_click_area(cl_timelineSlider, 9);
  lv_obj_add_event_cb(cl_timelineSlider, [](lv_event_t *) {
    cl_playing = false;
    cloudPickTime(lv_slider_get_value(cl_timelineSlider));
  }, LV_EVENT_RELEASED, nullptr);
  cl_timeTarget = cloudLabel(cl_screen, "LIVE", fontS(), CL_ACCENT, LV_ALIGN_TOP_RIGHT, -12, timelineY + 9);
  lv_obj_add_flag(cl_timeTarget, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_ext_click_area(cl_timeTarget, 7);
  lv_obj_add_event_cb(cl_timeTarget, [](lv_event_t *) { cloudStopReplay(); }, LV_EVENT_CLICKED, nullptr);
}

static void cloudUpdate(const UiModel &m) {
  bool compact = lv_display_get_horizontal_resolution(lv_display_get_default()) < 360;
  uiLocal(cl_title, compact ? "CLOUDS" : "SATELLITE", "卫星云图", compact ? fontM() : fontL());
  uiLocal(lv_obj_get_child(cl_center, 0), "SITE", "居中");
  if (!compact) {
    uiLocal(lv_obj_get_child(cl_back, 0), LV_SYMBOL_LEFT "  RADAR", LV_SYMBOL_LEFT "  雷达");
    uiLocal(lv_obj_get_child(cl_next, 0), "WIND  " LV_SYMBOL_RIGHT, "风场  " LV_SYMBOL_RIGHT);
  }
  if (m.cloudTimeline && (m.cloudTimeline->count != cl_timeline.count ||
      memcmp(m.cloudTimeline->stamps, cl_timeline.stamps, sizeof(cl_timeline.stamps)) != 0)) {
    cl_timeline = *m.cloudTimeline;
    int latest = cl_timeline.count - 1;
    lv_slider_set_range(cl_timelineSlider, 0, latest > 0 ? latest : 1);
    if (!cl_wanted[0]) lv_slider_set_value(cl_timelineSlider, latest > 0 ? latest : 0, LV_ANIM_OFF);
  }
  if (cl_timeline.count >= 2) {
    lv_obj_clear_state(cl_play, LV_STATE_DISABLED);
    lv_obj_clear_state(cl_timelineSlider, LV_STATE_DISABLED);
  } else {
    lv_obj_add_state(cl_play, LV_STATE_DISABLED);
    lv_obj_add_state(cl_timelineSlider, LV_STATE_DISABLED);
  }
  if (m.cloudReplayFailed) cl_playing = false;
  cloudText(cl_playText, cl_playing ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY);
  char wanted[16] = "LIVE";
  if (cl_wanted[0]) snprintf(wanted, sizeof(wanted), "%.2s:%.2sZ", cl_wanted + 8, cl_wanted + 10);
  uiCopy(cl_timeTarget, cl_wanted[0] ? wanted : uiLang("LIVE", "最新"));

  bool siteMoved = cl_siteLat != m.stationLat || cl_siteLon != m.stationLon;
  bool markerMoved = cl_own.known != m.own.known || cl_own.lat != m.own.lat || cl_own.lon != m.own.lon;
  cl_siteLat = m.stationLat;
  cl_siteLon = m.stationLon;
  cl_own = m.own;
  snprintf(cl_airportCode, sizeof(cl_airportCode), "%s", m.stationCode ? m.stationCode : m.own.known ? "" : "CENTER");
  cl_focus = m.live && !m.cloudReplay ? m.focus : nullptr;
  const CloudFrame *frame = m.cloud;
  CloudFrame expected = {};
  cloudRegion(expected, m.stationLat, m.stationLon);
  bool validFrame = frame && frame->pixels && frame->tileX == expected.tileX && frame->tileY == expected.tileY;
  bool replayReady = validFrame && m.cloudReplay && strcmp(frame->observed, cl_wanted) == 0;
  const char *status = uiLang("NO DATA", "暂无数据");
  switch (m.cloudState) {
    case CloudState::Clock:   status = uiLang("SYNC CLOCK", "校时中"); break;
    case CloudState::Loading: status = uiLang("FETCHING", "获取中"); break;
    case CloudState::Ready:   status = uiLang("LATEST", "最新"); break;
    case CloudState::Cached:  status = uiLang("CACHED", "缓存"); break;
    case CloudState::Error:   status = uiLang("FETCH FAILED", "获取失败"); break;
    case CloudState::Offline: break;
  }
  if (m.cloudReplay) status = replayReady ? uiLang("REPLAY", "回放") : m.cloudReplayFailed ? uiLang("FRAME ERROR", "帧不可用") : uiLang("REPLAY WAIT", "等待回放");
  else if (validFrame && m.source == FlightSource::Demo) status = uiLang("SAMPLE", "样本");
  else if (!validFrame && (m.cloudState == CloudState::Ready || m.cloudState == CloudState::Cached))
    status = uiLang("NO DATA", "暂无数据");
  uiCopy(cl_state, status);
  uiCopy(cl_notice, m.cloudState == CloudState::Loading ? uiLang("LOADING SATELLITE IMAGE", "正在获取卫星云图")
             : m.cloudState == CloudState::Clock ? uiLang("WAITING FOR NETWORK CLOCK", "等待网络校时")
             : m.cloudState == CloudState::Error ? uiLang("IMAGE UNAVAILABLE / RETRYING", "图像暂不可用，正在重试")
             : uiLang("NO SATELLITE IMAGE", "暂无卫星云图"));
  if (!validFrame) {
    cl_hasFrame = false;
    for (lv_obj_t *obj : {cl_image, cl_airport, cl_you, cl_zoomLabel, cl_scaleLabel, cl_blip, cl_tag})
      lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
    for (lv_obj_t *city : cl_cityLabel) lv_obj_add_flag(city, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(cl_notice, LV_OBJ_FLAG_HIDDEN);
    cloudText(cl_time, "");
    lv_obj_invalidate(cl_overlay);
    return;
  }
  if (!cl_hasFrame || cl_imageSrc.data != reinterpret_cast<const uint8_t *>(frame->pixels)) {
    bool recenter = !cl_hasFrame || siteMoved || cl_tileX != frame->tileX || cl_tileY != frame->tileY;
    cl_tileX = frame->tileX;
    cl_tileY = frame->tileY;
    if (cl_imageSrc.data) lv_image_cache_drop(&cl_imageSrc);
    cl_imageSrc.header.magic = LV_IMAGE_HEADER_MAGIC;
    cl_imageSrc.header.cf = LV_COLOR_FORMAT_RGB565;
    cl_imageSrc.header.w = cl_imageSrc.header.h = CLOUD_SIDE;
    cl_imageSrc.header.stride = CLOUD_SIDE * sizeof(uint16_t);
    cl_imageSrc.data_size = CLOUD_BYTES;
    cl_imageSrc.data = reinterpret_cast<const uint8_t *>(frame->pixels);
    lv_image_set_src(cl_image, &cl_imageSrc);
    cl_hasFrame = true;
    lv_obj_clear_flag(cl_image, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(cl_notice, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(cl_zoomLabel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(cl_scaleLabel, LV_OBJ_FLAG_HIDDEN);
    if (recenter) cloudCenter();
    lv_obj_invalidate(cl_image);
  } else if (siteMoved) cloudCenter();
  else if (markerMoved) lv_obj_invalidate(cl_overlay);
  if (cl_metricDistance != g_settings.metricDistance) {
    cl_metricDistance = g_settings.metricDistance;
    cloudSetView(cl_scale, cl_left, cl_top);
  }
  const char *t = frame->observed;
  char text[25];
  snprintf(text, sizeof(text), "%.2s-%.2s  %.2s:%.2s UTC", t + 4, t + 6, t + 8, t + 10);
  cloudText(cl_time, text);

  if (m.scene) cl_rangeKm = m.scene->rangeKm;
  cloudPlace();
  if (cl_playing && replayReady) {
    uint32_t now = lv_tick_get();
    if (!cl_frameSince) cl_frameSince = now;
    if (now - cl_frameSince >= 1200) {
      int next = lv_slider_get_value(cl_timelineSlider) + 1;
      lv_slider_set_value(cl_timelineSlider, next, LV_ANIM_OFF);
      cloudPickTime(next);
      if (!cl_wanted[0]) cl_playing = false;
    }
  }
}

/* ---------- 手势 ---------- */

enum class CloudTouch { Pass, Consume, Back, Next };
static bool cl_waitRelease = true, cl_contact, cl_consumed, cl_pinching;
static int cl_edge; // -1 left edge, +1 right edge, 0 map
static float cl_startX, cl_startY, cl_startLeft, cl_startTop, cl_gap, cl_pinchScale, cl_anchorX, cl_anchorY;

static void cloudResetTouch() {
  cl_waitRelease = true;
  cl_contact = cl_consumed = cl_pinching = false;
  cl_edge = 0;
}

static CloudTouch cloudContacts(const lv_point_t *p, unsigned count) {
  if (!count) {
    cl_contact = cl_consumed = cl_pinching = cl_waitRelease = false;
    cl_edge = 0;
    return CloudTouch::Pass;
  }
  if (cl_waitRelease) return CloudTouch::Pass;
  lv_area_t map;
  lv_obj_get_coords(cl_map, &map);
  float x = p[0].x - map.x1, y = p[0].y - map.y1;
  if (!cl_contact) {
    if (y < 0 || y >= cl_h) return CloudTouch::Pass;
    cl_contact = true;
    cl_startX = x;
    cl_startY = y;
    cl_startLeft = cl_left;
    cl_startTop = cl_top;
    cl_edge = x < cl_w / 10 ? -1 : x >= cl_w * 9 / 10 ? 1 : 0;
  }
  if (count >= 2 && cl_hasFrame) {
    float x2 = p[1].x - map.x1, y2 = p[1].y - map.y1;
    float midX = (x + x2) / 2, midY = (y + y2) / 2;
    float gap = hypotf(x - x2, y - y2);
    if (!cl_pinching) {
      if (gap < 6) return CloudTouch::Consume;
      cl_pinching = true;
      cl_gap = gap;
      cl_pinchScale = cl_scale;
      cl_anchorX = (midX - cl_left) / cl_scale;
      cl_anchorY = (midY - cl_top) / cl_scale;
    }
    cloudZoomAt(cl_pinchScale * gap / cl_gap, midX, midY, cl_anchorX, cl_anchorY);
    return CloudTouch::Consume;
  }
  if (cl_pinching) return CloudTouch::Consume; // 先结束捏合，再允许单指拖动
  float dx = x - cl_startX, dy = y - cl_startY;
  if (cl_edge && -dx * cl_edge > cl_w / 8 && fabsf(dx) > fabsf(dy) * 1.4f) {
    cl_waitRelease = true;
    return cl_edge < 0 ? CloudTouch::Back : CloudTouch::Next;
  }
  if (!cl_edge && cl_hasFrame && (cl_consumed || fabsf(dx) + fabsf(dy) > 6)) {
    cl_consumed = true;
    cloudSetView(cl_scale, cl_startLeft + dx, cl_startTop + dy);
    return CloudTouch::Consume;
  }
  return CloudTouch::Pass;
}

#endif
