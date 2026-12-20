"""W7.4 只读工装：比对 b20 与目标版本的 rigplane，核对两处移植表的出处是否仍然成立。

只做只读比对并打印结论，不写仓内任何文件。判据见 tools/upstream/README.md。

  python tools/upstream/toml_probe.py \
      --b20 "C:/Users/ASUS/python-sdk/python3.13.2/Lib/site-packages/rigplane" \
      --new "D:/tmp/rp365/.venv/Lib/site-packages/rigplane"

退出码：0 = 两版都能读到且比对完成；1 = 路径/解析不成立（不可当作"已核对"）。
"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

# set_mode_dialog.cpp 里 kPresets 的 (group, item, 名称)
PRESETS = [
    (0x00, 0x45, "Quick SPLIT"),
    (0x00, 0x89, "REF Adjust"),
    (0x01, 0x31, "CI-V Transceive"),
    (0x01, 0x16, "USB MOD Level"),
    (0x01, 0x17, "LAN MOD Level"),
    (0x01, 0x18, "DATA OFF MOD"),
    (0x01, 0x19, "DATA MOD"),
    (0x01, 0x65, "System Date"),
    (0x01, 0x66, "System Time"),
    (0x01, 0x70, "UTC Offset"),
    (0x02, 0x52, "Dot/Dash Ratio"),
    (0x03, 0x57, "NB Depth"),
    (0x03, 0x58, "NB Width"),
    (0x03, 0x59, "VOX Delay"),
]


def sections(toml_text: str) -> list[str]:
    return [ln.strip() for ln in toml_text.splitlines() if ln.startswith("[")]


def address_hits(text: str, group: int, item: int) -> list[str]:
    """找 (group,item) 的同地址字面：0xNN 0xNN / NNMM / "nnmm" / 0xNNMM。"""
    found = []
    for pat in (
        rf"0x{group:02X}\s+0x{item:02X}",
        rf"\b{group:02X}\s?{item:02X}\b",
        rf"0x{group:02X}{item:02X}",
        rf'"{group:02x}{item:02x}"',
        rf"\b{group:02d}\s?{item:02d}\b",
    ):
        for m in re.finditer(pat, text, re.IGNORECASE):
            found.append(f"L{text.count(chr(10), 0, m.start()) + 1}:{m.group(0)}")
    return sorted(set(found))[:2]


def signature(path: Path, name: str) -> list[str]:
    """取 def 到右括号为止的签名行（函数体不参与比较，只看接口形状）。"""
    lines = path.read_text(encoding="utf-8").splitlines()
    for i, ln in enumerate(lines):
        if ln.startswith(f"def {name}") or ln.startswith(f"async def {name}"):
            out = [ln]
            for nxt in lines[i + 1 :]:
                out.append(nxt)
                if nxt.strip().startswith(")"):
                    break
            return out
    return []


def body_marker(path: Path, name: str) -> str:
    """函数体里的形状线索（例如 bytearray(N) / layout.record_length）。"""
    text = path.read_text(encoding="utf-8")
    i = text.find(f"def {name}")
    if i < 0:
        return "函数不存在"
    seg = text[i : i + 4000]
    marks = []
    for pat in (r"bytearray\(\d+\)", r"layout\.record_length", r"_MEMORY_BLOCK_LEN", r"copies"):
        m = re.search(pat, seg)
        if m:
            marks.append(m.group(0))
    return " ".join(marks) or "未见形状标记"


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--b20", required=True)
    ap.add_argument("--new", required=True)
    args = ap.parse_args()

    for tag, root in (("b20", args.b20), ("new", args.new)):
        if not Path(root).is_dir():
            print(f"[{tag}] 路径不存在：{root}", file=sys.stderr)
            return 1

    tb = Path(args.b20) / "rigs" / "ic705.toml"
    tn = Path(args.new) / "rigs" / "ic705.toml"
    mb = Path(args.b20) / "commands" / "memory.py"
    mn = Path(args.new) / "commands" / "memory.py"
    for p in (tb, tn, mb, mn):
        if not p.exists():
            print(f"[missing] {p}", file=sys.stderr)
            return 1

    stb, stn = tb.read_text(encoding="utf-8"), tn.read_text(encoding="utf-8")
    sec_b, sec_n = sections(stb), sections(stn)
    print(f"=== ic705.toml ===")
    print(f"  行数 {len(stb.splitlines())} → {len(stn.splitlines())}")
    print(f"  顶层节 {len(sec_b)} → {len(sec_n)}")
    print(f"  新增节 {sorted(set(sec_n) - set(sec_b))}")
    print(f"  移除节 {sorted(set(sec_b) - set(sec_n)) or '无'}")

    ok = 0
    for g, i, name in PRESETS:
        hb, hn = address_hits(stb, g, i), address_hits(stn, g, i)
        if hb and hn:
            ok += 1
        print(f"  [{'OK ' if hb and hn else 'MISS'}] {g:02X} {i:02X} {name:16s} b20={hb[:1]} new={hn[:1]}")
    print(f"  菜单预设命中 {ok}/{len(PRESETS)}（两侧都有同地址证据才算）")
    print(f"  存在 [menu] 节? {any('menu' in s.lower() for s in sec_n)}")

    print("=== commands/memory.py: build_memory_contents_set ===")
    sb, sn = signature(mb, "build_memory_contents_set"), signature(mn, "build_memory_contents_set")
    print(f"  b20  签名 {len(sb)} 行；形状：{body_marker(mb, 'build_memory_contents_set')}")
    print(f"  new  签名 {len(sn)} 行；形状：{body_marker(mn, 'build_memory_contents_set')}")
    added = [ln.strip() for ln in sn if ln.strip() not in [x.strip() for x in sb]]
    print(f"  new 多出的参数/行：{added}")
    layout = re.search(r"\[memory\.write_layout\].*?(?=^\[)", stn, re.S | re.M)
    if layout:
        kv = re.findall(r"^(record_length|copies|clear|default_tone_centihz)\s*=\s*(.+?)\s*(?:#.*)?$",
                        layout.group(0), re.MULTILINE)
        print(f"  new [memory.write_layout]：{dict(kv)}")
        fields = re.findall(r'\{ field = "(\w+)", offset = (\d+), length = (\d+)', layout.group(0))
        print(f"  字段表 {len(fields)} 项：{[f[0] for f in fields]}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
