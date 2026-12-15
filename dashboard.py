"""Stream the first 60 SysTick samples of each QEMU run on localhost."""
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path
import subprocess
import sys
from threading import Timer


def trace(mode):
    cmd = "qemu-system-arm -M netduinoplus2 -display none -monitor none -serial null -serial stdio -icount shift=3 -kernel"
    with subprocess.Popen([*cmd.split(), f"build/{mode}.elf"], stdout=subprocess.PIPE) as proc:
        watchdog = Timer(4, proc.kill)
        watchdog.start()
        try:
            for line in proc.stdout:
                if line.startswith(b"@"):
                    yield line[1:].strip()
                if b"FAIL" in line:
                    raise RuntimeError(line)
                if b"PASS preemption" in line or b"PASS inversion" in line:
                    return
            raise RuntimeError("QEMU stopped before PASS")
        finally:
            watchdog.cancel()
            proc.terminate()


class Dashboard(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path == "/":
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.end_headers()
            self.wfile.write(Path("dashboard.html").read_bytes())
        elif self.path in ("/on", "/off"):
            self.send_response(200)
            self.send_header("Content-Type", "text/event-stream")
            self.end_headers()
            for row in trace(self.path[1:]):
                self.wfile.write(b"data: " + row + b"\n\n")
            self.wfile.write(b"data: done\n\n")
        else:
            self.send_error(404)


if __name__ == "__main__":
    if "--test" in sys.argv:
        for mode in ("on", "off"):
            rows = [list(map(int, r.split(b","))) for r in trace(mode)]
            assert [r[0] for r in rows] == list(range(1, 61))
            assert all(0 < r[2] <= 1024 for r in rows)
            assert rows[24][1::2] == ([2, 3] if mode == "on" else [1, 2]), rows[24]
            print("PASS inheritance", mode)
    else:
        print("Open http://127.0.0.1:8070", flush=True)
        HTTPServer(("127.0.0.1", 8070), Dashboard).serve_forever()
