#!/usr/bin/env python3
"""Zeichnet docs/Schaltplan.svg (Schaltzeichen nach DIN EN 60617, Widerstände als Rechteck).

Aufruf:  python tools/schaltplan/make_schaltplan.py
PDF/PNG: docs/Schaltplan.svg im Browser öffnen -> Drucken -> "Als PDF speichern" (Querformat),
         bzw. Bildschirmfoto. (Im Repository mit Playwright/Chromium erzeugt.)
"""
import os

W, H = 1480, 1190
out = []
A = out.append


def esc(t):
    return t.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")


def wire(*pts, dash=False):
    d = " ".join(f"{x},{y}" for x, y in pts)
    A(f'<polyline points="{d}" class="w{" opt" if dash else ""}"/>')


def dot(x, y):
    A(f'<circle cx="{x}" cy="{y}" r="4" class="dot"/>')


def text(x, y, t, cls="t", anchor="start"):
    A(f'<text x="{x}" y="{y}" class="{cls}" text-anchor="{anchor}">{esc(t)}</text>')


def resistor(x1, y1, x2, y2, name, value, side=1, dash=False):
    """Widerstand zwischen zwei Punkten (waagrecht oder senkrecht), Rechteck 44x16."""
    mx, my = (x1 + x2) / 2, (y1 + y2) / 2
    o = " opt" if dash else ""
    if y1 == y2:  # waagrecht
        wire((x1, y1), (mx - 22, my), dash=dash)
        wire((mx + 22, my), (x2, y2), dash=dash)
        A(f'<rect x="{mx-22}" y="{my-8}" width="44" height="16" class="part{o}"/>')
        text(mx, my - 14, name, "n", "middle")
        text(mx, my + 26, value, "v", "middle")
    else:  # senkrecht
        wire((x1, y1), (mx, my - 22), dash=dash)
        wire((mx, my + 22), (x2, y2), dash=dash)
        A(f'<rect x="{mx-8}" y="{my-22}" width="16" height="44" class="part{o}"/>')
        tx = mx + 14 if side > 0 else mx - 14
        an = "start" if side > 0 else "end"
        text(tx, my - 2, name, "n", an)
        text(tx, my + 16, value, "v", an)


def cap(x, y1, y2, name, value, polar=False, dash=False, side=1):
    """Kondensator senkrecht zwischen y1 (oben) und y2 (unten)."""
    my = (y1 + y2) / 2
    o = " opt" if dash else ""
    wire((x, y1), (x, my - 5), dash=dash)
    wire((x, my + 5), (x, y2), dash=dash)
    A(f'<line x1="{x-16}" y1="{my-5}" x2="{x+16}" y2="{my-5}" class="plate{o}"/>')
    if polar:  # Elko: untere Platte als Rechteck (gefüllt = Minus)
        A(f'<rect x="{x-16}" y="{my+3}" width="32" height="5" class="fill"/>')
        text(x + 20, my - 10, "+", "n", "start")
    else:
        A(f'<line x1="{x-16}" y1="{my+5}" x2="{x+16}" y2="{my+5}" class="plate{o}"/>')
    tx = x + 24 if side > 0 else x - 24
    an = "start" if side > 0 else "end"
    text(tx, my - 4, name, "n", an)
    text(tx, my + 14, value, "v", an)


def gnd(x, y, dash=False):
    o = " opt" if dash else ""
    wire((x, y), (x, y + 12), dash=dash)
    A(f'<line x1="{x-14}" y1="{y+12}" x2="{x+14}" y2="{y+12}" class="w{o}"/>')
    A(f'<line x1="{x-9}" y1="{y+18}" x2="{x+9}" y2="{y+18}" class="w{o}"/>')
    A(f'<line x1="{x-4}" y1="{y+24}" x2="{x+4}" y2="{y+24}" class="w{o}"/>')


def supply(x, y, label, up=True):
    """Versorgungssymbol: Querbalken mit Netzname (oben oder unten)."""
    A(f'<line x1="{x-14}" y1="{y}" x2="{x+14}" y2="{y}" class="bar"/>')
    text(x, y - 8 if up else y + 20, label, "pwr", "middle")


