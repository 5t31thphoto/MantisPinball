"""PINMANTIS offline table baker.

Heightfield + material maps rendered with lights, soft shadows, ambient
occlusion, glossy speculars and environment reflections, supersampled 2x,
then written as a baseline 4:4:4 JPEG for flash (decoded once at load).
"""
import io
import math
import os

import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy import ndimage

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
GF = "/usr/share/fonts/truetype/google-fonts"

# materials
(FELT, CUSHION, WOOD, BRASS, HOLE, CHROME, RUBBER, PLASTIC, PLASTIC_GOLD,
 INSERT, APRON, PEARL, GOLDPRINT, STONE, JADE, PAINT) = range(16)

# albedo (sRGB), spec strength, shininess, metallic, env
MAT = {
    FELT: ((14, 96, 66), 0.03, 6, 0, 0.0),
    CUSHION: ((12, 84, 58), 0.05, 8, 0, 0.0),
    WOOD: ((98, 34, 20), 0.55, 70, 0, 0.10),
    BRASS: ((214, 166, 74), 0.9, 60, 1, 0.55),
    HOLE: ((10, 8, 8), 0.0, 1, 0, 0.0),
    CHROME: ((205, 210, 220), 1.0, 90, 1, 0.75),
    RUBBER: ((26, 24, 24), 0.35, 24, 0, 0.0),
    PLASTIC: ((232, 218, 188), 0.45, 50, 0, 0.05),
    PLASTIC_GOLD: ((196, 146, 54), 0.7, 50, 1, 0.3),
    INSERT: ((255, 255, 255), 0.6, 90, 0, 0.03),
    APRON: ((224, 212, 184), 0.30, 30, 0, 0.0),
    PEARL: ((242, 238, 226), 0.7, 80, 0, 0.1),
    GOLDPRINT: ((196, 146, 54), 0.5, 30, 1, 0.15),
    STONE: ((120, 112, 98), 0.08, 10, 0, 0.0),
    JADE: ((40, 140, 110), 0.6, 60, 0, 0.1),
    PAINT: ((200, 60, 40), 0.3, 30, 0, 0.0),
}


def srgb_to_lin(c):
    c = np.asarray(c, np.float32) / 255.0
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def lin_to_srgb(c):
    c = np.clip(c, 0, 1)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * c ** (1 / 2.4) - 0.055)


class Light:
    def __init__(self, pos, color, intensity, cone=None, cone_pow=1.0):
        self.pos = np.array(pos, np.float32)
        self.color = np.array(color, np.float32)
        self.intensity = intensity
        self.cone = None if cone is None else np.array(cone, np.float32) / np.linalg.norm(cone)
        self.cone_pow = cone_pow


def value_noise(shape, scale, seed):
    rng = np.random.default_rng(seed)
    gh, gw = int(shape[0] / scale) + 3, int(shape[1] / scale) + 3
    g = rng.random((gh, gw)).astype(np.float32)
    yy = np.arange(shape[0]) / scale
    xx = np.arange(shape[1]) / scale
    Y, X = np.meshgrid(yy, xx, indexing="ij")
    return ndimage.map_coordinates(g, [Y, X], order=3, mode="wrap")


