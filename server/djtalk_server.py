"""Prototype HTTP server for Aladeng V7K ZMAEE / DJTalk endpoints.

Implements the baseline JSON endpoints observed in E:\\zmaee\\register.dat,
GetCmdData.ini, and backup_v7k.bin (0x23af18..0x24928c), and logs every
incoming request so new/voice endpoints can be captured verbatim.
"""
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
import sys
import time


class DJTalkHandler(BaseHTTPRequestHandler):
    def _send_json(self, obj: dict, code: int = 200) -> None:
        body = (json.dumps(obj, separators=(",", ":")) + "\n").encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def _handle(self) -> None:
        length = int(self.headers.get("Content-Length", "0") or 0)
        raw = self.rfile.read(length) if length > 0 else b""
        print(f"[{time.strftime('%H:%M:%S')}] {self.command} {self.path} body={raw!r}", flush=True)

        if self.path.startswith("/dev_manage/watch/register"):
            self._send_json({
                "deviceid": "v7k_custom_01",
                "is_bind": "1",
                "qrcode_url": "",
                "qrcode_url_data": f"http://{self.headers.get('Host', '127.0.0.1')}/watch/x/d.htm?u=100001&c=1234",
                "result": "1",
                "token": "custom_tok",
                "userid": "100001",
                "verify_code": "1234",
                "width": "41",
            })
        elif self.path.startswith("/dev_manage/watch/login"):
            self._send_json({"result": "1", "token": "custom_tok", "userid": "100001"})
        elif self.path.startswith("/app_manage/watch/get_cmd"):
            self._send_json({
                "app_cmd": [],
                "app_priority": [],
                "firewall_switch": "0",
                "priority_version": "0",
                "result": "1",
                "watch_userid": 100001,
            })
        elif self.path.startswith("/time/watch/sync_time"):
            self._send_json({"result": "1", "time": int(time.time())})
        elif self.path.startswith("/course_list/watch/get_forbidden"):
            self._send_json({"result": "1", "list": []})
        else:
            self._send_json({"result": "1"})

    def do_GET(self) -> None:
        self._handle()

    def do_POST(self) -> None:
        self._handle()


def main() -> None:
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 9022
    srv = HTTPServer(("0.0.0.0", port), DJTalkHandler)
    print(f"DJTalk prototype server listening on 0.0.0.0:{port}", flush=True)
    srv.serve_forever()


if __name__ == "__main__":
    main()
