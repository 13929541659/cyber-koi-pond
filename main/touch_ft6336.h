// FT6336G 电容触摸（ES3C28P 板载）：点屏幕 = 撒鱼食
#pragma once
#include <stdbool.h>
#include "driver/i2c_master.h"

#ifdef __cplusplus
extern "C" {
#endif

void touch_init(void);
// 共享 I2C0 总线句柄（ES8311 也挂在这条总线上）
i2c_master_bus_handle_t touch_i2c_bus(void);
// 有手指在屏上返回 true（读坐标会顺带清 INT）
bool touch_touched(int *x, int *y);

#ifdef __cplusplus
}
#endif