def transistor(cx, cy, name, types, pnp):
    """Basis links (cx-30,cy), Kollektor oben (cx+10,cy-40), Emitter unten (cx+10,cy+40)."""
    A(f'<circle cx="{cx+2}" cy="{cy}" r="25" class="part"/>')
    A(f'<line x1="{cx-10}" y1="{cy-15}" x2="{cx-10}" y2="{cy+15}" class="base"/>')
    wire((cx - 30, cy), (cx - 10, cy))
    wire((cx - 10, cy - 7), (cx + 10, cy - 20), (cx + 10, cy - 40))
    wire((cx - 10, cy + 7), (cx + 10, cy + 20), (cx + 10, cy + 40))
    # Pfeil am Emitter: NPN zeigt hinaus, PNP zeigt zur Basis
    ex, ey, bx, by = cx + 10, cy + 20, cx - 10, cy + 7
    if pnp:
        tip, frm = (bx + 4, by + 2.6), (ex, ey)
    else:
        tip, frm = (ex - 2, ey - 1.3), (bx, by)
    import math
    ang = math.atan2(tip[1] - frm[1], tip[0] - frm[0])
    L, Wd = 11, 5
    p1 = (tip[0] - L * math.cos(ang) + Wd * math.sin(ang), tip[1] - L * math.sin(ang) - Wd * math.cos(ang))
    p2 = (tip[0] - L * math.cos(ang) - Wd * math.sin(ang), tip[1] - L * math.sin(ang) + Wd * math.cos(ang))
    A(f'<polygon points="{tip[0]:.1f},{tip[1]:.1f} {p1[0]:.1f},{p1[1]:.1f} {p2[0]:.1f},{p2[1]:.1f}" class="fill"/>')
    text(cx + 34, cy - 6, name, "n")
    for i, t in enumerate(types):
        text(cx + 34, cy + 12 + i * 16, t, "v")
    text(cx + 14, cy - 30, "C", "pin")
    text(cx + 14, cy + 38, "E", "pin")
    text(cx - 26, cy - 6, "B", "pin")


def block(x, y, w, h, title, sub=None):
    A(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="6" class="blk"/>')
    text(x + w / 2, y + 24, title, "bt", "middle")
    if sub:
        text(x + w / 2, y + 42, sub, "v", "middle")


def pin(x, y, label, side):
    """Anschluss am Block: side = 'r' (Pin rechts, Text innen links davon) oder 'l'."""
    if side == "r":
        text(x - 8, y + 5, label, "pl", "end")
    else:
        text(x + 8, y + 5, label, "pl", "start")
    A(f'<circle cx="{x}" cy="{y}" r="3" class="pin"/>')


def led_h(x1, x2, y, name, value):
    """LED waagrecht: Anode rechts (x2), Kathode links (x1); Strom fließt nach links."""
    mx = (x1 + x2) / 2
    wire((x1, y), (mx - 12, y))
    wire((mx + 12, y), (x2, y))
    A(f'<polygon points="{mx+12},{y-12} {mx+12},{y+12} {mx-12},{y}" class="part"/>')
    A(f'<line x1="{mx-12}" y1="{y-12}" x2="{mx-12}" y2="{y+12}" class="plate"/>')
    for dx in (0, 10):  # Lichtpfeile
        A(f'<line x1="{mx-4+dx}" y1="{y-16}" x2="{mx+6+dx}" y2="{y-28}" class="w"/>')
        A(f'<polygon points="{mx+8+dx},{y-30} {mx+1+dx},{y-27} {mx+6+dx},{y-22}" class="fill"/>')
    text(mx, y + 30, name, "n", "middle")
    text(mx, y + 46, value, "v", "middle")


def button(x, y1, y2, name):
    """Taster (Schließer) senkrecht zwischen y1 und y2."""
    my = (y1 + y2) / 2
    wire((x, y1), (x, my - 14))
    wire((x, my + 14), (x, y2))
    A(f'<line x1="{x}" y1="{my+14}" x2="{x-14}" y2="{my-12}" class="w"/>')
    A(f'<line x1="{x-18}" y1="{my-4}" x2="{x-30}" y2="{my-4}" class="w"/>')
    A(f'<line x1="{x-30}" y1="{my-12}" x2="{x-30}" y2="{my+4}" class="w"/>')
    text(x + 12, my - 2, name, "n")
    text(x + 12, my + 16, "Taster", "v")


# ------------------------------------------------------------------ Kopf und Stil
A(f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}" '
  'font-family="DejaVu Sans, Arial, Helvetica, sans-serif">')
