# ink-board

基于 **ESP32-S3-RLCD-4.2** 的 400 × 300、1-bit 数据面板。固件直接绘制黑白 framebuffer，无需服务端生成整图，集中展示本地环境、天气、行情、Kimi Code 编程额度与小智 AI 语音对话。

![ink-board 面板效果预览](design/dashboard-1bit-preview.png)

> 上图为主机测试生成的 3 倍 1-bit 预览，使用测试数据，不是实际 RLCD 屏幕实拍。

## 功能特性

- **本地状态**：SHTC3 温湿度、电池电压与百分比、本地时间、Wi-Fi 信号状态。
- **当地天气**：先按当前公网 IP 获取大致经纬度，再请求 Open-Meteo，不固定城市。
- **行情信息**：新浪 Au99.99 金价、上证指数、沪深 300、创业板，以及东方财富涨跌家数。
- **Kimi Code 额度**：同时展示两个账号的 Slide / Week 剩余百分比、重置倒计时和进度条。
- **小智 AI 对话**：复用已验证的 ES8311 / ES7210、Opus、ESP-SR 唤醒和小智协议；平时不显示助手图标，唤醒后底部两行分别显示用户话术与 AI 回复。
- **待办事项**：复用 `self.memo.add/list/done/clear` 四个 MCP 工具，最多 10 条，支持可选 `HH:MM` 标签并保存到 NVS；AI 操作后右栏立即显示全部待办。
- **热点配网**：Wi-Fi 凭据保存于 NVS；无凭据或连接超时后启动 `Xiaozhi-xxxx` 热点，手机访问 `http://192.168.4.1` 配网。
- **独立按键**：GPIO0 BOOT 短按切换完整 AI / 低功耗纯面板模式，长按 5 秒进入配网；GPIO18 KEY 短按只切换 Kimi 余额/全部待办，长按 800 ms 才执行全量刷新。
- **明确的数据状态**：未联网或请求失败时，网络数据显示 `...`，不使用测试值或旧数据冒充实时结果。
- **直接 framebuffer 渲染**：主机测试与固件共用 Canvas、布局及解析代码。
- **独立请求与分接口局部刷新**：天气链、行情、涨跌家数和两个 Kimi 账号分别请求，各自完成后立即更新对应区域；本地周期数据也按区域更新。
- **独立调度与 KEY 刷新**：SNTP 每 30 分钟同步，IP 定位每 24 小时更新；开机和长按 GPIO18 KEY 时强制重新定位；长按 KEY 会刷新全部网络服务并执行一次 SNTP。

天气和 Kimi 每 5 分钟刷新；金价、指数和涨跌家数只在交易日交易时段自动刷新，周末、法定节假日和调休周末休市，收盘后保留 5 分钟补刷窗口。年历开机及长按 KEY 强制获取，此后缓存 30 天并在跨年立即更新；无当年年历时退化为普通工作日规则。各接口完成后立即局部刷新；内存与音频状态允许时最多三路并行（天气、日历/Kimi 02、面板主请求），第三路要求当前内部 RAM 不少于 48 KiB 且历史最低余量不少于 24 KiB，否则自动降为双路或串行。SNTP 每 30 分钟、IP 定位每 24 小时独立调度。时钟、温湿度、电池和额度倒计时每 60 秒按区域更新，首次开机保留整屏刷新。IP 定位仅提供运营商级大致位置，不等同于 GPS 精确定位。

BOOT 进入纯面板模式时会停止音乐、对话/TTS、唤醒词、AFE 和音频任务，清空队列并关闭 codec；随后 CPU 在面板任务间隙 light sleep，Wi-Fi 保持连接并使用 MAX_MODEM，BOOT/KEY 可唤醒。再次按 BOOT 恢复音频任务与语音唤醒；该模式的待办提醒仅显示、不响铃。

## 定时任务对照

下表比较正常运行时未按 BOOT 的完整 AI 模式，以及短按 BOOT 后的纯面板低功耗模式。纯面板模式停止音频链路，但面板数据任务仍按原计划运行；CPU 只在任务间隙进入 light sleep。

