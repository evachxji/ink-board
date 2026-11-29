# 数据源调研（2026-11-27）

本文件只确定数据源，尚未把请求逻辑接入固件。PC 端实测通过的接口不代表已经通过 ESP32-S3 的 TLS、DNS 和长时间轮询验证。

## 推荐接入组合

| 面板数据 | 主数据源 | 鉴权 | PC 实测 |
|---|---|---|---|
| 当前公网 IP 所在地天气图标 | Open-Meteo | 无 | 200，返回 `current.weather_code` |
| 本地温湿度 | SHTC3，继续使用现有驱动 | 无 | 不访问天气接口 |
| 上证、沪深300、创业板指 | 东方财富 `ulist.np/get` | 无 | 200，一次返回三项 |
| 金价（人民币/克） | 东方财富 Au99.99（黄金9999） | 无 | 200，可与指数合并请求 |
| 涨跌/下跌家数 | 东方财富涨跌分布 | 无 | 200，需按分布桶求和 |
| Kimi 01 / 02 的 Slide / Week | Kimi Code `coding/v1/usages` | 各账号 Code API Key | 无有效 Key 返回 401，端点存在 |
| Kimi 开放平台余额（备用，不用于替代订阅额度） | Moonshot `/v1/users/me/balance` | 开放平台 API Key | 无有效 Key 返回 401，端点存在 |

### 1. 天气（只取天气状况，不取温湿度）

开机和长按 KEY 时请求 `https://ipwho.is/`，读取 `latitude` 和 `longitude`；正常运行每 24 小时更新一次定位，天气每 5 分钟使用缓存坐标生成以下请求（不再固定鹿城区）：

```text
https://api.open-meteo.com/v1/forecast?latitude={IP定位纬度}&longitude={IP定位经度}&current=weather_code&timezone=auto
```

使用字段：`current.weather_code`（WMO 天气码）。后续接入时将天气码映射到现有黑白天气图标；当前面板 JSON 尚无天气状况字段，需要补充，不能用网络温度覆盖 SHTC3。

备用（有正式文档、需要注册）：和风天气，使用控制台分配的专属 API Host，不再固定使用 `devapi.qweather.com`：

```text
https://{API_HOST}/v7/weather/now?location=120.674231,28.003352&key={QWEATHER_KEY}
```

使用字段：`now.text` 或 `now.icon`。实测旧公共 host 返回 `403 Invalid Host`，因此专属 host 必须由账号配置提供。

### 2. 指数与金价

一次请求三大指数：

```text
https://push2.eastmoney.com/api/qt/ulist.np/get?secids=1.000001,1.000300,0.399006&fields=f2,f3,f4,f12,f14&fltt=2
```

- `1.000001`：上证指数。
- `1.000300`：沪深300。
- `0.399006`：创业板指。
- 数组 `data.diff[]`：`f14` 名称、`f2` 最新点位、`f3` 涨跌幅百分比。金价另取 `f4` 涨跌额（人民币/克）。
- `fltt=2` 让价格及百分比直接以小数返回，避免默认整数倍率造成误读。

可将金价合并在同一请求中：

```text
https://push2.eastmoney.com/api/qt/ulist.np/get?secids=1.000001,1.000300,0.399006,118.AU9999&fields=f2,f3,f4,f12,f14&fltt=2
```

`118.AU9999` 返回名称为“黄金9999”，`f2` 为人民币/克价格，`f4` 为涨跌额。面板若继续显示“金价”，应在接入说明中明确采用 Au99.99，而不是金店饰品金价。

其他常用指数代码（按需添加，不扩大当前三列布局）：

| 指数 | secid |
|---|---|
| 深证成指 | `0.399001` |
| 科创50 | `1.000688` |
| 中证500 | `1.000905` |
| 中证1000 | `1.000852` |
| 北证50 | `0.899050` |

备用：新浪文本接口，需要请求头 `Referer: https://finance.sina.com.cn/`：

```text
https://hq.sinajs.cn/list=s_sh000001,s_sh000300,s_sz399006
```

金价备用（民生金，不是 Au99.99）：

```text
https://api.jdjygold.com/gw/generic/hj/h5/m/latestPrice
```

使用字段：`resultData.datas.price`（字符串价格）。国际现货备用为 `https://goldprice.dev/v1/spot/XAU`；免费档实测返回延迟 15 分钟且默认单位为 USD/金衡盎司，不建议作为当前人民币/克金价主源。

### 3. 上涨 / 下跌家数

```text
https://push2ex.eastmoney.com/getTopicZDFenBu?ut=7eea3edcaed734bea9cbfc24409ed989&dpt=wz.ztzt
```

`data.fenbu` 是 `[{"-1":71},{"10":1332}, ...]` 形式的分布桶。正键的值求和为上涨家数，负键求和为下跌家数，`0` 为平盘。该口径与全部沪深证券列表可能不完全相同，接入时应固定此口径，不把它描述成全市场精确总数。

### 4. Kimi Code 订阅额度（对应面板 Slide / Week）

