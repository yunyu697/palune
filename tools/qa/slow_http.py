"""限速 HTTP 服务器：给走查造「真的在缓冲」的远程播放工况。

用法：
    python slow_http.py --root <目录> --port 8765 --kbps 40

只做只读 GET/HEAD，支持 Range（mpv 会先发 Range 探测）。每发一块 sleep 到目标码率，
所以播放器读不满缓存就会停在 paused-for-cache —— 这是「正在缓冲」提示的唯一真实触发条件。
本地文件读得太快，永远出不来这个状态，所以不能用本地样本代替。
"""
import argparse
import os
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

ROOT = "."
KBPS = 40


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, fmt, *args):
        pass

    def _path(self):
        rel = self.path.split("?")[0].lstrip("/")
        full = os.path.abspath(os.path.join(ROOT, rel))
        if not full.startswith(os.path.abspath(ROOT)) or not os.path.isfile(full):
            return None
        return full

    def do_HEAD(self):
        full = self._path()
        if not full:
            self.send_error(404)
            return
        size = os.path.getsize(full)
        self.send_response(200)
        self.send_header("Content-Type", "video/mp4")
        self.send_header("Content-Length", str(size))
        self.send_header("Accept-Ranges", "bytes")
        self.end_headers()

    def do_GET(self):
        full = self._path()
        if not full:
            self.send_error(404)
            return
        size = os.path.getsize(full)
        start, end = 0, size - 1
        rng = self.headers.get("Range")
        if rng and rng.startswith("bytes="):
            spec = rng[6:].split(",")[0].strip()
            a, _, b = spec.partition("-")
            if a:
                start = int(a)
                if b:
                    end = min(int(b), size - 1)
            elif b:  # 后缀范围：最后 N 字节
                start = max(0, size - int(b))
        if start > end:
            self.send_error(416)
            return
        length = end - start + 1
        self.send_response(206 if rng else 200)
        self.send_header("Content-Type", "video/mp4")
        self.send_header("Content-Length", str(length))
        self.send_header("Accept-Ranges", "bytes")
        if rng:
            self.send_header("Content-Range", f"bytes {start}-{end}/{size}")
        self.end_headers()
        chunk = 16 * 1024
        limit = chunk / max(KBPS, 1) / 1024.0
        with open(full, "rb") as f:
            f.seek(start)
            remaining = length
            while remaining > 0:
                data = f.read(min(chunk, remaining))
                if not data:
                    break
                began = time.time()
                try:
                    self.wfile.write(data)
                    self.wfile.flush()
                except (BrokenPipeError, ConnectionResetError):
                    return
                remaining -= len(data)
                rest = limit - (time.time() - began)
                if rest > 0:
                    time.sleep(rest)


def main():
    global ROOT, KBPS
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", required=True)
    ap.add_argument("--port", type=int, default=8765)
    ap.add_argument("--kbps", type=int, default=40)
    args = ap.parse_args()
    ROOT = args.root
    KBPS = args.kbps
    srv = ThreadingHTTPServer(("127.0.0.1", args.port), Handler)
    srv.serve_forever()


if __name__ == "__main__":
    main()