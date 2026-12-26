# -*- coding: utf-8 -*-
import os as _os
_HERE = _os.path.dirname(_os.path.abspath(__file__))
_REPO = _os.path.dirname(_HERE)
"""LCEDA .esch2 → 几何网表（v2：NET 通过 parentId=wireId 附着；Global Net Name 来自 Power flag）。"""
import io, json, math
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
docs = []
cur = None
for i, l in enumerate(raw):
    if l.startswith('{"type":"DOCHEAD"'):
        o = parse_line(l)
        meta = o[1] if len(o) > 1 else {}
        cur = {"docType": meta.get("docType"), "uuid": meta.get("uuid"), "items": []}
        docs.append(cur)
    elif cur is not None:
        cur["items"].append(l)

page = [d for d in docs if d["docType"] == "SCH_PAGE"][0]

# ---- symbols ----
symbols = {}
for d in docs:
    if d["docType"] != "SYMBOL":
        continue
    pins_obj = {}
    attrs = defaultdict(dict)
    for l in d["items"]:
        o = parse_line(l)
        if not o:
            continue
        a = o[0]; b = o[1] if len(o) > 1 else {}
        if a.get("type") == "PIN":
            pins_obj[a["id"]] = b
        elif a.get("type") == "ATTR" and "parentId" in b:
            attrs[b["parentId"]][b.get("key")] = b.get("value")
    pins = []
    for pid, b in pins_obj.items():
        at = attrs.get(pid, {})
        pins.append({"num": at.get("Pin Number"), "name": at.get("Pin Name"),
                     "x": b.get("x"), "y": b.get("y")})
    symbols[d["uuid"]] = pins

# ---- page objects ----
comps = {}
wires = []
for l in page["items"]:
    o = parse_line(l)
    if not o:
        continue
    a = o[0]; b = o[1] if len(o) > 1 else {}
    t = a.get("type")
    if t == "COMPONENT":
        comps[a["id"]] = b
    elif t == "LINE" and "startX" in b:
        wires.append((b["startX"], b["startY"], b["endX"], b["endY"], b.get("lineGroup")))
    elif t == "ATTR" and "parentId" in b:
        pass

attrs_by_parent = defaultdict(dict)
for l in page["items"]:
    o = parse_line(l)
    if len(o) > 1 and o[0].get("type") == "ATTR" and "parentId" in o[1]:
        attrs_by_parent[o[1]["parentId"]][o[1].get("key")] = o[1].get("value")


def rot(px, py, r):
    r = int(round(r)) % 360
    if r == 0: return px, py
    if r == 90: return -py, px
    if r == 180: return -px, -py
    if r == 270: return py, -px
    a = math.radians(r); c, s = math.cos(a), math.sin(a)
    return px * c - py * s, px * s + py * c


pin_terms = []   # (x,y,des,num,name)
net_terms = []   # (x,y,name)  Global Net Name flags
comp_ok = 0
for cid, b in comps.items():
    at = attrs_by_parent.get(cid, {})
    sym = at.get("Symbol")
    pins = symbols.get(sym)
    if not pins:
        # power flag may use Device symbol not in Symbol attr; skip
        continue
    des = at.get("Designator")
    gname = at.get("Global Net Name")
    cx, cy = b.get("x", 0), b.get("y", 0)
    r = b.get("rotation", 0)
    for p in pins:
        if p["x"] is None:
            continue
        px, py = p["x"], p["y"]
        rx, ry = rot(px, py, r)
        X, Y = cx + rx, cy + ry
        if des:
            pin_terms.append((X, Y, des, p["num"], p["name"]))
        elif gname:
            net_terms.append((X, Y, gname))
        elif "Ground-GND" in str(b.get("attrs", {}).get("DeviceName", "")):
            net_terms.append((X, Y, "GND"))
    if des:
        comp_ok += 1

print("comps with pins:", comp_ok, "pin terms", len(pin_terms), "net flag terms", len(net_terms), "wire segs", len(wires))

# wire-name mapping: NET attr parentId == wire id
wire_net = {}
for wid, at in attrs_by_parent.items():
    if "NET" in at and at["NET"]:
        wire_net[wid] = at["NET"]

# ---- union find ----
parent = {}
def find(a):
    parent.setdefault(a, a)
    while parent[a] != a:
        parent[a] = parent[parent[a]]; a = parent[a]
    return a
def union(a, b):
    ra, rb = find(a), find(b)
    if ra != rb: parent[ra] = rb
def K(x, y):
    return (round(x * 10), round(y * 10))

wires_by_id = defaultdict(list)
for sx, sy, ex, ey, g in wires:
    union(K(sx, sy), K(ex, ey))
    wires_by_id[g].append((sx, sy, ex, ey))

def on_seg(px, py, x1, y1, x2, y2, eps=0.35):
    dx, dy = x2 - x1, y2 - y1
    L2 = dx * dx + dy * dy
    if L2 == 0:
        return abs(px - x1) < eps and abs(py - y1) < eps
    t = ((px - x1) * dx + (py - y1) * dy) / L2
    if t < -1e-6 or t > 1 + 1e-6:
        return False
    qx, qy = x1 + t * dx, y1 + t * dy
    return (px - qx) ** 2 + (py - qy) ** 2 <= eps * eps

all_terms = []
for (x, y, des, num, name) in pin_terms:
    all_terms.append((x, y))
for (x, y, nm) in net_terms:
    all_terms.append((x, y))
for (sx, sy, ex, ey, g) in wires:
    all_terms.append((sx, sy)); all_terms.append((ex, ey))

# terminals on wires
for (x, y) in all_terms:
    for (sx, sy, ex, ey, g) in wires:
        if on_seg(x, y, sx, sy, ex, ey):
            union(K(x, y), K(sx, sy))

# ---- names & pins per root ----
root = {}
for (x, y, des, num, name) in pin_terms:
    root.setdefault(find(K(x, y)), {"names": set(), "pins": []})["pins"].append((des, num, name))
for (x, y, nm) in net_terms:
    root.setdefault(find(K(x, y)), {"names": set(), "pins": []})["names"].add(nm)
for wid, nm in wire_net.items():
    segs = wires_by_id.get(wid, [])
    if segs:
        sx, sy = segs[0][0], segs[0][1]
        root.setdefault(find(K(sx, sy)), {"names": set(), "pins": []})["names"].add(nm)

lines_out = []
for r, g in root.items():
    if not g["pins"]:
        continue
    nm = "/".join(sorted(n for n in g["names"] if n)) or "(unnamed)"
    pins_s = sorted(set("%s.%s(%s)" % (d, n if n is not None else "?", pn or "") for d, n, pn in g["pins"]))
    lines_out.append((nm, pins_s))
lines_out.sort()
with io.open(OUT, "w", encoding="utf-8") as f:
    for nm, pins_s in lines_out:
        f.write("### " + nm + "\n    " + "  ".join(pins_s) + "\n")
print("nets:", len(lines_out), "->", OUT)

for nm, pins_s in lines_out:
    if any(p.startswith(("U6.", "U8.", "D5.", "D3.", "F1.", "U7.", "U9.", "C26.", "C25.", "R9.", "R10.", "D2.")) for p in pins_s):
        print("NET", nm, "::", "  ".join(pins_s))