```text
GET https://api.kimi.com/coding/v1/usages
Authorization: Bearer {KIMI_CODE_API_KEY}
```

国际站备用 host：`https://api.kimi.ai/coding/v1/usages`，密钥区域必须与 host 一致。

这是 Kimi Code CLI 同源的额度接口，不是正式公开文档承诺长期稳定的开放 API；轮询应保持现有 5 分钟节奏，失败显示 `...` 并记录错误，不保留旧数据，不能高频重试。已用无效凭据验证该路径返回 401，而相邻错误路径返回 404；**已按本机官方 CLI 及两个真实账号核对返回结构：`usage`、`limits[].detail`、`limits[].window`、`resetTime`。滑动窗口完全未使用时，API 可能省略 `limits[].detail.used`，固件按 `used=0` 解析为剩余 100%；字段存在但格式无效时仍判定失败**。

Kimi 官方说明显示：新会员使用滚动 5 小时窗口与月额度，周窗口仅适用于旧套餐。因此面板 `Week` 的实际语义需要以真实账号返回为准，不能假定所有账号都有周额度。

### 5. Kimi 开放平台余额（另一类账户）

官方文档：https://platform.kimi.com/docs/api/balance

```text
GET https://api.moonshot.cn/v1/users/me/balance
Authorization: Bearer {MOONSHOT_API_KEY}
```

返回 `data.available_balance`、`data.voucher_balance`、`data.cash_balance`，单位为人民币元。国际站端点为 `https://api.kimi.ai/v1/users/me/balance`。

开放平台按量余额与 Kimi Code 订阅额度是两套产品、两套密钥，不能混用；该接口没有 Slide / Week 窗口，不能直接填充现有面板。

## 接入与验证注意事项

1. Wi-Fi 通过 `Xiaozhi-xxxx` 热点和 `http://192.168.4.1` 配网并保存到 NVS；在根目录 `config.h` 填写两个 Kimi Code 账号各自的 API Key，不要读取、打印或提交真实凭据。
2. 若改用和风天气，需要专属 API Host 与 Key；采用 Open-Meteo 则不需要。
3. 两个真实 Key 的线上响应已在实板核对；不要在日志中输出 Key、Authorization 或完整响应。
4. ESP32-S3 实板 HTTPS CA、响应解析和局部刷新已验证；断线会持续自动重连。

官方参考：

- Open-Meteo：https://open-meteo.com/en/docs
- Kimi Code 平台区别：https://www.kimi.com/code/docs/
- Kimi 会员额度说明：https://www.kimi.com/code/docs/kimi-code/membership.html
- Kimi 开放平台余额：https://platform.kimi.com/docs/api/balance

### 6. 小智 AI 对话与配网

- 激活与版本入口：`https://api.tenclass.net/xiaozhi/ota/`，协议实现复用本机已验证的小智工程，不换用其他大模型 REST 接口。
- 用户话术：`stt.text`；AI 分句回复：`tts.sentence_start.text`。语音为 Opus，本地唤醒模型为 `wn9_nihaoxiaozhi_tts`，使用 ES8311 / ES7210 和设备端 AEC。
- 无已保存 Wi-Fi 或连接超时后，`78/esp-wifi-connect` 启动 `Xiaozhi-xxxx` 热点、DNS captive portal 与 `http://192.168.4.1` 网页，凭据写入 NVS。
- GPIO0 BOOT 在启动阶段用于进入配网；正常运行时切换完整 AI / 低功耗纯面板模式。关闭 AI 会停止音乐 HTTP 流、对话/TTS、唤醒词、AFE 和音频任务，关闭 codec 后进入 light sleep；Wi-Fi 保持 MAX_MODEM。
- 真实唤醒、线上 STT/TTS、BOOT 按键和 RLCD 对话栏肉眼效果必须分别实测，不能由主机预览或构建成功推定。

### 7. 待办事项

- MCP 工具与参考项目一致：`self.memo.add`、`self.memo.list`、`self.memo.done`、`self.memo.clear`。
- NVS `memo/items` 为 JSON 数组，每项 `t` 是可选 `HH:MM` 标签，`c` 是待办内容，最多 10 条；保留原项目数据即可直接迁移。
- GPIO18 KEY 短按只切换右栏 Kimi/待办，不请求网络；长按 800 ms 先显示网络数据 `...`，再执行全量网络刷新；定时刷新不提前清空旧数据。AI 操作后自动显示右栏待办并写回 NVS。

### 8. 交易日历与行情调度

- 年历接口：`https://timor.tech/api/holiday/year/{year}`，返回法定节假日和调休信息；开机与长按 KEY 强制请求，成功后缓存 30 天，跨年时立即请求新年度。
- 自动行情刷新排除周末和 `holiday=true` 的工作日；调休上班的周六、周日仍按交易所规则休市。无当年有效年历时退化为普通周一至周五并记录警告。
- 金价、指数和涨跌家数共用 09:30–11:35、13:00–15:05 请求窗口，后 5 分钟用于补到收盘数据。休市跳过请求时保留最后成功数据；开机和长按 KEY 不受该窗口限制。
