# -*- coding: utf-8 -*-
import os as _os
_HERE = _os.path.dirname(_os.path.abspath(__file__))
_REPO = _os.path.dirname(_HERE)
"""从 LCEDA Pro 工程 JSON(.esch2) 里按几何位置反推网络，输出主控板的网表。
用于核对原理图连线（尤其新增的 24V 电源部分）。
"""
import io, json, math, sys
from collections import defaultdict

SRC = _REPO + r"\02_硬件\PCB\PHM-32A\sch\Schematic1\P1.esch2"
OUT = _REPO + r"\05_记录\临时\eda_netlist.txt"

def parse_line(l):
    out = []
    for pt in l.split("||"):
        pt = pt.strip().rstrip("|").strip()
        if pt:
            try:
                out.append(json.loads(pt))
            except Exception:
                pass
    return out

raw = io.open(SRC, encoding="utf-8", errors="ignore").read().splitlines()
# split into docs
docs = []
cur = None
for i, l in enumerate(raw):
    if l.startswith('{"type":"DOCHEAD"'):
        o = parse_line(l)
        meta = o[1] if len(o) > 1 else {}
        cur = {"docType": meta.get("docType"), "uuid": meta.get("uuid"), "items": [], "start": i}
        docs.append(cur)
    elif cur is not None and i > 0 and '"type":"DOCHEAD"' not in l:
        cur["items"].append(l)

page = None
for d in docs:
    if d["docType"] == "SCH_PAGE":
        page = d
print("docs", len(docs), "page items", len(page["items"]))

# -------- symbols --------
symbols = {}
for d in docs:
    if d["docType"] != "SYMBOL":
        continue
    pins = []   # (id,x,y,rotation,length)
    attrs = defaultdict(dict)
    objs = {}
    for l in d["items"]:
        o = parse_line(l)
        if not o:
            continue
        a = o[0]; b = o[1] if len(o) > 1 else {}
        t = a.get("type")
        if t == "PIN":
            objs[a["id"]] = b
        elif t == "ATTR" and "parentId" in b:
            attrs[b["parentId"]][b.get("key")] = b.get("value")
    for pid, b in objs.items():
        at = attrs.get(pid, {})
        pins.append({"num": at.get("Pin Number"), "name": at.get("Pin Name"),
                     "x": b.get("x"), "y": b.get("y"), "rot": b.get("rotation", 0),
                     "len": b.get("length", 0)})
    symbols[d["uuid"]] = pins

print("symbols", len(symbols))

# -------- page objects --------
comps = {}       # cid -> placement/attrs
wires = []       # list of segments
labels = []      # (x,y,name)
for l in page["items"]:
    o = parse_line(l)
    if not o:
        continue
    a = o[0]; b = o[1] if len(o) > 1 else {}
    t = a.get("type")
    if t == "COMPONENT":
        comps[a["id"]] = b
    elif t == "ATTR" and "parentId" in b:
        pid = b["parentId"]
        if pid in comps:
            comps[pid].setdefault("attrs", {})[b.get("key")] = b.get("value")
    elif t == "LINE":
        if "startX" not in b:
            print("BADLINE", l[:260])
            continue
        wires.append((b["startX"], b["startY"], b["endX"], b["endY"], b.get("lineGroup")))
    elif t == "ATTR" and b.get("key") in ("NET", "Global Net Name"):
        labels.append((b.get("x"), b.get("y"), b.get("value"), b.get("key")))

# Note: some ATTR lines may come before their COMPONENT; do a second pass for attrs
pending = []
# rebuild attrs robustly
attrs_by_parent = defaultdict(dict)
for l in page["items"]:
    o = parse_line(l)
    if len(o) > 1 and o[0].get("type") == "ATTR" and "parentId" in o[1]:
        attrs_by_parent[o[1]["parentId"]][o[1].get("key")] = o[1].get("value")

# -------- transform & pins --------
def rot(px, py, r):
    r = int(round(r)) % 360
    if r == 0: return px, py
    if r == 90: return -py, px
    if r == 180: return -px, -py
    if r == 270: return py, -px
    a = math.radians(r); c, s = math.cos(a), math.sin(a)
    return px*c - py*s, px*s + py*c

