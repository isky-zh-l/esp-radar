"""生成一个自包含的 UI 预览页（图片全部内嵌 base64，可直接双击打开）。

    python tools/build-ui-preview.py  →  docs/ui-preview.html
"""
import base64
import io
import os
import pathlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
IMG = ROOT / "screenshots"
OUT = ROOT / "docs" / "ui-preview.html"

SHOTS = [
    ("lvgl_radar.png", "1 · 雷达", "PAGE_RADAR",
     "五级距离环、方向机标、选中角框、独立扫描动画与来源/年龄状态栏",
     "ADS-B · 15 s 轮询 · 预览为演示目标"),
    ("lvgl_list.png", "2 · 航班列表", "PAGE_LIST",
     "按距离排序，底部 RECENT 可以切到最近飞过的航班",
     "同一份场景数据"),
    ("lvgl_detail2.png", "3 · 单机轨迹", "PAGE_DETAIL",
     "北向上航迹盘：4 道环 + 12 根辐射线、±12° 5 分钟预测锥、尾迹按新旧渐变",
     "track.h 5 分钟窗口 · ADSBDB / HexDB"),
    ("lvgl_detail_info.png", "3 · 下滑资料", "PAGE_DETAIL / MORE",
     "先显示航班号、航司、航线和目的地跑道，继续下滑可看机型、遥测、航电与接收质量",
     "同上"),
    ("lvgl_destination.png", "3 · 目的地跑道", "DESTINATION RUNWAYS",
     "在航线卡下方显示此航班目的地的跑道图、跑道方向、尺寸和目的地 METAR 风分量",
     "演示航线 · 北京大兴 METAR 观测样本"),
    ("lvgl_recent.png", "3 · 最后看到的航迹", "PAGE_DETAIL / RECORDED",
     "灰蓝尾迹、空心末点和最后看到的时间", "仅显示已记录的位置"),
    ("lvgl_cloud.png", "4 · 卫星云图", "PAGE_CLOUD",
     "JMA 向日葵红外瓦片、机场和个人位置、最近一小时回放",
     "JMA · 红外观测"),
    ("lvgl_wind.png", "5 · 风场", "PAGE_WIND",
     "16×16 风羽、本站风矢和所选机场的 METAR 实况",
     "Open-Meteo · Aviation Weather Center"),
    ("lvgl_airport.png", "5 · 机场实况", "AIRPORT BRIEF",
     "点 METAR 打开。真北朝上的跑道布局、标高、尺寸和按跑道方向计算的顶风、顺风与侧风",
     "OurAirports · Aviation Weather Center"),
    ("lvgl_airport_metar_zh.png", "5 · 机场实况下滑", "METAR / 中文",
     "保留原始 METAR，单列 UTC 观测时间、风、阵风、能见度与云底高",
     "长沙黄花机场观测样本"),
    ("lvgl_settings.png", "6 · 设置", "PAGE_SETTINGS",
     "语言、WiFi 配网、机场与个人位置分别设置、数据源和亮度",
     "改动即时生效并写 NVS"),
    ("lvgl_settings_zh.png", "6 · 简体中文", "LANGUAGE",
     "主要页面和状态显示中文，航空代码、报文和通用缩写保留原样",
     "改动即时生效并写 NVS"),
    ("lvgl_settings_metric.png", "6 · 公制与自定义单位", "UNITS",
     "整套切换航空/公制，或分别切换距离、飞机速度、高度与风速；保留实际量程", "单位设置保存到 NVS"),
    ("lvgl_detail_metric.png", "3 · 公制航迹详情", "METRIC",
     "同一份原始数据换算为公里、公里每小时与米；真航迹仍标注 T", "切换单位不改变原始数据"),
    ("lvgl_wind_metric.png", "5 · 公制模型风场", "METRIC WIND",
     "风速使用 m/s，距离使用 km；模型有效时间与 METAR 观测时间分别展示", "原始 METAR 保留原报文单位"),
]

NOTES = [
    ("这是 PC 预览器的渲染，不是真机照片",
     "页面代码与固件完全相同（同一个 ui_lvgl/），但屏幕还没到货，"
     "所以没有 AMOLED 的实拍；预热色、视角、亮度都以真屏为准。"),
    ("数据：云图、地图、风场是真实样本；飞机是预览器的演示数据",
     "云图是真实 JMA 红外帧（右上角是观测时刻），地图是 Natural Earth 1:50m，风场是抓取到本地的真实 64 点样本。"
     "飞机是 PC 预览器生成的演示目标（界面写着 DEMO）；真机上换成实时 ADS-B。"),
    ("六个页面，左右滑动切换",
     "2 列表 ← 1 雷达 → 4 云图 → 5 风场 → 6 设置；点飞机或航班行进 3 详情。"),
]


def b64(path: pathlib.Path) -> str:
    return base64.b64encode(path.read_bytes()).decode("ascii")


cards = []
for name, title, kicker, body, foot in SHOTS:
    p = IMG / name
    if not p.exists():
        raise SystemExit("missing " + str(p))
    cards.append(f"""
    <figure class="card">
      <img src="data:image/png;base64,{b64(p)}" alt="{title}" data-title="{title} · {body}">
      <figcaption>
        <div class="row"><b>{title}</b><span class="tag">{kicker}</span></div>
        <p>{body}</p>
        <p class="foot">{foot}</p>
      </figcaption>
    </figure>""")

ui_map = IMG / "ui-map-6page.png"
map_block = ""
if ui_map.exists():
    map_block = f"""
  <section class="wide">
    <h2>界面规划</h2>
    <img src="data:image/png;base64,{b64(ui_map)}" alt="界面规划" data-title="六页与跳转">
  </section>"""

