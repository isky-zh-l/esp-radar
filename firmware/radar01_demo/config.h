#ifndef RADAR01_CONFIG_H
#define RADAR01_CONFIG_H
/* ============================================================
   config.h —— 所有可调参数
   ============================================================ */

/* ---- 兜底坐标（IP 定位失败时使用；默认取城市中心，按需改成自己的位置）---- */
#define HOME_LAT   31.85f
#define HOME_LON   117.25f
#define USE_IP_LOCATION 1       /* 0: always use the configured station coordinates */

/* ---- 面板 ----
   1 = CO5300（QSPI 480×480，真机，代码未上电验证）
   0 = ILI9341（SPI 240×320，Wokwi 仿真） ---- */
#define LCD_PANEL_CO5300 1

/* ---- WiFi ----
   Wokwi 仿真自动用它的虚拟热点；真机用下面自己填的。 */
#if defined(WOKWI_SIM)
  #define WIFI_SSID  "Wokwi-GUEST"
  #define WIFI_PASS  ""
#else
  #define WIFI_SSID  "你的WiFi名"
  #define WIFI_PASS  "你的WiFi密码"
#endif

/* ---- 雷达量程与刷新 ---- */
#define RANGE_KM     46.3f      /* 25 NM; geography remains in km */
#define POLL_MS      15000      /* 抓取间隔 */

/* 云图断电保留：把 9 张瓦片（约 60 KB）写进 SPIFFS，重启后直接解码出来，
   不用重新下载。分区里没有 SPIFFS 时会自动跳过。 */
#define CLOUD_CACHE   1

#if defined(WOKWI_SIM)
  #define FRAME_MS   2000       /* 仿真器写 SPI 太慢，降到 0.5fps */
#else
  #define FRAME_MS   100        /* 真机 10 fps */
#endif

/* ---- 数据源 ----
   主：adsb.lol   免费、免 key、返回 ac[]
   备：adsb.fi    使用新版 v3 距离端点，兼容 v2 字段

   注：airplanes.live 现在对未报备的客户端直接 403，已弃用。
   （实测 100 nm 半径内通常能返回数十架） */
#define ADSB_1_HOST  "api.adsb.lol"
#define ADSB_1_PATH  "/v2/point/%s/%s/%d"

#define ADSB_2_HOST  "opendata.adsb.fi"
#define ADSB_2_PATH  "/api/v3/lat/%s/lon/%s/dist/%d"

/* 定位（HTTP，不加密，省 RAM/TLS） */
#define GEO_HOST  "ip-api.com"
#define GEO_PATH  "/json/?fields=status,city,lat,lon"

/* CST9220 on the XIAO I2C bus. Orientation depends on the display mounting. */
#ifndef RADAR_TOUCH
  #if defined(WOKWI_SIM)
    #define RADAR_TOUCH 0
  #else
    #define RADAR_TOUCH 1
  #endif
#endif
#define TOUCH_SDA 5
#define TOUCH_SCL 6
#define TOUCH_ADDRESS 0x5A       /* 参考板常见地址 */
#define TOUCH_ADDRESS_ALT 0x15   /* CST92xx 系列的另一个常见地址 */
#define TOUCH_SWAP_XY 0
#define TOUCH_INVERT_X 0
#define TOUCH_INVERT_Y 0

/* ---- 风场（open-meteo，8×8 点，见 docs/NEXT-风粒子 的 A 方案） ---- */
#define WIND_SPAN_KM   140.0f    /* 采样正方形边长 */
#define WIND_POLL_MS   600000UL  /* 10 分钟刷一次（源本身 15 分钟一变） */
#define WIND_STALE_MS  3600000UL /* 超过 1 小时按 NO DATA */

/* ---- 防烧屏 ----
   AMOLED 长时间显示同一画面会留下残影：每 5 分钟整屏平移 1 px，
   并把周期换成 5 个位置循环，避免长时间停在同一个偏移上。 */
#define BURN_IN_MS  300000
#define NIGHT_DIM   1        /* 1 = 夜间自动降亮度（需要 NTP 对时） */
#define TZ_OFFSET_H 8        /* 本地时区，北京时间 = +8 */
#define NIGHT_BRIGHT 90      /* 夜间亮度 0..255 */
#define DAY_BRIGHT   255

/* 调试：1 = 强制假数据 */
#if defined(WOKWI_SIM)
  #define USE_MOCK_DATA 1
#else
  #define USE_MOCK_DATA 0
#endif

#endif /* RADAR01_CONFIG_H */
