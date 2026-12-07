"""Draw the original SkiJet HUD art (RGBA PNGs) into the module folder given as argv[1]."""
import os, sys, random
from PIL import Image, ImageDraw

out = sys.argv[1]
os.makedirs(out, exist_ok=True)
W, H, GROUND = 224, 96, 78   # playfield; ground surface y
T = (0, 0, 0, 0)

def save(im, name):
    im.save(os.path.join(out, "SkiJet" + name + ".png"))

def sprite(rows, pal):
    h, w = len(rows), max(len(r) for r in rows)
    im = Image.new("RGBA", (w, h), T)
    for y, r in enumerate(rows):
        for x, c in enumerate(r):
            if c != ".":
                im.putpixel((x, y), pal[c])
    return im

# Sky: dusk gradient with a few stars.
sky = Image.new("RGBA", (W, H))
top, bot = (14, 20, 48), (176, 92, 60)
for y in range(H):
    t = min(1, y / GROUND)
    c = tuple(int(top[i] + (bot[i] - top[i]) * t * t) for i in range(3))
    for x in range(W):
        sky.putpixel((x, y), c + (255,))
random.seed(7)
for _ in range(30):
    x, y = random.randrange(W), random.randrange(30)
    sky.putpixel((x, y), (220, 220, 255, 255))
d = ImageDraw.Draw(sky)
d.ellipse((92, 8, 104, 20), fill=(240, 226, 190, 255))        # a pale moon, clear of the score
save(sky, "Sky")

# Far ridge: W wide and seamless (two copies scroll side by side). Formatted text drops a
# bitmap wider than its control, and the control is forced to the HUD's width, so nothing
# here may be wider than W.
ridge = Image.new("RGBA", (W, 40), T)
d = ImageDraw.Draw(ridge)
random.seed(3)
hs = [random.randrange(6, 30) for _ in range(W // 16)]
hs.append(hs[0])
d.polygon([(0, 40)] + [(i * 16, h) for i, h in enumerate(hs)] + [(W, 40)], fill=(48, 34, 58, 255))
save(ridge, "Ridge")

# Ground strip: W wide, tiles every 16 px so it is seamless too.
gw, gh = W, H - GROUND
ground = Image.new("RGBA", (gw, gh), (92, 78, 70, 255))
d = ImageDraw.Draw(ground)
d.rectangle((0, 0, gw, 2), fill=(214, 220, 232, 255))           # snow crust
d.line((0, 3, gw, 3), fill=(150, 150, 168, 255))
for x0 in range(0, gw, 16):
    d.point([(x0 + 3, 7), (x0 + 11, 11), (x0 + 6, 14), (x0 + 13, 5)], fill=(64, 52, 48, 255))
    d.line((x0 + 8, 8, x0 + 10, 8), fill=(120, 104, 92, 255))
save(ground, "Ground")

# Player: a light armor on skis. 14 x 18.
P = {"h": (210, 170, 60, 255), "v": (90, 220, 255, 255), "a": (150, 156, 170, 255),
     "d": (70, 74, 90, 255), "s": (230, 230, 240, 255), "p": (110, 80, 50, 255)}
body = [
    ".....hhhh.....",
    "....hhhhhh....",
    "....hhvvvv....",
    "....hhhhhh....",
    ".....aaaa.....",
    "..ppaaaaaaa...",
    "..ppaaaaaaaa..",
    "..ppaaaaa.aa..",
    "..ppaaaaa..a..",
    "...daaaaa.....",
    "....ddddd.....",
]
run1 = body + ["....dd.dd.....", "...dd...dd....", "...d.....d....", "..ss.....ss...", ".sssssssssssss", ".............."]
run2 = body + ["....dd.dd.....", "....dd.dd.....", "....d...d.....", "...ss...ss....", ".sssssssssssss", ".............."]
jet = body + ["....dd.dd.....", "....dd.dd.....", ".f..ddddd.....", "ff..ss.ss.....", "fy.sssssssssss", "y............."]
P2 = dict(P, f=(255, 150, 40, 255), y=(255, 236, 120, 255))
save(sprite(run1, P), "Run1")
save(sprite(run2, P), "Run2")
save(sprite(jet, P2), "Jet")

# Mine: 10 x 5, low, jump it.
save(sprite([
    "....rr....",
    "..gggggg..",
    ".gddddddg.",
    "gddddddddg",
    "gggggggggg"], {"r": (255, 40, 40, 255), "g": (120, 128, 110, 255), "d": (70, 76, 64, 255)}), "Mine")

# Turret: 12 x 16, tall, jet over it.
save(sprite([
    "............",
    "..bbbbbbbbbb",
    ".bbbbbbb....",
    ".kkkkk......",
    "kkkkkkk.....",
    "kkkekkk.....",
    "kkkkkkk.....",
    ".kkkkk......",
    "...kk.......",
    "...kk.......",
    "..kkkk......",
    "..kkkk......",
    ".kkkkkk.....",
    ".kkkkkk.....",
    "kkkkkkkk....",
    "kkkkkkkk...."], {"b": (60, 64, 72, 255), "k": (100, 104, 116, 255), "e": (255, 80, 60, 255)}), "Turret")

# Disc: 16 x 5, flies in at head height-plus; don't jet into it.
save(sprite([
    "...........www..",
    "......cc..wbbbw.",
    "..ccccccc.wbbbbw",
    "......cc..wbbbw.",
    "...........www.."], {"w": (235, 240, 255, 255), "b": (80, 150, 255, 255), "c": (120, 180, 255, 140)}), "Disc")

# Energy bar pieces: 1 x 4 fill (stretched by repetition in script is not possible, so 40 px).
save(Image.new("RGBA", (40, 4), (90, 220, 255, 255)), "Energy")
print("ok")
