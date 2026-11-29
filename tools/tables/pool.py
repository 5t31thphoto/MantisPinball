#!/usr/bin/env python3
"""BREAK SHOT (pool table) — geometry + offline 3D bake.

Single source of truth: the same shapes produce the physics colliders
(src/gen/pool_table.h) and the pre-rendered lit deck (JPEG in flash).

    python3 tools/tables/pool.py
"""
import math
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bake  # noqa: E402

W, H = 240, 470
BALL_R = 6.3

# ---- felt (cushion faces) ----
L, R, T, B = 22, 198, 36, 330
LANE_IN, LANE_OUT = 212, 234
ARC_C = (212, 94)
ARC_R = 22
GATE_Y0, GATE_Y1 = 72, 94
PLUNGER_Y = 452
DRAIN_Y = 458

POCKETS = [  # x, y, hole radius
    (20, 34, 10.5), (200, 34, 10.5),
    (17, 183, 9.5), (203, 183, 9.5),
    (20, 332, 10.5), (200, 332, 10.5),
]
# throat polygons (felt floor reaching each pocket)
THROATS = [
    [(22, 46), (15, 39), (25, 29), (32, 36), (22, 36)],
    [(198, 46), (205, 39), (195, 29), (188, 36), (198, 36)],
    [(22, 172), (16, 175), (16, 191), (22, 194)],
    [(198, 172), (204, 175), (204, 191), (198, 194)],
    [(22, 320), (15, 327), (15, 337), (22, 344)],
    [(198, 320), (205, 327), (205, 337), (198, 344)],
]

RACK_APEX = (110, 150)

# flippers: pivot, length, base radius, tip radius, rest angle, up angle (deg)
FLIPPERS = [
    (70, 418, 33, 6.0, 3.0, 30, -28),
    (150, 418, 33, 6.0, 3.0, 150, 208),
]

# materials (must match engine/physics.h enum)
M_CUSHION, M_RAIL, M_METAL, M_RUBBER, M_SLING, M_GATE, M_POST = range(7)
F_ONEWAY = 1

COLL = []  # (ax, ay, bx, by, rad, mat, flags)


def seg(a, b, mat, rad=0.0, flags=0):
    COLL.append((a[0], a[1], b[0], b[1], rad, mat, flags))


def poly(pts, mat, rad=0.0, closed=False):
    for i in range(len(pts) - 1):
        seg(pts[i], pts[i + 1], mat, rad)
    if closed:
        seg(pts[-1], pts[0], mat, rad)


def arc_pts(c, r, a0, a1, n):
    return [(c[0] + r * math.cos(math.radians(a0 + (a1 - a0) * i / n)),
             c[1] + r * math.sin(math.radians(a0 + (a1 - a0) * i / n))) for i in range(n + 1)]


def SLING_PTS(m):
    return m((58, 350)), m((58, 380)), m((80, 398))


LOWER_FLOOR = [(22, 326), (198, 326), (198, 372), (156, 411), (160, 428), (128, 474),
               (92, 474), (60, 428), (64, 411), (22, 372)]


def mirror(p):
    return (220 - p[0], p[1])


def build_colliders():
    # cushions (pool rails) + jaws
    seg((22, 46), (22, 172), M_CUSHION)
    seg((22, 194), (22, 320), M_CUSHION)
    seg((32, 36), (188, 36), M_CUSHION)
    seg((198, 46), (198, GATE_Y0), M_CUSHION)
    seg((198, GATE_Y1), (198, 172), M_CUSHION)
    seg((198, 194), (198, 320), M_CUSHION)
    for th in THROATS:
        seg(th[0], th[1], M_CUSHION)
        if len(th) == 5:
            seg(th[2], th[3], M_CUSHION)
        else:
            seg(th[2], th[3], M_CUSHION)
    # pocket backs (only reached if a ball skims the hole edge)
    for (px, py, pr) in POCKETS:
        cx, cy = 110, 183
        ang = math.degrees(math.atan2(py - cy, px - cx))
        poly(arc_pts((px, py), pr + 4.5, ang - 80, ang + 80, 8), M_RAIL)
    # lower playfield: no outlanes. Outer walls slope straight into the
    # flipper pivots, so every side lane returns the ball to a flipper.
    for m in (lambda p: p, mirror):
        seg(m((22, 344)), m((22, 372)), M_RAIL)
        seg(m((22, 372)), m((64, 411)), M_METAL, 1.2)
        seg(m((64, 411)), m((60, 428)), M_RAIL)
        seg(m((60, 428)), m((92, 470)), M_RAIL)
    # shooter lane
    seg((LANE_IN, 470), (LANE_IN, GATE_Y1), M_RAIL)
    seg((LANE_OUT, 470), (LANE_OUT, ARC_C[1]), M_METAL)
    poly(arc_pts(ARC_C, ARC_R, 0, -90, 10), M_METAL)
    seg((LANE_IN, GATE_Y0), (198, GATE_Y0), M_METAL)
    seg((198, GATE_Y1), (LANE_IN, GATE_Y1), M_RAIL)
    # one-way gate: solid only from the felt side (normal points -x)
    seg((198, GATE_Y1), (198, GATE_Y0), M_GATE, 0.0, F_ONEWAY)


