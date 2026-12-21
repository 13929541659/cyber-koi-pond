# 赛博鱼缸 · Cyber Koi Pond

[![License: GPL-3.0](https://img.shields.io/badge/license-GPL--3.0-blue.svg)](LICENSE)
[![ESP-IDF](https://img.shields.io/badge/ESP--IDF-6.1-red.svg)](https://docs.espressif.com/projects/esp-idf/)
[![MCU](https://img.shields.io/badge/MCU-ESP32--S3-orange.svg)](https://www.espressif.com/en/products/socs/esp32-s3)
[![Release](https://img.shields.io/github/v/release/13929541659/cyber-koi-pond?color=brightgreen)](https://github.com/13929541659/cyber-koi-pond/releases)
[![Stars](https://img.shields.io/github/stars/13929541659/cyber-koi-pond?style=social)](https://github.com/13929541659/cyber-koi-pond/stargazers)

**中文** | [English](README_EN.md)

### 一块 2.8 寸触摸屏，一池宋人的鱼

青蓝水面，荷叶荷花，三条锦鲤绕着缸底游。手指一点撒下鱼食——鱼从不同方向挤过来，靠近时张嘴、把鱼食吸进去、吞下后原地悬停一会儿；抢输了的那条甩头躲开。

`ESP32-S3` · `2.8″ 240×320 触摸屏` · `ESP-IDF 6.1` · `GPL-3.0` · 不联网、不上云、不收集任何数据

![俯视锦鲤池塘 · 动态预览](images/preview.gif)

<sub>动态预览（480×360）：`tools/pond_scene_render.py` 把 `main/pond.h` 的绘制代码 1:1 移植成 Python 后逐帧重跑，锦鲤摆尾、口部开合、焦散漂移、涟漪与荷叶抖动全部走固件同一套算法，非屏摄、非视频循环。</sub>

**不想读文档？** 直接下固件烧进去看：[最新 Release](https://github.com/13929541659/cyber-koi-pond/releases) 里的 `koi-pond_v20.bin` 是合成好的单镜像，`0x0` 一次烧完。

```bash
esptool --chip esp32s3 -p COM4 -b 460800 write-flash 0x0 koi-pond_v20.bin
```

---

## 这是什么

本项目是 [Sparkadium/Digital-Aquarium](https://github.com/Sparkadium/Digital-Aquarium)（Glowtank，Waveshare ESP32-C6-LCD-1.47 / Arduino）的 **ESP-IDF 移植 + 新场景**。上游那套程序化水族箱渲染管线（鱼群 AI、光照、焦散、水草、深海生物、宝可梦）被完整保留，本移植在其之上做了三件事：

1. **新增俯视锦鲤池塘场景（KOI POND），设为默认场景**——完全手写的矢量锦鲤、荷叶荷花、涟漪与喂食行为，没有一张贴图；
2. **把整机搬到 ES3C28P**：自建 `esp_lcd` 兼容层、FT6336G 触摸驱动、横屏布局、双缓冲 + 副核 SPI DMA 推屏；
3. **触摸交互**：点按撒食、长按沉底藻片、超长按换场景、双击调背光。

## 实机

![桌面上的一缸鱼](images/in-use.jpg)

<sub>桌面实拍：亚克力夹层外壳 + 铜柱，插上 Type-C 就是一缸鱼。不换水、不喂食、不会死。屏内是实时演算画面。</sub>

<p align="center">
<img src="images/board.png" width="48%" alt="ES3C28P 实机">
<img src="images/board-screen.png" width="48%" alt="屏面 1:1">
</p>

<sub>左：LCDWIKI ES3C28P（ESP32-S3 / 2.8" 240×320 IPS ILI9341V + FT6336G 触摸），横屏、双缓冲 + 副核 SPI DMA，约 18 fps，屏摄已做梯形校正与去摩尔纹。右：屏面 1:1 裁切（原生 320×240 放大 4×），可对照真实像素布局。</sub>

## 材料清单

整套东西没有稀缺件，全是验证过的常见货（价格为 2026 年 12 月国内电商常见区间，仅作参考）：

| 件 | 说明 | 参考价 |
| --- | --- | --- |
| LCDWIKI ES3C28P | ESP32-S3 + 2.8" 240×320 IPS + 电容触摸 + 喇叭 + TF 卡槽，板载 Type-C | ¥70–90 |
| 亚克力夹层外壳 | 3 mm 板激光切割，或直接用随板附的亚克力壳 | ¥15–30 |
| M3 铜柱 + 螺丝 | 4 套，把两层板撑开做夹心 | ¥5 |
| Type-C 线 | 供电与烧录同一根 | ¥5 |

合计约 **¥100–130**，不需要额外焊接。想省事可以直接用板子自带的亚克力壳，只是没有"缸"的层次感。

## 快速开始

```bash
# ESP-IDF 6.1，目标 esp32s3
idf.py set-target esp32s3
idf.py build
idf.py -p COM4 flash monitor
```

`SDKCONFIG_DEFAULTS` 已写在 `sdkconfig.defaults` 里（16MB Flash、8MB Octal PSRAM 80MHz、CPU 240MHz、主任务栈 8KB、性能优化）。首次构建会自动生成 `sdkconfig`，**不要把它提交进仓库**。

烧录（可选：合成单个镜像，方便分发）

```bash
esptool --chip esp32s3 merge-bin -o glowtank.bin \
  --flash-mode dio --flash-freq 80m --flash-size 16MB \
  0x0 build/bootloader/bootloader.bin \
  0x8000 build/partition_table/partition-table.bin \
  0x10000 build/glowtank.bin
esptool --chip esp32s3 -p COM4 -b 460800 write-flash 0x0 glowtank.bin
```

更细的构建说明、踩坑记录见 [docs/BUILD.md](docs/BUILD.md)，硬件与引脚见 [docs/HARDWARE.md](docs/HARDWARE.md)。

## 操作

| 操作 | 行为 |
| --- | --- |
| 点一下屏幕 | 在手指附近撒 5 颗鱼食，锦鲤上浮抢食 |
| 按住 0.55 s | 丢一片沉底藻片 |
| 按住 2 s 后松开 | 切换下一个场景 |
| 连续点两下 | 背光两档切换（255 / 45） |
| BOOT 键 | 与触摸等价（点按也走"双击"判定） |

触摸采用"单击延迟 380 ms"策略：只有 380 ms 内没有第二下，才真正撒食。这样双击调亮度不会误撒一把鱼食。

## 场景

| # | 主题 | 内容 |
| --- | --- | --- |
| 0 | **KOI POND**（默认） | 俯视陶缸：红白 / 山吹黄金 / 昭和三色锦鲤，荷叶荷花，水面焦散、涟漪、吃食争抢 |
| 1 | REALISTIC | 上游写实水族箱：霓虹灯鱼群、鼠鱼、水草、气泡 |
| 2 | FANTASY | 幻想生物：棱镜鱼、缎带鳗、玫瑰水母 |
| 3 | COMB JELLIES | 深海栉水母，八列梳板跑彩虹光 |
| 4 | ABYSS | 深海：灯笼鱼、斧头鱼、宽咽鱼、鮟鱇，450 点浮游生物 |
| 5 | POKEMON | 投影几何画的宝可梦 |

场景编号即 `TankTheme` 枚举顺序，`KOI POND = 0`，开机默认进入，选择结果存 NVS（键 `theme2`）。

## 性能

320×240、双帧缓冲、SPI 实际跑 40 MHz：

```
fps 17.1 | ms: sim 0.3  base 9.0  mid 0.0  glow 48.7  blm 0.0  front 0.0  post 0.0  in 2.0
KOI POND | landscape 320x240 | 3 creatures | worst 60.1 ms | heap 8058531
PONDPROF caus 12244 koi 30604 pads 6406 rip 1717 tot 50971 (us/frame)
```

- 2 条鱼约 18.7 fps，3 条约 16.5 fps；
- 开销几乎全在 `glow`（锦鲤与荷叶的半透明混合），焦散与烘焙底图走查表与缓存；
- `PONDPROF` 每 60 帧打印一次分阶段耗时，改池塘代码时先看它。

## 锦鲤是怎么画出来的

这一段是这个仓库里唯一"踩过血"的部分，改之前值得读一遍（更细的参数与调参方法见 [docs/KOI_ART.md](docs/KOI_ART.md)）。

![锦鲤 · 单帧细看](images/preview.png)

<sub>同算法单帧渲染 640×480（2× 超采样），用来看清斑纹走向、荷叶缺刻与叶脉。</sub>

- **体宽表必须用 Q8 缩放存储**。`koiProfile()` 在鳃盖后峰值 1.02，早期直接存 `uint8_t(系数 × 255)`，`1.02 × 255 = 260` 溢出回绕成 `4`，于是每条鱼每一帧在鳃后都出现一条 2 像素宽的水色空带——看起来就是"鱼头和鱼身断开"。现在表按 200 缩放存储（`pf * 200`，峰值 204 仍在字节内），读取端 `hw = Wd * (...) / 200`。
- **尾扇跟身体走同一个节奏**。尾叶的摆角基线不能只取尾柄末两点（那样一拍就整片掰过去），要用 `0.55 * atan((bend[24]-bend[16]) / (L*0.333))` 这样的长基线；两叶摆幅与相位都比尾柄延后一点，才有"悠扬"的拖尾感。
- **尾鳍不写死白色**。取尾柄处的斑纹概率 `koiPatch[kind][31][8]` 得到尾根色，软膜向暖白混 72%、鳍条向暖白混 16%，沿尾长 `rq = 0.22 + 0.78u` 渐白，尖端再降透明度——末端才"泛白且略透明"。
- **性能红线**：`tank.h` 里的 `blendPx` 与 `hh` 必须保持 `static inline __attribute__((always_inline))`。代码体积一变，编译器就可能不再内联，锦鲤阶段会从 18 ms 跳到 28 ms。
- **共享内存**：四个场景共用一块 `union CreatureStorage`，`PondState` 必须不超过 `CommunityState`，有 `static_assert` 兜着；加字段前先确认余量。

### 吃食与争抢状态机

```
每颗鱼食 → 最近的鱼 = owner
owner：直奔 → d<13 减速 → d<12 张嘴 → d<6 吸食 110ms → 吞下
                                    ↓
              硬涟漪 2.0 + 张嘴定格 + 悬停 240~600ms + 前窜 burst
非 owner：从侧翼（±10px 切向偏移）绕进去，鱼与鱼之间 14px 横向避让
落败者：以 ±1.0 的 veer 甩头躲开，0.64s 内平滑衰减
```

## 常见问题

**能跑 60 fps 吗？** 现在 16–19 fps，瓶颈是屏幕 SPI + PSRAM 带宽（不是 CPU）：每帧要往屏上推 320×240×2 B。想更快只能降分辨率（160×120 约 4 倍余量）、改局部刷新，或者换 QSPI/RGB 接口的屏。

**能换圆屏吗？** 能，但需要改布局。锦鲤场景是俯视构图，圆屏把四个角裁掉正好——视觉上反而更"缸"。圆屏板常见的坑是 QSPI 或 RGB 接口，`gfx_compat.h` 那一层要按新屏重写；240×240 的圆屏最省事。

**为什么不用 LVGL / TFT_eSPI？** 上游的渲染管线是逐像素自己算的（焦散、半透明混合、鱼体渐层），走的是"直接写帧缓冲"的路子，中间插一层 GUI 框架只会更慢。这里只需要 `esp_lcd` 的 `draw_bitmap`。

**能加 WiFi 喂鱼 / 手机遥控吗？** 源码里留了 `net_link.h` / `ws_link.h` / `voice_ui.h`（`GLOW_XZ 1` 分支），默认关闭。开启要自己放 `esp_codec_dev`、`esp_audio_codec` 两个组件并加回 `main/CMakeLists.txt` 的 `REQUIRES`。

**它真的不用喂吗？** 真的。鱼食是画的。

## 路线图

- [x] ESP-IDF 6.1 移植 + 触摸交互
- [x] 俯视锦鲤池塘场景（矢量锦鲤 / 荷叶 / 焦散 / 吃食争抢）
- [x] 离线渲染器 + 动图预览（与固件同源）
- [ ] 圆屏版本（240×240 / 412×412 圆屏，配套 3D 打印缸体）
- [ ] 外壳 STL 与打印说明
- [ ] 更省带宽的局部刷新

## 目录结构

```
cyber-koi-pond/
├── CMakeLists.txt
├── partitions.csv
├── sdkconfig.defaults
├── main/
│   ├── main.cpp            # setup/loop、触摸与按键手势、双缓冲推屏
│   ├── tank.h              # 上游渲染管线 + 场景派发 + 性能关键内联
│   ├── pond.h              # ★ 俯视锦鲤池塘全部实现
│   ├── pond_types.h        # 池塘状态（鱼/鱼食/涟漪/荷叶）
│   ├── abyss.h, abyss_kernels.h, pokemon.h, pokemon_types.h, crab.h
│   ├── tank_layout.h       # 横竖屏布局常量
│   ├── gfx_compat.h        # Arduino_GFX → esp_lcd 兼容层
│   ├── arduino_compat.h    # millis/delay/pinMode/Preferences 等薄封装
│   ├── board_config.h      # ES3C28P 引脚
│   ├── touch_ft6336.cpp/.h # FT6336G 触摸
│   └── cn_font.h           # 中文字库（语音版使用，默认编译不启用）
├── docs/{BUILD,HARDWARE,KOI_ART}.md
├── images/
└── tools/
    ├── pond_scene_render.py   # 池塘场景离线渲染器（1:1 移植 pond.h 的绘制代码）
    ├── pond_anim.py           # 由上面的渲染器逐帧出图，再合成 preview.gif
    └── koi_art_preview.py     # 锦鲤美术离线预览器（与固件同参数）
```

## 已知限制

- 帧率 16–19 fps，不是 60 fps：屏幕 SPI + PSRAM 带宽是瓶颈，而非 CPU。想更快只能降分辨率或改为局部刷新。
- 池塘场景为横屏专用（`GT_LANDSCAPE 1`）。上游的竖屏/旋转逻辑在这个移植里没有验证过，已移除。
- 语音/联网分支（`GLOW_XZ 1`，包含 `audio_link.h`、`net_link.h`、`ws_link.h`、`voice_ui.h`）保留在源码里但默认关闭；开启需要自行放入 `esp_codec_dev`、`esp_audio_codec` 两个组件并把它们加回 `main/CMakeLists.txt` 的 `REQUIRES`。

## 致谢与协议

- 上游：[Sparkadium/Digital-Aquarium](https://github.com/Sparkadium/Digital-Aquarium)（Glowtank，GPL-3.0）。本仓库是其衍生作品，同样以 **GPL-3.0** 发布，详见 [LICENSE](LICENSE)。
- 开发过程中用于比对的实景与参考图均为公开素材，仅作美术参考，未随仓库分发。
- 屏幕/触摸/音频初始化参考了 LCDWIKI 官方例程与 Espressif `esp_lcd` 示例。

<br>

<sub>如果这缸鱼让你多看了两眼，点个 ⭐ 就行。有问题、想换屏、要外壳尺寸，直接开 [Issue](https://github.com/13929541659/cyber-koi-pond/issues) —— 更新记录见 [CHANGELOG.md](CHANGELOG.md)。</sub>
