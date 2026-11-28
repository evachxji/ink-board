# 小智 QQ 音乐播放（板子独立，不依赖电脑）

固件内置设备端 MCP 工具 `self.music.play_qq`：小智大模型只传歌名关键词，
**搜索、取播放链接、MP3 拉流播放全部在 ESP32 上完成**，电脑可以关机。

```
你点歌 → 大模型调 self.music.play_qq(keyword)
      → 板子搜 QQ 音乐 → 取 MP3 直链（带会员 Cookie）→ 拉流播放
```

## 配置会员 Cookie（可选）

不配置也能烧录使用，但点歌只能尝试免登录歌曲，会员歌曲会提示不可用。

1. 运行 `build_flash.cmd`，烧录前引导是否配置 Cookie 时输入 `Y`，
   会自动打开 QQ 音乐网页版（也可随时单独运行 `python tools/set_cookie.py`）
2. 在浏览器里登录你的会员账号（头像旁应有绿钻标识）
3. 按 `F12` 打开开发者工具，切到 **Network（网络）** 标签
4. 按 `Ctrl+R` 刷新页面，在请求列表里点第一个 `y.qq.com` 请求
5. 右侧 **Headers → Request Headers**，复制 `Cookie:` 后面的整段值
   （很长的一行，`uin=...; p_skey=...` 开头，整段都要）
6. 回到烧录窗口粘贴回车。脚本会自动校验：缺 `uin` 会要求重试，
   带 `Cookie:` 前缀或引号会自动清理，缺鉴权字段会警告确认
3. 脚本生成 `components/xiaozhi/qq_music_cookie.h`（含凭据，已 gitignore），
   重新烧录后生效
4. Cookie 会过期，会员歌曲突然都放不了时重跑一次配置即可

## 控制台提示词

在 xiaozhi.me 控制台对应智能体的角色设定中追加：

```
用户点歌时，调用 self.music.play_qq，keyword 填歌名（可带歌手）。
板子会自己搜索并播放最匹配的一首，失败时板子会显示原因，如实转告用户。
```

## 实现要点

- `components/xiaozhi/qq_music.cc`：搜索（`c.y.qq.com`）与取链（`u.y.qq.com` 老 vkey
  接口，无需签名），与 QQMusicApi 的 `/song/urls` 同一接口。
- 搜索只取最匹配的 1 条结果；响应体读入 PSRAM，控制 cJSON 节点对内部 RAM 的占用。
- 搜索任务复用一块 8 KiB PSRAM 静态栈，不在内部 RAM 反复创建任务。
- 未配置 `qq_music_cookie.h` 时 `QQ_MUSIC_COOKIE` 为空，编译与运行均正常。

## 格式说明（2026-11-28 排查结论）

- 会员 Cookie 下 QQ vkey 接口默认返回 **M4A(AAC)** 流，不是 MP3；
  强制 `M500` 请求 128k MP3 时 CDN 返回 404（全曲库不再保证有 MP3 文件）。
- 因此 `application.cc` 的音乐播放按 URL 后缀 / Content-Type 自动选择
  MP3 或 M4A 解码器（`ESP_AUDIO_SIMPLE_DEC_TYPE_M4A`，AAC 与 M4A 解码本就已编译进固件）。
- 可用 `python tools/test_qq_music.py [关键词]` 在 PC 上诊断搜索、取链、音频流，
  脚本不打印 Cookie 内容。

## 验证边界

- 2026-11-28：编译通过、COM4 烧录各段 Hash verified、启动正常、
  `self.music.play_qq` 注册成功、主机测试 9/9 通过。
- PC 侧诊断：搜索、取链（M4A）、音频流 Range 请求 HTTP 206 均通过（真实会员 Cookie）。
- 2026-11-28 真机实测：**点歌正常播放**（晴天等会员歌曲），TTS 说话打断正常。
- 内存优化：开启 `CONFIG_SPIRAM_ALLOW_BSS_SEG_EXTERNAL_MEMORY` 并配合
  `EXT_RAM_BSS_ATTR`（canvas framebuffer）、音乐任务 PSRAM 栈与缓冲区、
  搜索任务等待 TTS 结束，稳定后内部 RAM 空闲约 56 KB（此前最低仅 60 字节）。