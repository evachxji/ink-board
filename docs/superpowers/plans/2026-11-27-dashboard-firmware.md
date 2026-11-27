# 数据面板固件实现计划

> **面向 AI 代理的工作者：** 按任务顺序执行；先写主机测试，再写实现。用户未要求 Git 提交，因此不执行 commit/push。

**目标：** 在 ESP32-S3-RLCD-4.2 上直接绘制已确认的 400×300 1 位灰度数据面板，并支持可配置 JSON 数据更新。

**架构：** 主机可运行的 Canvas/字体/布局代码同时用于 ESP-IDF 和测试。设备负责 Wi-Fi、SNTP、HTTPS 拉取；cJSON 只负责解析聚合数据，显示驱动复用同型号项目的 RLCD SPI 实现。

**技术栈：** C++11、ESP-IDF 5.5.6、FreeRTOS、esp_http_client、cJSON、Pillow（仅生成可复现字库，不参与固件构建）。

## 文件职责

- `main/canvas.*`：1 位 framebuffer、图形和 UTF-8 文本绘制。
- `main/panel_data.*`：面板数据模型、演示数据和时钟/倒计时更新。
- `main/panel_utils.h`：百分比、进度、倒计时等纯函数。
- `main/dashboard.*`：最终布局，供主机预览和设备共用。
- `main/panel_json.*`：聚合 JSON 到数据模型的安全映射。
- `main/network.*`：Wi-Fi、SNTP、HTTPS。
- `main/main.cpp`：初始化、首次渲染、周期刷新。
- `main/fonts.h`：生成的黑白字库与天气图标。
- `components/port_bsp/`：同型号 RLCD SPI 驱动。
- `third_party/cjson/`：可移植主机测试所需 cJSON 与许可证。
- `tests/`：主机 C++ 测试及预览输出。

### 任务 1：纯函数与数据模型

- [x] 先写 `tests/host_panel_utils_test.cpp`，覆盖 0/100 限制、总量为 0、倒计时 `0h48m`/`121h06m`、RSSI 0..4 格。
- [x] 运行测试并确认因实现缺失而失败。
- [x] 实现 `panel_utils.h` 和 `panel_data.*`，重跑至全部通过。

### 任务 2：Canvas、字库和最终布局

- [x] 写 `tests/host_dashboard_test.cpp`，断言缓冲区为 15,000 字节、四角为白、状态栏和分隔线为黑、进度边界可裁剪。
- [x] 生成 `main/fonts.h`；实现 Canvas 和最终布局。
- [x] 编译运行测试，输出 `tests/dashboard_host.pbm` 并转换为 PNG 目检。

### 任务 3：JSON 数据映射

- [x] 写 `tests/host_panel_json_test.cpp`，覆盖完整数据、缺字段保留旧值、非法百分比/负数/超长天气文本。
- [x] 使用 vendored cJSON 实现解析，重跑全部主机测试。

### 任务 4：RLCD 与设备集成

- [x] 创建 ESP-IDF CMake 配置，复制最小 RLCD 驱动。
- [x] 实现未配置时演示、Wi-Fi/SNTP/HTTPS 可配置更新、每分钟时钟和倒计时刷新。
- [x] 编写 `.gitignore`、示例配置和 README 的 JSON schema/构建烧录说明。

### 任务 5：验证与烧录

- [x] 运行全部主机测试并检查预览。
- [x] 激活 ESP-IDF 后执行 `idf.py build`，确认生成固件。
- [x] 检测 COM 口，使用 `python -m esptool --chip esp32s3 -p <PORT> -b 460800 write_flash @flash_args` 烧录。
- [x] 读取串口启动日志，记录真实屏幕/实时接口是否实际验证。

## 实施补充

- 右侧文案按用户要求改为 `Interval / Week / Reset`。
- 左上温湿度接入板载 SHTC3，新增 `main/shtc3.*`、`main/shtc3_utils.h` 和对应主机测试。
- 构建、烧录和传感器实机日志见 `docs/verification-2026-11-27.md`；肉眼显示与实时接口未标记完成。
