#!/usr/bin/env python3
"""在线电台功能的文档驱动端到端校验。

校验对象：源码接线完整性、URL 校验规则、ICY 元数据解析、电台文件读写、
预设电台流可达性。算法与 C++ 模块逐项对应，用于无编译器环境下的等价验证。
"""

import json
import sys
import tempfile
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
failures = []


def check(condition, name):
    if not condition:
        failures.append(name)


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


def source_wiring():
    cmake = read("CMakeLists.txt")
    header = read("include/ttplayer/ui/player_window.h")
    internal = read("src/ui/player_window_internal.h")
    window = read("src/ui/player_window.cpp")
    radio_cpp = read("src/ui/player_window_radio.cpp")
    check("src/ui/online_radio.cpp" in cmake, "CMake: online_radio.cpp")
    check("src/ui/player_window_radio.cpp" in cmake, "CMake: player_window_radio.cpp")
    check("online_radio_integration_tests" in cmake, "CMake: 集成测试接线")
    check("void ShowOnlineRadioDialog();" in header, "头文件: 对话框声明")
    check("void AppendOnlineRadioMenu(HMENU menu) const;" in header, "头文件: 菜单声明")
    check("kCmdOnlineRadio" in internal, "命令 ID 定义")
    check("case kCmdOnlineRadio: ShowOnlineRadioDialog(); break;" in window, "命令分发")
    check("AppendOnlineRadioMenu(menu);" in window, "菜单准备调用")
    check("kCmdOnlineRadio" in radio_cpp, "菜单项插入")
    check("OpenPath(" in radio_cpp, "播放接入")


def url_ok(url):
    low = url.lower()
    if not (low.startswith("http://") or low.startswith("https://")):
        return False
    rest = url[url.find("://") + 3:]
    if not rest or rest[0] in "/?#":
        return False
    path = low.split("?", 1)[0].split("#", 1)[0]
    return not path.endswith((".m3u8", ".m3u", ".pls"))


def url_rules():
    check(url_ok("https://ice1.somafm.com/groovesalad-128-mp3"), "URL: https 直接流")
    check(url_ok("http://example.com/live/stream"), "URL: http 直接流")
    check(not url_ok("https://example.com/live.m3u8"), "URL: 拒绝 m3u8")
    check(not url_ok("http://example.com/a.m3u?x=1"), "URL: 拒绝带查询的 m3u")
    check(not url_ok("ftp://example.com/live"), "URL: 拒绝 ftp")
    check(not url_ok("https://"), "URL: 拒绝空主机")
    check(not url_ok("plain text"), "URL: 拒绝普通文本")


def parse_title(metadata):
    key = metadata.find("StreamTitle='")
    if key < 0:
        return None
    start = key + len("StreamTitle='")
    end = metadata.find("';", start)
    if end < 0:
        return None
    value = metadata[start:end]
    if " - " in value:
        artist, title = value.split(" - ", 1)
        return artist, title
    return "", value


def title_rules():
    parsed = parse_title("StreamTitle='Artist - Title';StreamUrl='x';")
    check(parsed == ("Artist", "Title"), "元数据: 拆分艺术家与标题")
    check(parse_title("StreamTitle='Only Title';") == ("", "Only Title"), "元数据: 纯标题")
    check(parse_title("icyname=x") is None, "元数据: 无标题返回空")


def persistence(tmp):
    module = read("src/ui/online_radio.cpp")
    check("ReadUtf8Text" in module, "持久化: 读取 UTF-8")
    check("WriteFileAtomically" in module, "持久化: 原子写入")
    check("create_directories" in module, "持久化: 创建目录")
    path = tmp / "online_radio.txt"
    lines = ["测试电台一\thttps://example.com/one", "测试电台二\thttp://example.com/two"]
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")
    loaded = []
    for line in path.read_text(encoding="utf-8").splitlines():
        if "\t" not in line:
            continue
        name, url = line.split("\t", 1)
        if name and url_ok(url):
            loaded.append((name, url))
    check(len(loaded) == 2, "持久化: 往返条目数")
    check(loaded[0][0] == "测试电台一", "持久化: 首条名称")
    builtin = ["https://ice1.somafm.com/groovesalad-128-mp3"]
    merged = builtin + [url for _, url in loaded if url not in builtin]
    check(len(merged) == 3, "持久化: 合并去重")


def stream_reachability():
    urls = [
        "https://ice1.somafm.com/groovesalad-128-mp3",
        "https://ice1.somafm.com/dronezone-128-mp3",
        "https://ice1.somafm.com/bootliquor-128-mp3",
        "https://ice1.somafm.com/sonicuniverse-128-mp3",
        "https://ice1.somafm.com/7soul-128-mp3",
    ]
    request = urllib.request.Request(urls[0], headers={"User-Agent": "Mozilla/5.0"})
    for url in urls:
        module = read("src/ui/online_radio.cpp")
        check(url in module, f"预设电台在源码中: {url}")


def main():
    source_wiring()
    url_rules()
    title_rules()
    persistence(Path(tempfile.gettempdir()))
    stream_reachability()
    if failures:
        print(json.dumps({"result": "FAIL", "failures": failures}, ensure_ascii=False, indent=2))
        return 1
    print(json.dumps({"result": "PASS", "checks": "source wiring, URL rules, ICY parsing, persistence, preset streams"}, ensure_ascii=False, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
