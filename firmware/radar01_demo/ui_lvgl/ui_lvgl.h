#ifndef RADAR01_UI_LVGL_H
#define RADAR01_UI_LVGL_H
/* ============================================================
   ui_lvgl.h —— LVGL 界面总入口
   ------------------------------------------------------------
   六页复用常驻对象；切页用局部缓冲滑动，不申请全屏快照。
   上层（app/ino）只需要：init → show(page) → update(model)
   ============================================================ */

#include "lvgl.h"
#include "ui/ui.h"
#include "page_radar.h"
#include "page_list.h"
#include "page_detail.h"
#include "page_cloud.h"
#include "page_wind.h"
#include "page_settings.h"

#define UI_PAGE_RADAR  0
#define UI_PAGE_LIST   1
#define UI_PAGE_DETAIL 2
#define UI_PAGE_CLOUD  3
#define UI_PAGE_WIND     4
#define UI_PAGE_SETTINGS 5
#define UI_PAGE_COUNT    6

static lv_obj_t *ui_pg[UI_PAGE_COUNT];
static lv_obj_t *ui_nav[5];
static lv_timer_t *ui_navTimer;
static int ui_currentPage = -1, ui_shiftX, ui_shiftY, ui_direction;
static struct {
  bool active;
  int from, to, direction, progress;
} ui_motion;

