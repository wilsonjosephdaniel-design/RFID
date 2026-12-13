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

def fuse(x, y, lab, left=False):
    o.append(f'<rect x="{x-11}" y="{y-26}" width="22" height="52" rx="3" fill="#fff" stroke="#2b3640" stroke-width="1.6"/>')
    t(x - 18 if left else x + 18, y + 5, lab, 12, "bold", "end" if left else "start")
def dbox(x, y, w, h, title, sub=""):
    o.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="8" fill="#fbfbfb" stroke="#7a848d" stroke-width="2" stroke-dasharray="8 6"/>')
    t(x + 10, y + 22, title, 14, "bold", c="#55606a")
    if sub: t(x + 10, y + 42, sub, 12, c="#7a848d")

o.append(f'<rect width="{W}" height="{H}" fill="#ffffff"/>')
t(30, 40, "Impinj R700 trigger wiring - panel box relay CH6", 24, "bold")
t(30, 64, "CH6 closes only on GREEN → +12 V onto R700 IN 0 → R700 reads. Same box firmware; only CH6 wiring differs from the WYUAN reader.  Crossing wires without a dot are NOT connected.", 13.5, c="#55606a")

PY, NY = 1010, 1045
# 12 V supply + buses
box(30, 960, 260, 120, "12 V DC supply", "sensors + relay board + R700 GPIO")
term(290, PY, "+V", "left"); term(290, NY, "−V", "left")
wire([(297, PY), (1680, PY)], "RD"); wire([(297, NY), (1680, NY)], "BK")
t(320, PY - 8, "+12 V bus", 12, "bold", c=C["RD"]); t(320, NY + 22, "0 V bus", 12, "bold")

# K1 POE board (context)
box(430, 120, 360, 280, "K1  POE-ETH-8DI-8DO (brain)", "fw 2.x · decides the light · PoE powered")
t(445, 195, "PoE jack ← plant PoE switch", 12.5)
t(445, 215, "Inputs as bench sheet: DI1 truck, DI2 beam", 12.5)
t(445, 235, "Digital Inputs COM → +12 V (NPN sensors)", 12.5)
for y, l in ((250, "A"), (285, "B")): term(790, y, l, "left")
t(700, 320, "RS485", 12, "bold", c="#55606a")
term(700, 400, "DI6", "above")
t(560, 380, "spare input (optional K3)", 11, c="#7a848d")

# K2 relay board, CH6 only
box(860, 120, 300, 380, "K2  Relay-6CH", "fw relay slave 1.0.0")
for y, l in ((250, "A"), (285, "B")): term(860, y, l, "right")
wire([(797, 250), (853, 250)], "OR"); wire([(797, 285), (853, 285)], "PU")
t(875, 335, "CH1-CH4 lights: as bench sheet", 12, c="#55606a")
t(875, 390, "CH6 reader", 14, "bold")
for y, l in ((420, "NO"), (450, "COM"), (480, "NC")):
    t(1140, y + 5, l, 12, "bold", "end"); term(1160, y)
t(875, 485, "NC: leave empty", 11, "bold", c="#b00000")

# R700
rx, ry = 1250, 120
box(rx, ry, 410, 600, "U1  Impinj R700", "power: PoE+ (802.3at) from switch - not the 12 V supply")
t(rx + 15, ry + 75, "GPIO: 9-pin Phoenix 3.81 mm plug", 12.5, "bold")
t(rx + 15, ry + 95, "pin 1 is the end nearest the reset pin-hole", 12, c="#55606a")
pins = [("1", "+5V out", "DO NOT CONNECT"), ("2", "Chassis GND", "empty"), ("3", "IN 0", "trigger ← CH6 NO"),
        ("4", "IN 1", "empty (spare)"), ("5", "OUT 0", "optional → K3 coil"), ("6", "OUT 1", "empty"),
        ("7", "OUT 2", "empty"), ("8", "V MINUS", "→ 0 V"), ("9", "V PLUS", "→ +12 V (F2)")]
P = {}
for i, (n, name, use) in enumerate(pins):
    y = ry + 150 + i * 48
    P[n] = y
    hot = n in ("3", "8", "9")
    term(rx, y, None, fill="#ffe9a8" if hot else "#e9eef2")
    t(rx + 18, y + 5, f"{n}", 13, "bold")
    t(rx + 45, y + 5, name, 13, "bold")
    t(rx + 175, y + 5, use, 12, "bold" if hot else "normal", c="#b00000" if n == "1" else ("#1d232a" if hot else "#7a848d"))

# CH6 COM <- F1 <- +12
wire([(1167, 450), (1190, 450), (1190, PY)], "RD"); dot(1190, PY, C["RD"])
fuse(1190, 880, "F1 0.5 A", True)
# CH6 NO -> IN 0
wire([(1167, 420), (1215, 420), (1215, P["3"]), (rx - 7, P["3"])], "OR")
# V MINUS -> 0 V, V PLUS -> F2 -> +12
wire([(rx - 7, P["8"]), (1205, P["8"]), (1205, NY)], "BK"); dot(1205, NY)
wire([(rx - 7, P["9"]), (1228, P["9"]), (1228, PY)], "RD"); dot(1228, PY, C["RD"])
fuse(1228, 900, "F2 0.5 A")

# optional K3 interposing relay: R700 OUT 0 -> box DI6
dbox(880, 600, 230, 190, "K3  12 V interposing relay", "optional - R700 output → box")
term(1110, 650, "A1 +", "left"); term(1060, 790, "A2 −", "above")
term(880, 660, "14", "right"); term(880, 720, "11", "right")
wire([(rx - 7, P["5"]), (1180, P["5"]), (1180, 650), (1117, 650)], "YE", dash=True)
wire([(1060, 797), (1060, NY)], "BK", dash=True); dot(1060, NY)
wire([(873, 660), (700, 660), (700, 407)], "YE", dash=True)
wire([(873, 720), (840, 720), (840, NY)], "BK", dash=True); dot(840, NY)

# notes
note(30, 110, 370, "How it works", [
    "Truck + beam → box goes GREEN",
    "→ relay CH6 closes (only on green)",
    "→ +12 V on R700 IN 0 (pin 3)",
    "→ R700 reads; IN 0 low → stops",
    "WYUAN was the opposite: 12 V held,",
    "  CH6 pulled pin 11 to 0 V"])
note(30, 300, 370, "R700 settings (Impinj web UI / app)", [
    "GPI trigger: IN 0 rising → start",
    "IN 0 falling → stop (or 2 s timeout)",
    "Input high = 3-30 V, low = 0-0.8 V",
    "Outputs = V PLUS - 0.5 V when on"], "#eef6ff", "#1e63c9")
note(30, 450, 370, "Checks", [
    "Meter IN 0 (pin 3) to pin 8:",
    "  red / yellow → 0 V",
    "  green → about 12 V",
    "R700 UI shows IN 0 high on green",
    "Confirm pinout on your R700's datasheet"], "#eef6ff", "#1e63c9")
note(30, 640, 370, "Do not", [
    "Pin 1 (+5V out) - never to 12 V",
    "Wire R700 OUT straight to a box DI -",
    "  R700 outputs send +V, box inputs",
    "  need 0 V (COM is +12 V); use K3",
    "Move box COM to 0 V (breaks NPN B1)",
    "Power the R700 from the 12 V supply"], "#fdecec", "#c62828")

svg = f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" width="{W}" height="{H}">' + "".join(o) + "</svg>"
open(__file__.replace(".py", ".svg"), "w").write(svg)
