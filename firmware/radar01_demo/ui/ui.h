#ifndef RADAR01_UI_H
#define RADAR01_UI_H
/* ============================================================
   ui.h —— 数据 → 界面 的输入契约
   ------------------------------------------------------------
   渲染已经全量换成 LVGL。这里只剩"界面需要什么数据"，
   不再有 UiPage 之类的自绘接口。

   页面实现在 ui_lvgl/ 下：
     page_radar.h / page_list.h / page_detail.h
   ============================================================ */

#include "scene.h"
#include "cloud_data.h"
#include "wind_data.h"
#include "airspace.h"
#include "metar.h"

struct UiModel {
  const Scene *scene;
  const char  *city;
  const char  *clock;
  int          wifiBars;   /* 0..3 */
  bool         live;
  uint32_t     frameMs;
  float        stationLat, stationLon;
  bool         stationViaIp;
  FlightSource source;
  float        snapshotAge;  /* seconds since the last successful poll, -1 for saved/demo */
  const FlightLookup *lookup;
  bool         lookupPending;
  const CloudFrame *cloud;
  CloudState      cloudState;
  const WindField *wind;
  WindState        windState;
  const char *stationCode;   /* 选中的 IATA 站点；空 = IP 定位 */
  const CloudTimeline *cloudTimeline;
  bool cloudReplay, cloudReplayFailed;
  OwnPosition own;
  Approach approach;
  bool recentMode;
  const RecentFlight *recent;
  const RecentFlight *const *recentRows;
  uint32_t utcNow;
  const char *stationIcao;
  const char *destinationIcao;
  const Metar *metar;
  bool metarLoading;

  int          sel;        /* scene->order 里的选中下标 */
  const Blip  *focus;      /* 选中目标，可能为 nullptr */

  /* 焦点飞机的历史轨迹（最近 5 分钟） */
  const TrkPoint *hist;
  int             histCount;
};

#endif /* RADAR01_UI_H */
