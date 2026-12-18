# 来源与致谢

本仓库是下列作品的衍生（derivative work）：

- **Glowtank / Digital-Aquarium** — © Sparkadium
  https://github.com/Sparkadium/Digital-Aquarium
  上游面向 Waveshare ESP32-C6-LCD-1.47（Arduino 框架），以 **GNU GPL-3.0** 发布。
  `main/tank.h`、`main/abyss.h`、`main/pokemon.h`、`main/crab.h`、`main/tank_layout.h` 等文件
  源自该项目并经过修改（改为 ESP-IDF、`esp_lcd`/`esp_lcd` 兼容层、横屏布局与新增场景）。

- 因上游为 GPL-3.0，本仓库整体同样以 **GPL-3.0** 发布（见 `LICENSE`）。
  若你需要闭源商用，请联系上游作者取得另行授权。

其他参考：

- Espressif `esp_lcd`、`esp_lcd_touch` 官方示例（SPI 面板初始化、DMA 推屏）。
- LCDWIKI ES3C28P 官方例程（引脚、FT6336G 触摸、ES8311 音频）。
- 锦鲤体形、斑纹、鳍形与泳姿参考了公开的俯拍锦鲤照片与插画，仅作美术参考，未随仓库分发任何第三方图片。

新增内容（© 本仓库作者，GPL-3.0）：

- `main/pond.h`、`main/pond_types.h`：俯视锦鲤池塘场景、锦鲤渲染、喂食与争抢行为。
- `main/gfx_compat.h`、`main/arduino_compat.h`、`main/board_config.h`、`main/touch_ft6336.*`：ES3C28P 板级适配。
- `tools/koi_art_preview.py`：锦鲤美术离线预览器。