| 定时任务 | 完整 AI 模式 | 纯面板低功耗模式 |
| --- | --- | --- |
| 面板主循环 | 约 25 ms 一次 | 睡眠至最近的“1 分钟任务”或“5 分钟网络任务” |
| BOOT / KEY 检测 | 每 20 ms 轮询，40 ms 消抖 | 检测任务随 CPU 休眠；BOOT / KEY 可通过 RTC 唤醒 |
| 时间、日期、星期 | 每 60 秒更新 | 每 60 秒唤醒更新 |
| 温湿度 SHTC3 | 每 60 秒采样 | 每 60 秒唤醒采样 |
| 电池电压 / 电量 | 每 60 秒采样 | 每 60 秒唤醒采样 |
| Wi-Fi 信号图标 | 每 60 秒更新 | 每 60 秒唤醒更新 |
| 待办提醒检查 | 每 60 秒检查 | 每 60 秒唤醒检查 |
| Kimi 额度倒计时衰减 | 每 60 秒更新 | 每 60 秒更新 |
| 音乐标题状态检查 | 最快每 100 ms 检查 | 仍会检查，但音乐已停止，顶部保持日期 / 星期 |
| 面板网络总周期 | 每 300 秒，即 5 分钟 | 仍然每 5 分钟执行 |
| 天气 | 每个 5 分钟周期请求 | 不变 |
| Kimi 01 / 02 额度 | 每个 5 分钟周期请求；空 Key 跳过 | 不变 |
| 金价、三个指数、涨跌家数 | 仅在交易时段的 5 分钟周期请求 | 不变 |
| SNTP 校时 | 成功后每 30 分钟；失败时下个 5 分钟周期重试 | 不变 |
| 公网 IP 定位 | 每 24 小时；开机 / 长按 KEY 强制 | 不变 |
| 交易日历 | 每 30 天；无缓存、失败或跨年时提前检查 | 不变 |
| 小智内部状态栏时钟 | 每 1 秒产生事件 | 代码不显式删除该定时器，但 CPU light sleep 时不会持续每秒运行 |

金价、指数和涨跌家数的自动请求时段为 **09:30–11:35、13:00–15:05**。周六、周日不请求，调休上班的周末仍休市；法定节假日按交易日历排除，没有有效当年日历时退化为普通周一至周五判断。

## 硬件与分区

| 项目 | 配置 |
| --- | --- |
| 主控与屏幕 | ESP32-S3-RLCD-4.2，400 × 300，1-bit |
| 温湿度传感器 | SHTC3，I²C 地址 `0x70` |
| I²C 引脚 | SCL = GPIO14，SDA = GPIO13 |
| Flash | 16 MiB |
| 应用分区 | 单一 8 MiB `factory`，起始地址 `0x10000`，不使用 OTA 双分区 |
| 资源分区 | 6 MiB `assets`，起始地址 `0x810000`，保存唤醒词模型与小智资源 |
| 音频 | ES8311 + ES7210；MCLK16、BCLK9、WS45、DIN10、DOUT8、PA46，与 SHTC3 共用 I²C 13/14 |

SHTC3 数据带 CRC 校验，并应用官方 4°C 板载温升补偿。网络天气不会覆盖成功读取的本地传感器值。

## 快速开始

### 1. 准备 ESP-IDF

安装并激活 **ESP-IDF 5.5+**。如果使用非标准安装位置，可通过 `INK_BOARD_IDF_PROFILE` 指定环境激活脚本。

### 2. 创建本地配置

```powershell
Copy-Item config.example.h config.h
```

在 `config.h` 中填写需要启用的 Kimi Code Key：

```cpp
#define KIMI_API_KEY_01 ""
#define KIMI_API_KEY_02 ""
```

空 Key 对应的账号不会发起请求。