# lamps: name, x, y, radius, rgb
LAMPS = [
    ("SHOOT_AGAIN", 110, 446, 5, (255, 60, 50)),
    ("X2", 84, 368, 4, (255, 170, 40)),
    ("X3", 98, 359, 4, (255, 170, 40)),
    ("X4", 122, 359, 4, (255, 170, 40)),
    ("X5", 136, 368, 4, (255, 170, 40)),
    ("BANK", 110, 384, 6, (60, 150, 255)),
    ("RACK1", 94, 401, 3, (90, 255, 140)),
    ("RACK2", 102, 401, 3, (90, 255, 140)),
    ("RACK3", 110, 401, 3, (90, 255, 140)),
    ("RACK4", 118, 401, 3, (90, 255, 140)),
    ("RACK5", 126, 401, 3, (90, 255, 140)),
]


# ------------------------------------------------------------------
#  BAKE
# ------------------------------------------------------------------
def bake_deck():
    S = 2
    cv = bake.Canvas(W, H, S)

    # ---- floor regions ----
    felt = cv.mask_polys([[(L, T), (R, T), (R, B + 8), (L, B + 8)]] + THROATS)
    lower = cv.mask_polys([LOWER_FLOOR])
    lane = cv.mask_polys([[(LANE_IN, GATE_Y1), (LANE_OUT, GATE_Y1), (LANE_OUT, H + 4), (LANE_IN, H + 4)],
                          [(198, GATE_Y0), (LANE_IN, GATE_Y0), (LANE_IN, GATE_Y1), (198, GATE_Y1)]])
    lane |= cv.mask_circle(ARC_C[0], ARC_C[1], ARC_R) & (cv.X >= ARC_C[0]) & (cv.Y <= ARC_C[1])
    holes = np.zeros_like(felt)
    for (px, py, pr) in POCKETS:
        holes |= cv.mask_circle(px, py, pr)
    floor = felt | lower | lane | holes
    solid = ~floor

    d_felt = cv.dist_to(felt)
    d_other = cv.dist_to(lower | lane)
    d_floor = np.minimum(d_felt, d_other)

    # ---- height + material ----
    h = np.zeros(cv.shape, np.float32)
    mat = np.full(cv.shape, bake.FELT, np.uint8)

    cushion = solid & (d_felt < 6.0) & (d_felt <= d_other + 0.01) & (cv.Y < 346)
    t = np.clip(d_felt / 6.0, 0, 1)
    h = np.where(cushion, 3.0 + 2.8 * np.sqrt(t), h)
    mat[cushion] = bake.CUSHION

    wood = solid & ~cushion
    dw = np.where(cv.Y < 346, np.maximum(d_felt - 6.0, 0), d_floor)
    dw = np.minimum(dw, d_floor)
    edge = np.clip(dw / 2.5, 0, 1)
    hw = 5.8 + 2.6 * (1 - (1 - edge) ** 2)
    hw = np.where(cv.Y >= 346, 2.0 + 6.4 * (1 - (1 - np.clip(d_floor / 3.0, 0, 1)) ** 2), hw)
    h = np.where(wood, hw, h)
    mat[wood] = bake.WOOD
    # chrome lining on lower walls and lane
    lining = wood & (d_floor < 1.6) & ((cv.Y >= 346) | (cv.X > 200))
    mat[lining] = bake.CHROME
    # outer cabinet edge darker (lockdown bevel)
    outer = (cv.X < 3) | (cv.X > W - 3)
    h = np.where(outer, h + 1.5, h)

    # felt grain + subtle cloth
    # pocket holes
    for (px, py, pr) in POCKETS:
        r = cv.radius(px, py)
        hole = r < pr
        h = np.where(hole, -9.0 * np.clip(1 - (r / pr) ** 3, 0, 1) - 1.0, h)
        mat[hole] = bake.HOLE
        rim = (r >= pr) & (r < pr + 2.6) & solid
        h = np.where(rim, 8.6 + 0.8 * np.sin(np.clip((r - pr) / 2.6, 0, 1) * math.pi), h)
        mat[rim] = bake.BRASS

    # diamonds (pearl sights) on wood rails
    for k in range(1, 4):
        cv.stamp_diamond(h, mat, L + (R - L) * k / 4, 18, 2.4, bake.PEARL, 8.6)
    for k in range(1, 8):
        if k == 4:
            continue
        yy = T + (B - T) * k / 8
        cv.stamp_diamond(h, mat, 11, yy, 2.4, bake.PEARL, 8.6)
        cv.stamp_diamond(h, mat, 206, yy, 2.0, bake.PEARL, 8.6)

    # ---- lower playfield toys ----
    for m in (lambda p: p, mirror):
        fx, fy = m((70, 418))
        cv.stamp_post(h, mat, (fx, fy), 3.2, 2.0, bake.CHROME)

    # inserts
    for (_, lx, ly, lr, col) in LAMPS:
        cv.stamp_insert(h, mat, lx, ly, lr, col)

    # apron plate
    apron = (cv.Y > DRAIN_Y - 2) & (cv.X > 22) & (cv.X < 198)
    h = np.where(apron, 3.5, h)
    mat[apron] = bake.APRON

    # felt printing in lower area: art-deco gold pinstripes
    deco = np.zeros(cv.shape, bool)
    for off in (0.0, 3.0):
        deco |= cv.mask_arc_line(110, 470, 128 - off, 0.6)
    deco &= lower & ~felt & (cv.Y > 340) & (cv.Y < DRAIN_Y - 3)
    mat[deco & (mat == bake.FELT)] = bake.GOLDPRINT
    spot = cv.mask_circle(RACK_APEX[0], RACK_APEX[1], 1.4)
    mat[spot & (mat == bake.FELT)] = bake.PEARL

    # ---- lights ----
    lights = [
        # two shaded pendant lamps over the felt (warm pools of light)
        bake.Light((110, 112, 150), (1.00, 0.84, 0.62), 2.1, cone=(0.0, 0.0, -1.0), cone_pow=10.0),
        bake.Light((110, 262, 150), (1.00, 0.84, 0.62), 2.1, cone=(0.0, 0.0, -1.0), cone_pow=10.0),
        # cool fill over the flipper apron
        bake.Light((110, 430, 140), (0.55, 0.72, 1.00), 0.9, cone=(0.0, -0.25, -1.0), cone_pow=4.0),
        # low teal backbox glow raking down the table (long soft shadows)
        bake.Light((110, -90, 70), (0.25, 0.95, 0.85), 0.55),
    ]
    # lane floor: dark lacquered wood
    lanefloor = lane & ~felt & (cv.X > 200)
    mat[lanefloor & (mat == bake.FELT)] = bake.PAINT
    rgb = cv.render(h, mat, lights, ambient=0.07, view=(0.0, 0.55, 0.83),
                    overrides={bake.PAINT: ((40, 22, 16), 0.5, 60, 0, 0.08)},
                    felt_rgb=(14, 96, 66), wood_rgb=(98, 34, 20))
    # apron text
    rgb = cv.text_on(rgb, "PINMANTIS", (110, 461), 7, (30, 24, 18), font="Poppins-Bold")
    rgb = cv.text_on(rgb, "BREAK SHOT", (110, 340), 7, (232, 190, 96), font="Poppins-Bold")
    return cv.downsample(rgb)


