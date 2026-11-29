# BOOT 低功耗与交易日行情实现计划

**目标：** BOOT 可安全停启完整音频链路并进入面板 light sleep，行情按年历和交易时段调度。

**架构：** 纯 C++ 年历/时段模块供主机测试和 network.cpp 共用；Application 串行处理模式切换；AudioService 等待任务退出后关闭 codec；面板任务按下一个本地/网络期限睡眠。

- [x] 先添加 `host_trading_schedule_test`，断言 2026-01-01 休市、2026-01-04 调休周末休市、普通周一时段、30 天及跨年刷新，编译确认初始失败。
- [x] 新增 `main/trading_schedule.*` 和 cJSON 年历解析，接入测试运行器并确认通过。
- [x] 在 `network.cpp` 缓存年历，仅在 `force_all || is_trading_session()` 时请求 Market/Breadth；KEY/开机路径继续强制。
- [x] 为 AudioService 三个任务增加退出通知，Stop 清空全部队列、等待退出、关闭输入输出；Start 只在完全停止后重建任务。
- [x] Application 增加原子低功耗状态和 BOOT 切换事件，阻止休眠模式下唤醒、播放和提醒声音。
- [x] 面板任务使用 GPIO0/GPIO18 + timer 的 light sleep；Wi-Fi 保持 MAX_MODEM，不新增断连策略。
- [x] 更新 README/AGENTS/数据源说明，运行主机测试、预览、idf.py build 和烧录日志检查。
