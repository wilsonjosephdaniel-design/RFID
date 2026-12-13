"""Bench wiring: POE-ETH-8DI-8DO + Relay-6CH + DIHOOL + JUTAI. python3 bench_wiring.py -> bench_wiring.svg"""
W, H = 1700, 1100
o = []
C = {"RD": "#d32f2f", "BK": "#1b1b1b", "BN": "#8d5524", "BU": "#1e63c9", "GN": "#2e9e3e",
     "WH": "#9aa3ab", "YE": "#e6b800", "OR": "#f08c00", "PU": "#7b3fbf"}
def t(x, y, s, sz=14, w="normal", a="start", c="#1d232a"):
    o.append(f'<text x="{x}" y="{y}" font-size="{sz}" font-weight="{w}" text-anchor="{a}" fill="{c}" font-family="Segoe UI,Arial,sans-serif">{s}</text>')
def box(x, y, w, h, title, sub="", fill="#f3f6f8"):
    o.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="8" fill="{fill}" stroke="#2b3640" stroke-width="2"/>')
    o.append(f'<rect x="{x}" y="{y}" width="{w}" height="30" rx="8" fill="#26323d"/><rect x="{x}" y="{y+20}" width="{w}" height="10" fill="#26323d"/>')
    t(x + 10, y + 21, title, 15, "bold", c="#fff")
    if sub: t(x + 10, y + 50, sub, 12, c="#55606a")
def term(x, y, lab=None, pos="above", fill="#e9eef2"):
    o.append(f'<circle cx="{x}" cy="{y}" r="7" fill="{fill}" stroke="#2b3640" stroke-width="1.6"/>')
    if lab:
        dx, dy, a = {"above": (0, -13, "middle"), "below": (0, 25, "middle"), "left": (-12, 5, "end"), "right": (12, 5, "start")}[pos]
        t(x + dx, y + dy, lab, 12, "bold", a)
def wire(pts, col, label=None, at=0, dash=False):
    d = " ".join(f"{x},{y}" for x, y in pts)
    da = ' stroke-dasharray="8 6"' if dash else ""
    if col == "WH":
        o.append(f'<polyline points="{d}" fill="none" stroke="#5b636b" stroke-width="5.5" stroke-linejoin="round"{da}/>')
        o.append(f'<polyline points="{d}" fill="none" stroke="#ffffff" stroke-width="3" stroke-linejoin="round"{da}/>')
    else:
        o.append(f'<polyline points="{d}" fill="none" stroke="{C[col]}" stroke-width="4" stroke-linejoin="round"{da}/>')
    if label:
        (x1, y1), (x2, y2) = pts[at], pts[at + 1]
        mx, my = (x1 + x2) / 2, (y1 + y2) / 2
        o.append(f'<rect x="{mx-26}" y="{my-11}" width="52" height="20" rx="4" fill="#fffbe8" stroke="#8a6d00"/>')
        t(mx, my + 5, label, 11, "bold", "middle")
def dot(x, y, c="#1b1b1b"):
    o.append(f'<circle cx="{x}" cy="{y}" r="6" fill="{c}"/>')
def note(x, y, w, title, lines, fill="#fff8e6", stroke="#d9a400"):
    h = 34 + 19 * len(lines)
    o.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="8" fill="{fill}" stroke="{stroke}" stroke-width="1.5"/>')
    t(x + 12, y + 22, title, 14, "bold")
    for i, l in enumerate(lines): t(x + 12, y + 44 + i * 19, l, 12.5)

o.append(f'<rect width="{W}" height="{H}" fill="#ffffff"/>')
t(30, 40, "Bench wiring - dock door test (door04)", 24, "bold")
t(30, 64, "POE-ETH-8DI-8DO (brain, PoE powered) → RS485 → Relay-6CH (lights + reader).  Crossing wires without a dot are NOT connected.", 13.5, c="#55606a")

# ---- 12 V supply and buses
PY, NY = 1010, 1045
box(30, 960, 200, 120, "12 V DC supply", "for sensors + relay board")
term(230, PY, "+V", "left"); term(230, NY, "−V", "left")
wire([(237, PY), (1660, PY)], "RD"); wire([(237, NY), (1660, NY)], "BK")
t(250, PY - 8, "+12 V bus", 12, "bold", c=C["RD"]); t(250, NY + 20, "0 V bus", 12, "bold")

# ---- POE board
bx, by = 400, 300
box(bx, by, 680, 320, "K1  Waveshare ESP32-S3-POE-ETH-8DI-8DO", "fw 2.1.0 · IP 192.168.1.218 · powered by PoE")
t(bx + 20, by + 80, "PoE jack ← Ethernet from PoE switch (power + network)", 13)
t(bx + 20, by + 100, "USB-C: only for flashing (unplug when testing)", 13, c="#55606a")
o.append(f'<rect x="{bx+130}" y="{by+215}" width="530" height="22" rx="4" fill="#dfe7de"/>')
t(bx + 395, by + 231, "Digital Inputs", 13, "bold", "middle")
labs = ["COM", "GND", "8", "7", "6", "5", "4", "3", "2", "1"]
X = {l: bx + 160 + i * 52 for i, l in enumerate(labs)}
for l in labs:
    term(X[l], by + 320, None, fill="#ffe9a8" if l in ("COM", "1", "2") else "#e9eef2")
    t(X[l], by + 290, l, 13, "bold", "middle")