A("""<style>
.w{fill:none;stroke:#111;stroke-width:2;stroke-linejoin:round;stroke-linecap:round}
.opt{stroke-dasharray:6 5}
.part{fill:#fff;stroke:#111;stroke-width:2}
.plate{stroke:#111;stroke-width:3}
.base{stroke:#111;stroke-width:4}
.bar{stroke:#c00;stroke-width:3}
.fill{fill:#111}
.dot{fill:#111}
.pin{fill:#fff;stroke:#111;stroke-width:1.5}
.blk{fill:#f4f7fb;stroke:#2b4a6f;stroke-width:2}
.t{font-size:14px;fill:#111}
.n{font-size:15px;font-weight:bold;fill:#111}
.v{font-size:13px;fill:#333}
.pl{font-size:13px;fill:#1d3557}
.bt{font-size:16px;font-weight:bold;fill:#1d3557}
.pwr{font-size:13px;font-weight:bold;fill:#c00}
.pin{font-size:11px}
text.pin{font-size:11px;fill:#555;stroke:none}
.pwr2{font-size:12px;fill:#fff}
.h{font-size:22px;font-weight:bold;fill:#111}
.sec{font-size:13px;font-weight:bold;fill:#2b4a6f;letter-spacing:.5px}
.note{font-size:13px;fill:#222}
.warn{font-size:13px;fill:#a40000;font-weight:bold}
.frame{fill:none;stroke:#999;stroke-width:1}
.area{fill:none;stroke:#b8c4d4;stroke-width:1;stroke-dasharray:4 4}
</style>""")
A(f'<rect x="0" y="0" width="{W}" height="{H}" fill="#fff"/>')
A(f'<rect x="10" y="10" width="{W-20}" height="{H-20}" class="frame"/>')
text(30, 44, "PV Monitor – Schaltplan", "h")
text(30, 66, "ESP32-C3 Super Mini · LCD 2004 mit I²C-Adapter (PCF8574) · Pegelwandler · Dimmung · Lichtsensor · Taster · Status-LED", "v")

# Bereiche (nur Orientierung)
A('<rect x="300" y="140" width="560" height="400" class="area"/>'); text(310, 158, "I²C ZUM LCD (3,3 V ↔ 5 V)", "sec")
A('<rect x="660" y="90" width="200" height="200" class="area"/>')
A('<rect x="690" y="580" width="720" height="282" class="area"/>'); text(700, 598, "DIMMBARE BELEUCHTUNG (PWM 5 kHz)", "sec")
A('<rect x="300" y="580" width="370" height="282" class="area"/>'); text(310, 598, "LICHTSENSOR UND TASTER", "sec")

# ------------------------------------------------------------------ ESP32-C3
block(60, 170, 220, 660, "ESP32-C3", "Super Mini")
P = {"5V": 220, "3V3": 260, "GND": 300, "GPIO6": 380, "GPIO7": 430, "GPIO4": 540, "GPIO3": 620, "GPIO10": 690}
lab = {"5V": "5V", "3V3": "3V3", "GND": "GND", "GPIO6": "GPIO6 (SDA)", "GPIO7": "GPIO7 (SCL)",
       "GPIO4": "GPIO4 (PWM)", "GPIO3": "GPIO3 (ADC)", "GPIO10": "GPIO10"}
for k, y in P.items():
    pin(280, y, lab[k], "r")
text(150, 472, "USB-C:", "pl", "middle")
text(150, 490, "Netzteil 5 V, ≥ 1 A", "v", "middle")
text(150, 506, "(CE, kurzes Kabel)", "v", "middle")
A('<rect x="30" y="80" width="600" height="52" rx="6" fill="#eef6ff" stroke="#2b4a6f"/>')
text(42, 100, "SDA/SCL bewusst auf GPIO6/GPIO7 (nicht GPIO8/9 wie auf vielen Pinout-Bildern):", "note")
text(42, 120, "GPIO9 = BOOT-Taste, GPIO8 = blaue LED (beide Startpins). I²C geht an jedem Pin.", "note")
pin(170, 830, "", "l"); text(170, 818, "GPIO0", "pl", "middle")
text(170, 720, "BOOT-Taste (GPIO9) auf", "v", "middle")
text(170, 734, "dem Board = Ersatz-Taster", "v", "middle")

# Versorgung am ESP
wire((280, 220), (330, 220), (330, 196)); supply(330, 196, "+5V")
wire((280, 260), (370, 260), (370, 236)); supply(370, 236, "+3V3")
wire((280, 300), (320, 300), (320, 318)); gnd(320, 318)

