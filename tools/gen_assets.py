#!/usr/bin/env python3
"""Generates resources/icon.png (48x48), resources/banner.png (256x128) and
resources/banner.wav (short jingle) with plain Python (no Pillow needed)."""
import math, os, struct, wave, zlib

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "resources")
SS = 3  # supersampling per axis


class Canvas:
    def __init__(self, w, h, bg):
        self.w, self.h = w, h
        self.px = [[list(bg) for _ in range(w * SS)] for _ in range(h * SS)]

    def fill(self, test, color):
        """test(x, y) -> bool in 1x pixel coordinates."""
        for sy in range(self.h * SS):
            y = (sy + 0.5) / SS
            row = self.px[sy]
            for sx in range(self.w * SS):
                x = (sx + 0.5) / SS
                if test(x, y):
                    a = color[3] / 255.0
                    p = row[sx]
                    p[0] = p[0] * (1 - a) + color[0] * a
                    p[1] = p[1] * (1 - a) + color[1] * a
                    p[2] = p[2] * (1 - a) + color[2] * a
                    p[3] = max(p[3], color[3])

    def ellipse(self, cx, cy, rx, ry, color):
        self.fill(lambda x, y: ((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2 <= 1, color)

    def rect(self, x0, y0, x1, y1, color):
        self.fill(lambda x, y: x0 <= x < x1 and y0 <= y < y1, color)

    def round_rect(self, x0, y0, x1, y1, r, color):
        def t(x, y):
            if not (x0 <= x < x1 and y0 <= y < y1):
                return False
            dx = max(x0 + r - x, 0, x - (x1 - r))
            dy = max(y0 + r - y, 0, y - (y1 - r))
            return dx * dx + dy * dy <= r * r
        self.fill(t, color)

    def line(self, x0, y0, x1, y1, w, color):
        vx, vy = x1 - x0, y1 - y0
        L2 = vx * vx + vy * vy or 1

        def t(x, y):
            u = max(0, min(1, ((x - x0) * vx + (y - y0) * vy) / L2))
            px, py = x0 + u * vx, y0 + u * vy
            return (x - px) ** 2 + (y - py) ** 2 <= (w / 2) ** 2
        self.fill(t, color)

    def to_png(self, path):
        rows = []
        for y in range(self.h):
            raw = bytearray([0])
            for x in range(self.w):
                acc = [0, 0, 0, 0]
                for j in range(SS):
                    for i in range(SS):
                        p = self.px[y * SS + j][x * SS + i]
                        for k in range(4):
                            acc[k] += p[k]
                n = SS * SS
                raw += bytes(int(round(v / n)) for v in acc)
            rows.append(bytes(raw))
        data = b"".join(rows)

        def chunk(tag, body):
            c = struct.pack(">I", len(body)) + tag + body
            return c + struct.pack(">I", zlib.crc32(tag + body) & 0xFFFFFFFF)

        png = b"\x89PNG\r\n\x1a\n"
        png += chunk(b"IHDR", struct.pack(">IIBBBBB", self.w, self.h, 8, 6, 0, 0, 0))
        png += chunk(b"IDAT", zlib.compress(data, 9))
        png += chunk(b"IEND", b"")
        with open(path, "wb") as f:
            f.write(png)


FUR = (244, 169, 80, 255)
FUR_DK = (214, 133, 52, 255)
CREAM = (255, 244, 226, 255)
INK = (60, 40, 30, 255)
PINK = (255, 154, 162, 255)
BG = (255, 233, 190, 255)
BROWN = (110, 70, 40, 255)


def hamster(c, cx, cy, u):
    c.ellipse(cx - 0.72 * u, cy - 0.66 * u, 0.32 * u, 0.32 * u, FUR_DK)
    c.ellipse(cx + 0.72 * u, cy - 0.66 * u, 0.32 * u, 0.32 * u, FUR_DK)
    c.ellipse(cx - 0.72 * u, cy - 0.66 * u, 0.19 * u, 0.19 * u, PINK)
    c.ellipse(cx + 0.72 * u, cy - 0.66 * u, 0.19 * u, 0.19 * u, PINK)
    c.ellipse(cx, cy, 1.25 * u, 1.075 * u, FUR)
    c.ellipse(cx, cy - 0.62 * u, 0.25 * u, 0.25 * u, FUR_DK)
    c.ellipse(cx, cy + 0.38 * u, 0.875 * u, 0.575 * u, CREAM)
    c.ellipse(cx - 0.92 * u, cy + 0.3 * u, 0.26 * u, 0.26 * u, (255, 130, 140, 190))
    c.ellipse(cx + 0.92 * u, cy + 0.3 * u, 0.26 * u, 0.26 * u, (255, 130, 140, 190))
    for s in (-1, 1):
        c.ellipse(cx + s * 0.55 * u, cy - 0.1 * u, 0.15 * u, 0.15 * u, INK)
        c.ellipse(cx + s * 0.55 * u - 0.05 * u, cy - 0.15 * u, 0.055 * u, 0.055 * u, (255, 255, 255, 255))
    c.ellipse(cx, cy + 0.18 * u, 0.1 * u, 0.07 * u, (255, 110, 130, 255))
    c.line(cx, cy + 0.27 * u, cx - 0.13 * u, cy + 0.4 * u, max(1.0, 0.05 * u), INK)
    c.line(cx, cy + 0.27 * u, cx + 0.13 * u, cy + 0.4 * u, max(1.0, 0.05 * u), INK)
    for s in (-1, 1):
        c.line(cx + s * 0.95 * u, cy + 0.14 * u, cx + s * 1.5 * u, cy + 0.02 * u, max(0.8, 0.03 * u), FUR_DK)
        c.line(cx + s * 0.95 * u, cy + 0.3 * u, cx + s * 1.5 * u, cy + 0.34 * u, max(0.8, 0.03 * u), FUR_DK)


SEG = {  # a,b,c,d,e,f,g
    "1": "bc", "2": "abged", "3": "abgcd", "4": "fgbc", "5": "afgcd",
    "6": "afgedc", "7": "abc", "8": "abcdefg", "9": "abcdfg",
}


def digit(c, x, y, w, h, d, color, t):
    segs = SEG[d]
    mid = y + h / 2
    boxes = {
        "a": (x, y, x + w, y + t), "d": (x, y + h - t, x + w, y + h), "g": (x, mid - t / 2, x + w, mid + t / 2),
        "f": (x, y, x + t, mid), "b": (x + w - t, y, x + w, mid),
        "e": (x, mid, x + t, y + h), "c": (x + w - t, mid, x + w, y + h),
    }
    for s in segs:
        c.rect(*boxes[s], color)


def make_icon():
    c = Canvas(48, 48, (0, 0, 0, 0))
    c.round_rect(1, 1, 47, 47, 9, BG)
    c.round_rect(1, 1, 47, 47, 9, (0, 0, 0, 0))
    hamster(c, 24, 25, 15.5)
    c.to_png(os.path.join(ROOT, "icon.png"))


def make_banner():
    c = Canvas(256, 128, BG)
    for i in range(0, 256, 32):
        c.rect(i, 0, i + 16, 128, (255, 238, 200, 255))
    hamster(c, 70, 66, 40)
    # mini Queens board: 5x5 coloured regions, one hamster per row/column/region
    layout = ["AAAAA", "BBAAA", "CBBAD", "CCCED", "CCCEE"]
    cols = {"A": (155, 246, 255, 255), "B": (255, 214, 165, 255), "C": (253, 255, 182, 255),
            "D": (202, 255, 191, 255), "E": (255, 173, 173, 255)}
    sol = [2, 0, 4, 1, 3]
    cs, bx, by = 22, 132, 9
    c.round_rect(bx - 5, by - 5, bx + 5 * cs + 5, by + 5 * cs + 5, 7, BROWN)
    for r in range(5):
        for k in range(5):
            c.rect(bx + k * cs, by + r * cs, bx + (k + 1) * cs, by + (r + 1) * cs, cols[layout[r][k]])
    for r in range(5):
        for k in range(5):
            if k < 4 and layout[r][k] != layout[r][k + 1]:
                c.rect(bx + (k + 1) * cs - 1.2, by + r * cs, bx + (k + 1) * cs + 1.2, by + (r + 1) * cs, BROWN)
            if r < 4 and layout[r][k] != layout[r + 1][k]:
                c.rect(bx + k * cs, by + (r + 1) * cs - 1.2, bx + (k + 1) * cs, by + (r + 1) * cs + 1.2, BROWN)
    for r in range(5):
        hamster(c, bx + sol[r] * cs + cs / 2, by + r * cs + cs / 2 + 1, cs * 0.3)
    c.to_png(os.path.join(ROOT, "banner.png"))


def make_wav():
    rate = 22050
    notes = [(523.25, 0.00), (659.25, 0.16), (783.99, 0.32), (1046.5, 0.48)]
    total = 1.4
    n = int(rate * total)
    samples = [0.0] * n
    for f, start in notes:
        first = int(start * rate)
        for i in range(n - first):
            t = i / rate
            env = math.exp(-t * 5.0) * min(1.0, t * 200)
            v = 0.32 * env * (math.sin(2 * math.pi * f * t) + 0.25 * math.sin(4 * math.pi * f * t))
            samples[first + i] += v
    with wave.open(os.path.join(ROOT, "banner.wav"), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(b"".join(struct.pack("<h", int(max(-1, min(1, s)) * 32000)) for s in samples))


if __name__ == "__main__":
    os.makedirs(ROOT, exist_ok=True)
    make_icon()
    make_banner()
    make_wav()
    print("assets written to", os.path.normpath(ROOT))