o.append(f'<rect x="{bx+600}" y="{by+120}" width="70" height="60" rx="5" fill="#d0d6db"/>')
t(bx + 635, by + 146, "7-36V", 12, "bold", "middle"); t(bx + 635, by + 165, "EMPTY", 12, "bold", "middle", "#b00000")
# RS485 on top edge
RA, RB, RG = bx + 40, bx + 80, bx + 120
for x, l in ((RA, "A"), (RB, "B"), (RG, "GND")):
    term(x, by); t(x + 9, by - 10, l, 12, "bold")
t(RG + 45, by - 10, "← RS485", 12, "bold", c="#55606a")

# ---- Relay-6CH
rx, ry = 1180, 110
box(rx, ry, 250, 500, "K2  Waveshare Relay-6CH", "fw relay slave 1.0.0")
for y, l in ((ry + 80, "A"), (ry + 115, "B"), (ry + 150, "GND")): term(rx, y, l, "right")
t(rx + 12, ry + 185, "RS485", 12, "bold", c="#55606a")
wire([(RA, by - 7), (RA, ry + 80), (rx - 7, ry + 80)], "OR", "A", 1)
wire([(RB, by - 7), (RB, ry + 115), (rx - 7, ry + 115)], "PU", "B", 1)
wire([(RG, by - 7), (RG, ry + 150), (rx - 7, ry + 150)], "BK", None, dash=True)
t(RG + 10, ry + 143, "GND optional (helps on long runs)", 11, c="#55606a")
t(1340, ry + 470, "7-36V", 12, "bold", "middle")
term(1320, ry + 500, "+", "above"); term(1360, ry + 500, "−", "above")
wire([(1320, ry + 507), (1320, PY)], "RD"); dot(1320, PY, C["RD"])
wire([(1360, ry + 507), (1360, NY)], "BK"); dot(1360, NY)
chs = ["CH1 red", "CH2 amber", "CH3 green", "CH4 buzzer", "CH5 spare", "CH6 reader"]
NOy, COMy = {}, {}
for i, l in enumerate(chs):
    y0 = ry + 60 + i * 60
    NOy[i], COMy[i] = y0, y0 + 24
    t(rx + 62, y0 + 17, l, 13, "bold")
    t(rx + 180, y0 + 5, "NO", 11, "bold", "end"); t(rx + 180, y0 + 29, "COM", 11, "bold", "end")
    o.append(f'<line x1="{rx+184}" y1="{y0}" x2="{rx+243}" y2="{y0}" stroke="#c9d1d8" stroke-width="1" stroke-dasharray="3 3"/>')
    term(rx + 250, y0); term(rx + 250, y0 + 24)
# COM jumper CH1-CH4 (inside edge) fed from +12
jx = rx + 215
o.append(f'<line x1="{jx}" y1="{COMy[0]}" x2="{jx}" y2="{COMy[3]}" stroke="{C["RD"]}" stroke-width="4"/>')
for i in range(4):
    o.append(f'<line x1="{jx}" y1="{COMy[i]}" x2="{rx+243}" y2="{COMy[i]}" stroke="{C["RD"]}" stroke-width="4"/>')
wire([(jx, COMy[3]), (jx, ry + 440), (1280, ry + 440), (1280, PY)], "RD"); dot(1280, PY, C["RD"])
t(rx + 20, ry + 432, "COM 1-4 jumpered → +12 V", 11, "bold", c=C["RD"])

# ---- Stack light
sx, sy = 1500, 110
box(sx, sy, 180, 300, "HL1 stack light")
t(sx + 10, sy + 265, "12 V, common = −", 11, c="#55606a")
lamps = [("#ff4040", "RED"), ("#ffb020", "AMBER"), ("#30c050", "GREEN"), ("#888", "BUZZER")]
for i, (c, l) in enumerate(lamps):
    y = NOy[i]
    o.append(f'<circle cx="{sx+60}" cy="{y}" r="14" fill="{c}" stroke="#333"/>')
    t(sx + 84, y + 5, l, 12, "bold")
    wire([(rx + 257, y), (sx + 46, y)], {0: "RD", 1: "YE", 2: "GN", 3: "WH"}[i])
term(sx + 90, sy + 285, "common −", "left")
wire([(sx + 97, sy + 285), (1660, sy + 285), (1660, NY)], "BK"); dot(1660, NY)

