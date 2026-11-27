# 分接口硬件局部刷新实现计划

> **面向 AI 代理的工作者：** 必需子技能：使用 superpowers:subagent-driven-development（推荐）或 superpowers:executing-plans 逐任务实现此计划。步骤使用复选框（`- [ ]`）语法来跟踪进度。

**目标：** 每个数据接口完成后立即通过 ST7305 地址窗口更新对应屏幕区域，本地周期数据也不再触发整屏上传。

**架构：** 用纯 C++ 映射函数把 400×300 横屏矩形转换为 ST7305 的 CASET/RASET 窗口和 framebuffer 裁剪参数，驱动只负责 SPI 写入。网络层通过函数指针通知主程序，主程序统一重绘 canvas 后仅上传 dirty 区域，保持网络层与显示驱动解耦。

**技术栈：** C++11、ESP-IDF 5.5、ST7305 SPI、主机 g++ 测试、Python 测试 runner。

---

## 文件结构

- 创建 `components/port_bsp/display_region.h`：无 ESP 依赖的矩形验证、对齐和地址映射。
- 创建 `tests/host_display_region_test.cpp`：整屏、四角、奇数坐标、越界和空矩形测试。
- 修改 `tests/run_host_tests.py`：编译并运行映射测试。
- 修改 `components/port_bsp/display_bsp.h/.cpp`：增加局部上传，保留整屏入口。
- 修改 `main/network.h/.cpp`：增加天气、行情、涨跌家数、Kimi 和聚合接口完成回调。
- 修改 `main/main.cpp`：模块矩形表、区域上传回调和本地周期区域更新。

### 任务 1：ST7305 地址映射

- [x] **步骤 1：编写失败测试**

测试整屏必须得到 `CASET=0x12..0x2A`、`RASET=0..0xC7`、75 个纵向块和 15000 字节；测试左上角单像素对齐到 `x=0..1/y=0..11`，右下角对齐到 `x=398..399/y=288..299`，并拒绝负坐标、反向矩形和超出 400×300 的输入。

```cpp
DisplayWindow w = {};
assert(make_landscape_window({0, 0, 399, 299}, w));
assert(w.column_start == 0x12 && w.column_end == 0x2A);
assert(w.row_start == 0 && w.row_end == 0xC7);
assert(w.block_start == 0 && w.block_count == 75);
assert(window_byte_count(w) == 15000);
assert(!make_landscape_window({-1, 0, 10, 10}, w));
assert(!make_landscape_window({20, 20, 10, 10}, w));
```

- [x] **步骤 2：运行测试确认失败**

运行 `python tests/run_host_tests.py`，预期因 `display_region.h` 或 `make_landscape_window` 不存在而编译失败。

- [x] **步骤 3：实现最少映射代码**

`DisplayWindow` 保存对齐矩形、CASET/RASET、`block_start/block_count`。横屏 x 对齐到 2，y 对齐到 12；`block_start=(300-aligned_y1-1)/4`，`block_count=(aligned_y1-aligned_y0+1)/4`，`column_start=0x12+block_start/3`，`column_end=column_start+block_count/3-1`，`row_start=aligned_x0/2`，`row_end=aligned_x1/2`。

- [x] **步骤 4：运行测试确认通过**

运行 `python tests/run_host_tests.py`，预期新增测试和现有测试全部通过。

- [x] **步骤 5：提交映射与测试**

```powershell
git add components/port_bsp/display_region.h tests/host_display_region_test.cpp tests/run_host_tests.py
git commit -m "test: 验证 ST7305 局部窗口映射"
```

### 任务 2：驱动局部上传与分接口回调

- [x] **步骤 1：增加驱动局部上传**

保留 `RLCD_Display()` 整屏行为，新增：

```cpp
bool RLCD_DisplayRegion(int x0, int y0, int x1, int y1);
```

有效矩形依次发送 CASET、RASET、RAMWR；对每个 `byte_x=row_start..row_end`，从 `DispBuffer[byte_x*75+block_start]` 上传 `block_count` 字节。无效矩形返回 `false`，不发送 SPI 数据。

- [x] **步骤 2：定义网络完成事件**

```cpp
enum class FetchRegion { kWeather, kMarket, kBreadth, kKimi01, kKimi02, kAll };
using FetchCallback = void (*)(FetchRegion region, void *context);
bool fetch_panel_data(panel::PanelData &data,
                      FetchCallback callback = nullptr, void *context = nullptr);
```

天气、行情、涨跌家数、每个 Kimi 请求及解析结束后立即调用对应事件；失败也调用，以便及时显示 `...`。可选聚合接口完成后使用 `kAll`。

- [x] **步骤 3：主程序按区域上传**

`flush_display_regions(uint32_t mask)` 只重绘一次 canvas 和驱动 framebuffer，然后上传 mask 中的模块矩形。网络回调映射：天气→天气区；行情→金价和指数区；涨跌家数→涨跌家数区；Kimi01/02→各自账号区；`kAll`→全部网络区。

- [x] **步骤 4：构建验证**

运行 `python tests/run_host_tests.py` 和 `idf.py build`，预期测试通过且固件链接成功。

- [x] **步骤 5：提交分接口局部刷新**

```powershell
git add components/port_bsp/display_bsp.h components/port_bsp/display_bsp.cpp main/network.h main/network.cpp main/main.cpp
git commit -m "feat: 按接口局部刷新面板"
```

### 任务 3：本地周期更新和实机验收

- [x] **步骤 1：移除周期整屏刷新**

启动时仍调用整屏 `flush_display()`；联网后状态、时钟、电池和温湿度只刷新状态区/天气温湿度区。60 秒本地更新与 300 秒网络周期保持不变；断网由有效数据变为失效时刷新全部网络区，避免旧数据残留。

- [x] **步骤 2：运行完整主机验证和预览**

运行 `python tests/run_host_tests.py`，预期所有测试通过；查看 `tests/dashboard_host_preview.png`，确认布局未改变。

- [x] **步骤 3：构建、烧录和串口验收**

运行 `build_flash.cmd COM4`，预期各段 `Hash of data verified`。抓取启动日志，预期天气区域的 `Dashboard region` 日志早于后续行情/Kimi，且周期日志不再出现整屏 `Dashboard rendered`。

- [ ] **步骤 4：真机目检与提交**

检查局部区域无错位、花屏、旧 `...` 残留或相邻模块被擦除。未肉眼验证的项目在最终报告中标记“未验证”。仅暂存本任务文件：

```powershell
git add main/main.cpp docs/superpowers/plans/2026-11-28-progressive-partial-refresh.md
git commit -m "feat: 本地状态改用局部刷新"
```