# ------------------------------------------------------------------ Pufferung
text(670, 108, "PUFFERUNG (nahe am LCD)", "sec")
supply(760, 138, "+5V")
wire((760, 138), (760, 150)); wire((710, 150), (810, 150)); dot(760, 150)
wire((710, 150), (710, 170)); cap(710, 170, 236, "C1", "470 µF / 10 V", polar=True, side=-1)
wire((810, 150), (810, 170)); cap(810, 170, 236, "C2", "100 nF")
wire((710, 236), (710, 246)); gnd(710, 246)
wire((810, 236), (810, 246)); gnd(810, 246)

# ------------------------------------------------------------------ Pegelwandler
block(440, 290, 160, 200, "Pegelwandler", "BSS138, 4 Kanäle")
pin(440, 350, "LV", "l"); pin(440, 380, "LV1", "l"); pin(440, 430, "LV2", "l")
pin(600, 350, "HV", "r"); pin(600, 380, "HV1", "r"); pin(600, 430, "HV2", "r")
pin(520, 490, "", "l"); text(520, 480, "GND", "pl", "middle")
wire((440, 350), (410, 350), (410, 316)); supply(410, 316, "+3V3")
wire((600, 350), (640, 350), (640, 316)); supply(640, 316, "+5V")
wire((520, 490), (520, 498)); gnd(520, 498)
wire((280, 380), (440, 380)); wire((280, 430), (440, 430))
text(520, 458, "Kanal 3/4 frei", "v", "middle")

# ------------------------------------------------------------------ LCD
block(900, 280, 230, 270, "LCD 2004", "mit I²C-Adapter PCF8574")
pin(900, 340, "VCC", "l"); pin(900, 380, "SDA", "l"); pin(900, 430, "SCL", "l"); pin(900, 500, "GND", "l")
pin(1130, 420, "Jumper „LED“: VCC-Stift", "r"); pin(1130, 470, "Jumper „LED“: LED-Stift", "r")
text(1015, 530, "Steckbrücke „LED“ ABZIEHEN", "warn", "middle")
wire((600, 380), (900, 380)); wire((600, 430), (900, 430))
text(750, 372, "SDA (5 V)", "v", "middle"); text(750, 422, "SCL (5 V)", "v", "middle")
text(360, 372, "SDA 3,3 V", "v", "middle"); text(360, 422, "SCL 3,3 V", "v", "middle")
wire((900, 340), (865, 340), (865, 316)); supply(865, 316, "+5V")
wire((900, 500), (865, 500), (865, 512)); gnd(865, 512)
wire((1130, 420), (1170, 420)); text(1178, 425, "frei lassen!", "warn")
text(1140, 400, "(mit Multimeter bestimmen)", "v")

# ------------------------------------------------------------------ Dimmung
# GPIO4 -> R1 -> Q2 (NPN) ; R4 nach GND
wire((280, 540), (740, 540), (740, 700)); dot(740, 700)
resistor(740, 700, 870, 700, "R1", "1 kΩ")
resistor(740, 700, 740, 800, "R4", "10 kΩ", side=-1)
gnd(740, 800)
transistor(900, 700, "Q2", ["NPN: BC337-25", "oder BC547"], pnp=False)
wire((910, 740), (910, 790)); gnd(910, 790)
# Q2-Kollektor -> R2 -> Basis Q1
wire((910, 660), (910, 640), (1020, 640))
resistor(1020, 640, 1180, 640, "R2", "1 kΩ")
wire((1180, 640), (1250, 640)); dot(1220, 640)
transistor(1280, 640, "Q1", ["PNP: BC327-25", "oder BC556B *"], pnp=True)
# R3 zwischen Basis und Emitter von Q1
resistor(1220, 640, 1220, 740, "R3", "10 kΩ", side=-1)
wire((1220, 740), (1290, 740)); dot(1290, 740)
wire((1290, 680), (1290, 790)); supply(1290, 790, "+5V", up=False)
# Q1-Kollektor -> LED-Stift (Anode der Beleuchtung)
wire((1290, 600), (1290, 470), (1130, 470))
text(1300, 540, "zur Anode (LCD-Pin 15)", "v")
text(700, 842, "GPIO4 = LOW (oder Reset): R4 hält Q2 aus → Q1 aus → Beleuchtung aus.", "note")
text(700, 857, "GPIO4 = HIGH: Q2 leitet → Q1 leitet → 5 V an die Beleuchtung.", "note")

# ------------------------------------------------------------------ Lichtsensor
block(470, 610, 150, 120, "KY-018", "Lichtsensor (LDR)")
pin(470, 680, "S", "l"); pin(620, 660, "+", "r"); pin(620, 705, "−", "r")
wire((280, 620), (450, 620), (450, 680), (470, 680))
wire((620, 660), (650, 660), (650, 636)); supply(650, 636, "+3V3")
wire((620, 705), (650, 705), (650, 712)); gnd(650, 712)
text(548, 694, "„+“ an 3,3 V,", "warn", "middle")
text(548, 711, "nicht an 5 V!", "warn", "middle")

