"""门控探针用的假 Jellyfin：只做一件事——把收到的每一个请求写进日志。

存在意义是提供「可证伪的对照组」：如果关库与开库都只看到 0 请求，
那 0 不能证明门控生效，只说明探针看不见东西。
"""
import http.server
import socketserver
import sys
import json
import time

port = int(sys.argv[1])
log_path = sys.argv[2]


class Handler(http.server.BaseHTTPRequestHandler):
    def _record(self):
        with open(log_path, "a", encoding="utf-8") as f:
            f.write("%s %s %s\n" % (time.strftime("%H:%M:%S"), self.command, self.path))

    def _reply(self):
        self._record()
        body = json.dumps({"ServerName": "probe", "Version": "10.8.7"}).encode()
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    do_GET = _reply
    do_POST = _reply
    do_HEAD = _reply

    def log_message(self, *args):
        pass


socketserver.TCPServer.allow_reuse_address = True
with socketserver.TCPServer(("127.0.0.1", port), Handler) as server:
    server.serve_forever()