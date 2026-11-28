"""本地诊断 QQ 音乐链路（搜索 -> 取链 -> 逐个域名试流）。
只输出状态信息，不打印 Cookie。用法：python tools/test_qq_music.py [关键词]
"""
import json
import os
import re
import sys
import urllib.parse
import urllib.request

HEADER = os.path.normpath(os.path.join(
    os.path.dirname(os.path.abspath(__file__)),
    "..", "components", "xiaozhi", "qq_music_cookie.h"))
UA = "Mozilla/5.0 (ESP32-S3) xiaozhi-test"


def load_cookie():
    if not os.path.exists(HEADER):
        return ""
    m = re.search(r'#define QQ_MUSIC_COOKIE "(.*)"', open(HEADER, encoding="utf-8").read())
    return m.group(1).replace('\\"', '"').replace("\\\\", "\\") if m else ""


def get(url, cookie="", range_first_byte=False):
    req = urllib.request.Request(url)
    req.add_header("User-Agent", UA)
    req.add_header("Referer", "https://y.qq.com")
    if cookie:
        req.add_header("Cookie", cookie)
    if range_first_byte:
        req.add_header("Range", "bytes=0-0")
    return urllib.request.urlopen(req, timeout=20)


def main():
    keyword = sys.argv[1] if len(sys.argv) > 1 else "晴天 周杰伦"
    cookie = load_cookie()
    print(f"[0] Cookie: {'已配置' if cookie else '未配置'}")
    m = re.search(r"uin=(o?\d+)", cookie)
    uin = m.group(1).lstrip("o") if m else "0"

    print("\n[1] 搜索:", keyword)
    search_url = ("https://c.y.qq.com/soso/fcgi-bin/client_search_cp?format=json&n=1&p=1&w="
                  + urllib.parse.quote(keyword) + "&cr=1&g_tk=5381&t=0")
    with get(search_url, cookie) as resp:
        body = resp.read().decode("utf-8", "replace")
        print("    HTTP", resp.status)
    song = json.loads(body)["data"]["song"]["list"][0]
    mid = song["songmid"]
    print("    找到:", song.get("songname"), "/", mid)

    print("\n[2] 取播放链接（M500 128k MP3）")
    vkey_url = (
        "https://u.y.qq.com/cgi-bin/musicu.fcg?-=getplaysongvkey&g_tk=5381&loginUin=" + uin +
        "&hostUin=0&format=json&inCharset=utf8&outCharset=utf-8&notice=0&platform=yqq.json&needNewCode=0"
        "&data=%7B\"req_0\"%3A%7B\"module\"%3A\"vkey.GetVkeyServer\"%2C\"method\"%3A\"CgiGetVkey\"%2C"
        "\"param\"%3A%7B\"guid\"%3A\"2796982635\"%2C\"filename\"%3A%5B%22M500" + mid + ".mp3%22%5D%2C"
        "\"songmid\"%3A%5B%22" + mid + "%22%5D%2C\"songtype\"%3A%5B0%5D%2C\"uin\"%3A%22" + uin +
        "%22%2C\"loginflag\"%3A1%2C\"platform\"%3A%2220%22%7D%7D%2C"
        "\"comm\"%3A%7B\"uin\"%3A" + uin + "%2C\"format\"%3A\"json\"%2C\"ct\"%3A24%2C\"cv\"%3A0%7D%7D")
    with get(vkey_url, cookie) as resp:
        d = json.loads(resp.read().decode("utf-8", "replace"))
        print("    HTTP", resp.status)
    req0 = d["req_0"]
    info = req0["data"]["midurlinfo"][0]
    purl = info.get("purl", "")
    sip = req0["data"].get("sip", [])
    print("    code:", req0.get("code"), "filename:", info.get("filename"), "purl:", "有" if purl else "空")
    if not purl:
        return

    print("\n[3] 逐个域名试流（Range 前 1 字节）")
    for domain in sip:
        host = urllib.parse.urlparse(domain).netloc
        try:
            with get(domain + purl, range_first_byte=True) as resp:
                print("    [OK]", host, "HTTP", resp.status, resp.headers.get("Content-Type"))
        except Exception as e:
            print("    [失败]", host, str(e)[:80])


if __name__ == "__main__":
    main()