# ---- Reader
ux, uy = 1500, 440
box(ux, uy, 180, 150, "U1 reader GPIO", "WYUAN M-808EK")
term(ux, uy + 80, "11 GPI1−", "right"); term(ux, uy + 120, "12 GPI1+", "right")
wire([(rx + 257, NOy[5]), (1470, NOy[5]), (1470, uy + 80), (ux - 7, uy + 80)], "GN")
wire([(rx + 257, COMy[5]), (1450, COMy[5]), (1450, NY)], "BK"); dot(1450, NY)
wire([(ux - 7, uy + 120), (1490, uy + 120), (1490, PY)], "RD"); dot(1490, PY, C["RD"])
o.append(f'<rect x="1478" y="{uy+170}" width="24" height="40" rx="3" fill="#fff" stroke="#333"/>')
t(1508, uy + 195, "0.5 A fuse", 11, "bold")

# ---- COM jumper to +12
wire([(X["COM"], by + 327), (X["COM"], PY)], "RD"); dot(X["COM"], PY, C["RD"])
t(X["COM"] - 10, 760, "COM → +12 V", 12, "bold", "end", C["RD"])
t(X["COM"] - 10, 776, "(NPN sensors)", 11, a="end", c="#55606a")
t(X["GND"] + 0, by + 350, "GND: empty", 11, "bold", "middle", "#b00000")

# ---- JUTAI beam (DI2)
jx0, jy0 = 620, 700
box(jx0, jy0, 280, 200, "B2  JUTAI IRR-7M beam", "forklift sensor → DI2")
t(jx0 + 10, jy0 + 70, "relay output · aim at reflector", 12, c="#55606a")
for xx, l in ((jx0 + 40, "RD +"), (jx0 + 100, "BK −"), (jx0 + 160, "WH COM")): term(xx, jy0 + 200, l, "above")
wire([(jx0 + 40, jy0 + 207), (jx0 + 40, PY)], "RD"); dot(jx0 + 40, PY, C["RD"])
wire([(jx0 + 100, jy0 + 207), (jx0 + 100, NY)], "BK"); dot(jx0 + 100, NY)
wire([(jx0 + 160, jy0 + 207), (jx0 + 160, NY)], "WH"); dot(jx0 + 160, NY)
term(jx0 + 280, jy0 + 60, "GN NO", "left"); term(jx0 + 280, jy0 + 120, "YE NC", "left")
wire([(jx0 + 287, jy0 + 60), (X["2"], jy0 + 60), (X["2"], by + 327)], "GN")
o.append(f'<line x1="{jx0+287}" y1="{jy0+120}" x2="{jx0+320}" y2="{jy0+120}" stroke="{C["YE"]}" stroke-width="4"/>')
o.append(f'<rect x="{jx0+318}" y="{jy0+111}" width="22" height="18" rx="3" fill="#333"/>')
t(jx0 + 329, jy0 + 148, "tape off", 11, "bold", "middle")

# ---- DIHOOL truck (DI1)
dx0, dy0 = 1000, 700
box(dx0 + 20, dy0, 240, 180, "B1  DIHOOL M16 laser", "truck sensor → DI1")
t(dx0 + 30, dy0 + 70, "NPN NO · 10-30 V · range screw", 12, c="#55606a")
term(dx0 + 20, dy0 + 120, "BK", "right")
wire([(dx0 + 13, dy0 + 120), (X["1"], dy0 + 120), (X["1"], by + 327)], "BK")
for xx, l, c, yb in ((dx0 + 170, "BN +", "BN", PY), (dx0 + 215, "BU −", "BU", NY)):
    term(xx, dy0 + 180, l, "above")
    wire([(xx, dy0 + 187), (xx, yb)], c); dot(xx, yb, C["RD"] if yb == PY else "#1b1b1b")

# ---- notes
note(30, 110, 330, "What it does", [
    "No truck → RED (CH1)",
    "Truck 2 s → AMBER (CH2), one chirp",
    "Truck + beam → GREEN (CH3) + CH6",
    "  CH6 closes → reader pin 11 to 0 V",
    "  → reader reads (trigger mode)",
    "Beam, no truck → RED + beeps",
    "Relay board hears nothing 2 s → RED"])
note(30, 420, 330, "Checks", [
    "Status: http://192.168.1.218/",
    "Hand at B1 → Truck yes → amber",
    "Break beam → Beam broken → green",
    "Beam reads backwards → GN↔YE",
    "B1 is PNP? → COM to 0 V instead",
    "Tower common is + ? → swap bus",
    "  wires on COM 1-4 and common"], "#eef6ff", "#1e63c9")
note(30, 720, 330, "Leave empty", [
    "K1 7-36V (PoE powers it)",
    "K1 Digital Inputs GND",
    "B2 yellow (NC) - taped",
    "Relay NC terminals"], "#fdecec", "#c62828")

svg = f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" width="{W}" height="{H}">' + "".join(o) + "</svg>"
open(__file__.replace(".py", ".svg"), "w").write(svg)
