"""上游 issue #4352 的复测工装（WO-275 引擎升版 lane）。

一个文件自足：内置最小 rigctld mock（不引上游 tests/fake_rigctld.py，
遵守「不抄 rigplane 代码」的路线 A 边界），拉起 sidecar，轮 /healthz，
把启动 gate 的关键日志原样打出来。

典型用法（两个解释器各跑一次即得 A/B 对照）：

  python gate_probe.py --rigplane-python D:/tmp/rp365/.venv/Scripts/python.exe
  python gate_probe.py --rigplane-python C:/Users/ASUS/python-sdk/python3.13.2/python.exe

退出码：0 = listener 开门（/healthz 有响应）；2 = 超时未开门；3 = 侧进程提前退出。
"""

from __future__ import annotations

import argparse
import http.client
import re
import socket
import socketserver
import subprocess
import sys
import threading
import time
from pathlib import Path

# 最小 rigctld 应答表：命令 -> 响应正文（不含结尾换行）。
# 覆盖 IC-705 profile 在 rigctld 后端下实际会被读到的全部命令。
GET_RESPONSES: dict[str, str] = {
    "f": "14270000",
    "m": "USB\n2400",
    "s": "0\nVFOA",
    "t": "0",
    "v": "VFOA",
    "l RF": "0.500000",
    "l AF": "0.500000",
    "l PREAMP": "0.500000",
    "l ATT": "0.500000",
    "l STRENGTH": "9",
    "l SWR": "0.000000",
    "u NB": "0",
    "u NR": "0",
    "u ANF": "0",
    "u MON": "0",
    "u VOX": "0",
    r"\chk_vfo": "CHKVFO 0",
    r"\get_powerstat": "1",
    r"\get_split_freq": "0",
    r"\get_freq": "14270000",
    r"\get_mode": "USB\n2400",
    r"\get_vfo": "VFOA",
    r"\get_ptt": "0",
}
# 未选 VFO：单接收机没有真值，回主值（这正是 #4352 里被判 critical 的那两条）
VFO_SUFFIXED = {
    "f VFOB": "14270000",
    "m VFOB": "USB\n2400",
    "f VFOA": "14270000",
    "m VFOA": "USB\n2400",
}
MUTATING = ("F", "M", "T", "V", "L", "U", "R", "W", "K", "X", "x")


class _Handler(socketserver.StreamRequestHandler):
    def handle(self) -> None:
        try:
            self._serve_lines()
        except (OSError, socket.timeout):
            # 客户端中途断开（sidecar 被 terminate 时常见），不是判据失败。
            return

    def _serve_lines(self) -> None:
        for raw in self.rfile:
            line = raw.decode("ascii", "replace").strip()
            if not line:
                continue
            server = self.server
            server.seen.append(line)  # type: ignore[attr-defined]
            body = VFO_SUFFIXED.get(line)
            if body is None:
                body = GET_RESPONSES.get(line)
            if body is None:
                head = line.split(maxsplit=1)[0]
                body = "RPRT 0" if head in MUTATING else "RPRT -2"
            self.wfile.write((body + "\n").encode("ascii"))
            if line in ("q", r"\quit"):
                break


class _Server(socketserver.ThreadingTCPServer):
    allow_reuse_address = True
    daemon_threads = True

    def __init__(self, port: int) -> None:
        super().__init__(("127.0.0.1", port), _Handler)
        self.seen: list[str] = []


def serve_mock(server: _Server, stop: threading.Event) -> None:
    def poller() -> None:
        while not stop.is_set():
            time.sleep(0.2)
        server.shutdown()
        server.server_close()

    threading.Thread(target=poller, daemon=True).start()
    server.serve_forever()


def healthz(port: int, timeout: float = 1.5) -> tuple[bool, int, str]:
    try:
        conn = http.client.HTTPConnection("127.0.0.1", port, timeout=timeout)
        conn.request("GET", "/healthz")
        resp = conn.getresponse()
        body = resp.read().decode("utf-8", "replace")[:160]
        conn.close()
        return True, resp.status, body
    except OSError as exc:
        return False, 0, type(exc).__name__


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument(
        "--rigplane-python",
        default=sys.executable,
        help="装有目标 rigplane 版本的解释器",
    )
    ap.add_argument("--control-port", type=int, default=14532)
    ap.add_argument("--web-port", type=int, default=18490)
    ap.add_argument("--max-seconds", type=float, default=60.0)
    ap.add_argument("--model", default="IC-705")
    ap.add_argument("--backend", default="rigctld")
    ap.add_argument("--log", default="gate-probe.log")
    args = ap.parse_args()

    probe = subprocess.run(  # noqa: S603
        [args.rigplane_python, "-c", "import importlib.metadata as m; print(m.version('rigplane'))"],
        capture_output=True,
        text=True,
        check=False,
    )
    ver = (probe.stdout or "?").strip() or "?"
    print(f"[env] target rigplane {ver} @ {args.rigplane_python}", flush=True)

    mock = _Server(args.control_port)
    stop = threading.Event()
    threading.Thread(target=serve_mock, args=(mock, stop), daemon=True).start()
    time.sleep(1.0)
    print(f"[mock] rigctld on 127.0.0.1:{args.control_port}", flush=True)

    cmd = [
        args.rigplane_python,
        "-m",
        "rigplane",
        "--backend",
        args.backend,
        "--host",
        "127.0.0.1",
        "--control-port",
        str(args.control_port),
        "--model",
        args.model,
        "web",
        "--listen",
        "127.0.0.1",
        "--port",
        str(args.web_port),
    ]
    print("[cmd] " + " ".join(cmd), flush=True)
    log_path = Path(args.log).resolve()
    with log_path.open("wb") as logf:
        proc = subprocess.Popen(cmd, stdout=logf, stderr=subprocess.STDOUT)  # noqa: S603
        opened_at: float | None = None
        detail = ""
        started = time.monotonic()
        rc: int | None = None
        while time.monotonic() - started < args.max_seconds:
            rc = proc.poll()
            if rc is not None:
                break
            ok, status, body = healthz(args.web_port)
            if ok:
                opened_at = time.monotonic() - started
                detail = f"{status} {body}"
                break
            time.sleep(1.0)
        stop.set()
        proc.terminate()
        try:
            proc.wait(timeout=10)
        except subprocess.TimeoutExpired:
            proc.kill()

    text = log_path.read_text(encoding="utf-8", errors="replace")
    stuck: list[str] = []
    for line in text.splitlines():
        if "still waiting on" in line:
            m = re.search(r"still waiting on (.+)", line)
            if m:
                stuck = [s.strip() for s in m.group(1).split(",")]
    complete = "acquisition complete" in text
    print(
        f"[result] listener_opened={opened_at is not None} after={opened_at and round(opened_at, 2)}s {detail}",
        flush=True,
    )
    print(f"[gate] acquisition_complete_log_line={complete}", flush=True)
    print(f"[gate] last stuck paths ({len(stuck)}): {', '.join(stuck[:8])}", flush=True)
    print(f"[mock] commands answered: {len(set(mock.seen))} distinct", flush=True)
    tail = [ln for ln in text.splitlines() if ln.strip()][-4:]
    print("---- sidecar log tail ----", flush=True)
    for ln in tail:
        print("  " + ln[:200], flush=True)

    if rc is not None and opened_at is None:
        print(f"[fail] sidecar exited early rc={rc}", flush=True)
        return 3
    return 0 if opened_at is not None else 2


if __name__ == "__main__":
    raise SystemExit(main())
