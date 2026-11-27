# ink-board

ESP32-S3-RLCD-4.2 的 400×300、1 位灰度数据面板。固件直接绘制黑白 framebuffer，不依赖服务端生成整图。

## 当前功能

- 顶部：本地时间、同粗体风格日期星期，以及圆角状态胶囊（Wi-Fi 扇形（断网叠加反斜杠）、小电池、ADC 实测百分比）。
- 左侧：大温度 + 斜杠 + 右下角小湿度、同排金价（仅标题和数字）、大字号上证、沪深300、创业板及涨跌幅，底部跌左涨右比例条。
- 右侧：两个 Kimi 账号的 `Slide` / `Week` 额度，以及 `倒计时 / 剩余百分比` 同行显示。
- 未配置网络、断网或接口请求失败时，网络数据统一显示 `...`；本机温湿度和电池仍显示实测值，时间以固件编译时间启动后再由 SNTP 校准。
- 配置后使用 SNTP 校时、RSSI 更新信号，每 5 分钟先按当前公网 IP 定位再查询当地天气，同时拉取金价、指数、涨跌家数及 Kimi 编程额度，每分钟刷新屏幕。IP 定位是运营商级大致位置，不是 GPS 精确定位。

## 配置

复制 `config.example.h` 为 `config.h`，在顶部填写 Wi-Fi SSID 和密码；其中已填好公网 IP 定位、天气、指数/金价、涨跌家数和 Kimi 编程额度 API 地址。`panel_config.h` 仅保留可选的旧聚合接口。两个本地配置文件均在 `.gitignore` 中。

在 `config.h` 底部自行填写 `KIMI_API_KEY_01` 和 `KIMI_API_KEY_02`；留空的账号不会发起请求。真实 Wi-Fi、URL、token 和 Kimi Key 不要提交或发到聊天中。天气通过 `IP_LOCATION_API_URL` 获取当前公网 IP 的经纬度，再请求 `WEATHER_API_URL`，不固定城市。

```cpp
#define WIFI_SSID "your-ssid"
#define WIFI_PASSWORD "your-password"
#define PANEL_DATA_URL "https://example.com/panel.json"
#define PANEL_DATA_TOKEN ""
```

`PANEL_DATA_URL` 留空即可使用上述直连数据源。若仍需使用旧的聚合接口，可按下述结构返回（所有字段可选，缺字段保留旧值）：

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
    "up": 3482, "down": 1786
  },
  "kimi": [
    {"interval": {"percent": 68, "reset_seconds": 8280},
     "weekly": {"percent": 85, "reset_seconds": 265500}},
    {"interval": {"percent": 42, "reset_seconds": 2880},
     "weekly": {"percent": 63, "reset_seconds": 435960}}
  ]
}
```

SHTC3 使用官方引脚 SCL=GPIO14、SDA=GPIO13、地址 0x70，带 CRC 校验和官方 4°C 板载温升补偿。屏幕温湿度以传感器为准，接口 `weather.temperature` 不覆盖成功读取的传感器值。

`percent` 自动限制到 0–100；`reset_seconds` 是距离重置的剩余秒数，与剩余百分比紧凑显示为 `2h14m/68%`；零单位省略（如 `48m`、Week 不足一天显示 `23h`），Week 超过一天显示 `3d1h/85%`，进度条按剩余容量填充。HTTPS 使用 ESP-IDF CA 证书包，不跳过证书验证。

## Flash 分区

设备为 16 MiB Flash，`partitions.csv` 使用单一 8 MiB `factory` 应用分区（起始地址 `0x10000`），不配置 OTA 双分区。修改分区表后需完整烧录分区表、bootloader 和应用，`build_flash.cmd` 会自动处理。

## 构建与烧录

推荐直接双击根目录 `build_flash.cmd`：脚本按源码 SHA-256 指纹判断是否需要构建，自动选择单块板子的串口，多串口时提示输入 COM 号，结束后暂停。也可执行 `build_flash.cmd COM4` 明确指定串口。非标准 ESP-IDF 安装位置可通过 `INK_BOARD_IDF_PROFILE` 指定激活脚本。

手动构建时，在已激活 ESP-IDF 5.5+ 的环境中：

```powershell
idf.py build
idf.py -p PORT flash monitor
```

把 `PORT` 替换为实际端口，不要写死 COM 口；以 `[System.IO.Ports.SerialPort]::GetPortNames()` 实际检测为准。退出 monitor 为 `Ctrl + ]`。

## 主机测试与预览

```powershell
python tests/run_host_tests.py
python tools/generate_fonts.py  # 仅修改字体/字符集时需要；固件构建不依赖 Pillow
```

测试使用同一套 Canvas/布局源码，生成 `tests/dashboard_host.png` 和 3 倍最近邻预览。生成字库时可用 `--cn-font` 和 `--num-font` 指定其他系统上的黑体与等宽粗体。

## 验证边界

- 电池百分比按 3.0–4.2V 线性映射到 0–100%，不是充放电曲线精确 SOC。
- 未联网或请求失败时，对应网络数据显示 `...`，不保留测试值或旧数据；只有对应接口成功返回后才代表实时数据。Kimi 返回结构按官方 CLI 的 `usage / limits / detail / window / resetTime` 解析，真实账号 Key 与线上响应仍需用户配置后验证。
- 编译或烧录成功不等于真实显示正确，需目检板子。

本次构建、烧录和实机传感器证据见 `docs/verification-2026-11-27.md`。
