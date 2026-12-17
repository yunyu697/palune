"""生成门控探针用的 settings.toml，并自校验（tomllib 能解析 + servers 是合法 JSON）。

用 python 写是为了避开 PowerShell 里手拼 TOML 转义的坑——上一版把 JSON 的引号
写成 `""id""`，TOML 解析后 servers 变成被截断的字符串，客户端拿到的 profile 列表是空的，
于是「开库也没有服务器请求」，看起来像门控生效，其实是探针自己写坏了配置。
"""
import json
import sys
import tomllib

mode = sys.argv[1]
port = int(sys.argv[2])
media = sys.argv[3]
out = sys.argv[4]

profile = {
    "id": "probe01",
    "kind": "jellyfin",
    "url": "http://127.0.0.1:%d" % port,
    "userId": "probe-user",
    "account": "probe",
    "alias": "探针服务器",
    "authMode": "password",
}
servers_json = json.dumps([profile], ensure_ascii=False, separators=(",", ":"))


def toml_string(value: str) -> str:
    return '"' + value.replace("\\", "\\\\").replace('"', '\\"') + '"'


lines = ["[update]", "autoCheck = false", ""]
if mode in ("off", "on"):
    lines += ["[library]", "enabled = %s" % ("true" if mode == "on" else "false")]
    lines += ['roots = ["%s"]' % media.replace("\\", "\\\\"), ""]
elif mode == "default":
    lines += ["[library]", 'roots = ["%s"]' % media.replace("\\", "\\\\"), ""]
lines += ["[media]", "servers = " + toml_string(servers_json)]

text = "\n".join(lines) + "\n"
with open(out, "w", encoding="utf-8", newline="\n") as f:
    f.write(text)

# 自校验：解析回来必须是「一条 profile、URL 对得上」
parsed = tomllib.loads(text)
profiles = json.loads(parsed["media"]["servers"])
assert len(profiles) == 1 and profiles[0]["url"].endswith(str(port)), "配置自校验失败"
print("settings.toml 已写入并自校验通过：%s（library.enabled=%s）"
      % (out, parsed.get("library", {}).get("enabled", "<缺省，按有服务器即开>")))