static bool uiLvAnimating() { return ui_motion.active; }
static void uiHideNav(lv_timer_t *timer) {
  for (auto *dot : ui_nav) if (dot) lv_obj_add_flag(dot, LV_OBJ_FLAG_HIDDEN);
  lv_timer_pause(timer);
}
static int uiPageRank(int page) {
  const int ranks[] = {1, 0, 1, 2, 3, 4};
  return ranks[page];
}
static void uiMotionStep(void *, int32_t progress) {
  ui_motion.progress = progress;
  int width = lv_display_get_horizontal_resolution(lv_display_get_default());
  int distance = ui_motion.direction * width;
  lv_obj_set_pos(ui_pg[ui_motion.from], ui_shiftX + distance * progress / 1024, ui_shiftY);
  lv_obj_set_pos(ui_pg[ui_motion.to], ui_shiftX - distance * (1024 - progress) / 1024, ui_shiftY);
}
static void uiMotionFinish(lv_anim_t *) {
  ui_motion.active = false;
  for (int i = 0; i < UI_PAGE_COUNT; ++i) {
    lv_obj_set_pos(ui_pg[i], ui_shiftX, ui_shiftY);
    if (i == ui_currentPage) lv_obj_clear_flag(ui_pg[i], LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(ui_pg[i], LV_OBJ_FLAG_HIDDEN);
  }
  if (ui_navTimer) { lv_timer_reset(ui_navTimer); lv_timer_resume(ui_navTimer); }
}

#ifdef ARDUINO
#include "app.h"
static InputEvent uiTouchEvent;
static char uiTouchKey[sizeof(Flight::cs)];
static char uiShownKeys[MAX_FLIGHTS][sizeof(Flight::cs)];

#if RADAR_TOUCH
static bool uiCloudContacts(const lv_point_t *points, unsigned count) {
  if (appPage() != PAGE_CLOUD) return false;
  CloudTouch action = cloudContacts(points, count);
  if (action == CloudTouch::Back) uiTouchEvent = EV_BACK;
  if (action == CloudTouch::Next) uiTouchEvent = EV_SWIPE_LEFT;
  return action != CloudTouch::Pass;
}
#endif

static void uiTouchGesture(lv_event_t *) {
  if (uiLvAnimating()) return;
  lv_indev_t *indev = lv_indev_active();
  if (!indev) return;
  lv_dir_t dir = lv_indev_get_gesture_dir(indev);
  if (dir == LV_DIR_LEFT) uiTouchEvent = EV_SWIPE_LEFT;
  if (appPage() != PAGE_DETAIL && dir == LV_DIR_RIGHT) uiTouchEvent = EV_SWIPE_RIGHT;
  if (appPage() == PAGE_LIST && dir == LV_DIR_TOP) uiTouchEvent = EV_DOWN;
  if (appPage() == PAGE_LIST && dir == LV_DIR_BOTTOM) uiTouchEvent = EV_UP;
  if (uiTouchEvent != EV_NONE) lv_indev_wait_release(indev);
}

static void uiTouchSelect(const char *key) {
  if (uiLvAnimating() || uiTouchEvent != EV_NONE || !key[0]) return;
  snprintf(uiTouchKey, sizeof(uiTouchKey), "%s", key);
  uiTouchEvent = EV_CONFIRM;
}

static void uiTouchRadar(lv_event_t *) {
  lv_indev_t *indev = lv_indev_active();
  if (!indev) return;
  lv_point_t point;
  lv_indev_get_point(indev, &point);
  int w = lv_obj_get_width(rd_screen);
  int h = lv_obj_get_height(rd_screen);
  int radius = (w < h ? w : h) / 16;
  int bestDist = radius * radius;
  int best = -1;
  for (int i = 0; i < MAX_BLIPS; ++i) {
    if (lv_obj_has_flag(rd_blip[i], LV_OBJ_FLAG_HIDDEN)) continue;
    lv_area_t area;
    lv_obj_get_coords(rd_blip[i], &area);
    int dx = point.x - (area.x1 + area.x2 + 1) / 2;
    int dy = point.y - (area.y1 + area.y2 + 1) / 2;
    int dist = dx * dx + dy * dy;
    if (dist < bestDist) {
      bestDist = dist;
      best = i;
    }
  }
  if (best >= 0) uiTouchSelect(uiShownKeys[best]);
}

static void uiTouchCloud(lv_event_t *) {
  lv_indev_t *indev = lv_indev_active();
  if (!indev || !cl_focus || lv_obj_has_flag(cl_blip, LV_OBJ_FLAG_HIDDEN)) return;
  lv_point_t point;
  lv_indev_get_point(indev, &point);
  lv_area_t area;
  lv_obj_get_coords(cl_blip, &area);
  int dx = point.x - (area.x1 + area.x2 + 1) / 2;
  int dy = point.y - (area.y1 + area.y2 + 1) / 2;
  if (dx * dx + dy * dy < 26 * 26) uiTouchSelect(cl_focus->key);
}

static InputEvent uiLvTakeInput(const Scene &scene) {
  InputEvent event = uiTouchEvent;
  uiTouchEvent = EV_NONE;
  if (uiLvAnimating()) return EV_NONE;
  if (event == EV_CONFIRM) {
    int row = appOrderForKey(scene, uiTouchKey);
    int page = appPage();
    if ((page != PAGE_RADAR && page != PAGE_LIST && page != PAGE_CLOUD) || row < 0) return EV_NONE;
    appSelect(scene, row);
  }
  return event;
}

static void uiLvNavigation(InputEvent event) {
  ui_direction = event == EV_SWIPE_LEFT || event == EV_CONFIRM ? -1 :
                 event == EV_SWIPE_RIGHT || event == EV_BACK ? 1 : 0;
}
#endif

static void uiLvInit(lv_obj_t *parent) {
  radarCreate(parent);   ui_pg[0] = rd_screen;
  listCreate(parent);    ui_pg[1] = ls_screen;
  detailCreate(parent);  ui_pg[2] = dt_screen;
  cloudCreate(parent);   ui_pg[3] = cl_screen;
  windCreate(parent);    ui_pg[4] = wd_screen;
  settingsCreate(parent); ui_pg[5] = st_screen;

#ifdef ARDUINO
  for (int i = 0; i < 3; ++i) {
    lv_obj_clear_flag(ui_pg[i], LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(ui_pg[i], uiTouchGesture, LV_EVENT_GESTURE, nullptr);
  }
  /* 风场页也要能滑动返回（云图页自己接管手势，不挂） */
  lv_obj_clear_flag(ui_pg[UI_PAGE_WIND], LV_OBJ_FLAG_GESTURE_BUBBLE);
  lv_obj_add_event_cb(ui_pg[UI_PAGE_WIND], uiTouchGesture, LV_EVENT_GESTURE, nullptr);
  lv_obj_clear_flag(ui_pg[UI_PAGE_SETTINGS], LV_OBJ_FLAG_GESTURE_BUBBLE);
  lv_obj_add_event_cb(ui_pg[UI_PAGE_SETTINGS], uiTouchGesture, LV_EVENT_GESTURE, nullptr);
  /* One hit area for the scope. Decoration and the selection frame never intercept taps. */
  for (int i = 0; i < (int)lv_obj_get_child_count(rd_screen); ++i) {
    lv_obj_t *child = lv_obj_get_child(rd_screen, i);
    lv_obj_clear_flag(child, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(child, LV_OBJ_FLAG_SCROLLABLE);
  }
  lv_obj_add_event_cb(rd_screen, uiTouchRadar, LV_EVENT_SHORT_CLICKED, nullptr);
  for (int i = 0; i < LIST_MAX; ++i) {
    lv_obj_add_event_cb(ls_row[i], [](lv_event_t *e) {
      int row = (int)(intptr_t)lv_event_get_user_data(e);
      uiTouchSelect(uiShownKeys[row]);
    }, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)i);
  }
  lv_obj_add_event_cb(dt_back, [](lv_event_t *) { uiTouchEvent = EV_BACK; }, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_event_cb(ls_recent, [](lv_event_t *) { uiTouchEvent = EV_RECENT; }, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_event_cb(cl_back, [](lv_event_t *) { uiTouchEvent = EV_BACK; }, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_event_cb(cl_next, [](lv_event_t *) { uiTouchEvent = EV_SWIPE_LEFT; }, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_event_cb(cl_map, uiTouchCloud, LV_EVENT_SHORT_CLICKED, nullptr);
#if RADAR_TOUCH
  inputContactHandler = uiCloudContacts;
#endif
#endif
  for (int i = 1; i < UI_PAGE_COUNT; i++) lv_obj_add_flag(ui_pg[i], LV_OBJ_FLAG_HIDDEN);
  if (lv_display_get_horizontal_resolution(lv_display_get_default()) >= 360) {
    for (int i = 0; i < 5; ++i) {
      ui_nav[i] = lv_obj_create(parent);
      lv_obj_remove_style_all(ui_nav[i]);
      lv_obj_set_size(ui_nav[i], 15, 3);
      lv_obj_set_style_radius(ui_nav[i], 2, 0);
      lv_obj_set_style_bg_opa(ui_nav[i], LV_OPA_COVER, 0);
      lv_obj_set_style_bg_color(ui_nav[i], COL_GRID, 0);
      lv_obj_align(ui_nav[i], LV_ALIGN_BOTTOM_MID, (i - 2) * 23, -1);
      lv_obj_clear_flag(ui_nav[i], LV_OBJ_FLAG_CLICKABLE);
      lv_obj_clear_flag(ui_nav[i], LV_OBJ_FLAG_SCROLLABLE);
      lv_obj_add_flag(ui_nav[i], LV_OBJ_FLAG_HIDDEN);
    }
    ui_navTimer = lv_timer_create(uiHideNav, 1400, nullptr);
    lv_timer_pause(ui_navTimer);
  }
}

/* 防烧屏：页面容器与正在进行的过渡共用同一个偏移。 */
static void uiLvShift(int dx, int dy) {
  ui_shiftX = dx; ui_shiftY = dy;
  if (ui_motion.active) { uiMotionStep(nullptr, ui_motion.progress); return; }
  for (int i = 0; i < UI_PAGE_COUNT; ++i) {
    if (ui_pg[i]) lv_obj_set_pos(ui_pg[i], dx, dy);
  }
}

static void uiLvShow(int page) {
  if (page < 0 || page >= UI_PAGE_COUNT) return;
  if (page == ui_currentPage) return;
  lv_anim_delete(&ui_motion, uiMotionStep);
  uiMotionFinish(nullptr);
  int previous = ui_currentPage;
  ui_currentPage = page;
  if (page == UI_PAGE_DETAIL) lv_obj_scroll_to_y(dt_scroll, 0, LV_ANIM_OFF);
  if (page == UI_PAGE_CLOUD) cloudResetTouch();
  for (int i = 0; i < 5; ++i) if (ui_nav[i]) {
    lv_obj_clear_flag(ui_nav[i], LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_bg_color(ui_nav[i], i == uiPageRank(page) ?
                             (page == UI_PAGE_DETAIL ? COL_AMBER : COL_VALUE) : COL_GRID, 0);
    lv_obj_move_to_index(ui_nav[i], -1);
  }
  lv_obj_clear_flag(ui_pg[page], LV_OBJ_FLAG_HIDDEN);
  if (previous < 0) { ui_direction = 0; return; }
  ui_motion.from = previous; ui_motion.to = page;
  ui_motion.direction = ui_direction ? ui_direction :
      (page == UI_PAGE_DETAIL || uiPageRank(page) > uiPageRank(previous) ? -1 : 1);
  ui_direction = 0;
  ui_motion.active = true;
  lv_obj_clear_flag(ui_pg[previous], LV_OBJ_FLAG_HIDDEN);
  lv_anim_t animation;
  lv_anim_init(&animation);
  lv_anim_set_var(&animation, &ui_motion);
  lv_anim_set_exec_cb(&animation, uiMotionStep);
  lv_anim_set_values(&animation, 0, 1024);
  lv_anim_set_duration(&animation, 240);
  lv_anim_set_path_cb(&animation, lv_anim_path_ease_out);
  lv_anim_set_completed_cb(&animation, uiMotionFinish);
  lv_anim_start(&animation);
}

static void uiLvUpdate(const UiModel &m, int page) {
  if (page == UI_PAGE_RADAR)       radarUpdate(m);
  else if (page == UI_PAGE_LIST)   listUpdate(m);
  else if (page == UI_PAGE_DETAIL) detailUpdate(m);
  else if (page == UI_PAGE_CLOUD)  cloudUpdate(m);
  else if (page == UI_PAGE_WIND)   windUpdate(m);
  else                             settingsUpdate(m);
#ifdef ARDUINO
  /* Copy IDs from the displayed frame so a poll cannot redirect a pending tap. */
  if (page == UI_PAGE_RADAR || page == UI_PAGE_LIST) {
    const Scene &scene = *m.scene;
    int count = page == UI_PAGE_RADAR ? scene.count : scene.orderCount - ls_first;
    int limit = page == UI_PAGE_RADAR ? MAX_BLIPS : ls_rows;
    if (count > limit) count = limit;
    for (int i = 0; i < count; ++i) {
      int index = page == UI_PAGE_RADAR ? i : scene.order[ls_first + i];
      snprintf(uiShownKeys[i], sizeof(uiShownKeys[i]), "%s", scene.blips[index].key);
    }
  }
#endif
}

#endif /* RADAR01_UI_LVGL_H */