notes = "\n".join(
    f"<li><b>{t}</b><span>{b}</span></li>" for t, b in NOTES)
motion_file = IMG / "preview" / "ui-transitions.gif"
motion_block = (f'<section><h2>切页动画</h2><p class="sub">240 ms 缓动；底部圆点短暂出现后自动隐藏。动图为桌面预览渲染。</p>'
                f'<img style="width:min(100%,480px);border-radius:14px" src="data:image/gif;base64,{b64(motion_file)}" alt="切页动画"></section>') if motion_file.exists() else ""

html = f"""<!DOCTYPE html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>radar-01 · 界面预览</title>
<style>
  :root{{
    --bg:#05080a; --panel:#0a1210; --line:#14251f;
    --green:#39d98a; --cyan:#7ee7ec; --amber:#ffb000; --text:#e8fff2; --muted:#6d8479;
  }}
  *{{box-sizing:border-box}}
  body{{margin:0;background:radial-gradient(120% 70% at 50% 0%,#0d151a 0%,#05080a 60%);
       color:var(--text);font:15px/1.6 "Microsoft YaHei","Segoe UI",system-ui,sans-serif;padding:40px 24px 80px}}
  .wrap{{max-width:1240px;margin:0 auto}}
  header{{margin-bottom:28px}}
  .kicker{{color:#5f7f72;letter-spacing:.22em;font-size:12px}}
  h1{{margin:8px 0 6px;font-size:30px;font-weight:700}}
  .sub{{color:var(--muted);font-size:14px}}
  .badges{{display:flex;gap:10px;flex-wrap:wrap;margin-top:14px}}
  .badge{{font-size:12px;color:#8fb3a6;border:1px solid var(--line);border-radius:999px;padding:4px 10px;background:#08100d}}
  .badge b{{color:var(--green);font-weight:600}}
  .grid{{display:grid;grid-template-columns:repeat(auto-fill,minmax(340px,1fr));gap:22px;margin-top:26px}}
  .card{{margin:0;background:var(--panel);border:1px solid var(--line);border-radius:16px;overflow:hidden;
         display:flex;flex-direction:column}}
  .card img{{width:100%;display:block;background:#000;cursor:zoom-in;image-rendering:auto}}
  figcaption{{padding:14px 16px 16px}}
  .row{{display:flex;align-items:baseline;justify-content:space-between;gap:10px}}
  .row b{{font-size:16px}}
  .tag{{font-size:11px;color:#1f5f75;background:#071a20;border:1px solid #123844;border-radius:5px;padding:1px 6px;white-space:nowrap}}
  figcaption p{{margin:6px 0 0;color:#9fb3aa;font-size:13px}}
  figcaption p.foot{{color:#5f7f72;font-size:12px}}
  h2{{font-size:20px;margin:44px 0 14px}}
  .wide img{{width:100%;border-radius:14px;border:1px solid var(--line);cursor:zoom-in}}
  ul.notes{{list-style:none;padding:0;margin:14px 0 0;display:grid;gap:10px}}
  ul.notes li{{background:#08100d;border:1px solid var(--line);border-radius:12px;padding:12px 14px}}
  ul.notes b{{display:block;color:var(--amber);font-size:13px;margin-bottom:2px}}
  ul.notes span{{color:#9fb3aa;font-size:13px}}
  dialog{{border:0;padding:0;background:transparent;max-width:96vw;max-height:96vh}}
  dialog img{{max-width:96vw;max-height:92vh;display:block;border-radius:12px;box-shadow:0 30px 90px #000}}
  dialog::backdrop{{background:rgba(2,6,8,.86)}}
  footer{{margin-top:52px;color:#4f6b5f;font-size:12px}}
</style>
</head>
<body>
<div class="wrap">
  <header>
    <div class="kicker">RADAR-01 · UI PREVIEW</div>
    <h1>六页界面预览</h1>
    <div class="sub">2.16″ 480×480 AMOLED ｜ 离屏渲染，点击图片放大</div>
    <div class="badges">
      <span class="badge">渲染 <b>480×480</b></span>
      <span class="badge">页面代码 <b>与固件同一份</b></span>
      <span class="badge">云图 <b>真实 JMA 帧</b></span>
      <span class="badge">飞机 <b>演示数据</b></span>
      <span class="badge">风场 <b>模型数据样本</b></span>
      <span class="badge">版本 <b>v1.1 · 480×480</b></span>
    </div>
  </header>

  {motion_block}
  <div class="grid">{''.join(cards)}
  </div>
{map_block}
  <section>
    <h2>看的时候注意</h2>
    <ul class="notes">{notes}</ul>
  </section>

  <footer>生成自 tools/build-ui-preview.py · 图片内嵌，可直接双击打开</footer>
</div>

<dialog id="view"><img id="zoom" alt=""></dialog>
<script>
  const dlg = document.getElementById('view'), zoom = document.getElementById('zoom');
  document.querySelectorAll('img[data-title]').forEach(img => {{
    img.addEventListener('click', () => {{
      zoom.src = img.src; dlg.showModal();
    }});
  }});
  dlg.addEventListener('click', () => dlg.close());
  addEventListener('keydown', e => {{ if (e.key === 'Escape') dlg.close(); }});
</script>
</body>
</html>
"""

io.open(OUT, "w", encoding="utf-8", newline="\n").write(html)
print("wrote", OUT, round(len(html) / 1024), "KB")
