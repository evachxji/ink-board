# ink-board

基于 **ESP32-S3-RLCD-4.2** 的 400 × 300、1-bit 数据面板。固件直接绘制黑白 framebuffer，无需服务端生成整图，集中展示本地环境、天气、行情与 Kimi Code 编程额度。

![ink-board 面板效果预览](design/dashboard-1bit-preview.png)

> 上图为主机测试生成的 3 倍 1-bit 预览，使用测试数据，不是实际 RLCD 屏幕实拍。

## 功能特性

- **本地状态**：SHTC3 温湿度、电池电压与百分比、本地时间、Wi-Fi 信号状态。
- **当地天气**：先按当前公网 IP 获取大致经纬度，再请求 Open-Meteo，不固定城市。
- **行情信息**：东方财富 Au99.99 金价、上证指数、沪深 300、创业板及涨跌家数。
- **Kimi Code 额度**：同时展示两个账号的 Slide / Week 剩余百分比、重置倒计时和进度条。
- **明确的数据状态**：未联网或请求失败时，网络数据显示 `...`，不使用测试值或旧数据冒充实时结果。
- **直接 framebuffer 渲染**：主机测试与固件共用 Canvas、布局及解析代码。
- **并行请求与分接口局部刷新**：天气链、行情、涨跌家数和两个 Kimi 账号并行请求，各自完成后立即更新对应区域；本地周期数据也按区域更新。
- **独立调度与 KEY 刷新**：SNTP 每 30 分钟同步，IP 定位每 24 小时更新；开机和按下 GPIO18 KEY 时强制重新定位；短按 KEY 会立即刷新全部网络服务并执行一次 SNTP。

天气、行情、涨跌家数和 Kimi 每 5 分钟并行请求，各接口完成后立即局部刷新；SNTP 每 30 分钟、IP 定位每 24 小时独立调度。时钟、温湿度、电池和额度倒计时每 60 秒按区域更新，首次开机保留整屏刷新。IP 定位仅提供运营商级大致位置，不等同于 GPS 精确定位。

## 硬件与分区

| 项目 | 配置 |
| --- | --- |
| 主控与屏幕 | ESP32-S3-RLCD-4.2，400 × 300，1-bit |
| 温湿度传感器 | SHTC3，I²C 地址 `0x70` |
| I²C 引脚 | SCL = GPIO14，SDA = GPIO13 |
| Flash | 16 MiB |
| 应用分区 | 单一 8 MiB `factory`，起始地址 `0x10000`，不使用 OTA 双分区 |

SHTC3 数据带 CRC 校验，并应用官方 4°C 板载温升补偿。网络天气不会覆盖成功读取的本地传感器值。

## 快速开始

### 1. 准备 ESP-IDF

安装并激活 **ESP-IDF 5.5+**。如果使用非标准安装位置，可通过 `INK_BOARD_IDF_PROFILE` 指定环境激活脚本。

### 2. 创建本地配置

```powershell
Copy-Item config.example.h config.h
```

在 `config.h` 中填写 Wi-Fi 和需要启用的 Kimi Code Key：

```cpp
#define WIFI_SSID "your-ssid"
#define WIFI_PASSWORD "your-password"
#define KIMI_API_KEY_01 ""
#define KIMI_API_KEY_02 ""
```

空 Key 对应的账号不会发起请求。`config_sample.h` 也提供了可分享的空白配置模板。

> `config.h` 和 `panel_config.h` 已被 `.gitignore` 排除。请勿提交或公开真实 Wi-Fi 密码、Kimi Key 与 Token。

### 3. 构建并烧录

推荐直接双击 `build_flash.cmd`。脚本会按源码 SHA-256 指纹按需构建、检测串口并烧录；多块板子连接时会提示选择 COM 端口。

也可以明确指定串口：

```powershell
.uild_flash.cmd COM4
```

手动执行时：

