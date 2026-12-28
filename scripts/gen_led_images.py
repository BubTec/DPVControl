"""Generates the LED bar illustrations (GIF) in images/led/ for README.md. Needs Pillow.

Layout matches src/ledBar.cpp: strip 2 (top row) shows the battery, strip 1 (bottom row) the state.
Run from the repo root: python scripts/gen_led_images.py
"""

import glob
import os

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

OUT = os.path.join(os.path.dirname(__file__), "..", "images", "led")
N = 10
OFF = (42, 42, 42)
PINK, RED, BLUE, WHITE, ORANGE = (
    (203, 27, 242),
    (255, 0, 0),
    (0, 0, 255),
    (255, 255, 255),
    (227, 143, 9),
)
GREEN, BATRED = (10, 158, 8), (227, 11, 11)
W, H, D, GAP, S = 420, 130, 30, 9, 2  # S = render scale


def font(size):
    for name in ("arial.ttf", "DejaVuSans.ttf"):
        try:
            return ImageFont.truetype(name, size * S)
        except OSError:
            pass
    return ImageFont.load_default()


def battery(green):
    return [GREEN] * green + [BATRED] * (N - green)  # strip 2 is mounted mirrored


def bar(n, on, off=OFF):
    return [on] * n + [off] * (N - n)


def frame(strip1, strip2, caption):
    img = Image.new("RGB", (W * S, H * S), (17, 17, 17))
    glow = Image.new("RGB", img.size, (0, 0, 0))
    gd, d = ImageDraw.Draw(glow), ImageDraw.Draw(img)
    x0 = (W - (N * D + (N - 1) * GAP)) / 2
    for colors, y in ((strip2, 18), (strip1, 62)):
        for i, c in enumerate(colors):
            cx, cy = (x0 + i * (D + GAP) + D / 2) * S, (y + D / 2) * S
            if c != OFF:
                r = (D / 2 + 3) * S
                gd.ellipse((cx - r, cy - r, cx + r, cy + r), fill=c)
            r = (D / 2 - 2) * S
            d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=c, outline=(85, 85, 85))
    glow = glow.filter(ImageFilter.GaussianBlur(5 * S)).point(lambda v: int(v * 0.6))
    img = ImageChops.add(img, glow)
    ImageDraw.Draw(img).text(
        (W * S / 2, (H - 14) * S),
        caption,
        fill=(170, 170, 170),
        font=font(12),
        anchor="mm",
    )
    return img.resize((W, H), Image.LANCZOS)


def save(name, frames, ms=600):
    imgs = [frame(*f) for f in frames]
    imgs[0].save(
        os.path.join(OUT, name + ".gif"),
        save_all=True,
        append_images=imgs[1:],
        duration=ms,
        loop=0,
        optimize=False,
    )


os.makedirs(OUT, exist_ok=True)
for old in glob.glob(os.path.join(OUT, "*")):
    os.remove(old)

BAT = battery(7)  # battery shown in the examples (70 %)

# Power-on: red Knight Rider sweep, both strips run the same way visually (strip 2 is mounted mirrored)
trail = [(80, 0, 0), (26, 0, 0), (10, 0, 0)]
frames = []
for step, pos in enumerate(list(range(N)) + list(range(N - 1, -1, -1))):
    direction = 1 if step < N else -1
    s1, s2 = [OFF] * N, [OFF] * N
    for k, c in enumerate(trail):
        p = pos - k * direction
        if 0 <= p < N:
            s1[p] = c
            s2[p] = c
    frames.append((s1, s2, "Power-on: Knight Rider sweep"))
save("startup", frames, 60)

save("standby", [([ORANGE] * N, BAT, "Standby")])
save(
    "speed",
    [
        (bar(n, PINK), BAT, f"Driving: speed level {n}")
        for n in list(range(1, N + 1)) + [N] * 3
    ],
    450,
)
save(
    "cruise",
    [
        ([PINK] * (n - 1) + [RED] + [OFF] * (N - n), BAT, f"Cruise control: level {n}")
        for n in range(1, N + 1)
    ],
    450,
)
save(
    "reverse", [([RED if i % 2 == 0 else BLUE for i in range(N)], BAT, "Reverse mode")]
)
save(
    "lamp",
    [([OFF] * (N - n) + [WHITE] * n, BAT, f"Lamp level {n}") for n in range(1, 5)],
    1000,
)
save("flash", [([WHITE] * N, BAT, "Short light flash")])
save(
    "leak",
    [
        (bar(5, BLUE), BAT, "Leak: back sensor"),
        ([OFF] * 5 + [BLUE] * 5, BAT, "Leak: front sensor"),
        ([BLUE] * N, BAT, "Leak: both sensors"),
    ],
    1500,
)
save(
    "humidity",
    [
        (bar(5, BLUE), BAT, "Humidity warning (blinking 1 Hz)"),
        ([OFF] * N, BAT, "Humidity warning (blinking 1 Hz)"),
    ],
    500,
)
save(
    "battery",
    [(bar(0, PINK), battery(g), f"Battery {g * 10} %") for g in range(10, -1, -1)],
    600,
)


# Static overview of all states (for viewers that do not play GIFs)
states = [
    ("Standby", [ORANGE] * N),
    ("Speed level 3", bar(3, PINK)),
    ("Speed level 10 (max)", bar(10, PINK)),
    ("Cruise control, level 6", [PINK] * 5 + [RED] + [OFF] * 4),
    ("Reverse mode", [RED if i % 2 == 0 else BLUE for i in range(N)]),
    ("Lamp OFF (regular display)", bar(3, PINK)),
    ("Lamp level 1", [OFF] * 9 + [WHITE]),
    ("Lamp level 2", [OFF] * 8 + [WHITE] * 2),
    ("Lamp level 3", [OFF] * 7 + [WHITE] * 3),
    ("Lamp level 4", [OFF] * 6 + [WHITE] * 4),
    ("Light flash", [WHITE] * N),
    ("Leak: back sensor", bar(5, BLUE)),
    ("Leak: front sensor", [OFF] * 5 + [BLUE] * 5),
    ("Leak: both sensors", [BLUE] * N),
    ("Humidity warning (blinks)", bar(5, BLUE)),
]
cols = 2
rows = (len(states) + cols - 1) // cols
sheet = Image.new("RGB", (W * cols, H * rows), (17, 17, 17))
for idx, (cap, s1) in enumerate(states):
    sheet.paste(frame(s1, battery(7), cap), ((idx % cols) * W, (idx // cols) * H))
sheet.save(os.path.join(OUT, "overview.png"))