pin_pts = []   # (x,y,compdes, num, name)
comps_named = []
for cid, b in comps.items():
    at = attrs_by_parent.get(cid, {})
    des = at.get("Designator")
    if not des:
        continue
    comps_named.append((des, cid, b, at))
    sym = at.get("Symbol")
    pins = symbols.get(sym)
    if pins is None:
        # maybe symbol value is a doc uuid; try find symbol by Device?
        continue
    cx, cy = b.get("x", 0), b.get("y", 0)
    r = b.get("rotation", 0)
    mir = b.get("isMirror", False)
    for p in pins:
        if p["x"] is None:
            continue
        px, py = p["x"], p["y"]
        if mir:
            px = -px
        rx, ry = rot(px, py, r)
        pin_pts.append((cx + rx, cy + ry, des, p["num"], p["name"]))

print("comps", len(comps_named), "pin points", len(pin_pts), "wires", len(wires), "labels", len(labels))

# -------- union find over points (rounded) --------
parent = {}
def find(a):
    while parent.setdefault(a, a) != a:
        parent[a] = parent[parent[a]]; a = parent[a]
    return a
def union(a, b):
    ra, rb = find(a), find(b)
    if ra != rb: parent[ra] = rb

def key(x, y):
    return (round(x * 10), round(y * 10))  # 0.1 unit precision

# wire endpoints union along the same wire
bygroup = defaultdict(list)
for sx, sy, ex, ey, g in wires:
    k1, k2 = key(sx, sy), key(ex, ey)
    union(k1, k2)
    bygroup[g].append((sx, sy, ex, ey))
# polyline continuity: segments in same group share endpoints already unioned by coords

# terminals: pin points, labels, wire endpoints
terms = []
for (x, y, des, num, name) in pin_pts:
    terms.append((x, y, ("PIN", des, num, name)))
for (x, y, val, k) in labels:
    if x is not None:
        terms.append((x, y, ("NET", val)))
for (sx, sy, ex, ey, g) in wires:
    terms.append((sx, sy, ("W",))); terms.append((ex, ey, ("W",)))

# attach terminal key to same coord key
for (x, y, info) in terms:
    find(key(x, y))

def on_segment(px, py, x1, y1, x2, y2, eps=0.35):
    dx, dy = x2 - x1, y2 - y1
    L2 = dx*dx + dy*dy
    if L2 == 0:
        return abs(px - x1) < eps and abs(py - y1) < eps
    t = ((px - x1)*dx + (py - y1)*dy) / L2
    if t < -1e-6 or t > 1 + 1e-6:
        return False
    qx, qy = x1 + t*dx, y1 + t*dy
    return (px - qx)**2 + (py - qy)**2 <= eps*eps

# for each terminal point, if it lies on a wire segment, union
for (x, y, info) in terms:
    k = key(x, y)
    for (sx, sy, ex, ey, g) in wires:
        if on_segment(x, y, sx, sy, ex, ey):
            union(k, key(sx, sy))

# also wire endpoints lying on other wires (T junction)
for (sx, sy, ex, ey, g) in wires:
    for (sx2, sy2, ex2, ey2, g2) in wires:
        if g == g2: continue
        for (px, py) in ((sx, sy), (ex, ey)):
            if on_segment(px, py, sx2, sy2, ex2, ey2):
                union(key(px, py), key(sx2, sy2))

# -------- assemble nets --------
groups = defaultdict(lambda: {"names": set(), "pins": []})
for (x, y, info) in terms:
    r = find(key(x, y))
    if info[0] == "PIN":
        groups[r]["pins"].append("%s.%s(%s)" % (info[1], info[2] if info[2] is not None else "?", info[3] or ""))
    elif info[0] == "NET":
        groups[r]["names"].add(info[1])

out = []
for r, g in groups.items():
    if not g["pins"]:
        continue
    nm = "/".join(sorted(n for n in g["names"] if n)) or "(no name)"
    out.append((nm, sorted(set(g["pins"]))))
out.sort()

with io.open(OUT, "w", encoding="utf-8") as f:
    for nm, pins in out:
        f.write("### %s\n" % nm)
        for p in pins:
            f.write("    " + p + "\n")
print("nets with pins:", len(out), "->", OUT)
# quick view power
for nm, pins in out:
    if any(x.startswith(("U6.", "U8.", "D5.", "D3.", "F1.", "U7.", "U9.", "C26.", "C25.", "R9.", "R10.", "D2.")) for x in pins):
        print("NET", nm, "::", " ; ".join(pins))
