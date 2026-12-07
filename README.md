# esp-radar

A live ADS-B radar for a 2.16″ round AMOLED, running on an ESP32-S3 with LVGL 9.
Six pages: radar scope, flight list, per-aircraft track, satellite cloud, wind field,
and settings — all fed by real network data, no API keys.

![Radar page](screenshots/lvgl_radar.png)

<p align="center"><sub>Rendered by the desktop preview, which compiles the same LVGL page code as the firmware.</sub></p>

**中文摘要** — 一块 2.16 英寸 480×480 圆形 AMOLED 上的航班雷达：ESP32-S3 + LVGL 9，
六个页面（雷达 / 航班列表 / 单机轨迹 / 卫星云图 / 风场 / 设置），数据来自 adsb.lol、
ADSBDB、JMA 与 Open-Meteo，全部免 API key。支持网页配网、中英切换、航空/公制单位。
`screenshots/` 里的图由桌面预览器渲染，跑的是固件同一份页面代码。

---

## Features

| Page | What it shows |
| --- | --- |
| **Radar** | Four range rings, sweep, targets coloured by altitude with velocity vectors, callsigns, 25 NM range |
| **Flight list** | Sorted by distance, amber selection, recent-aircraft history at the bottom |
| **Detail** | North-up track disc: 4 rings, 12 radials, ±12° five-minute prediction cone, altitude-coloured trail, scrollable telemetry, route and destination runways |
| **Cloud** | JMA Himawari B13 infrared, 3×3 tiles stitched to 768×768, airport and own-position markers, one-hour playback timeline |
| **Wind** | 8×8 sampled wind field with 16×16 barbs and 72 particles, colour scale, site wind vector, METAR panel with runway diagram |
| **Settings** | Wi-Fi scan and provisioning, station picker, data source, range, brightness, wind particles, night dim, language |

Also: 322 offline airports, 3,700+ runway records, English/简体中文, independent
aviation/metric units, burn-in protection for the OLED, NVS-persisted settings.

## Hardware

| Part | Detail |
| --- | --- |
| MCU | Seeed Studio XIAO ESP32S3 (8 MB flash, 8 MB OPI PSRAM) |
| Display | 2.16″ 480×480 round AMOLED, CO5300 driver, 31-pin FPC, QSPI |
| Touch | CST9220 over I2C, address `0x5A` or `0x15` (auto-detected), SDA `GPIO5`, SCL `GPIO6` |
| Firmware | Arduino ESP32 core **3.3.12**, FQBN `esp32:esp32:XIAO_ESP32S3:PSRAM=opi` |

Display: RGB565 with 40-line partial buffers, so only the changed band is pushed over QSPI.
Hold **BOOT (GPIO 0)** for 3 seconds at power-up to erase the saved Wi-Fi credentials and
return to the setup portal.

## Screenshots

<table>
  <tr>
    <td><img src="screenshots/lvgl_list.png" alt="Flight list" width="360"></td>
    <td><img src="screenshots/lvgl_detail2.png" alt="Aircraft track" width="360"></td>
  </tr>
  <tr>
    <td><img src="screenshots/lvgl_cloud.png" alt="Satellite cloud" width="360"></td>
    <td><img src="screenshots/lvgl_wind.png" alt="Wind field" width="360"></td>
  </tr>
  <tr>
    <td><img src="screenshots/lvgl_settings.png" alt="Settings" width="360"></td>
    <td><img src="screenshots/lvgl_airport.png" alt="Airport METAR" width="360"></td>
  </tr>
</table>

- [UI map — page flow](screenshots/ui-map-6page.png)
- [Page transitions (GIF)](screenshots/ui-transitions.gif)
- [Full self-contained preview](docs/ui-preview.html) — open it directly in a browser

## Data sources

