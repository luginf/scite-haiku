#!/usr/bin/env python3
"""The SciTE icon in the Haiku vector format (HVIF): the striped blue ball of
gtk/Sci48M.png, redrawn. Writes icon.rdef next to this script; the result is in
the repository, run it again only to change the icon.
Usage: icon.py [preview.png]   (the preview needs Pillow)
"""
import math, os, sys

CX, CY, R = 32.0, 32.0, 30.0


def normalise(v):
    n = math.sqrt(sum(c * c for c in v))
    return tuple(c / n for c in v)


def cross(a, b):
    return (a[1]*b[2] - a[2]*b[1], a[2]*b[0] - a[0]*b[2], a[0]*b[1] - a[1]*b[0])


def circle(n=40):
    return [(CX + R * math.cos(2*math.pi*i/n), CY + R * math.sin(2*math.pi*i/n)) for i in range(n)]


def stripes():
    """Parallel rings around a tilted axis: the front half of each, as a ribbon
    thinning towards the edge of the ball. y points down, z to the viewer."""
    axis = normalise((0.62, -0.72, 0.30))
    u = normalise(cross(axis, (0, 0, 1)))
    v = cross(axis, u)
    result = []
    for lat in (-52, -32, -12, 8, 28, 48, 66):
        s, c = math.sin(math.radians(lat)), math.cos(math.radians(lat))
        points = []
        for i in range(360):
            a = math.radians(i)
            points.append(tuple(s*axis[k] + c*(math.cos(a)*u[k] + math.sin(a)*v[k]) for k in range(3)))
        # Start just after a hidden point so the visible arc is in one piece.
        start = next((i for i in range(360) if points[i][2] <= 0), 0)
        front = [p for p in points[start:] + points[:start] if p[2] > 0]
        if len(front) < 8:
            continue
        step = max(1, len(front) // 24)
        front = front[::step] + [front[-1]]
        sides = ([], [])
        for p in front:
            width = math.radians(0.6 + 4.2 * math.sqrt(p[2]))
            for sign, side in zip((1, -1), sides):
                q = normalise(tuple(p[k] + sign * width * axis[k] for k in range(3)))
                side.append((CX + R*q[0], CY + R*q[1]))
        result.append(sides[0] + sides[1][::-1])
    return result


# A radial gradient without transformation is centred on the top left corner
# with a radius of 64 units: the light comes from there.
BALL = [(0, (70, 110, 190)), (140, (38, 62, 128)), (255, (6, 8, 22))]
LINES = [(0, (255, 255, 255)), (80, (238, 246, 255)), (160, (120, 168, 240)), (255, (42, 62, 120))]
LAYERS = [(BALL, [circle()]), (LINES, stripes())]


def coord(value):
    n = round((value + 128) * 102)
    return bytes([0x80 | (n >> 8), n & 255])


def hvif():
    data = bytearray(b'ncif')
    data.append(len(LAYERS))                    # styles
    for stops, _ in LAYERS:
        data += bytes([2, 1, 4, len(stops)])    # gradient, radial, no alpha
        for offset, rgb in stops:
            data += bytes([offset, *rgb])
    paths = [p for _, layer in LAYERS for p in layer]
    data.append(len(paths))
    for path in paths:
        assert len(path) < 256
        data += bytes([(1 << 1) | (1 << 3), len(path)])   # closed, no curves
        for x, y in path:
            data += coord(x) + coord(y)
    data.append(len(LAYERS))                    # shapes
    first = 0
    for style, (_, layer) in enumerate(LAYERS):
        data += bytes([10, style, len(layer), *range(first, first + len(layer)), 0])
        first += len(layer)
    return bytes(data)


def preview(name):
    from PIL import Image, ImageDraw
    size, scale = 64 * 6, 6
    image = Image.new('RGBA', (size, size), (210, 210, 210, 255))
    for stops, layer in LAYERS:
        fill = Image.new('RGBA', (size, size))
        pixels = fill.load()
        for y in range(size):
            for x in range(size):
                t = min(255.0, math.hypot(x, y) / scale / 64 * 255)
                for (a, ca), (b, cb) in zip(stops, stops[1:]):
                    if a <= t <= b:
                        f = (t - a) / (b - a)
                        pixels[x, y] = tuple(round(p + (q - p)*f) for p, q in zip(ca, cb)) + (255,)
        mask = Image.new('L', (size, size))
        for path in layer:
            ImageDraw.Draw(mask).polygon([(x*scale, y*scale) for x, y in path], fill=255)
        image.paste(fill, (0, 0), mask)
    image.save(name)


data = hvif()
out = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'icon.rdef')
with open(out, 'w') as f:
    f.write('// Written by icon.py\nresource vector_icon {\n')
    f.write(''.join(f'\t$"{data[i:i+32].hex().upper()}"\n' for i in range(0, len(data), 32)))
    f.write('};\n')
if len(sys.argv) > 1:
    preview(sys.argv[1])
print(len(data), 'bytes')
