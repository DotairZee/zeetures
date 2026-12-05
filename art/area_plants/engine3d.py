"""
Lightweight 3D pre-rendered sprite engine (late-1990s 3D aesthetic).

Renders true 3D geometry (spline tubes, curved parametric leaves, SDF-sculpted
fruits/rocks/mounds, and blossom petals) into a 4x supersampled G-buffer with
soft upper-left directional lighting, depth-buffer self-shadowing, screen-space
ambient occlusion, mild specular highlights, and natural dark soft edges.
"""

import math
import numpy as np
from PIL import Image


# ---------------------------------------------------------------------------
# Fast deterministic 3D value noise & fBM (vectorized numpy)
# ---------------------------------------------------------------------------

def _hash3(ix, iy, iz):
    n = (ix * 374761393 + iy * 668265263 + iz * 2147483647) & 0xFFFFFFFF
    n = ((n ^ (n >> 13)) * 1274126177) & 0xFFFFFFFF
    n = n ^ (n >> 16)
    return (n & 0xFFFFFF) / 16777216.0


def noise3(x, y, z):
    """Smooth 3D value noise in [0, 1]. Accepts numpy arrays or floats."""
    ix = np.floor(x).astype(np.int64)
    iy = np.floor(y).astype(np.int64)
    iz = np.floor(z).astype(np.int64)
    fx = x - ix
    fy = y - iy
    fz = z - iz
    ux = fx * fx * (3.0 - 2.0 * fx)
    uy = fy * fy * (3.0 - 2.0 * fy)
    uz = fz * fz * (3.0 - 2.0 * fz)

    c000 = _hash3(ix, iy, iz)
    c100 = _hash3(ix + 1, iy, iz)
    c010 = _hash3(ix, iy + 1, iz)
    c110 = _hash3(ix + 1, iy + 1, iz)
    c001 = _hash3(ix, iy, iz + 1)
    c101 = _hash3(ix + 1, iy, iz + 1)
    c011 = _hash3(ix, iy + 1, iz + 1)
    c111 = _hash3(ix + 1, iy + 1, iz + 1)

    c00 = c000 + (c100 - c000) * ux
    c10 = c010 + (c110 - c010) * ux
    c01 = c001 + (c101 - c001) * ux
    c11 = c011 + (c111 - c011) * ux

    c0 = c00 + (c10 - c00) * uy
    c1 = c01 + (c11 - c01) * uy
    return c0 + (c1 - c0) * uz


def fbm3(x, y, z, octaves=3):
    val = 0.0
    amp = 0.55
    freq = 1.0
    norm = 0.0
    for _ in range(octaves):
        val = val + amp * noise3(x * freq, y * freq, z * freq)
        norm += amp
        amp *= 0.5
        freq *= 2.07
    return val / norm


# ---------------------------------------------------------------------------
# Math & spline helpers
# ---------------------------------------------------------------------------

def smin(a, b, k=1.2):
    """Polynomial smooth minimum for organic SDF blending."""
    h = np.clip(0.5 + 0.5 * (b - a) / k, 0.0, 1.0)
    return b * (1.0 - h) + a * h - k * h * (1.0 - h)


def normalize(v):
    v = np.asarray(v, dtype=np.float32)
    n = np.linalg.norm(v, axis=-1, keepdims=True)
    return v / np.maximum(n, 1e-8)


def rot_matrix(rx=0.0, ry=0.0, rz=0.0):
    """Euler XYZ rotation matrix (radians)."""
    cx, sx = math.cos(rx), math.sin(rx)
    cy, sy = math.cos(ry), math.sin(ry)
    cz, sz = math.cos(rz), math.sin(rz)
    Rx = np.array([[1, 0, 0], [0, cx, -sx], [0, sx, cx]], dtype=np.float32)
    Ry = np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]], dtype=np.float32)
    Rz = np.array([[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]], dtype=np.float32)
    return Rz @ Ry @ Rx


def catmull_rom(pts, samples_per_seg=10):
    """Evaluate a smooth 3D Catmull-Rom spline through control points."""
    pts = np.asarray(pts, dtype=np.float32)
    if len(pts) < 2:
        return pts
    if len(pts) == 2:
        ts = np.linspace(0.0, 1.0, samples_per_seg + 1, dtype=np.float32)[:, None]
        return pts[0] * (1.0 - ts) + pts[1] * ts

    ext = np.vstack([2 * pts[0] - pts[1], pts, 2 * pts[-1] - pts[-2]])
    out = []
    n_seg = len(pts) - 1
    for i in range(n_seg):
        p0, p1, p2, p3 = ext[i], ext[i + 1], ext[i + 2], ext[i + 3]
        t_vals = np.linspace(0.0, 1.0, samples_per_seg, endpoint=(i == n_seg - 1), dtype=np.float32)
        t = t_vals[:, None]
        t2 = t * t
        t3 = t2 * t
        seg = 0.5 * (
            (2.0 * p1)
            + (-p0 + p2) * t
            + (2.0 * p0 - 5.0 * p1 + 4.0 * p2 - p3) * t2
            + (-p0 + 3.0 * p1 - 3.0 * p2 + p3) * t3
        )
        out.append(seg)
    return np.vstack(out)


def bezier3(p0, p1, p2, p3, n=24):
    t = np.linspace(0.0, 1.0, n, dtype=np.float32)[:, None]
    u = 1.0 - t
    return (
        (u ** 3) * np.asarray(p0, dtype=np.float32)
        + 3 * (u ** 2) * t * np.asarray(p1, dtype=np.float32)
        + 3 * u * (t ** 2) * np.asarray(p2, dtype=np.float32)
        + (t ** 3) * np.asarray(p3, dtype=np.float32)
    )


def bezier2(p0, p1, p2, n=20):
    t = np.linspace(0.0, 1.0, n, dtype=np.float32)[:, None]
    u = 1.0 - t
    return (
        (u ** 2) * np.asarray(p0, dtype=np.float32)
        + 2 * u * t * np.asarray(p1, dtype=np.float32)
        + (t ** 2) * np.asarray(p2, dtype=np.float32)
    )


# ---------------------------------------------------------------------------
# Scene3D: 4x supersampled G-buffer renderer
# ---------------------------------------------------------------------------

