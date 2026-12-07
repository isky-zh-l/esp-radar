#ifndef RADAR01_APP_H
#define RADAR01_APP_H
/* ============================================================
   app.h —— 页面索引与选中状态（LVGL 版）
   ------------------------------------------------------------
   渲染全部交给 ui_lvgl/，这里只管：
     当前第几页、选中第几条、把输入事件翻译成动作
   ============================================================ */

#include "input.h"
#include "scene.h"
#include <string.h>

#define PAGE_RADAR  0
#define PAGE_LIST   1
#define PAGE_DETAIL 2
#define PAGE_CLOUD  3
#define PAGE_WIND    4
#define PAGE_SETTINGS 5
#define PAGE_COUNT   6

static int g_page = PAGE_RADAR;
static int g_sel  = 0;
static char g_selectedKey[sizeof(Flight::cs)];
static char g_recentKey[sizeof(Flight::cs)];
static bool g_recentMode;
static inline bool appRecent() { return g_recentMode; }

static inline void appBegin() {
  g_page = PAGE_RADAR;
  g_sel = 0;
  g_selectedKey[0] = 0;
  g_recentKey[0] = 0;
  g_recentMode = false;
}

static inline int appOrderForKey(const Scene &scene, const char *key) {
  if (!key || !key[0] || strcmp(key, "????") == 0) return -1;
  int found = -1;
  for (int i = 0; i < scene.orderCount; ++i) {
    const Blip &b = scene.blips[scene.order[i]];
    if (strcmp(b.key, key) == 0) {
      if (found >= 0) return -1;
      found = i;
    }
  }
  return found;
}

static inline void appRebindSelection(const Scene &scene) {
  const char *key = g_recentMode ? g_recentKey : g_selectedKey;
  g_sel = key[0] ? appOrderForKey(scene, key)
                           : (scene.orderCount > 0 ? 0 : -1);
}

static inline void appSelect(const Scene &scene, int index) {
  if (index < 0 || index >= scene.orderCount) return;
  g_sel = index;
  const Blip &b = scene.blips[scene.order[index]];
  snprintf(g_recentMode ? g_recentKey : g_selectedKey, sizeof(g_selectedKey), "%s", b.key);
}

static inline void appGo(int page) {
  if (page < 0 || page >= PAGE_COUNT) return;
  g_page = page;
  Serial.printf("[app] page=%d sel=%d\n", g_page, g_sel);
}

static inline void appMoveSel(const Scene &scene, int dir) {
  int count = scene.orderCount;
  if (count <= 0) return;
  int next = g_sel + dir;
  if (next < 0) next = count - 1;
  if (next >= count) next = 0;
  appSelect(scene, next);
  Serial.printf("[app] sel=%d\n", g_sel);
}

static inline void appHandle(InputEvent e, const Scene &scene) {
  switch (e) {
    case EV_SWIPE_LEFT:
      if (g_page == PAGE_DETAIL) appGo(PAGE_LIST);
      else if (g_page == PAGE_RADAR) appGo(PAGE_CLOUD);
      else if (g_page == PAGE_LIST) { g_recentMode = false; appGo(PAGE_RADAR); }
      else if (g_page == PAGE_CLOUD) appGo(PAGE_WIND);
      else if (g_page == PAGE_WIND) appGo(PAGE_SETTINGS);
      break;
    case EV_SWIPE_RIGHT:
      if (g_page == PAGE_RADAR) appGo(PAGE_LIST);
      else if (g_page == PAGE_CLOUD) appGo(PAGE_RADAR);
      else if (g_page == PAGE_WIND) appGo(PAGE_CLOUD);
      else if (g_page == PAGE_SETTINGS) appGo(PAGE_WIND);
      break;
    case EV_UP:   if (g_page == PAGE_LIST) appMoveSel(scene, -1); break;
    case EV_DOWN: if (g_page == PAGE_LIST) appMoveSel(scene, +1); break;
    case EV_CONFIRM:
      if ((g_page == PAGE_RADAR || g_page == PAGE_LIST || g_page == PAGE_CLOUD) &&
          g_sel >= 0 && g_sel < scene.orderCount) {
        appSelect(scene, g_sel);
        appGo(PAGE_DETAIL);
      }
      break;
    case EV_BACK:
      if (g_page == PAGE_DETAIL) appGo(PAGE_LIST);
      else if (g_page == PAGE_CLOUD) appGo(PAGE_RADAR);
      else if (g_page == PAGE_WIND) appGo(PAGE_CLOUD);
      else if (g_page == PAGE_SETTINGS) appGo(PAGE_WIND);
      break;
    case EV_RECENT:
      if (g_page == PAGE_LIST) g_recentMode = !g_recentMode;
      break;
    default: break;
  }
}

static inline int appPage() { return g_page; }
static inline int appSel()  { return g_sel; }

#endif /* RADAR01_APP_H */