Wi-Fi 不再写入该文件。首次启动若 NVS 中没有凭据，连接板子的 `Xiaozhi-xxxx` 热点并访问 `http://192.168.4.1`，选择或填写 Wi-Fi；保存后自动重连，后续启动直接使用 NVS 中的凭据。程序运行后长按 BOOT 5 秒以上也可主动进入配网。

> `config.h` 已被 `.gitignore` 排除。请勿提交或公开真实 Wi-Fi 密码、Kimi Key 与 Token。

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

`idf.py flash` 和 `build_flash.cmd` 会同时烧录应用及 `generated_assets.bin`。修改 `partitions.csv` 后，必须同时烧录分区表、bootloader、应用和 assets，不能只烧录应用。

## 主机测试与预览

```powershell
python tests/run_host_tests.py
```

测试会复用固件的解析、数据处理和布局源码，并生成 `tests/dashboard_host.pbm`。安装 Pillow 时还会生成：

- `tests/dashboard_host.png`：400 × 300 原始 1-bit 预览。
- `tests/dashboard_host_preview.png`：3 倍最近邻预览。
- `tests/dashboard_chat_host_preview.png`：唤醒后的两行中文对话栏预览。
- `tests/dashboard_memo_host_preview.png`：右栏全部 10 条待办预览。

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
| 金价 | 新浪 Au99.99，人民币／克，不是金店饰品价 |
| 指数 | 固定为上证、沪深 300、创业板 |
| 涨跌家数 | 跌左涨右，以比例条展示 |
| Kimi 额度 | 仅使用 `https://api.kimi.com/coding/v1/usages` |
| Kimi 剩余量 | `100 - used / limit * 100` |

Kimi 响应按官方 CLI 的 `usage / limits / detail / window / resetTime` 结构解析。新账号可能不存在 Week 窗口；此时不伪造周额度数据。

倒计时与剩余百分比同行显示，例如 `2h14m/68%`、`3d1h/85%`。HTTPS 使用 ESP-IDF CA 证书包，不跳过证书验证。

## 小智对话口径

- 小智点歌走板内 `self.music.play_qq`：搜索、取链、播放全在板子上完成，不依赖电脑；会员 Cookie 配置见 [docs/qq-music.md](docs/qq-music.md)，`build_flash.cmd` 烧录前会引导配置，可跳过。

- 用户文本取小智协议的 `stt.text`，AI 文本取 `tts.sentence_start.text`，与参考项目显示逻辑一致。
- 对话栏只在配网、激活或对话活动期间出现；回到空闲状态后恢复原面板，不显示表情或常驻图标。
- 16px 中文字体覆盖 GB2312 汉字和全角标点，超长文本按像素宽度截断，不越出底部边框。
- 面板 HTTPS 最多双路并行：天气任务常驻并复用 PSRAM 栈，其余请求由面板任务执行；内部 RAM 低于 24 KiB、AFE 未就绪或对话处理运行时自动退回串行，各数据源仍独立解析并局部刷新。

## 待办事项口径

- 与参考项目共用 NVS `memo/items` JSON：`[{"t":"15:00","c":"开会"}]`，因此原设备里的待办可直接读取。
- KEY 短按只切换右栏，不发起网络请求；长按先把网络数据置为 `...` 并刷新，再执行全量请求，不切换右栏。定时自动刷新不预先清空旧数据；Kimi 后台更新不会强制切回余额页。
- AI 新增、列表、完成或清空后自动切到待办页并局部刷新；全部条目按添加顺序逐行显示，长文本按像素宽度截断。

## 目录结构

```text
main/
  dashboard.cpp       # 屏幕布局与绘制
  network.cpp         # Wi-Fi、SNTP 与数据源请求
  trading_schedule.cpp# 年历解析、交易日与交易时段调度
  provider_json.cpp   # 天气、行情和 Kimi 响应解析
  panel_data.cpp      # 面板数据结构与衰减
components/port_bsp/ # 屏幕与硬件适配
components/xiaozhi/  # 小智应用、音频、协议、配网与资源（含 MIT 许可证）
scripts/             # 中文语言包与唤醒词 assets 生成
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
