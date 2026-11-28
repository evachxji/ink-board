# ink-board 项目协作说明

## 项目目标

ESP32-S3-RLCD-4.2 的 400×300、1-bit 数据面板。固件直接绘制 framebuffer，显示本地温湿度、公网 IP 所在地天气、金价、A 股指数、涨跌家数及两个 Kimi Code 账号的编程额度。

## 开发原则

1. **编码前思考**：不假设接口字段、硬件状态或用户配置；有歧义先说明，不在日志中伪造成功。
2. **简洁优先**：只实现当前需求，不为一次性逻辑增加抽象层。
3. **精准修改**：视觉反馈只改点名元素；不同步改动其他布局、字体或文档内容。
4. **目标驱动执行**：修改解析逻辑先补主机测试；修改固件后构建并烧录；真实硬件未目检必须标注“未验证”。

## Flash 分区

- `partitions.csv` 定义单一 `factory` 应用分区：起始地址 `0x10000`，大小 8 MiB；设备为 16 MiB Flash，不使用 OTA 双分区。
- 修改分区表后必须同时构建并烧录分区表、bootloader 和应用，不能只烧录应用。
- `build_flash.cmd` 已将 `partitions.csv` 纳入固件指纹检查。

## 私密配置

- `config.h`：本地私密配置，包含 Wi-Fi、API 地址和两个 Kimi Code Key，已加入 `.gitignore`。
- `config_sample.h`、`config.example.h`：可分享且允许提交 Git 的空白模板，不得写入真实凭据。
- `panel_config.h`：可选的旧聚合接口配置，同样不得提交真实 token。
- 不读取、打印、复制到聊天或提交真实 Wi-Fi 密码、Kimi Key、token。测试只使用空白或虚构凭据。
- 不要在串口日志中输出 `Authorization` 请求头、配置文件内容或密钥长度以外的敏感信息。

## 目录与关键实现

- `main/dashboard.cpp`：屏幕布局；视觉修改后必须重新生成并目检主机预览。
- `main/network.cpp`：Wi-Fi、SNTP 和各数据源并行请求；天气/行情/Kimi 每 5 分钟，SNTP 每 30 分钟，IP 定位每 24 小时；短按 KEY 强制全部网络服务并额外执行 SNTP。任务并行调度，最多 3 条并发 TLS，响应缓冲区使用 PSRAM。
- `main/provider_json.cpp`：IP 定位、天气、行情、涨跌家数和 Kimi Code 响应解析。
- `main/panel_data.*`：面板数据结构和本地数据衰减。
- `main/fonts.h`：生成文件，不手工编辑；由 `tools/generate_fonts.py` 生成。
- `tests/`：与固件共用源码的主机测试和预览。
- `docs/data-sources.md`：数据源、字段口径和验证边界。

## 数据规则

- 温湿度只使用本机 SHTC3，网络天气不得覆盖传感器值。
- 天气通过当前公网 IP 获取大致经纬度，再请求 Open-Meteo；定位缓存 24 小时，开机和 KEY 强制更新定位，不要恢复为固定城市。
- 金价默认东方财富 Au99.99（人民币/克），不是金店饰品价。
- 三个指数固定为上证、沪深300、创业板；涨跌幅显示剩余方向箭头时不要改变整体居中。
- Kimi 只使用 `https://api.kimi.com/coding/v1/usages` 编程额度接口，不换用开放平台余额接口。
- Kimi 面板显示剩余百分比：`100 - used / limit * 100`；空 Key 跳过对应账号；未联网或请求失败时网络数据显示 `...`，不保留测试值或旧数据。
- 新账号不一定存在 Week 窗口，映射以官方 CLI 的 `usage / limits / detail / window / resetTime` 结构为准。

## 常用命令

```powershell
# 主机测试和预览
python tests/run_host_tests.py

# 字库或天气图标变化时
python tools/generate_fonts.py

# 在本机 ESP-IDF 环境中
idf.py build
idf.py -p COM4 flash monitor
```

双击 `build_flash.cmd` 可自动检查源码指纹、按需构建并烧录。也可在终端执行 `build_flash.cmd COM4` 指定串口。多块板子时输入实际 COM 串口号，不要输入磁盘盘符。

## 验证要求

- 完成前运行 `python tests/run_host_tests.py` 和 `idf.py build`，如实记录结果。
- 默认使用检测到的 ESP32 串口烧录，烧录后检查启动日志及各段 `Hash of data verified`。
- PC 接口实测、主机测试、构建、烧录、实机联网和真实 RLCD 目检是不同验证层级，不得相互替代。
- Kimi 真 Key 的线上字段、Wi-Fi 实板请求和真实屏幕效果，在未实际验证时明确写“未验证”。