# ------------------------------------------------------------------ Taster
wire((280, 690), (360, 690), (360, 712)); dot(360, 700)
button(360, 712, 790, "S1")
gnd(360, 790)
wire((360, 700), (440, 700), (440, 740), dash=True)
cap(440, 740, 790, "C3", "100 nF, optional", dash=True)
gnd(440, 790, dash=True)
text(310, 852, "Pull-up für GPIO10 ist im Chip (kein Widerstand nötig).", "note")

# ------------------------------------------------------------------ Status-LED (GPIO0)
A('<rect x="300" y="880" width="1110" height="200" class="area"/>')
text(310, 898, "WEISSE STATUS-LED (GPIO0, PWM) – Werte als Empfehlung", "sec")
wire((170, 830), (170, 990), (520, 990)); dot(520, 990)
resistor(520, 990, 700, 990, "R5", "1 kΩ")
resistor(520, 990, 520, 1050, "R6", "10 kΩ (optional)", side=-1, dash=True)
gnd(520, 1050, dash=True)
transistor(730, 990, "Q3", ["NPN: BC337-25", "oder BC547"], pnp=False)
wire((740, 1030), (740, 1050)); gnd(740, 1050)
wire((740, 950), (740, 945), (790, 945))
led_h(790, 860, 945, "LED1", "weiß")
resistor(860, 945, 1000, 945, "R7", "100 Ω")
wire((1000, 945), (1000, 932)); supply(1000, 932, "+5V")
text(1060, 930, "R7 begrenzt den LED-Strom auf ca. 15–20 mA:", "note")
text(1060, 948, "R7 ≈ (5 V − 3 V LED − 0,1 V) / 20 mA ≈ 100 Ω", "note")
text(1060, 972, "R6 hält die LED beim Einschalten sicher aus.", "note")
text(1060, 996, "GPIO0 = HIGH → Q3 leitet → LED an (PWM = dimmen).", "note")
text(1060, 1020, "Was die LED anzeigt: Webinterface →", "note")
text(1060, 1036, "Einstellungen → Weiße Status-LED", "note")

# ------------------------------------------------------------------ Hinweise / Pinbelegung
A('<rect x="1180" y="84" width="280" height="190" rx="6" fill="#fffbea" stroke="#d4b106"/>')
text(1192, 106, "Transistoren (TO-92)", "n")
# Vorderansicht: flache, beschriftete Seite
A('<rect x="1270" y="120" width="70" height="62" rx="10" fill="#333"/>')
text(1305, 146, "flache", "pwr2", "middle")
text(1305, 162, "Seite", "pwr2", "middle")
for lx, l in [(1285, "C"), (1305, "B"), (1325, "E")]:
    A(f'<line x1="{lx}" y1="182" x2="{lx}" y2="214" stroke="#555" stroke-width="3"/>')
    text(lx, 232, l, "n", "middle")
text(1192, 252, "Flache Seite vorn, Beine unten: C – B – E", "v")
text(1192, 267, "gilt für BC327, BC337, BC547, BC556", "v")

A('<rect x="30" y="1098" width="1420" height="70" rx="6" fill="#fff4f4" stroke="#c00"/>')
text(44, 1118, "* BC556B statt BC327-25: gleiche Beinbelegung, aber nur 100 mA Dauerstrom (BC327: 800 mA). Vor dem Einbau den Strom der "
     "Beleuchtung messen:", "note")
text(44, 1136, "Steckbrücke „LED“ abziehen, Multimeter (mA-Bereich) zwischen die beiden Jumper-Stifte, USB einstecken. "
     "Bis ca. 90 mA: BC556B ist in Ordnung.", "note")
text(44, 1154, "Darüber: Widerstand 10 Ω (¼ W) zwischen Q1-Kollektor und LED-Stift einfügen (Beleuchtung wird etwas dunkler) "
     "– oder einen BC327-25 / BC807 / 2N2907A verwenden.", "note")
text(1440, 44, "Stand: Dezember 2026 · noch nicht nachgemessen", "v", "end")

A("</svg>")
root = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
path = os.path.join(root, "docs", "Schaltplan.svg")
open(path, "w", encoding="utf-8").write("\n".join(out) + "\n")
print("geschrieben:", path)
