# 2026-11-27 验证记录（数据源配置版）

## 已通过

- `python tests/run_host_tests.py`：6 组主机测试全部通过，覆盖天气码与图标、IP 定位、指数、金价、涨跌家数、Kimi 额度/重置时间及温湿度不覆盖规则。
- PC 实测 `ipwho.is` 公网 IP 定位到 Open-Meteo 当地天气请求成功；指数和金价组合接口、涨跌分布接口返回有效 JSON。
- 主机预览已重新生成并目检，默认天气图标及既有布局未发生非预期变化。
- `idf.py build`：通过；`ink_board.bin` 为 413,488 字节，现有 1 MiB 应用分区剩余 61%。
- COM4 烧录：bootloader/app/partition 均出现 `Hash of data verified`，最终 `Done`。
- 启动日志正常：SHTC3 `0x0887`，电池 4071mV/89%，两次 `Dashboard rendered`，黑像素数 18256、18284，无启动崩溃。

## 未验证 / 待用户配置

- `config.h` 顶部 Wi-Fi SSID、密码和底部两个 Kimi Code API Key 均留空，设备启动日志按预期提示未配置并保留本地数据。
- ESP32 实板 Wi-Fi、IP 定位、HTTPS 天气/行情请求：未验证。
- 两个真实 Kimi 账号的线上响应、剩余百分比和重置时间：未验证；解析结构已按官方 CLI 实现并通过主机样例测试。
- 真实 RLCD 的肉眼显示效果：未验证。

## build_flash.cmd 实测

- 第一轮：按需完成构建，自动检测 COM4，bootloader/app/partition 均 `Hash of data verified`。
- 第二轮：输出“字库已是最新”“固件已是最新，跳过构建”，随后直接烧录成功。
- 最终固件 989,328 字节，1 MiB 分区剩余 59,248 字节（6%）；HTTPS 仍启用常用 CA 证书包验证。
- 当前仅一块板，多个串口时的输入引导未作多板实测。
- 最新启动日志正常，两次 `Dashboard rendered`；Wi-Fi 驱动已启动，但 20 秒连接超时，真实网络数据仍未验证。未读取或输出任何凭据。

## 离线网络数据占位

- 6 组主机测试通过；离线预览已目检，天气、金价、指数、涨跌家数、两个 Kimi 的 Slide/Week 均显示 `...`，远程数据进度条为空。
- 本机时间、SHTC3 温湿度、电池保持真实采集，不用网络占位符替代。
- COM4 构建烧录成功，各段 `Hash of data verified`。
- 启动渲染为 9112 黑像素，Wi-Fi 超时后渲染为 9119 黑像素；无测试行情或测试额度恢复显示。
- 真实 RLCD 肉眼显示：未验证。

## factory 分区扩容

- 新增根目录 `partitions.csv`，单一 `factory` 从 1 MiB 扩至 8 MiB，NVS/PHY 和应用起始地址不变。
- 构建检查：`ink_board.bin` 989,488 字节，8 MiB 分区剩余 88%。
- COM4 已烧录分区表、bootloader 和应用，各段 `Hash of data verified`。
- 启动日志明确显示：`factory app ... 00010000 00800000`，应用正常启动并完成 `Dashboard rendered`。
- `build_flash.cmd` 已将 `partitions.csv` 纳入源码指纹检查。
