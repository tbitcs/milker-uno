#!/usr/bin/env python3
from PIL import Image, ImageDraw, ImageFont
import pathlib
import math

W, H = 2600, 1760
img = Image.new("RGB", (W, H), (248, 248, 245))
d = ImageDraw.Draw(img)
F_T = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", 46)
F_B = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", 30)
F_S = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", 24)
F_XS = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", 21)
F_XSB = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", 21)
RED = (200, 30, 30); BLK = (30, 30, 30); BLUE = (30, 90, 200); ORG = (235, 120, 20)
GRN = (20, 140, 60); GRY = (110, 110, 110); AQ = (70, 130, 170); WHT = (255, 255, 255)

def wire(pts, color, width=5):
    d.line(pts, fill=color, width=width, joint="curve")
    for (x, y) in (pts[0], pts[-1]):
        d.ellipse([x - 6, y - 6, x + 6, y + 6], fill=color)

def jdot(x, y, color=BLUE):
    d.ellipse([x - 8, y - 8, x + 8, y + 8], fill=color)

d.text((40, 24), "Stroker, Consolidated — Top View of the Parts and Wires", font=F_T, fill=BLK)
d.text((40, 86), "Drawn as the parts look from above. Red +12V, black ground, blue shield outputs, green signals.", font=F_S, fill=GRY)

d.rectangle([620, 196, 2540, 232], fill=RED)
d.text((1500, 158), "+12V SWITCHED BUS", font=F_XSB, fill=RED)
d.rectangle([60, 1660, 2540, 1695], fill=BLK)
d.text((80, 1667), "GND BUS", font=F_XSB, fill=WHT)

d.ellipse([60, 150, 190, 280], fill=WHT, outline=BLK, width=4)
d.ellipse([95, 185, 155, 245], outline=BLK, width=3)
d.text((58, 292), "DC INLET", font=F_XSB, fill=BLK)
d.rounded_rectangle([330, 165, 620, 265], 12, fill=(230, 60, 60), outline=BLK, width=3)
d.text((375, 198), "RED ROCKER", font=F_B, fill=WHT)
d.text((330, 292), "master switch", font=F_XS, fill=BLK)
wire([(190, 215), (330, 215)], RED)
wire([(125, 280), (125, 1660)], BLK, width=4)