class Canvas:
    def __init__(self, w, h, s=2):
        self.W, self.H, self.S = w, h, s
        self.shape = (h * s, w * s)
        ys = (np.arange(h * s) + 0.5) / s
        xs = (np.arange(w * s) + 0.5) / s
        self.Y, self.X = np.meshgrid(ys, xs, indexing="ij")
        self.insert_col = np.zeros(self.shape + (3,), np.float32)
        self.env_color = (0.55, 0.45, 0.35)

    # ---------- masks ----------
    def mask_polys(self, polys):
        img = Image.new("L", (self.W * self.S, self.H * self.S), 0)
        d = ImageDraw.Draw(img)
        for p in polys:
            d.polygon([(x * self.S, y * self.S) for (x, y) in p], fill=255)
        return np.array(img) > 127

    def radius(self, x, y):
        return np.hypot(self.X - x, self.Y - y)

    def mask_circle(self, x, y, r):
        return self.radius(x, y) < r

    def mask_arc_line(self, cx, cy, r, w):
        return np.abs(self.radius(cx, cy) - r) < w

    def dist_to(self, mask):
        if not mask.any():
            return np.full(self.shape, 1e6, np.float32)
        return (ndimage.distance_transform_edt(~mask) / self.S).astype(np.float32)

    def seg_dist(self, p, q):
        px, py = p
        qx, qy = q
        dx, dy = qx - px, qy - py
        l2 = dx * dx + dy * dy
        if l2 < 1e-9:
            return np.hypot(self.X - px, self.Y - py)
        t = np.clip(((self.X - px) * dx + (self.Y - py) * dy) / l2, 0, 1)
        return np.hypot(self.X - (px + t * dx), self.Y - (py + t * dy))

    # ---------- stamps (mutate h / mat in place) ----------
    @staticmethod
    def _apply(h, mat, region, hv, m):
        upd = region & (hv >= h - 0.05)
        h[upd] = hv[upd]
        mat[upd] = m

    def stamp_capsule(self, h, mat, p, q, rad, height, m):
        d = self.seg_dist(p, q)
        reg = d < rad
        hv = height * np.sqrt(np.clip(1 - (d / rad) ** 2, 0, 1)) + 0.0
        self._apply(h, mat, reg, hv.astype(np.float32), m)

    def stamp_post(self, h, mat, p, rad, height, m):
        d = np.hypot(self.X - p[0], self.Y - p[1])
        reg = d < rad
        hv = (height - 1.2 * (d / rad) ** 4).astype(np.float32)
        self._apply(h, mat, reg, hv, m)

    def stamp_poly(self, h, mat, pts, height, m, bevel=1.5):
        reg = self.mask_polys([pts])
        din = (ndimage.distance_transform_edt(reg) / self.S).astype(np.float32)
        t = np.clip(din / bevel, 0, 1)
        hv = height * (t * t * (3 - 2 * t)) + 0.3
        self._apply(h, mat, reg, hv.astype(np.float32), m)
        gold = reg & (din > 0.9) & (din < 1.9)
        mat[gold & (mat == m)] = PLASTIC_GOLD

    def stamp_diamond(self, h, mat, x, y, r, m, height):
        reg = (np.abs(self.X - x) + np.abs(self.Y - y) * 0.7) < r
        h[reg] = np.maximum(h[reg], height)
        mat[reg] = m

    def stamp_insert(self, h, mat, x, y, r, col):
        d = np.hypot(self.X - x, self.Y - y)
        disc = d < r
        rim = (d >= r) & (d < r + 0.9)
        base = h.copy()
        h[disc] = base[disc] + 0.35 * np.sqrt(np.clip(1 - (d[disc] / r) ** 2, 0, 1))
        mat[disc] = INSERT
        self.insert_col[disc] = srgb_to_lin(col)
        h[rim] = base[rim] + 0.6
        mat[rim] = CHROME

    # ---------- render ----------
    def render(self, h, mat, lights, ambient=0.15, view=(0, 0.55, 0.83),
               felt_rgb=None, wood_rgb=None, overrides=None):
        S = self.S
        mats = dict(MAT)
        if felt_rgb:
            mats[FELT] = (felt_rgb,) + MAT[FELT][1:]
            mats[CUSHION] = (tuple(int(c * 0.86) for c in felt_rgb),) + MAT[CUSHION][1:]
        if wood_rgb:
            mats[WOOD] = (wood_rgb,) + MAT[WOOD][1:]
        if overrides:
            mats.update(overrides)

        gy, gx = np.gradient(h.astype(np.float32))
        gx *= S
        gy *= S
        n = np.stack([-gx, -gy, np.ones_like(h)], -1)
        n /= np.linalg.norm(n, axis=-1, keepdims=True)

        alb = np.zeros(self.shape + (3,), np.float32)
        ks = np.zeros(self.shape, np.float32)
        shin = np.ones(self.shape, np.float32)
        metal = np.zeros(self.shape, np.float32)
        env = np.zeros(self.shape, np.float32)
        for m, (rgb, k, sh, mt, ev) in mats.items():
            sel = mat == m
            if not sel.any():
                continue
            alb[sel] = srgb_to_lin(rgb)
            ks[sel] = k
            shin[sel] = sh
            metal[sel] = mt
            env[sel] = ev
        ins = mat == INSERT
        alb[ins] = self.insert_col[ins] * 0.42 + 0.004

        # surface texture
        fine = value_noise(self.shape, 1.3 * S, 1) - 0.5
        broad = value_noise(self.shape, 40 * S, 2) - 0.5
        felt = (mat == FELT) | (mat == CUSHION) | (mat == GOLDPRINT)
        alb[felt] *= (1 + 0.07 * fine[felt] + 0.05 * broad[felt])[:, None]
        wd = mat == WOOD
        if wd.any():
            warp = value_noise(self.shape, 18 * S, 3)
            horiz = self.Y < 30
            coord = np.where(horiz, self.Y, self.X)
            along = np.where(horiz, self.X, self.Y)
            g = np.sin(coord * 2.7 + warp * 9.0 + np.sin(along * 0.05) * 1.5)
            g = 0.82 + 0.18 * g + 0.10 * (value_noise(self.shape, 4 * S, 4) - 0.5)
            alb[wd] *= g[wd][:, None]
        st = mat == STONE
        if st.any():
            sn = value_noise(self.shape, 3 * S, 5) * 0.5 + value_noise(self.shape, 11 * S, 6) * 0.5
            alb[st] *= (0.72 + 0.5 * sn[st])[:, None]

        # ambient occlusion
        hb = ndimage.gaussian_filter(h, 3.0 * S)
        ao = np.clip(1 - 0.16 * np.maximum(hb - h, 0), 0.3, 1)
        hb2 = ndimage.gaussian_filter(h, 1.0 * S)
        ao *= np.clip(1 - 0.12 * np.maximum(hb2 - h, 0), 0.5, 1)

        P = np.stack([self.X, self.Y, h], -1)
        V = np.array(view, np.float32)
        V /= np.linalg.norm(V)
        col = alb * (ambient * ao)[..., None]
        for li in lights:
            Lv = li.pos[None, None, :] - P
            dist = np.linalg.norm(Lv, axis=-1)
            Ld = Lv / dist[..., None]
            ndl = np.clip((n * Ld).sum(-1), 0, 1)
            att = li.intensity / (1 + (dist / 260.0) ** 2)
            if li.cone is not None:
                att *= np.clip((-Ld * li.cone).sum(-1), 0, 1) ** li.cone_pow
            sh = self._shadow(h, li)
            Hh = Ld + V
            Hh /= np.linalg.norm(Hh, axis=-1, keepdims=True)
            ndh = np.clip((n * Hh).sum(-1), 0, 1)
            spec = ks * ndh ** shin * (shin + 8) / 30.0 * (ndl > 0)
            spec_col = np.where(metal[..., None] > 0.5, alb, 1.0)
            lc = li.color[None, None, :]
            col += (alb * ndl[..., None] * (1 - metal[..., None] * 0.6) + spec[..., None] * spec_col * 0.9) \
                * (att * sh)[..., None] * lc
        # environment reflection (studio gradient)
        ndv = np.clip((n * V).sum(-1), 0, 1)
        Rv = 2 * ndv[..., None] * n - V
        sky = np.clip(Rv[..., 2], 0, 1) ** 2 * 0.9 + np.clip(-Rv[..., 1], 0, 1) * 0.25
        fres = env * (0.35 + 0.65 * (1 - ndv) ** 3)
        envc = np.array(self.env_color, np.float32)[None, None, :]
        col += np.where(metal[..., None] > 0.5, alb, envc) * (sky * fres)[..., None] * ao[..., None]

        hole = mat == HOLE
        depth = np.clip(-h / 10.0, 0, 1)
        col[hole] *= (1 - 0.9 * depth[hole])[:, None]

        col = 1 - np.exp(-col * 1.45)
        return lin_to_srgb(col).astype(np.float32)

    def _shadow(self, h, li):
        S = self.S
        sh = np.ones(self.shape, np.float32)
        P = np.stack([self.X, self.Y], -1)
        d = li.pos[None, None, :2] - P
        dl = np.linalg.norm(d, axis=-1) + 1e-6
        dirx, diry = d[..., 0] / dl, d[..., 1] / dl
        hz = li.pos[2] - h
        tan_el = hz / dl
        rows, cols = np.indices(self.shape).astype(np.float32)
        for s in np.arange(0.8, 26.0, 1.4):
            sx = cols + dirx * s * S
            sy = rows + diry * s * S
            hs = ndimage.map_coordinates(h, [sy, sx], order=1, mode="nearest")
            ray = h + tan_el * s
            sh = np.minimum(sh, np.clip(1 - (hs - ray - 0.15) * 1.2, 0, 1))
        return ndimage.gaussian_filter(sh, 1.1 * S)

    def text_on(self, rgb, text, center, size, color, font="Poppins-Bold"):
        path = f"{GF}/{font}.ttf"
        f = ImageFont.truetype(path, int(size * self.S * 1.25))
        img = Image.new("L", (self.W * self.S, self.H * self.S), 0)
        d = ImageDraw.Draw(img)
        bb = d.textbbox((0, 0), text, font=f)
        tw, th = bb[2] - bb[0], bb[3] - bb[1]
        d.text((center[0] * self.S - tw / 2 - bb[0], center[1] * self.S - th / 2 - bb[1]), text, font=f, fill=255)
        a = (np.array(img).astype(np.float32) / 255.0)[..., None]
        c = np.array(color, np.float32) / 255.0
        return rgb * (1 - a) + c * a

    def downsample(self, rgb):
        S = self.S
        h, w = self.H, self.W
        return rgb.reshape(h, S, w, S, 3).mean(axis=(1, 3))


