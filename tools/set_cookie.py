"""配置小智 QQ 音乐会员 Cookie：生成 components/xiaozhi/qq_music_cookie.h。

由 build_flash.cmd 在烧录前引导调用，也可单独运行：
    python tools/set_cookie.py
获取方法：浏览器登录 y.qq.com -> F12 -> Network -> 刷新 -> 点第一个 y.qq.com
请求 -> Headers -> Request Headers -> 复制 Cookie: 后面的整段值。
生成后重新烧录固件生效；文件含私密凭据，已被 .gitignore 排除。
"""
import os
import sys

# 登录后一定会有的标识字段；鉴权字段至少需要一个，否则会员歌曲基本取不到链接。
AUTH_KEYS = ("p_skey", "qqmusic_key", "qm_keyst")


def clean_input(raw):
    """容忍常见复制格式：带 Cookie: 前缀、带引号、换行。"""
    raw = raw.strip().strip('"').strip("'")
    if raw.lower().startswith("cookie:"):
        raw = raw[7:].strip()
    return " ".join(raw.split())


def parse_cookies(raw):
    cookies = {}
    for part in raw.split(";"):
        part = part.strip()
        if part and "=" in part:
            k, v = part.split("=", 1)
            cookies[k.strip()] = v.strip()
    return cookies


def main():
    header_path = os.path.normpath(os.path.join(
        os.path.dirname(os.path.abspath(__file__)),
        "..", "components", "xiaozhi", "qq_music_cookie.h",
    ))

    print("")
    print("获取 Cookie 的步骤（在弹出的浏览器窗口里操作）：")
    print("  1. 打开 y.qq.com 并登录你的会员账号（头像旁应有绿钻标识）")
    print("  2. 按 F12 打开开发者工具，切到 Network（网络）标签")
    print("  3. 按 Ctrl+R 刷新页面，在请求列表里点第一个 y.qq.com 请求")
    print("  4. 右侧 Headers -> Request Headers，复制 Cookie: 后面的整段值")
    print("     （很长的一行，uin=...; p_skey=... 开头，整段都要）")
    print("")

    while True:
        raw = clean_input(input("粘贴 Cookie 后回车（直接回车取消配置）："))
        if not raw:
            print("已取消，未修改任何文件。")
            return 1
        if "=" not in raw:
            print("输入不像 Cookie（没有 = 号），请重新粘贴，或直接回车取消。\n")
            continue

        cookies = parse_cookies(raw)
        if "uin" not in cookies:
            print("缺少 uin 字段，说明复制不完整。请按上面第 4 步整段复制后重试。\n")
            continue

        missing_auth = [k for k in AUTH_KEYS if k not in cookies]
        if len(missing_auth) == len(AUTH_KEYS):
            print("警告：没有找到 p_skey / qqmusic_key / qm_keyst 中的任何一个，")
            print("会员歌曲很可能仍无法播放。建议重新检查是否已登录后再复制。")
            confirm = input("仍要使用这份 Cookie 吗？输入 Y 确认，其他键重新粘贴：").strip()
            if not confirm.lower().startswith("y"):
                print("")
                continue

        escaped = raw.replace("\\", "\\\\").replace('"', '\\"')
        content = (
            "// 由 tools/set_cookie.py 生成，包含私密凭据，已被 .gitignore 排除，不要提交。\n"
            "#pragma once\n"
            f'#define QQ_MUSIC_COOKIE "{escaped}"\n'
        )
        with open(header_path, "w", encoding="utf-8") as f:
            f.write(content)
        print(f"\n已写入 {len(cookies)} 个 Cookie 字段到 {header_path}")
        print("继续烧录后，板子即可独立搜索并播放 QQ 音乐（含会员歌曲）。")
        return 0


if __name__ == "__main__":
    sys.exit(main())