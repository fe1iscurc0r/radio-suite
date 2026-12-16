"""上游 /api/v1/ws 契约探针（WO-275 §17 W7.3）。

按 spike 的 ws 通路逐条验：不发 subscribe（3.6.5 已无此命令）、从 hello 取
proto/version/capabilities；用 response 的 id 关联测 PTT 往返。

  python tools/upstream/ws_probe.py --rigplane-python <装有目标 rigplane 的解释器>
"""

from __future__ import annotations

import argparse
import asyncio
import json
import subprocess
import sys
import threading
import time
from pathlib import Path

GATE_DIR = Path(__file__).resolve().parent


def serve_mock(port: int, stop: threading.Event) -> None:
    sys.path.insert(0, str(GATE_DIR))
    import gate_probe

    srv = gate_probe._Server(port)  # noqa: SLF001
    gate_probe.serve_mock(srv, stop)


async def drive(web_port: int) -> int:
    import aiohttp

    hello: dict = {}
    rtt: list[float] = []
    types: dict[str, int] = {}
    async with aiohttp.ClientSession() as sess:
        async with sess.ws_connect(f"ws://127.0.0.1:{web_port}/api/v1/ws") as ws:
            # 1) hello：连上应自动收到，不需要任何客户端动作
            deadline = time.monotonic() + 8
            while time.monotonic() < deadline and not hello:
                try:
                    msg = await ws.receive(timeout=2.0)
                except asyncio.TimeoutError:
                    continue
                if msg.type != 1:
                    continue
                obj = json.loads(msg.data)
                types[obj.get("type", "?")] = types.get(obj.get("type", "?"), 0) + 1
                if obj.get("type") == "hello":
                    hello = obj

            # 2) PTT：与 onPttClicked 同形状（id=p1，params={"state":true}）
            sent = time.monotonic()
            await ws.send_str(json.dumps(
                {"type": "cmd", "id": "p1", "name": "ptt", "params": {"state": True}}
            ))
            end = time.monotonic() + 6
            got_ptt_reply = None
            while time.monotonic() < end:
                try:
                    msg = await ws.receive(timeout=1.0)
                except asyncio.TimeoutError:
                    continue
                except Exception:  # noqa: BLE001
                    break
                if msg.type == 1:
                    obj = json.loads(msg.data)
                    kind = obj.get("type", "?")
                    types[kind] = types.get(kind, 0) + 1
                    if kind == "response" and obj.get("id") == "p1":
                        rtt.append((time.monotonic() - sent) * 1000.0)
                        got_ptt_reply = obj
                        await ws.send_str(json.dumps(
                            {"type": "cmd", "id": "p2", "name": "ptt", "params": {"state": False}}
                        ))
                        break
                elif msg.type in (255, 8):
                    break

    caps = hello.get("capabilities") or []
    print(f"[hello] proto={hello.get('proto')} version={hello.get('version')} "
          f"radio={hello.get('radio')} radio_ready={hello.get('radio_ready')} caps={len(caps)}", flush=True)
    print(f"[hello] capabilities[:12] = {list(caps)[:12]}", flush=True)
    print(f"[ptt]   reply={json.dumps(got_ptt_reply)[:160] if got_ptt_reply else 'NONE'}", flush=True)
    print(f"[ptt]   RTT = {round(rtt[0], 1) if rtt else 'n/a'} ms（指标 3 的可用测量源）", flush=True)
    print(f"[ws]    消息类型计数 = {types}", flush=True)
    ok = bool(hello) and rtt and got_ptt_reply and got_ptt_reply.get("ok")
    print(f"[verdict] ws 通路可用（无需 subscribe）= {bool(ok)}", flush=True)
    return 0 if ok else 2


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--rigplane-python", default=sys.executable)
    ap.add_argument("--control-port", type=int, default=14562)
    ap.add_argument("--web-port", type=int, default=18522)
    ap.add_argument("--log", default="ws-probe.log", help="sidecar 日志落点")
    args = ap.parse_args()

    stop = threading.Event()
    threading.Thread(target=serve_mock, args=(args.control_port, stop), daemon=True).start()
    time.sleep(1.0)
    cmd = [
        args.rigplane_python, "-m", "rigplane", "--backend", "rigctld",
        "--host", "127.0.0.1", "--control-port", str(args.control_port),
        "--model", "IC-705", "web", "--listen", "127.0.0.1", "--port", str(args.web_port),
    ]
    log = Path(args.log)
    proc = subprocess.Popen(cmd, stdout=open(log, "wb"), stderr=subprocess.STDOUT)  # noqa: SIM115, S603
    try:
        import urllib.request

        for i in range(50):
            time.sleep(1)
            try:
                with urllib.request.urlopen(f"http://127.0.0.1:{args.web_port}/healthz", timeout=2) as r:
                    if r.status == 200:
                        print(f"[web] up after {i + 1}s", flush=True)
                        break
            except OSError:
                if proc.poll() is not None:
                    return 4
        else:
            print("[web] never up", flush=True)
            return 4
        return asyncio.run(drive(args.web_port))
    finally:
        stop.set()
        proc.terminate()
        try:
            proc.wait(timeout=10)
        except subprocess.TimeoutExpired:
            proc.kill()


if __name__ == "__main__":
    raise SystemExit(main())