def emit(img):
    gen = os.path.join(bake.ROOT, "src", "gen")
    jpg = bake.save_outputs(img, "pool")
    lines = ["// generated by tools/tables/pool.py - do not edit\n#pragma once\n",
             "#include \"../engine/table_data.h\"\n\n"]
    lines.append(bake.bytes_array("POOL_DECK_JPG", jpg))
    lines.append(f"static const ColliderDef POOL_COLL[{len(COLL)}] PROGMEM = {{\n")
    for c in COLL:
        lines.append("  {%.2ff,%.2ff,%.2ff,%.2ff,%.2ff,%d,%d},\n" % c)
    lines.append("};\n")
    lines.append(f"static const PocketDef POOL_POCKETS[{len(POCKETS)}] PROGMEM = {{\n")
    for p in POCKETS:
        lines.append("  {%.1ff,%.1ff,%.1ff},\n" % p)
    lines.append("};\n")
    lines.append(f"static const FlipperDef POOL_FLIPPERS[{len(FLIPPERS)}] PROGMEM = {{\n")
    for f in FLIPPERS:
        lines.append("  {%.1ff,%.1ff,%.1ff,%.1ff,%.1ff,%.1ff,%.1ff},\n" % f)
    lines.append("};\n")
    lines.append(f"static const LampDef POOL_LAMPS[{len(LAMPS)}] PROGMEM = {{\n")
    for (_, x, y, r, c) in LAMPS:
        lines.append("  {%.1ff,%.1ff,%.1ff,%d,%d,%d},\n" % (x, y, r, c[0], c[1], c[2]))
    lines.append("};\n")
    for i, (n, *_r) in enumerate(LAMPS):
        lines.append(f"#define POOL_L_{n} {i}\n")
    lines.append(f"""
#define POOL_W {W}
#define POOL_H {H}
#define POOL_LANE_X {(LANE_IN + LANE_OUT) / 2:.1f}f
#define POOL_LANE_IN {LANE_IN}
#define POOL_LANE_OUT {LANE_OUT}
#define POOL_PLUNGER_Y {PLUNGER_Y}
#define POOL_DRAIN_Y {DRAIN_Y}
#define POOL_RACK_X {RACK_APEX[0]}.0f
#define POOL_RACK_Y {RACK_APEX[1]}.0f
#define POOL_FELT_L {L}
#define POOL_FELT_R {R}
#define POOL_FELT_T {T}
#define POOL_FELT_B {B}
""")
    with open(os.path.join(gen, "pool_table.h"), "w") as f:
        f.write("".join(lines))
    print(f"pool: {len(COLL)} colliders, deck jpeg {len(jpg)} bytes")


if __name__ == "__main__":
    build_colliders()
    emit(bake_deck())
