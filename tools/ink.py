"""Small drawing helpers for the print, in screen pixels at S times the size (Pillow). The same file serves both twins."""
import math
import os

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
S = 3
FILES = {"semi": "BarlowSemiCondensed-SemiBold.ttf", "medium": "BarlowSemiCondensed-Medium.ttf", "black": "TitilliumWeb-Black.ttf", "bold": "TitilliumWeb-Bold.ttf"}


def font(size, kind="semi", s=S):
    return ImageFont.truetype(os.path.join(HERE, "fonts", FILES[kind]), int(round(size * s)))


def text(d, x, y, t, size, fill, anchor="lm", kind="semi", track=0.0, fit=None, s=S):
    """Text at a screen pixel; returns its width. Too wide for `fit`: first the tracking goes, then the size, never below 80 %."""
    def width(f, k): return sum(f.getlength(c) for c in t) / s + k * (len(t) - 1) if k else f.getlength(t) / s
    f = font(size, kind, s)
    while fit and width(f, track) > fit and track > 0: track = max(0, track - 0.25)
    least = size * 0.8
    while fit and width(f, track) > fit and size > least: size -= 0.5; f = font(size, kind, s)
    w = width(f, track)
    assert not fit or w <= fit + 0.5, (t, w, fit)
    if not track:
        d.text((x * s, y * s), t, font=f, fill=fill, anchor=anchor)
        return w
    cx = x - w / 2.0 if anchor[0] == "m" else x - w if anchor[0] == "r" else x
    for c in t:
        d.text((cx * s, y * s), c, font=f, fill=fill, anchor="l" + anchor[1])
        cx += f.getlength(c) / s + track
    return w


def rr(d, box, r, fill=None, outline=None, width=1.0, s=S):
    d.rounded_rectangle([v * s for v in box], radius=r * s, fill=fill, outline=outline, width=max(1, int(round(width * s))))


def line(d, pts, fill, w=1.0, s=S):
    d.line([(a * s, b * s) for a, b in pts], fill=fill, width=max(1, int(round(w * s))), joint="curve")


def dot(d, x, y, r, fill=None, outline=None, width=1.0, s=S):
    d.ellipse([(x - r) * s, (y - r) * s, (x + r) * s, (y + r) * s], fill=fill, outline=outline, width=max(1, int(round(width * s))))


def marks(d, x, y, r, n, bipolar, big, small, zero):
    """The scale round a knob: eleven marks, or one for each choice of a short list."""
    each = 2 <= n <= 9
    n = n if each else 11
    for i in range(n):
        a = math.radians(-135 + 270.0 * i / (n - 1))
        major = each or i in (0, 5, 10)
        r0, r1 = r + 4, r + (9 if major else 7)
        line(d, [(x + q * math.sin(a), y - q * math.cos(a)) for q in (r0, r1)], zero if bipolar and i * 2 == n - 1 else big if major else small, 2.0 if major else 1.4)