def save_outputs(img, name, quality=90):
    """img: float sRGB HxWx3. Writes preview PNG, flash JPEG, host raw. Returns jpeg bytes."""
    out = os.path.join(ROOT, "tools", "out")
    os.makedirs(out, exist_ok=True)
    u8 = (np.clip(img, 0, 1) * 255 + 0.5).astype(np.uint8)
    im = Image.fromarray(u8, "RGB")
    im.save(os.path.join(out, f"{name}_deck.png"))
    buf = io.BytesIO()
    im.save(buf, "JPEG", quality=quality, subsampling=0, optimize=True, progressive=False)
    jpg = buf.getvalue()
    # host harness gets exactly what the device decodes
    dec = np.array(Image.open(io.BytesIO(jpg)).convert("RGB")).astype(np.uint16)
    r5 = (dec[..., 0] >> 3) << 11
    g6 = (dec[..., 1] >> 2) << 5
    b5 = dec[..., 2] >> 3
    raw = (r5 | g6 | b5).astype("<u2")
    hostdir = os.path.join(ROOT, "tools", "host", "assets")
    os.makedirs(hostdir, exist_ok=True)
    raw.tofile(os.path.join(hostdir, f"{name}_deck.rgb565"))
    return jpg


def bytes_array(name, data):
    lines = [f"static const uint8_t {name}[{len(data)}] PROGMEM = {{\n"]
    for i in range(0, len(data), 32):
        lines.append("  " + ",".join(str(b) for b in data[i:i + 32]) + ",\n")
    lines.append("};\n")
    lines.append(f"#define {name}_LEN {len(data)}\n")
    return "".join(lines)
