# -*- coding: utf-8 -*-
"""Generate TASKBAR_* v1.6 test vectors and append to docs/protocol/test-vectors.json.

Run:  python -I tools/gen_taskbar_vectors.py
Idempotent: replaces vectors whose name starts with "taskbar_" then appends fresh ones.
"""
import json
import io
import os

HERE = os.path.dirname(os.path.abspath(__file__))
PATH = os.path.join(HERE, "..", "docs", "protocol", "test-vectors.json")


def frame(msg_type, seq, payload):
    assert len(payload) <= 4096
    return bytes([len(payload) & 0xFF, (len(payload) >> 8) & 0xFF, msg_type, seq]) + payload


def u64(v):
    return v.to_bytes(8, "little")


# iconId: fixed 16-byte pattern (MD5-like) used across vectors
ICON = bytes.fromhex("0123456789abcdef0123456789abcdef")
ICON2 = bytes.fromhex("aabbccddeeff00112233445566778899")

def item(ident, state, icon, title):
    t = title.encode("utf-8")
    assert len(t) <= 60
    return u64(ident) + bytes([state]) + icon + bytes([len(t)]) + t


vecs = []

# 1) SYNC snapshot: 2 windows (foreground + minimized)
payload = bytes([2]) + item(0x00010204, 2, ICON, "Notepad") + item(0x00010205, 1, ICON, "Explorer")
vecs.append(("taskbar_sync_snapshot",
             "TASKBAR_SYNC count=2 前台窗口 0x10204 state=2 title=Notepad + 最小化窗口 0x10205 state=1 title=Explorer（同一 iconId）",
             frame(0x27, 0x2A, payload)))

# 2) SYNC pinned-not-running
payload = bytes([1]) + item(0x1122334455667788, 3, ICON2, "Paint")
vecs.append(("taskbar_sync_pinned",
             "TASKBAR_SYNC count=1 固定未运行项 id=0x1122334455667788 state=3 title=Paint",
             frame(0x27, 0x2B, payload)))

# 3-5) ACTION activate / close / launch
vecs.append(("taskbar_action_activate",
             "TASKBAR_ACTION id=0x10204 action=1 ACTIVATE",
             frame(0x28, 0x2C, u64(0x00010204) + bytes([1]))))
vecs.append(("taskbar_action_close",
             "TASKBAR_ACTION id=0x10205 action=2 CLOSE",
             frame(0x28, 0x2D, u64(0x00010205) + bytes([2]))))
vecs.append(("taskbar_action_launch",
             "TASKBAR_ACTION id=0x1122334455667788 action=3 LAUNCH",
             frame(0x28, 0x2E, u64(0x1122334455667788) + bytes([3]))))

# 6) ICON_REQ
vecs.append(("taskbar_icon_req",
             "TASKBAR_ICON_REQ iconId=0123456789abcdef0123456789abcdef",
             frame(0x29, 0x2F, ICON)))

# 7) ICON single frame FIN (PNG magic as data)
data = bytes.fromhex("89504e470d0a1a0a")
vecs.append(("taskbar_icon_single_fin",
             "TASKBAR_ICON iconId=…0123456789abcdef flags=FIN data=PNG magic 8B（单帧传输）",
             frame(0x2A, 0x30, ICON + bytes([0x01]) + data)))

# 8-9) ICON two-frame chunk (non-FIN first, FIN second)
d1 = bytes.fromhex("0000000d49484452")
d2 = bytes.fromhex("49454e44ae426082")
vecs.append(("taskbar_icon_chunk_first",
             "TASKBAR_ICON 分帧第 1 帧 flags=0 非 FIN data=IHDR 头 8B（同一 iconId）",
             frame(0x2A, 0x31, ICON + bytes([0x00]) + d1)))
vecs.append(("taskbar_icon_chunk_fin",
             "TASKBAR_ICON 分帧第 2 帧 flags=FIN data=IEND 尾 8B（同一 iconId，累积至 FIN 结束）",
             frame(0x2A, 0x32, ICON + bytes([0x01]) + d2)))

with io.open(PATH, "r", encoding="utf-8") as f:
    doc = json.load(f)

old = [v for v in doc["vectors"] if not v["name"].startswith("taskbar_")]
for name, desc, frame_bytes in vecs:
    old.append({"name": name, "desc": desc, "hex": frame_bytes.hex()})
doc["vectors"] = old

with io.open(PATH, "w", encoding="utf-8", newline="\n") as f:
    json.dump(doc, f, ensure_ascii=False, indent=2)
    f.write("\n")

print("total vectors:", len(doc["vectors"]))
for name, desc, fb in vecs:
    print(name, "->", fb.hex())