class Scene3D:
    """
    Orthographic 3D G-buffer renderer for late-1990s pre-rendered game sprites.

    World space:
      x in [-width/2, +width/2]  (+X right)
      y in [0, height]           (+Y up; y=0 is bottom row of sprite)
      z                          (+Z toward camera)
    """

    def __init__(self, width, height, ss=4, y_bottom=0.0):
        self.width = int(width)
        self.height = int(height)
        self.ss = int(ss)
        self.y_bottom = float(y_bottom)

        self.W = self.width * self.ss
        self.H = self.height * self.ss

        # Pixel-center world coordinates
        xs = (np.arange(self.W, dtype=np.float32) + 0.5) / self.ss - self.width * 0.5
        ys = self.y_bottom + self.height - (np.arange(self.H, dtype=np.float32) + 0.5) / self.ss
        self.xs = xs
        self.ys = ys

        # G-buffers
        self.depth = np.full((self.H, self.W), -1e6, dtype=np.float32)
        self.mask = np.zeros((self.H, self.W), dtype=bool)
        self.normal = np.zeros((self.H, self.W, 3), dtype=np.float32)
        self.albedo = np.zeros((self.H, self.W, 3), dtype=np.float32)
        self.spec = np.zeros((self.H, self.W), dtype=np.float32)
        self.shininess = np.full((self.H, self.W), 16.0, dtype=np.float32)
        self.emissive = np.zeros((self.H, self.W, 3), dtype=np.float32)
        self.subsurface = np.zeros((self.H, self.W), dtype=np.float32)
        self.rim_strength = np.full((self.H, self.W), 1.0, dtype=np.float32)

        # Optional local point lights (e.g. glowing willow fruits)
        self.point_lights = []

    def add_point_light(self, pos, color, radius=32.0, intensity=0.55):
        self.point_lights.append((
            np.asarray(pos, dtype=np.float32),
            np.asarray(color, dtype=np.float32),
            float(radius),
            float(intensity),
        ))

    def _bbox_slices(self, xmin, xmax, ymin, ymax):
        px0 = int(math.floor((xmin + self.width * 0.5) * self.ss)) - 1
        px1 = int(math.ceil((xmax + self.width * 0.5) * self.ss)) + 1
        py0 = int(math.floor((self.y_bottom + self.height - ymax) * self.ss)) - 1
        py1 = int(math.ceil((self.y_bottom + self.height - ymin) * self.ss)) + 1
        px0 = max(0, min(self.W, px0))
        px1 = max(0, min(self.W, px1))
        py0 = max(0, min(self.H, py0))
        py1 = max(0, min(self.H, py1))
        return px0, px1, py0, py1

    # ------------------------------------------------------------------
    # Primitive 1: Smooth 3D Capsule-Spline Tube (stems, trunks, vines)
    # ------------------------------------------------------------------
    def add_tube(
        self,
        pts,
        radii,
        color=(0.35, 0.45, 0.25),
        color_end=None,
        spec=0.06,
        shininess=14.0,
        subsurface=0.10,
        emissive=(0.0, 0.0, 0.0),
        bark_freq=0.0,
        bark_amp=0.0,
        ring_freq=0.0,
        ring_amp=0.0,
        stripe_fn=None,
        color_fn=None,
        rim_strength=1.0,
    ):
        pts = np.asarray(pts, dtype=np.float32)
        n = len(pts)
        if n < 2:
            return
        if np.isscalar(radii):
            r_arr = np.full(n, float(radii), dtype=np.float32)
        else:
            r_arr = np.asarray(radii, dtype=np.float32)
            if len(r_arr) != n:
                r_arr = np.interp(
                    np.linspace(0, 1, n),
                    np.linspace(0, 1, len(r_arr)),
                    r_arr,
                ).astype(np.float32)

        c0 = np.asarray(color, dtype=np.float32)
        c1 = c0 if color_end is None else np.asarray(color_end, dtype=np.float32)
        em = np.asarray(emissive, dtype=np.float32)

        # Cumulative arc parameter t in [0, 1]
        diffs = np.diff(pts, axis=0)
        seg_lens = np.linalg.norm(diffs, axis=1)
        cum = np.concatenate([[0.0], np.cumsum(seg_lens)])
        total_len = max(float(cum[-1]), 1e-5)
        t_nodes = cum / total_len

        for i in range(n - 1):
            a = pts[i]
            b = pts[i + 1]
            ra = float(r_arr[i])
            rb = float(r_arr[i + 1])
            rmax = max(ra, rb)
            if rmax <= 0.05:
                continue

            xmin = min(a[0], b[0]) - rmax - 0.5
            xmax = max(a[0], b[0]) + rmax + 0.5
            ymin = min(a[1], b[1]) - rmax - 0.5
            ymax = max(a[1], b[1]) + rmax + 0.5
            px0, px1, py0, py1 = self._bbox_slices(xmin, xmax, ymin, ymax)
            if px0 >= px1 or py0 >= py1:
                continue

            gx = self.xs[px0:px1][None, :]
            gy = self.ys[py0:py1][:, None]

            ab = b - a
            ab_xy2 = float(ab[0] * ab[0] + ab[1] * ab[1])
            if ab_xy2 < 1e-6:
                u = np.zeros((py1 - py0, px1 - px0), dtype=np.float32)
            else:
                u = ((gx - a[0]) * ab[0] + (gy - a[1]) * ab[1]) / ab_xy2
                u = np.clip(u, 0.0, 1.0)

            cx = a[0] + u * ab[0]
            cy = a[1] + u * ab[1]
            cz = a[2] + u * ab[2]
            r = ra + u * (rb - ra)

            dx = gx - cx
            dy = gy - cy
            d2 = dx * dx + dy * dy
            r2 = r * r
            hit = d2 <= r2
            if not np.any(hit):
                continue

            dz = np.sqrt(np.maximum(r2 - d2, 0.0))
            z = cz + dz

            depth_sub = self.depth[py0:py1, px0:px1]
            vis = hit & (z > depth_sub)
            if not np.any(vis):
                continue

            # Surface normal of tapered capsule
            inv_r = 1.0 / np.maximum(r, 1e-4)
            nx = dx * inv_r
            ny = dy * inv_r
            nz = dz * inv_r

            # Slight taper normal correction along segment direction
            seg_l = max(float(seg_lens[i]), 1e-4)
            dr_dl = (rb - ra) / seg_l
            if abs(dr_dl) > 1e-4:
                tx, ty, tz = ab[0] / seg_l, ab[1] / seg_l, ab[2] / seg_l
                nx = nx - dr_dl * tx
                ny = ny - dr_dl * ty
                nz = nz - dr_dl * tz

            t_global = t_nodes[i] + u * (t_nodes[i + 1] - t_nodes[i])

            # Optional ring/bark normal bump and color modulation
            bump_shade = np.ones_like(z)
            if ring_freq > 0.0 and ring_amp > 0.0:
                ang = t_global * ring_freq * 2.0 * math.pi
                ring_s = np.sin(ang)
                ring_c = np.cos(ang)
                tx, ty = ab[0] / seg_l, ab[1] / seg_l
                nx = nx + ring_c * ring_amp * tx
                ny = ny + ring_c * ring_amp * ty
                bump_shade = bump_shade * (1.0 + 0.14 * ring_s)

            if bark_freq > 0.0 and bark_amp > 0.0:
                bn = fbm3(gx * bark_freq, gy * bark_freq, z * bark_freq, octaves=2)
                bn_x = fbm3((gx + 0.35) * bark_freq, gy * bark_freq, z * bark_freq, octaves=2)
                bn_y = fbm3(gx * bark_freq, (gy + 0.35) * bark_freq, z * bark_freq, octaves=2)
                nx = nx + (bn - bn_x) * bark_amp * 2.5
                ny = ny + (bn - bn_y) * bark_amp * 2.5
                bump_shade = bump_shade * (0.86 + 0.28 * bn)

            nlen = np.sqrt(nx * nx + ny * ny + nz * nz)
            nx = nx / np.maximum(nlen, 1e-6)
            ny = ny / np.maximum(nlen, 1e-6)
            nz = nz / np.maximum(nlen, 1e-6)

            if color_fn is not None:
                col = color_fn(t_global, gx, gy, z, nx, ny, nz)
            else:
                tg = t_global[..., None]
                col = (c0 * (1.0 - tg) + c1 * tg) * bump_shade[..., None]
                if stripe_fn is not None:
                    col = stripe_fn(col, t_global, gx, gy, z, nx, ny, nz)

            depth_sub[vis] = z[vis]
            self.mask[py0:py1, px0:px1][vis] = True
            self.normal[py0:py1, px0:px1][vis] = np.stack([nx[vis], ny[vis], nz[vis]], axis=-1)
            self.albedo[py0:py1, px0:px1][vis] = np.clip(col[vis], 0.0, 1.5)
            self.spec[py0:py1, px0:px1][vis] = spec
            self.shininess[py0:py1, px0:px1][vis] = shininess
            self.subsurface[py0:py1, px0:px1][vis] = subsurface
            self.emissive[py0:py1, px0:px1][vis] = em
            self.rim_strength[py0:py1, px0:px1][vis] = rim_strength

    # ------------------------------------------------------------------
    # Primitive 2: Sculpted 3D SDF Solid (fruits, rocks, moss mounds)
    # ------------------------------------------------------------------
    def add_sdf_solid(
        self,
        center,
        bound_radius,
        sdf_fn,
        color_fn,
        rot=(0.0, 0.0, 0.0),
        spec=0.35,
        shininess=28.0,
        subsurface=0.18,
        emissive_fn=None,
        rim_strength=1.0,
        max_steps=42,
    ):
        """
        Orthographic 3D sphere-traced solid in local rotated coordinates.
        sdf_fn(lx, ly, lz) -> signed distance (<=0 inside) in local space.
        color_fn(lx, ly, lz, nx, ny, nz) -> (..., 3) RGB albedo.
        """
        c = np.asarray(center, dtype=np.float32)
        R = rot_matrix(*rot)
        Rt = R.T  # world -> local
        br = float(bound_radius)

        px0, px1, py0, py1 = self._bbox_slices(c[0] - br, c[0] + br, c[1] - br, c[1] + br)
        if px0 >= px1 or py0 >= py1:
            return

        gx = self.xs[px0:px1][None, :]
        gy = self.ys[py0:py1][:, None]

        # Sphere-bounding test in XY
        dx = gx - c[0]
        dy = gy - c[1]
        in_circle = (dx * dx + dy * dy) <= (br * br)
        if not np.any(in_circle):
            return

        # Ray starts at z = c[2] + br, marches in -Z direction
        # Work only on active pixels inside bounding disk for speed
        iy_idx, ix_idx = np.where(in_circle)
        wx = gx[0, ix_idx]
        wy = gy[iy_idx, 0]
        wz = np.full_like(wx, c[2] + br)
        z_min = c[2] - br

        # Ray direction in local space is Rt @ [0, 0, -1]
        rd_l = -Rt[:, 2]
        # Start point in local space
        rel_x = wx - c[0]
        rel_y = wy - c[1]
        rel_z = wz - c[2]
        lx = Rt[0, 0] * rel_x + Rt[0, 1] * rel_y + Rt[0, 2] * rel_z
        ly = Rt[1, 0] * rel_x + Rt[1, 1] * rel_y + Rt[1, 2] * rel_z
        lz = Rt[2, 0] * rel_x + Rt[2, 1] * rel_y + Rt[2, 2] * rel_z

        t = np.zeros_like(wx)
        max_t = 2.0 * br
        hit = np.zeros(len(wx), dtype=bool)
        active = np.ones(len(wx), dtype=bool)

        for _ in range(max_steps):
            if not np.any(active):
                break
            ax = lx[active] + rd_l[0] * t[active]
            ay = ly[active] + rd_l[1] * t[active]
            az = lz[active] + rd_l[2] * t[active]
            d = sdf_fn(ax, ay, az)

            h_now = d < 0.015
            if np.any(h_now):
                act_idx = np.where(active)[0]
                hit[act_idx[h_now]] = True
                active[act_idx[h_now]] = False

            step = np.maximum(d * 0.78, 0.025)
            act_idx = np.where(active)[0]
            still = ~h_now
            if np.any(still):
                t_new = t[act_idx] + step[still]
                over = t_new > max_t
                t[act_idx] = t_new
                if np.any(over):
                    active[act_idx[over]] = False

        if not np.any(hit):
            return

        h_idx = np.where(hit)[0]
        hy = iy_idx[h_idx]
        hx = ix_idx[h_idx]
        zhit = (c[2] + br) - t[h_idx]

        depth_sub = self.depth[py0:py1, px0:px1]
        vis = zhit > depth_sub[hy, hx]
        if not np.any(vis):
            return

        h_idx = h_idx[vis]
        hy = hy[vis]
        hx = hx[vis]
        zhit = zhit[vis]

        px = lx[h_idx] + rd_l[0] * t[h_idx]
        py = ly[h_idx] + rd_l[1] * t[h_idx]
        pz = lz[h_idx] + rd_l[2] * t[h_idx]

        # Smooth 3D gradient normal (central differences in local space)
        eps = 0.08
        gnx = sdf_fn(px + eps, py, pz) - sdf_fn(px - eps, py, pz)
        gny = sdf_fn(px, py + eps, pz) - sdf_fn(px, py - eps, pz)
        gnz = sdf_fn(px, py, pz + eps) - sdf_fn(px, py, pz - eps)
        glen = np.sqrt(gnx * gnx + gny * gny + gnz * gnz)
        gnx /= np.maximum(glen, 1e-6)
        gny /= np.maximum(glen, 1e-6)
        gnz /= np.maximum(glen, 1e-6)

        # Rotate normal back to world space
        wnx = R[0, 0] * gnx + R[0, 1] * gny + R[0, 2] * gnz
        wny = R[1, 0] * gnx + R[1, 1] * gny + R[1, 2] * gnz
        wnz = R[2, 0] * gnx + R[2, 1] * gny + R[2, 2] * gnz

        col = color_fn(px, py, pz, wnx, wny, wnz)
        if np.ndim(col) == 1:
            col = np.broadcast_to(col, (len(px), 3))

        if emissive_fn is not None:
            em = emissive_fn(px, py, pz, wnx, wny, wnz)
        else:
            em = np.zeros((len(px), 3), dtype=np.float32)

        depth_sub[hy, hx] = zhit
        self.mask[py0:py1, px0:px1][hy, hx] = True
        self.normal[py0:py1, px0:px1][hy, hx] = np.stack([wnx, wny, wnz], axis=-1)
        self.albedo[py0:py1, px0:px1][hy, hx] = np.clip(col, 0.0, 1.5)
        self.spec[py0:py1, px0:px1][hy, hx] = spec
        self.shininess[py0:py1, px0:px1][hy, hx] = shininess
        self.subsurface[py0:py1, px0:px1][hy, hx] = subsurface
        self.emissive[py0:py1, px0:px1][hy, hx] = em
        self.rim_strength[py0:py1, px0:px1][hy, hx] = rim_strength

    # ------------------------------------------------------------------
    # Primitive 3: Curved 3D Parametric Leaf / Petal Mesh
    # ------------------------------------------------------------------
    def _rasterize_grid(
        self,
        P,
        N,
        U,
        V,
        color_fn,
        spec=0.10,
        shininess=16.0,
        subsurface=0.22,
        emissive=(0.0, 0.0, 0.0),
        rim_strength=0.92,
        double_sided=True,
    ):
        """
        Rasterize a smooth (Nu, Nv, 3) parametric surface grid into the G-buffer
        via exact barycentric triangle interpolation.
        """
        Nu, Nv, _ = P.shape
        em = np.asarray(emissive, dtype=np.float32)

        # Build triangle vertex indices
        p00 = P[:-1, :-1].reshape(-1, 3)
        p10 = P[1:, :-1].reshape(-1, 3)
        p01 = P[:-1, 1:].reshape(-1, 3)
        p11 = P[1:, 1:].reshape(-1, 3)

        n00 = N[:-1, :-1].reshape(-1, 3)
        n10 = N[1:, :-1].reshape(-1, 3)
        n01 = N[:-1, 1:].reshape(-1, 3)
        n11 = N[1:, 1:].reshape(-1, 3)

        u00 = U[:-1, :-1].reshape(-1)
        u10 = U[1:, :-1].reshape(-1)
        u01 = U[:-1, 1:].reshape(-1)
        u11 = U[1:, 1:].reshape(-1)

        v00 = V[:-1, :-1].reshape(-1)
        v10 = V[1:, :-1].reshape(-1)
        v01 = V[:-1, 1:].reshape(-1)
        v11 = V[1:, 1:].reshape(-1)

        # Two triangles per quad
        A = np.concatenate([p00, p10], axis=0)
        B = np.concatenate([p10, p11], axis=0)
        C = np.concatenate([p01, p01], axis=0)

        NA = np.concatenate([n00, n10], axis=0)
        NB = np.concatenate([n10, n11], axis=0)
        NC = np.concatenate([n01, n01], axis=0)

        UA = np.concatenate([u00, u10], axis=0)
        UB = np.concatenate([u10, u11], axis=0)
        UC = np.concatenate([u01, u01], axis=0)

        VA = np.concatenate([v00, v10], axis=0)
        VB = np.concatenate([v10, v11], axis=0)
        VC = np.concatenate([v01, v01], axis=0)

        # Area in XY
        areas = (B[:, 0] - A[:, 0]) * (C[:, 1] - A[:, 1]) - (B[:, 1] - A[:, 1]) * (C[:, 0] - A[:, 0])
        valid = np.abs(areas) > 1e-5
        if not np.any(valid):
            return

        A, B, C = A[valid], B[valid], C[valid]
        NA, NB, NC = NA[valid], NB[valid], NC[valid]
        UA, UB, UC = UA[valid], UB[valid], UC[valid]
        VA, VB, VC = VA[valid], VB[valid], VC[valid]
        areas = areas[valid]

        # Overall bounding box check
        xmin = float(min(A[:, 0].min(), B[:, 0].min(), C[:, 0].min()))
        xmax = float(max(A[:, 0].max(), B[:, 0].max(), C[:, 0].max()))
        ymin = float(min(A[:, 1].min(), B[:, 1].min(), C[:, 1].min()))
        ymax = float(max(A[:, 1].max(), B[:, 1].max(), C[:, 1].max()))
        gpx0, gpx1, gpy0, gpy1 = self._bbox_slices(xmin, xmax, ymin, ymax)
        if gpx0 >= gpx1 or gpy0 >= gpy1:
            return

        # Precompute local pixel coords for each triangle
        for k in range(len(A)):
            ax, ay, az = float(A[k, 0]), float(A[k, 1]), float(A[k, 2])
            bx, by, bz = float(B[k, 0]), float(B[k, 1]), float(B[k, 2])
            cx, cy, cz = float(C[k, 0]), float(C[k, 1]), float(C[k, 2])

            tx0 = int(math.floor((min(ax, bx, cx) + self.width * 0.5) * self.ss))
            tx1 = int(math.ceil((max(ax, bx, cx) + self.width * 0.5) * self.ss))
            ty0 = int(math.floor((self.y_bottom + self.height - max(ay, by, cy)) * self.ss))
            ty1 = int(math.ceil((self.y_bottom + self.height - min(ay, by, cy)) * self.ss))
            tx0 = max(0, min(self.W, tx0))
            tx1 = max(0, min(self.W, tx1))
            ty0 = max(0, min(self.H, ty0))
            ty1 = max(0, min(self.H, ty1))
            if tx0 >= tx1 or ty0 >= ty1:
                continue

            gx = self.xs[tx0:tx1][None, :]
            gy = self.ys[ty0:ty1][:, None]

            inv_area = 1.0 / float(areas[k])
            w0 = ((bx - gx) * (cy - gy) - (by - gy) * (cx - gx)) * inv_area
            w1 = ((cx - gx) * (ay - gy) - (cy - gy) * (ax - gx)) * inv_area
            w2 = 1.0 - w0 - w1

            inside = (w0 >= -1e-4) & (w1 >= -1e-4) & (w2 >= -1e-4)
            if not np.any(inside):
                continue

            z = w0 * az + w1 * bz + w2 * cz
            depth_sub = self.depth[ty0:ty1, tx0:tx1]
            vis = inside & (z > depth_sub)
            if not np.any(vis):
                continue

            w0v, w1v, w2v = w0[vis], w1[vis], w2[vis]
            uv = w0v * UA[k] + w1v * UB[k] + w2v * UC[k]
            vv = w0v * VA[k] + w1v * VB[k] + w2v * VC[k]

            nx = w0v * NA[k, 0] + w1v * NB[k, 0] + w2v * NC[k, 0]
            ny = w0v * NA[k, 1] + w1v * NB[k, 1] + w2v * NC[k, 1]
            nz = w0v * NA[k, 2] + w1v * NB[k, 2] + w2v * NC[k, 2]
            if double_sided:
                flip = nz < 0.0
                if np.any(flip):
                    nx = np.where(flip, -nx, nx)
                    ny = np.where(flip, -ny, ny)
                    nz = np.where(flip, -nz, nz)

            nlen = np.sqrt(nx * nx + ny * ny + nz * nz)
            nx /= np.maximum(nlen, 1e-6)
            ny /= np.maximum(nlen, 1e-6)
            nz /= np.maximum(nlen, 1e-6)

            col, dnx, dny = color_fn(uv, vv, nx, ny, nz)
            if dnx is not None:
                nx = nx + dnx
                ny = ny + dny
                nlen = np.sqrt(nx * nx + ny * ny + nz * nz)
                nx /= np.maximum(nlen, 1e-6)
                ny /= np.maximum(nlen, 1e-6)
                nz /= np.maximum(nlen, 1e-6)

            depth_sub[vis] = z[vis]
            self.mask[ty0:ty1, tx0:tx1][vis] = True
            self.normal[ty0:ty1, tx0:tx1][vis] = np.stack([nx, ny, nz], axis=-1)
            self.albedo[ty0:ty1, tx0:tx1][vis] = np.clip(col, 0.0, 1.5)
            self.spec[ty0:ty1, tx0:tx1][vis] = spec
            self.shininess[ty0:ty1, tx0:tx1][vis] = shininess
            self.subsurface[ty0:ty1, tx0:tx1][vis] = subsurface
            self.emissive[ty0:ty1, tx0:tx1][vis] = em
            self.rim_strength[ty0:ty1, tx0:tx1][vis] = rim_strength

    def add_leaf(
        self,
        base,
        tip,
        width=10.0,
        arch=3.5,
        droop=0.0,
        fold=0.35,
        cup=0.18,
        twist=0.0,
        face_dir=(0.0, 0.35, 1.0),
        shape="ovate",
        color_base=(0.24, 0.44, 0.22),
        color_tip=(0.38, 0.58, 0.28),
        vein_color=None,
        vein_strength=0.14,
        spec=0.11,
        shininess=16.0,
        subsurface=0.25,
        emissive=(0.0, 0.0, 0.0),
        nu=15,
        nv=9,
    ):
        """
        Build a smooth 3D curved botanical leaf surface from base to tip.
        """
        p0 = np.asarray(base, dtype=np.float32)
        p2 = np.asarray(tip, dtype=np.float32)
        chord = p2 - p0
        length = float(np.linalg.norm(chord))
        if length < 1e-4:
            return
        fwd = chord / length

        up_ref = normalize(np.asarray(face_dir, dtype=np.float32))
        if abs(float(np.dot(fwd, up_ref))) > 0.96:
            up_ref = np.array([0.0, 0.0, 1.0], dtype=np.float32)
        side = normalize(np.cross(up_ref, fwd))
        up = normalize(np.cross(fwd, side))

        us = np.linspace(0.0, 1.0, nu, dtype=np.float32)
        vs = np.linspace(-1.0, 1.0, nv, dtype=np.float32)
        U, V = np.meshgrid(us, vs, indexing="ij")

        # Width profile W(u) — soft, organic, rounded botanical silhouettes
        if shape == "ovate":
            s = np.maximum(np.sin(np.power(U, 0.76) * math.pi), 0.0)
            W = np.power(s, 0.78)
        elif shape == "rounded":
            # Lush, softly rounded garden shrub leaf (camellia / boxwood feel)
            s = np.maximum(np.sin(np.power(U, 0.84) * math.pi), 0.0)
            W = np.power(s, 0.56) * (0.85 + 0.22 * np.sin(U * math.pi))
        elif shape == "heart":
            # Plump cordate melon/vine leaf with soft rounded shoulders & soft tip
            s = np.maximum(np.sin(np.power(U, 0.62) * math.pi), 0.0)
            W = np.power(s, 0.68) * (1.0 + 0.24 * np.exp(-((U - 0.26) / 0.18) ** 2))
        elif shape == "lanceolate":
            s = np.maximum(np.sin(np.power(U, 0.78) * math.pi), 0.0)
            W = np.power(s, 0.82) * (1.0 - 0.12 * U)
        elif shape == "broad":
            # Broad rounded glossy tropical rosette leaf
            s = np.maximum(np.sin(np.power(U, 0.78) * math.pi), 0.0)
            W = np.power(s, 0.58)
        elif shape == "lobed":
            # Softly 3-to-5 lobed sculptural fig leaf
            s = np.maximum(np.sin(np.power(U, 0.74) * math.pi), 0.0)
            base_w = np.power(s, 0.62)
            lobes = 1.0 + 0.26 * np.sin(U * 3.0 * math.pi) * s
            W = base_w * lobes
        elif shape == "petal":
            s = np.maximum(np.sin(np.power(U, 0.70) * math.pi), 0.0)
            W = np.power(s, 0.62)
        else:
            W = np.maximum(np.sin(U * math.pi), 0.0)

        W = np.maximum(W, 0.0) * (width * 0.5)

        # Spine curve in local (fwd, up, side)
        # Arch lifts in the middle, droop bends the tip downwards in world Y
        mid_arch = 4.0 * U * (1.0 - U) * arch
        tip_droop = (U ** 2.2) * droop

        # Cross-section twist along u
        ang = twist * U
        ca, sa = np.cos(ang), np.sin(ang)
        s_vec = side[None, None, :] * ca[..., None] + up[None, None, :] * sa[..., None]
        u_vec = -side[None, None, :] * sa[..., None] + up[None, None, :] * ca[..., None]

        # V-fold at midrib + gentle transverse cup
        lat = V * W
        z_local = (
            mid_arch
            + fold * np.abs(V) * W * 0.45
            - cup * (V * V) * W * 0.35
        )

        P = (
            p0[None, None, :]
            + (U * length)[..., None] * fwd[None, None, :]
            + lat[..., None] * s_vec
            + z_local[..., None] * u_vec
        )
        P[..., 1] -= tip_droop

        # Compute smooth surface normals via central differences on the grid
        dP_du = np.zeros_like(P)
        dP_du[1:-1] = P[2:] - P[:-2]
        dP_du[0] = P[1] - P[0]
        dP_du[-1] = P[-1] - P[-2]

        dP_dv = np.zeros_like(P)
        dP_dv[:, 1:-1] = P[:, 2:] - P[:, :-2]
        dP_dv[:, 0] = P[:, 1] - P[:, 0]
        dP_dv[:, -1] = P[:, -1] - P[:, -2]

        N = np.cross(dP_du, dP_dv)
        # Ensure normal faces roughly toward face_dir
        nlen = np.linalg.norm(N, axis=-1, keepdims=True)
        N = N / np.maximum(nlen, 1e-6)

        cb = np.asarray(color_base, dtype=np.float32)
        ct = np.asarray(color_tip, dtype=np.float32)
        vc = (
            np.asarray(vein_color, dtype=np.float32)
            if vein_color is not None
            else np.clip(ct * 1.18 + 0.05, 0.0, 1.0)
        )

        def leaf_col(uv, vv, nx, ny, nz):
            t = np.clip(uv, 0.0, 1.0)[..., None]
            col = cb * (1.0 - t) + ct * t
            # Subtle organic surface mottle so leaves feel gently textured, not flat plastic
            mottle = 0.93 + 0.14 * np.sin(uv * 11.0 + vv * 5.0) * np.cos(uv * 6.0 - vv * 8.0)
            col = col * mottle[..., None]
            # Midrib + herringbone lateral veins
            midrib = np.exp(-((vv / 0.11) ** 2)) * (1.0 - 0.65 * uv)
            vein_phase = np.sin((uv * 7.5 - np.abs(vv) * 2.8) * math.pi)
            lat_vein = np.power(np.maximum(vein_phase, 0.0), 5.0) * (1.0 - np.abs(vv) * 0.65) * np.maximum(np.sin(uv * math.pi), 0.0)
            vein_mask = np.clip(midrib * 0.85 + lat_vein * 0.55, 0.0, 1.0) * vein_strength
            col = col * (1.0 - vein_mask[..., None]) + vc * vein_mask[..., None]
            # Subtle soft rounding shade toward blade margin
            edge_soft = 1.0 - 0.16 * (vv * vv)
            col = col * edge_soft[..., None]
            # Gentle normal perturbation for vein relief
            dnx = -np.sign(vv) * midrib * 0.14 + np.cos((uv * 7.5 - np.abs(vv) * 2.8) * math.pi) * 0.05
            dny = lat_vein * 0.07
            return col, dnx, dny

        self._rasterize_grid(
            P, N, U, V,
            color_fn=leaf_col,
            spec=spec,
            shininess=shininess,
            subsurface=subsurface,
            emissive=emissive,
            rim_strength=0.88,
        )

    def add_star_leaf(
        self,
        center,
        radius=8.5,
        n_lobes=5,
        tilt_x=0.25,
        tilt_y=0.0,
        spin=0.0,
        color_center=(0.45, 0.54, 0.22),
        color_tip=(0.56, 0.64, 0.25),
        spec=0.09,
        subsurface=0.25,
    ):
        """5-lobed star-shaped creeper leaf (for the grey rock creepers)."""
        R = rot_matrix(tilt_x, tilt_y, spin)
        c = np.asarray(center, dtype=np.float32)
        for k in range(n_lobes):
            ang = spin + k * (2.0 * math.pi / n_lobes)
            # Local lobe direction
            local_dir = np.array([math.cos(ang), math.sin(ang), 0.12], dtype=np.float32)
            world_dir = R @ local_dir
            lobe_len = radius * (0.92 + 0.14 * math.sin(k * 2.1))
            tip = c + world_dir * lobe_len
            face = R @ np.array([0.0, 0.0, 1.0], dtype=np.float32)
            self.add_leaf(
                c - world_dir * (radius * 0.12),
                tip,
                width=radius * 0.52,
                arch=radius * 0.14,
                droop=radius * 0.10,
                fold=0.35,
                cup=0.15,
                face_dir=face,
                shape="ovate",
                color_base=color_center,
                color_tip=color_tip,
                vein_strength=0.12,
                spec=spec,
                subsurface=subsurface,
                nu=7,
                nv=5,
            )

    def add_blossom(
        self,
        center,
        radius=3.5,
        n_petals=5,
        tilt_x=0.2,
        tilt_y=0.0,
        spin=0.0,
        petal_color=(0.90, 0.91, 0.87),
        petal_tip=(0.95, 0.96, 0.93),
        center_color=(0.78, 0.68, 0.28),
        emissive=(0.0, 0.0, 0.0),
    ):
        """Small 3D cupped flower blossom with rounded petals and stamen center."""
        R = rot_matrix(tilt_x, tilt_y, spin)
        c = np.asarray(center, dtype=np.float32)
        face = R @ np.array([0.0, 0.0, 1.0], dtype=np.float32)
        for k in range(n_petals):
            ang = k * (2.0 * math.pi / n_petals)
            ldir = np.array([math.cos(ang), math.sin(ang), 0.35], dtype=np.float32)
            wdir = R @ normalize(ldir)
            self.add_leaf(
                c,
                c + wdir * radius,
                width=radius * 0.72,
                arch=radius * 0.18,
                fold=0.15,
                cup=0.22,
                face_dir=face,
                shape="petal",
                color_base=petal_color,
                color_tip=petal_tip,
                vein_strength=0.04,
                spec=0.12,
                subsurface=0.30,
                emissive=emissive,
                nu=6,
                nv=5,
            )
        # Stamen bud
        r_bud = max(radius * 0.28, 0.8)
        cc = np.asarray(center_color, dtype=np.float32)
        self.add_sdf_solid(
            c + face * (r_bud * 0.4),
            bound_radius=r_bud * 1.4,
            sdf_fn=lambda x, y, z: np.sqrt(x * x + y * y + z * z) - r_bud,
            color_fn=lambda x, y, z, nx, ny, nz: np.broadcast_to(cc, (len(x), 3)),
            spec=0.15,
            shininess=18.0,
            subsurface=0.20,
        )

    def add_fern_frond(
        self,
        pts,
        n_pairs=11,
        max_pinna_len=9.5,
        pinna_width=2.6,
        stem_r0=0.85,
        stem_r1=0.28,
        stem_color=(0.24, 0.38, 0.20),
        leaf_base=(0.24, 0.44, 0.22),
        leaf_tip=(0.38, 0.56, 0.27),
        droop_pinna=1.2,
        spread_z=0.35,
        spec=0.10,
        subsurface=0.25,
    ):
        """3D arching palm or fern frond with central curved rachis and paired leaflets."""
        curve = catmull_rom(pts, samples_per_seg=8)
        radii = np.linspace(stem_r0, stem_r1, len(curve), dtype=np.float32)
        self.add_tube(curve, radii, color=stem_color, color_end=leaf_tip, spec=0.07, subsurface=0.15)

        # Place paired pinnae along curve
        for i in range(1, n_pairs + 1):
            frac = 0.14 + 0.83 * (i / (n_pairs + 0.3))
            idx = min(int(frac * (len(curve) - 1)), len(curve) - 2)
            pos = curve[idx]
            tang = normalize(curve[idx + 1] - curve[max(idx - 1, 0)])

            # Sideways vector roughly perpendicular to tangent & camera Z
            side = normalize(np.cross(tang, np.array([0.0, 0.0, 1.0], dtype=np.float32)))
            if np.linalg.norm(side) < 0.1:
                side = np.array([1.0, 0.0, 0.0], dtype=np.float32)
            out_z = normalize(np.cross(side, tang))

            # Pinna length envelope: taper at base & tip
            env = math.sin(math.pow(frac, 0.72) * math.pi)
            plen = max_pinna_len * (0.28 + 0.78 * env)
            pw = pinna_width * (0.55 + 0.48 * env)

            for sgn in (-1.0, 1.0):
                pdir = normalize(
                    sgn * side * 0.72
                    + tang * 0.52
                    + out_z * (sgn * spread_z)
                )
                tip = pos + pdir * plen
                tip[1] -= droop_pinna * (0.35 + 0.65 * frac)
                face = normalize(out_z * 0.7 + np.array([0.0, 0.45, 0.55], dtype=np.float32))
                self.add_leaf(
                    pos,
                    tip,
                    width=pw,
                    arch=plen * 0.12,
                    droop=droop_pinna * 0.45,
                    fold=0.35,
                    cup=0.10,
                    face_dir=face,
                    shape="lanceolate",
                    color_base=leaf_base,
                    color_tip=leaf_tip,
                    vein_strength=0.10,
                    spec=spec,
                    subsurface=subsurface,
                    nu=7,
                    nv=5,
                )

    def add_willow_strand(
        self,
        pts,
        n_leaves=7,
        leaf_len=7.5,
        leaf_w=2.1,
        stem_r=0.42,
        stem_color=(0.40, 0.50, 0.32),
        leaf_base=(0.44, 0.60, 0.36),
        leaf_tip=(0.56, 0.70, 0.42),
        spec=0.10,
        subsurface=0.30,
        emissive=(0.0, 0.0, 0.0),
    ):
        """Pendulous weeping-willow shoot with alternating slender pale-green leaves."""
        curve = catmull_rom(pts, samples_per_seg=8)
        radii = np.linspace(stem_r * 1.15, stem_r * 0.55, len(curve), dtype=np.float32)
        self.add_tube(curve, radii, color=stem_color, color_end=leaf_tip, spec=0.06, subsurface=0.20)

        for i in range(n_leaves):
            frac = 0.12 + 0.84 * (i / max(n_leaves - 1, 1))
            idx = min(int(frac * (len(curve) - 1)), len(curve) - 2)
            pos = curve[idx]
            tang = normalize(curve[idx + 1] - curve[max(idx - 1, 0)])
            sgn = -1.0 if (i % 2 == 0) else 1.0
            scale = 0.72 + 0.35 * math.sin(frac * math.pi)
            ldir = normalize(np.array([sgn * 0.52, -0.78, 0.25 * sgn], dtype=np.float32) + tang * 0.35)
            tip = pos + ldir * (leaf_len * scale)
            self.add_leaf(
                pos,
                tip,
                width=leaf_w * scale,
                arch=0.8,
                droop=0.8,
                fold=0.25,
                cup=0.12,
                face_dir=(sgn * 0.2, 0.2, 1.0),
                shape="lanceolate",
                color_base=leaf_base,
                color_tip=leaf_tip,
                vein_strength=0.08,
                spec=spec,
                subsurface=subsurface,
                emissive=emissive,
                nu=6,
                nv=5,
            )

    # ------------------------------------------------------------------
    # Global shading pass + 4x premultiplied downsample
    # ------------------------------------------------------------------
    def render(
        self,
        key_dir=(-0.55, 0.62, 0.56),
        key_color=(1.04, 1.02, 0.98),
        sky_ambient=(0.30, 0.33, 0.36),
        ground_ambient=(0.18, 0.17, 0.15),
        ground_ao=True,
        ground_ao_height=4.5,
        shadow_strength=0.34,
        shadow_scale=1.0,
        ao_strength=0.32,
        exposure=1.08,
    ):
        """
        Shade the G-buffer with upper-left lighting, depth-buffer soft shadows,
        SSAO, subtle local glow lights, dark soft edges, and downsample to 1x RGBA.
        """
        H, W = self.H, self.W
        mask = self.mask
        if not np.any(mask):
            return Image.new("RGBA", (self.width, self.height), (0, 0, 0, 0))

        L = normalize(np.asarray(key_dir, dtype=np.float32))
        key_c = np.asarray(key_color, dtype=np.float32)
        sky_c = np.asarray(sky_ambient, dtype=np.float32)
        gnd_c = np.asarray(ground_ambient, dtype=np.float32)

        nx = self.normal[..., 0]
        ny = self.normal[..., 1]
        nz = np.maximum(self.normal[..., 2], 0.0)

        # 1. Soft directional self-shadowing via depth-buffer raymarch
        shadow = np.ones((H, W), dtype=np.float32)
        if shadow_strength > 0.0:
            # Step in pixel space toward light: +X is +col, +Y is -row
            dx_px = L[0] * self.ss
            dy_px = -L[1] * self.ss
            dz_step = L[2]
            occ_acc = np.zeros((H, W), dtype=np.float32)
            steps = [s * shadow_scale for s in (1.2, 2.5, 4.2, 6.2, 8.5, 11.0)]
            weights = [0.22, 0.22, 0.20, 0.16, 0.12, 0.08]
            for st, wt in zip(steps, weights):
                ox = int(round(dx_px * st))
                oy = int(round(dy_px * st))
                z_sample = np.full((H, W), -1e6, dtype=np.float32)
                y_src0 = max(0, oy)
                y_src1 = min(H, H + oy)
                x_src0 = max(0, ox)
                x_src1 = min(W, W + ox)
                y_dst0 = max(0, -oy)
                y_dst1 = min(H, H - oy)
                x_dst0 = max(0, -ox)
                x_dst1 = min(W, W - ox)
                if y_dst1 > y_dst0 and x_dst1 > x_dst0:
                    z_sample[y_dst0:y_dst1, x_dst0:x_dst1] = self.depth[y_src0:y_src1, x_src0:x_src1]
                dz_diff = z_sample - (self.depth + dz_step * st * 0.55)
                # Softly count occluders that are in front but not too far away
                occ = np.clip(dz_diff / 2.2, 0.0, 1.0) * np.clip(1.0 - dz_diff / 26.0, 0.0, 1.0)
                occ_acc += occ * wt
            shadow = 1.0 - shadow_strength * np.clip(occ_acc * 1.45, 0.0, 1.0)

        # 2. Screen-Space Ambient Occlusion (SSAO) for organic depth & crevices
        ao = np.ones((H, W), dtype=np.float32)
        if ao_strength > 0.0:
            ao_acc = np.zeros((H, W), dtype=np.float32)
            offsets = [
                (-3, 0), (3, 0), (0, -3), (0, 3),
                (-5, -5), (5, -5), (-5, 5), (5, 5),
                (-9, 0), (9, 0), (0, -9), (0, 9),
            ]
            for ox, oy in offsets:
                z_s = np.full((H, W), -1e6, dtype=np.float32)
                y_s0, y_s1 = max(0, oy), min(H, H + oy)
                x_s0, x_s1 = max(0, ox), min(W, W + ox)
                y_d0, y_d1 = max(0, -oy), min(H, H - oy)
                x_d0, x_d1 = max(0, -ox), min(W, W - ox)
                z_s[y_d0:y_d1, x_d0:x_d1] = self.depth[y_s0:y_s1, x_s0:x_s1]
                diff = z_s - self.depth - 0.45
                occ = np.clip(diff / 3.5, 0.0, 1.0) * np.clip(1.0 - diff / 18.0, 0.0, 1.0)
                ao_acc += occ
            ao = 1.0 - ao_strength * np.clip((ao_acc / len(offsets)) * 2.2, 0.0, 1.0)

        # Subtle ground contact darkening near y = 0
        if ground_ao:
            gy_col = self.ys[:, None] - self.y_bottom
            g_factor = 0.80 + 0.20 * np.clip(gy_col / ground_ao_height, 0.0, 1.0)
            ao = ao * g_factor

        # 3. Wrap diffuse + hemispherical ambient
        ndotl = nx * L[0] + ny * L[1] + nz * L[2]
        wrap = 0.24 + self.subsurface * 0.35
        diff = np.clip((ndotl + wrap) / (1.0 + wrap), 0.0, 1.0)
        # Gentle subsurface forward-glow wrap on organic thin/translucent surfaces
        sss_boost = self.subsurface * np.power(np.clip(0.5 - 0.5 * ndotl, 0.0, 1.0), 1.5) * 0.28

        hemi = 0.5 + 0.5 * ny
        ambient = sky_c * hemi[..., None] + gnd_c * (1.0 - hemi[..., None])

        # 4. Mild Blinn-Phong specular highlight (upper-left key)
        half_v = normalize(L + np.array([0.0, 0.0, 1.0], dtype=np.float32))
        ndoth = np.maximum(nx * half_v[0] + ny * half_v[1] + nz * half_v[2], 0.0)
        spec_term = self.spec * np.power(ndoth, self.shininess) * (0.4 + 0.6 * shadow)
        # Broad soft secondary sheen on waxy fruits
        sheen_term = (self.spec * 0.22) * np.power(ndoth, 5.0) * (0.5 + 0.5 * shadow)

        # 5. Natural dark soft edges (Fresnel / view-angle falloff of rounded 3D forms)
        edge_curve = 0.60 + 0.40 * np.power(np.clip(nz, 0.0, 1.0), 0.45)
        edge_factor = 1.0 - self.rim_strength * (1.0 - edge_curve)

        # Combine main lighting
        light_rgb = (
            ambient * ao[..., None]
            + key_c * (diff * shadow + sss_boost)[..., None] * (0.45 + 0.55 * ao[..., None])
        )
        rgb = self.albedo * light_rgb * edge_factor[..., None]
        rgb = rgb + key_c * (spec_term + sheen_term)[..., None]

        # 6. Optional local point lights (glowing willow fruits illuminating nearby fronds)
        if self.point_lights:
            gx_grid = np.broadcast_to(self.xs[None, :], (H, W))
            gy_grid = np.broadcast_to(self.ys[:, None], (H, W))
            for lpos, lcol, lrad, lint in self.point_lights:
                lx = lpos[0] - gx_grid
                ly = lpos[1] - gy_grid
                lz = lpos[2] - self.depth
                dist2 = lx * lx + ly * ly + lz * lz
                dist = np.sqrt(np.maximum(dist2, 1e-4))
                atten = np.power(np.clip(1.0 - dist / lrad, 0.0, 1.0), 2.0) * lint
                l_ndotl = np.clip((nx * lx + ny * ly + nz * lz) / dist + 0.35, 0.0, 1.0)
                rgb = rgb + self.albedo * lcol * (atten * l_ndotl)[..., None]

        # Add emissive (inner glow for lanterns / sea-glass / translucent gourds)
        rgb = rgb + self.emissive * (0.65 + 0.35 * edge_factor[..., None])

        # 7. Gentle filmic tone curve (keeps highlights soft & colours slightly muted/natural)
        rgb = rgb * exposure
        rgb = rgb / (1.0 + 0.20 * rgb)
        rgb = np.clip(rgb, 0.0, 1.0)

        # Subtle sRGB gamma polish (already mostly perceptually lit, slight lift for midtones)
        rgb = np.power(rgb, 0.94)

        # Premultiplied alpha 4x -> 1x downsample (zero haloing!)
        alpha = mask.astype(np.float32)
        rgba_pre = np.zeros((H, W, 4), dtype=np.float32)
        rgba_pre[..., :3] = rgb * alpha[..., None]
        rgba_pre[..., 3] = alpha

        # Box-average ss x ss blocks
        ss = self.ss
        down = rgba_pre.reshape(self.height, ss, self.width, ss, 4).mean(axis=(1, 3))

        out_a = down[..., 3]
        out_rgb = np.zeros((self.height, self.width, 3), dtype=np.float32)
        nz_a = out_a > 1e-4
        out_rgb[nz_a] = down[nz_a, :3] / out_a[nz_a, None]

        # Subtle dark soft outer edge on partial-alpha boundary pixels (authentic 90s sprite blend)
        edge_darken = 0.78 + 0.22 * np.clip(out_a, 0.0, 1.0)
        out_rgb = out_rgb * edge_darken[..., None]

        out_rgba = np.zeros((self.height, self.width, 4), dtype=np.uint8)
        out_rgba[..., :3] = np.clip(np.round(out_rgb * 255.0), 0, 255).astype(np.uint8)
        out_rgba[..., 3] = np.clip(np.round(out_a * 255.0), 0, 255).astype(np.uint8)

        return Image.fromarray(out_rgba, mode="RGBA")