| Data | Source | Refresh |
| --- | --- | --- |
| Aircraft positions and telemetry | [adsb.lol](https://adsb.lol) `v2/point`, fallback [adsb.fi](https://opendata.adsb.fi) `v3` | 15 s |
| Airline and route | [ADSBDB](https://www.adsbdb.com) callsign lookup | on detail open |
| Type and registration | [HexDB](https://hexdb.io) | on detail open |
| Location (fallback) | [ip-api.com](https://ip-api.com) | once at boot |
| Satellite cloud | [JMA Himawari](https://www.jma.go.jp/bosai/himawari/) B13, z5 | 10 min |
| Wind field | [Open-Meteo](https://open-meteo.com) 8×8 samples | 10 min |
| Airport weather | [Aviation Weather Center](https://aviationweather.gov/data/api/) METAR | on demand |
| Time | `pool.ntp.org` | once at boot |

Offline assets are generated and committed: airports from
[OurAirports](https://ourairports.com/data/) (public domain), coastlines from
[Natural Earth](https://www.naturalearthdata.com/) (public domain).

## Build

**Option A — plain arduino-cli (recommended if you are not on this machine):**

```bash
arduino-cli core install esp32:esp32@3.3.12
arduino-cli compile --fqbn esp32:esp32:XIAO_ESP32S3:PSRAM=opi firmware/radar01_demo
arduino-cli upload  --fqbn esp32:esp32:XIAO_ESP32S3:PSRAM=opi -p COM7 firmware/radar01_demo
```

LVGL 9.2.2 is vendored under `firmware/radar01_demo/src/lvgl`, so there is nothing
else to install. The board sketch is `firmware/board_selftest` for a screen-less
smoke test.

**Option B — the wrapper scripts in `tools/` (Windows):**

They expect a local toolchain dropped under `tools/` — `arduino-cli/`, `arduino15/`,
`mingw/` and `python/` — which is **not** committed (it is ~3.6 GB). With that in place:

```powershell
.\tools\check.bat                      # list packages and boards
.\tools\build.bat                      # compile the radar firmware
.\tools\upload.bat -Port COM7          # compile and flash
.\tools\monitor.bat -Port COM7         # 115200 baud serial
.\tools\build.bat -Target selftest     # compile the board self-test
```

The scripts map a temporary ASCII drive letter over the project so GCC never sees a
non-ASCII path; they unmap it when they exit. Settings live in `tools/config.psd1`.

## Configure

Everything is in [`firmware/radar01_demo/config.h`](firmware/radar01_demo/config.h):

| Key | Meaning |
| --- | --- |
| `LCD_PANEL_CO5300` | `1` = real QSPI panel, `0` = ILI9341 SPI (simulator) |
| `HOME_LAT` / `HOME_LON` | fallback position when IP geolocation fails |
| `RANGE_KM`, `POLL_MS` | radar range and ADS-B polling interval |
| `TOUCH_*` | I2C pins, address and axis mapping |

You do not need to put Wi-Fi credentials in the source. On first boot the board raises
an open access point **`radar01-setup`**; connect to it and open `http://192.168.4.1/`
to hand over your network. Up to four networks are remembered in NVS.

## Desktop preview

The previewer compiles the firmware's LVGL pages against a Win32/SDL-less framebuffer
and writes PNGs — no board needed:

```powershell
.\tools\preview.bat                     # 480x480 -> screenshots/preview/
.\tools\preview.bat -Size 240           # 240x320 (legacy small-panel layout)
python tools\build-ui-preview.py        # rebuild docs/ui-preview.html
```

It needs `tools/mingw` (GCC) and `tools/python` (with Pillow). Data comes from the
recorded samples in `tools/lvgl-preview/fixtures/`, so screenshots are reproducible
offline.

## Repository layout

```text
firmware/
  radar01_demo/        main sketch: pages, workers, drivers, vendored LVGL
  board_selftest/      screen-less hardware smoke test
tools/
  *.bat, radar.ps1     build / flash / monitor / preview entry points
  lvgl-preview/        PC renderer for the same UI code
  gen-*.py             asset generators (fonts, coastline, airports, runways)
docs/ui-preview.html   self-contained page gallery
screenshots/           renders used by this README
```

## Regenerating assets

The generated headers (`stations.h`, `runway_catalog.h`, `cloud_coast.h`,
`radar_zh_*.c`) are committed so a clone builds as-is. To rebuild them you need the
upstream datasets and, for the fonts, Node plus `lv_font_conv`:

```powershell
python tools\gen-stations.py <airports.csv>
python tools\gen-runways.py <runways.csv> <airports.csv>
python tools\gen-map-data.py <geojson-dir> firmware\radar01_demo\ui_lvgl\cloud_coast.h
.\tools\gen-fonts.bat
```

## Status and limitations

- The page code is verified by the desktop previewer and the firmware builds clean.
- Networking, ADS-B refresh, JMA cloud decoding and the 64-point wind fetch have run on
  real hardware. The **CO5300 QSPI panel and CST9220 touch path have not yet been
  validated on a physical panel** — treat the display driver as experimental.
- Screenshots are previewer output, not photographs of the screen.
- Wi-Fi captive portals (802.1X, web-login networks) are not supported; use a normal
  WPA2 network or a phone hotspot.
- Data providers have their own terms of use; this project only reads their public
  endpoints at a low rate.

## Privacy

No credentials or personal data are committed. `HOME_LAT` / `HOME_LON` ship with a
city-level default — set them to your own area, or leave geolocation to `ip-api.com`.
Remembered Wi-Fi passwords live in the board's NVS, not in this repository.

## Licence

MIT — see [LICENSE](LICENSE).

Bundled third-party work: LVGL 9.2.2 (MIT, `firmware/radar01_demo/src/lvgl/LICENCE.txt`),
Noto Sans SC subsets (SIL OFL 1.1,
`firmware/radar01_demo/src/NotoSansSC-OFL.txt`), OurAirports and Natural Earth data
(public domain). Aircraft, weather and imagery remain subject to their providers' terms.