```powershell
idf.py build
idf.py -p COM4 flash monitor
```

将 `COM4` 替换为实际串口。可通过 `[System.IO.Ports.SerialPort]::GetPortNames()` 查看可用端口，串口监视器按 `Ctrl + ]` 退出。

修改 `partitions.csv` 后，必须同时烧录分区表、bootloader 和应用，不能只烧录应用。

## 主机测试与预览

```powershell
python tests/run_host_tests.py
```

测试会复用固件的解析、数据处理和布局源码，并生成 `tests/dashboard_host.pbm`。安装 Pillow 时还会生成：

- `tests/dashboard_host.png`：400 × 300 原始 1-bit 预览。
- `tests/dashboard_host_preview.png`：3 倍最近邻预览。

只有修改字体或字符集时才需要重新生成字库：

```powershell
python tools/generate_fonts.py
```

可通过 `--cn-font` 和 `--num-font` 指定其他系统上的中文字体与等宽粗体数字字体。常规固件构建不依赖 Pillow。

## 数据口径

| 数据 | 规则 |
| --- | --- |
| 温湿度 | 只采用本机 SHTC3 实测值 |
| 天气 | 公网 IP 大致定位后查询 Open-Meteo |
| 金价 | 东方财富 Au99.99，人民币／克，不是金店饰品价 |
| 指数 | 固定为上证、沪深 300、创业板 |
| 涨跌家数 | 跌左涨右，以比例条展示 |
| Kimi 额度 | 仅使用 `https://api.kimi.com/coding/v1/usages` |
| Kimi 剩余量 | `100 - used / limit * 100` |

Kimi 响应按官方 CLI 的 `usage / limits / detail / window / resetTime` 结构解析。新账号可能不存在 Week 窗口；此时不伪造周额度数据。

倒计时与剩余百分比同行显示，例如 `2h14m/68%`、`3d1h/85%`。HTTPS 使用 ESP-IDF CA 证书包，不跳过证书验证。

## 可选聚合接口

默认直接请求各数据源。若仍需兼容旧的聚合接口，可参考 `panel_config.example.h` 创建 `panel_config.h`，填写 `PANEL_DATA_URL` 和可选 Token。

聚合接口的所有字段均可选，缺字段时保留旧值：

```json
{
  "weather": {"temperature": 23},
  "gold": {"price": 946.80},
  "market": {
    "indices": [
      {"name": "上证", "value": 3876.42, "change_percent": 0.42},
      {"name": "沪深300", "value": 4612.38, "change_percent": 0.68},
      {"name": "创业板", "value": 3056.18, "change_percent": -0.21}
    ],
    "up": 3482,
    "down": 1786
  }
}
```

其中 `weather.temperature` 不会覆盖成功读取的 SHTC3 本地温度。

## 目录结构

```text
main/
  dashboard.cpp       # 屏幕布局与绘制
  network.cpp         # Wi-Fi、SNTP 与数据源请求
  provider_json.cpp   # 天气、行情和 Kimi 响应解析
  panel_json.cpp      # 可选聚合接口解析
  panel_data.cpp      # 面板数据结构与衰减
components/port_bsp/ # 屏幕与硬件适配
tests/               # 主机测试与预览
design/              # 设计稿与效果预览
tools/               # 字库、图标和构建烧录脚本
docs/                # 数据源与验证记录
```

## 验证边界

- 电池百分比按 3.0–4.2V 线性映射到 0–100%，不是基于充放电曲线的精确 SOC。
- 主机测试、固件构建、烧录、实机联网和真实 RLCD 目检是不同验证层级，不能相互替代。
- 真实 Kimi Key 的线上字段和实板网络请求，必须在实际配置后单独验证。
- 本次构建、烧录和实机传感器证据见 [验证记录](docs/verification-2026-11-27.md)。
- 数据源与字段的详细说明见 [数据源文档](docs/data-sources.md)。
