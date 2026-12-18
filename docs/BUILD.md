# 构建与烧录

## 环境

| 项 | 值 |
| --- | --- |
| ESP-IDF | 6.1（`IDF_PATH` 指向你的 idf 目录） |
| 目标芯片 | esp32s3（240 MHz） |
| Flash | 16 MB，DIO，80 MHz |
| PSRAM | 8 MB Octal，80 MHz，`SPIRAM_USE_MALLOC` |
| 串口 | 115200（日志）/ 460800（烧录） |

`sdkconfig.defaults` 已经把这套参数写好了。第一次构建时 IDF 会据此生成 `sdkconfig`；`sdkconfig` 属于本机产物，不要提交。

```bash
idf.py set-target esp32s3
idf.py build
idf.py -p COM4 flash monitor
```

Windows 下一次点完的批处理写法（本仓库开发时用的就是这个）：

```bat
@echo off
call C:\Espressif\frameworks\esp-idf\export.bat
cd /d <repo>\idf_glowtank
idf.py build
```

## 合成单文件镜像

```bash
esptool --chip esp32s3 merge-bin -o glowtank.bin \
  --flash-mode dio --flash-freq 80m --flash-size 16MB \
  0x0 build/bootloader/bootloader.bin \
  0x8000 build/partition_table/partition-table.bin \
  0x10000 build/glowtank.bin

esptool --chip esp32s3 -p COM4 -b 460800 write-flash 0x0 glowtank.bin
```

`partitions.csv`：nvs 0x9000(24K) / phy_init 0xf000(4K) / factory 0x10000(6MB)。16MB 的 Flash 只用到 6MB，剩余空间留给以后放图片或音频资源。

## 常见坑（都是真踩过的）

1. **帧缓冲必须放 PSRAM**。320×240×2 字节 = 150 KB，片内 DRAM 只有 512 KB，还要装各种静态表。`main.cpp` 里用 `GT_FB_ALLOC`（`heap_caps_aligned_alloc(..., MALLOC_CAP_SPIRAM)`）分配，且按 64 字节对齐。
2. **DMA 直接读 PSRAM 前必须 `esp_cache_msync`**。双缓冲推屏时副核把 buffer 交给 SPI DMA，若不做 `DIR_C2M | INVALIDATE`，DMA 会读到 cache 里的新旧混合数据，表现为"整屏横向亮条闪烁"。
3. **SPI 时钟不要随手拉到 60/80 MHz**。这块板走线在 60 MHz 会静默回落（画面花/黑），80 MHz 出现横条。代码里写 60 MHz 定义、实际稳定跑 40 MHz；要改先确认你的板子。
4. **面板字节序**。ILI9341V 要 big-endian RGB565，推屏前用 `swapBuf()` 两像素一换；MADCTL 统一 `+0x08` 修 BGR，否则红蓝互换。
5. **屏幕 RST 与 ESP32 EN 共用**，只能软复位；`LCD_RST = -1`。
6. **触摸坐标要换轴**。FT6336 报的是面板原生 240×320 坐标，横屏（MADCTL=0x60，MV|MX）下要 `touchX = ry`、`touchY = (LCD_W - 1) - rx`。
7. **不要让编译器放弃内联**。`blendPx` 和 `hh` 一旦不再内联，锦鲤阶段从 18 ms 变 28 ms，帧率掉一档。它们带 `always_inline`，改动附近代码后请对照 `ms: glow` 指标。

## 看运行指标

串口每 2 秒打印一次：

```
fps 17.1 | ms: sim 0.3  base 9.0  mid 0.0  glow 48.7  blm 0.0  front 0.0  post 0.0  in 2.0
KOI POND | landscape 320x240 | 3 creatures | worst 60.1 ms | >33.3ms 35/35 | heap 8058531
PONDPROF caus 12244 koi 30604 pads 6406 rip 1717 tot 50971 (us/frame)
```

- `sim` = 物理/AI，`base` = 底图，`glow` = 半透明混合（大头），`in` = 触摸与按键；
- `PONDPROF` 里 `koi` 是锦鲤绘制、`pads` 是荷叶、`rip` 是涟漪。

## 想改画什么

`main.cpp` 顶部的宏决定整机形态：

```c
#define GT_BLOOM 0        // 泛光（此移植关闭：PSRAM 带宽不够）
#define GT_TRAILS 0       // 拖影
#define FRAME_MIN_MS 0    // 帧率上限（0 = 不限制）
#define TANK_LIGHT 3      // 0 白天 / 1 黄昏 / 2 夜光 / 3 昼夜循环
#define GT_LANDSCAPE 1    // 横屏 320x240
#define GLOW_XZ 0         // 0 纯鱼缸；1 融合语音助手（需额外组件）
```
