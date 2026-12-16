"""生成 scope v2 帧的 C++ fixture：字节由上游生产路径的编码器产出。

出处：`web/server.py:1950` 用 `ScopeHub(encoder=encode_scope_frame_v2)`，
所以这里 encode 出来的字节 == sidecar 在线上发的字节。
"""

from __future__ import annotations

import json
import sys
from pathlib import Path

from rigplane.scope.models import ScopeWireFrame
from rigplane.web.protocol import SCOPE_V2_HEADER_SIZE, decode_scope_frame_v2, encode_scope_frame_v2

CASES: dict[str, ScopeWireFrame] = {
    # 正常帧：radio 源 / receiver 0 / 带像素
    "kRadioMain": ScopeWireFrame(
        source="radio",
        source_id="ic7610-main",
        receiver=0,
        view_start_hz=13_000_000.0,
        view_end_hz=30_000_000.0,
        coverage_start_hz=14_000_000.0,
        coverage_end_hz=14_300_000.0,
        width=8,
        pixels=bytes([0x00, 0x20, 0x40, 0x60, 0x80, 0xA0, 0xFF, 0x10]),
        out_of_range=False,
        epoch=7,
        seq=70_000,  # > 0xFFFF：钉死 seq 已加宽到 u32
        sent_at_ms=1_700_000_000_123,
    ),
    # 仅元数据：pixels=None（v2 允许不带像素，v1 不行）
    "kMetaOnly": ScopeWireFrame(
        source="radio",
        source_id="ic7610-main",
        receiver=0,
        view_start_hz=13_000_000.0,
        view_end_hz=30_000_000.0,
        coverage_start_hz=14_000_000.0,
        coverage_end_hz=14_300_000.0,
        width=4,
        pixels=None,
        out_of_range=True,
        epoch=3,
        seq=1,
        sent_at_ms=None,
    ),
    # audio_fft 源：无 receiver
    "kAudioFft": ScopeWireFrame(
        source="audio_fft",
        source_id="fft-1",
        receiver=None,
        view_start_hz=0.0,
        view_end_hz=12_000.0,
        coverage_start_hz=0.0,
        coverage_end_hz=12_000.0,
        width=6,
        pixels=bytes([1, 2, 3, 4, 5, 6]),
        out_of_range=False,
        epoch=0,
        seq=0xFFFFFFFF,  # u32 上界
        sent_at_ms=0,
    ),
}


def emit(path: Path) -> None:
    lines = [
        "// SPDX-License-Identifier: AGPL-3.0-or-later",
        "// 由 tools/upstream/make_scope_v2_fixtures.py 生成，勿手改。",
        "// 字节 = rigplane 3.6.5 web/protocol.py:encode_scope_frame_v2 的输出",
        "// （生产发帧路径：web/server.py:1950 ScopeHub(encoder=encode_scope_frame_v2)）",
        "#pragma once",
        "",
        "#include <cstdint>",
        "",
        "namespace radio::spike::fixture {",
        "",
        f"inline constexpr int kScopeV2HeaderSize = {SCOPE_V2_HEADER_SIZE};",
        "",
    ]
    meta = {}
    for name, frame in CASES.items():
        raw = encode_scope_frame_v2(frame)
        back = decode_scope_frame_v2(raw)  # 上游解码器自校验：round-trip 必须成立
        lines.append(f"inline constexpr unsigned char kRaw_{name}[] = {{")
        lines.append("    " + ", ".join(str(b) for b in raw))
        lines.append("};")
        lines.append(f"inline constexpr int kLen_{name} = {len(raw)};")
        lines.append("")
        meta[name] = {
            "len": len(raw),
            "source": back.source,
            "source_id": back.source_id,
            "receiver": back.receiver,
            "width": back.width,
            "pixels": None if back.pixels is None else list(back.pixels),
            "out_of_range": back.out_of_range,
            "epoch": back.epoch,
            "seq": back.seq,
            "sent_at_ms": back.sent_at_ms,
            "view": [back.view_start_hz, back.view_end_hz],
            "coverage": [back.coverage_start_hz, back.coverage_end_hz],
        }
    lines.append("}  // namespace radio::spike::fixture")
    lines.append("")
    path.write_text("\n".join(lines), encoding="utf-8")
    Path(str(path) + ".json").write_text(json.dumps(meta, indent=1), encoding="utf-8")
    for name, m in meta.items():
        print(f"{name}: len={m['len']} seq={m['seq']} recv={m['receiver']} px={'None' if m['pixels'] is None else len(m['pixels'])} oob={m['out_of_range']} sent={m['sent_at_ms']}")


if __name__ == "__main__":
    emit(Path(sys.argv[1]) if len(sys.argv) > 1 else Path("tests/scope_v2_fixture.g.h"))
