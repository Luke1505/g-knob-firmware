import os
import subprocess
import sys
import threading
import unittest
import urllib.parse
from http.server import BaseHTTPRequestHandler, HTTPServer

SCRIPT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "ha-setup.py")


class HaSetupTest(unittest.TestCase):
    def test_sends_input_without_printing_token(self):
        seen = {}

        class Handler(BaseHTTPRequestHandler):
            def do_POST(self):
                seen["path"] = self.path
                seen["form"] = urllib.parse.parse_qs(self.rfile.read(int(self.headers["Content-Length"])).decode())
                self.send_response(200)
                self.end_headers()
                self.wfile.write(b"ok")

            def log_message(self, *args):
                pass

        server = HTTPServer(("127.0.0.1", 0), Handler)
        threading.Thread(target=server.handle_request, daemon=True).start()
        run = subprocess.run([sys.executable, "-B", SCRIPT, f"127.0.0.1:{server.server_port}"],
                             input="https://ha.example.test\nlight.a cover.b\nfake_token_0123456789\n",
                             capture_output=True, text=True, timeout=30, start_new_session=True)
        server.server_close()
        self.assertEqual(run.returncode, 0, run.stderr)
        self.assertEqual(seen["path"], "/ha")
        self.assertEqual(seen["form"], {"url": ["https://ha.example.test"], "entities": ["light.a cover.b"],
                                        "token": ["fake_token_0123456789"]})
        self.assertNotIn("0123456789", run.stdout)


if __name__ == "__main__":
    unittest.main()