# ---------------------------------------------------------------------------
# Helpers for cropping/grounding sprites cleanly
# ---------------------------------------------------------------------------

def ground_and_trim(img, target_w=None, target_h=None, pad_x=2, pad_top=2, align_bottom=True):
    """
    Crop excess transparent margins cleanly.
    For plants (align_bottom=True), places the lowest non-transparent row on the
    exact bottom row of the image (y = H - 1).
    For fruits (align_bottom=False), centers inside target_w x target_h.
    """
    arr = np.asarray(img)
    alpha = arr[..., 3]
    ys, xs = np.where(alpha > 12)
    if len(ys) == 0:
        return img
    y0, y1 = int(ys.min()), int(ys.max())
    if align_bottom:
        solid_ys = np.where(alpha >= 160)[0]
        if len(solid_ys) > 0:
            y1 = int(solid_ys.max())
    x0, x1 = int(xs.min()), int(xs.max())
    crop = img.crop((x0, y0, x1 + 1, y1 + 1))
    cw, ch = crop.size

    if target_w is None:
        target_w = cw + 2 * pad_x
    if target_h is None:
        target_h = ch + pad_top

    W = max(target_w, cw)
    H = max(target_h, ch)
    canvas = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    dx = (W - cw) // 2
    if align_bottom:
        dy = H - ch  # sits directly on bottom row!
    else:
        dy = (H - ch) // 2
    canvas.paste(crop, (dx, dy))
    return canvas