# UNO + shield
UX, UY = 120, 430
d.rounded_rectangle([UX, UY, UX + 900, UY + 640], 18, fill=(20, 90, 160), outline=BLK, width=4)
SX, SY = 170, 480
d.rounded_rectangle([SX, SY, SX + 800, SY + 520], 14, fill=(40, 110, 200), outline=BLK, width=3)
d.text((SX + 24, SY + 18), "ARDUINO MOTOR SHIELD", font=F_B, fill=WHT)
d.text((SX + 24, SY + 58), "stacked on UNO R4 WiFi", font=F_XS, fill=WHT)
d.rectangle([SX + 300, SY + 130, SX + 500, SY + 330], fill=(25, 25, 25), outline=BLK, width=2)
d.text((SX + 348, SY + 215), "L298P", font=F_B, fill=WHT)
for i in range(8):
    x = SX + 545 + (i % 4) * 54
    y = SY + 140 + (i // 4) * 62
    d.rectangle([x, y, x + 42, y + 36], fill=(180, 180, 185), outline=BLK, width=1)
d.text((SX + 545, SY + 290), "flyback diodes", font=F_XS, fill=WHT)
terms = [("GND", 560), ("Vin", 640), ("B-", 720), ("B+", 800), ("A-", 880), ("A+", 950)]
for name, tx in terms:
    d.rectangle([tx - 27, 442, tx + 27, 484], fill=(25, 80, 210), outline=BLK, width=2)
    d.ellipse([tx - 9, 454, tx + 9, 472], fill=(205, 205, 210), outline=BLK, width=1)
    if name == "GND":
        tw = d.textlength(name, font=F_XSB); d.text((tx - 30 - tw, 402), name, font=F_XSB, fill=BLK)
    elif name == "Vin":
        d.text((tx + 30, 402), name, font=F_XSB, fill=BLK)
    else:
        tw = d.textlength(name, font=F_XSB); d.text((tx - tw / 2, 494), name, font=F_XSB, fill=WHT)
for name, px in [("D7", 300), ("5V", 560), ("GND", 700)]:
    d.rectangle([px - 14, 1064, px + 14, 1094], fill=BLK)
    tw = d.textlength(name, font=F_XSB)
    d.text((px - tw / 2, 1102), name, font=F_XSB, fill=BLK)
d.text((770, 1150), "UNO R4 + MOTOR SHIELD", font=F_B, fill=BLK)
d.text((770, 1192), "terminal screw order per board silkscreen", font=F_XS, fill=GRY)
wire([(640, 232), (640, 442)], RED)
wire([(560, 442), (560, 360), (125, 360), (125, 1660)], BLK, width=4)

# pump
d.rounded_rectangle([1420, 330, 1850, 580], 20, fill=ORG, outline=BLK, width=4)
d.ellipse([1205, 355, 1455, 555], fill=(150, 150, 155), outline=BLK, width=4)
d.ellipse([1275, 415, 1385, 525], fill=(110, 110, 115), outline=BLK, width=2)
d.text((1470, 370), "PUMP", font=F_B, fill=WHT)
d.text((1470, 412), "orange diaphragm head", font=F_XS, fill=WHT)
d.text((1470, 442), "motor leads red / blue", font=F_XS, fill=WHT)
d.rectangle([1850, 435, 1922, 475], fill=(190, 150, 60), outline=BLK, width=2)
jdot(1280, 555); jdot(1380, 555)
wire([(950, 442), (950, 290), (1280, 290), (1280, 555)], BLUE)
wire([(880, 442), (880, 320), (1380, 320), (1380, 555)], BLUE)

# manifold + coils
MX, MY = 2050, 330
d.rounded_rectangle([MX, MY, MX + 470, MY + 210], 16, fill=WHT, outline=BLK, width=4)
d.text((MX + 24, MY + 20), "VALVE MANIFOLD", font=F_B, fill=BLK)
d.text((MX + 24, MY + 62), "white block, brass barbs on top", font=F_XS, fill=BLK)
for bx in (2140, 2380):
    d.rectangle([bx, MY - 34, bx + 44, MY + 4], fill=(190, 150, 60), outline=BLK, width=2)
d.line([(1922, 455), (1990, 455), (1990, 312), (2162, 312), (2162, 296)], fill=AQ, width=12)
d.line([(2402, 330), (2402, 252), (2540, 252)], fill=AQ, width=12)
d.text((2430, 262), "to sleeve", font=F_XS, fill=AQ)
for cx, nm, l2 in [(2050, "RED SUCTION", "B+ / GND, D13 HIGH"), (2290, "YELLOW BLOW", "B- / GND, D13 LOW")]:
    d.rounded_rectangle([cx, 600, cx + 230, 780], 14, fill=(35, 35, 35), outline=BLK, width=3)
    d.text((cx + 16, 622), nm, font=F_XSB, fill=WHT)
    d.text((cx + 16, 658), l2, font=F_XS, fill=WHT)
d.text((2050, 792), "no passive vent proven: coils off = HOLD", font=F_XS, fill=BLK)
d.text((2050, 818), "release = active 2 s yellow blow", font=F_XS, fill=BLK)
# B+ (800) to red suction only; B- (720) to yellow blow only.
wire([(800, 442), (800, 270), (2100, 270), (2100, 600)], BLUE)
wire([(720, 442), (720, 300), (2340, 300), (2340, 600)], BLUE)
# The other lead of each coil goes to the GND bus.
wire([(2200, 780), (2200, 880), (1980, 880), (1980, 1660)], BLK, width=4)
wire([(2440, 780), (2440, 860), (2520, 860), (2520, 1660)], BLK, width=4)
d.text((1000, 238), "Channel B selector: one coil at a time, D11 enable", font=F_XS, fill=BLUE)

# fan
FX, FY = 2050, 920
d.rounded_rectangle([FX, FY, FX + 400, FY + 380], 14, fill=(40, 40, 40), outline=BLK, width=3)
d.ellipse([FX + 40, FY + 40, FX + 360, FY + 340], outline=WHT, width=3)
d.ellipse([FX + 165, FY + 155, FX + 235, FY + 225], fill=WHT)
for a in range(0, 360, 45):
    x2 = FX + 200 + 130 * math.cos(math.radians(a))
    y2 = FY + 190 + 130 * math.sin(math.radians(a))
    d.line([(FX + 200, FY + 190), (x2, y2)], fill=WHT, width=5)
d.text((FX, FY - 36), "FAN 12V", font=F_B, fill=BLK)
jdot(FX + 200, FY + 380, RED); jdot(FX + 300, FY + 380, BLK)
d.text((FX + 168, FY + 392), "+", font=F_XSB, fill=RED)
d.text((FX + 288, FY + 392), "−", font=F_XSB, fill=BLK)

# relay module
RX, RY = 1150, 1300
d.rounded_rectangle([RX, RY, RX + 480, RY + 200], 12, fill=(30, 80, 180), outline=BLK, width=3)
d.text((RX + 20, RY + 14), "RELAY MODULE — fan control", font=F_XSB, fill=WHT)
d.text((RX + 20, RY + 52), "COM takes the +12V bus", font=F_XS, fill=WHT)
d.text((RX + 20, RY + 82), "NC feeds the fan: relay OFF = fan ON", font=F_XS, fill=WHT)
d.text((RX + 20, RY + 112), "UNO D7 energizes it to hold the fan off", font=F_XS, fill=WHT)
d.rectangle([RX + 330, RY + 130, RX + 430, RY + 175], fill=(20, 20, 20), outline=WHT, width=1)
d.text((RX + 338, RY + 140), "SRD-05", font=F_XS, fill=WHT)
for name, px in [("IN", 1250), ("VCC", 1400)]:
    d.rectangle([px - 12, RY - 22, px + 12, RY], fill=BLK)
    tw = d.textlength(name, font=F_XSB)
    d.text((px - 38 - tw, RY - 44), name, font=F_XSB, fill=BLK)
d.rectangle([1488, RY + 200, 1512, RY + 222], fill=BLK)
d.text((1460, RY + 228), "GND", font=F_XSB, fill=BLK)
for name, py in [("COM", 1360), ("NC", 1440)]:
    d.rectangle([RX + 480, py - 12, RX + 502, py + 12], fill=BLK)
    d.text((RX + 510, py - 28), name, font=F_XSB, fill=BLK)
wire([(300, 1094), (300, 1240), (1250, 1240), (1250, 1300)], GRN)
wire([(560, 1094), (560, 1260), (1400, 1260), (1400, 1300)], RED, width=3)
wire([(1500, 1500), (1500, 1660)], BLK, width=3)
wire([(1960, 232), (1960, 1360), (1652, 1360)], RED)
wire([(1652, 1440), (2250, 1440), (2250, 1300)], RED)
wire([(2350, 1300), (2350, 1660)], BLK, width=4)

img.save(pathlib.Path(__file__).with_name("topview-diagram.png"))
print("saved", img.size)
