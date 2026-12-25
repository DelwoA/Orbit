"""What the plants are drawn with: tubes, leaves put in place by the thousand, branches that grow, and the .glb writer.

Axes: metres, y up, the foot of the plant at 0. Every point carries a colour round 1 (1 is the colour of the texture) and two numbers for the
wind: how far it moves (0 at the foot, 1 at the tip of the outermost leaf) and a phase from 0 to 1 that is its own for each branch and leaf.
"""
import json
import struct
import zlib

import numpy as np
from scipy.cluster.vq import kmeans2
from scipy.spatial import ConvexHull, cKDTree

from trees_leaf import tile_uv

TAU = 2 * np.pi
GOLDEN = np.pi * (3 - 5 ** 0.5)
UP = np.array([0.0, 1.0, 0.0])


def unit(a):
    return a / np.maximum(np.linalg.norm(a, axis=-1, keepdims=True), 1e-9)


def heading(a, rise=0.0):
    """A direction that points at angle a round the plant and climbs by `rise` (both in radians)."""
    a, rise = np.broadcast_arrays(np.asarray(a, float), np.asarray(rise, float))
    return np.stack([np.cos(a) * np.cos(rise), np.sin(rise), np.sin(a) * np.cos(rise)], -1)


PLANTS = {}


def plant(name, **facts):
    """Marks a function that draws a plant. It gives back the light version when there is one (light=True)."""
    def keep(fn):
        PLANTS[name] = (fn, facts)
        return fn
    return keep


class Leaf:
    """One leaf at size 1: y from foot to tip, x across, z the upper side. `at` says for each point how far along the leaf it is."""
    def __init__(self, v, f, uv, at):
        self.v, self.f, self.uv, self.at = np.asarray(v, float), np.asarray(f, int), np.asarray(uv, float), np.asarray(at, float)
        n = np.zeros_like(self.v)
        g = np.cross(self.v[self.f[:, 1]] - self.v[self.f[:, 0]], self.v[self.f[:, 2]] - self.v[self.f[:, 0]])
        for k in range(3):
            np.add.at(n, self.f[:, k], g)
        self.n = unit(n)


def leaf(tile, widths, at=None, fold=0.0, bend=0.0, rake=0.0, mid=True, v0=0.0, v1=1.0, foot=0.0, tip=0.0, twist=0.0):
    """A leaf from its half widths at places along it (both for a length of 1). It folds along the midrib and bends down along its length,
    by angles in radians. rake: how far the edge lies ahead of the midrib. foot, tip: half widths of a cut off end; 0 is a point."""
    widths = np.asarray(widths, float)
    at = np.linspace(0, 1, len(widths) + 2)[1:-1] if at is None else np.asarray(at, float)
    rake = np.broadcast_to(np.asarray(rake, float), widths.shape)
    rows = [(0.0, foot, 0.0), *zip(at, widths, rake), (1.0, tip, 0.0)]
    t = np.linspace(0, 1, 41)
    along = np.stack([np.cumsum(np.cos(bend * t)), -np.cumsum(np.sin(bend * t))], 1) / 41
    along -= along[0]
    place = lambda s: (np.interp(s, t, along[:, 0]), np.interp(s, t, along[:, 1]), bend * s)
    v, uv, where, ids = [], [], [], []
    for s, w, r in rows:
        y, z, a = place(s)
        row, vv = [], v0 + (v1 - v0) * s
        if w <= 0:
            row.append(len(v))
            v.append((0, y, z)); uv.append((0.5, vv)); where.append(s)
        else:
            lift, side = w * np.sin(fold), w * np.cos(fold)
            tw = twist * s
            for q in ((-1, 0, 1) if mid else (-1, 1)):
                row.append(len(v))
                x, up = q * side, abs(q) * lift
                x, up = x * np.cos(tw) - up * np.sin(tw), x * np.sin(tw) + up * np.cos(tw)
                v.append((x, y + abs(q) * r + up * np.sin(a), z + up * np.cos(a)))
                uv.append((0.5 + q / 2, vv)); where.append(s)
        ids.append(row)
    f = []
    for a, b in zip(ids, ids[1:]):
        if len(a) == 1:
            f += [(a[0], b[k + 1], b[k]) for k in range(len(b) - 1)]
        elif len(b) == 1:
            f += [(a[k], a[k + 1], b[0]) for k in range(len(a) - 1)]
        else:
            for k in range(len(a) - 1):
                f += [(a[k], a[k + 1], b[k + 1]), (a[k], b[k + 1], b[k])]
    v, f = np.array(v), np.array(f).reshape(-1, 3)
    n = np.cross(v[f[:, 1]] - v[f[:, 0]], v[f[:, 2]] - v[f[:, 0]])
    f[n[:, 2] < 0] = f[n[:, 2] < 0][:, ::-1]
    uv = np.array(uv)
    return Leaf(v, f, tile_uv(tile, uv[:, 0], uv[:, 1]), where)


def merge(leaves):
    """Several leaves that always go together, such as the leaflets of one stalk."""
    v, f, uv, at, base = [], [], [], [], 0
    for q in leaves:
        v.append(q.v); f.append(q.f + base); uv.append(q.uv); at.append(q.at)
        base += len(q.v)
    return Leaf(np.vstack(v), np.vstack(f), np.vstack(uv), np.concatenate(at))


def moved(q, turn_z=0.0, tilt=0.0, size=1.0, shift=(0, 0, 0), at=(0.0, 1.0)):
    """A copy of a leaf turned about its own upper side, tilted down, resized and shifted. at: where its foot and tip lie in the whole."""
    c, s = np.cos(turn_z), np.sin(turn_z)
    ct, st = np.cos(tilt), np.sin(tilt)
    v = q.v * size
    v = np.stack([v[:, 0], v[:, 1] * ct + v[:, 2] * st, -v[:, 1] * st + v[:, 2] * ct], 1)
    v = np.stack([v[:, 0] * c - v[:, 1] * s, v[:, 0] * s + v[:, 1] * c, v[:, 2]], 1) + np.asarray(shift, float)
    return Leaf(v, q.f, q.uv, at[0] + (at[1] - at[0]) * q.at)


class Plant:
    def __init__(self, name):
        self.name, self.rng = name, np.random.default_rng(zlib.crc32(name.encode()))
        self.slots, self.leafy = {}, []                     # leafy: middle, area and colour of each leaf, for the light version

    def add(self, slot, v, f, n, uv, c=1.0, sway=0.0, phase=0.0):
        v, f = np.asarray(v, float).reshape(-1, 3), np.asarray(f, int).reshape(-1, 3)
        c = np.broadcast_to(np.asarray(c, float), (len(v), 3)) if np.ndim(c) != 1 or len(np.atleast_1d(c)) == 3 else np.repeat(np.asarray(c, float)[:, None], 3, 1)
        w = np.stack([np.broadcast_to(np.asarray(sway, float), len(v)), np.broadcast_to(np.asarray(phase, float), len(v))], 1)
        self.slots.setdefault(slot, []).append((v, f, unit(np.asarray(n, float)), np.asarray(uv, float), c, w))

    def tube(self, slot, path, radius, sides=8, c=1.0, metres=1.0, tile=None, sway=0.0, phase=0.0, shape=None, cap=False, along=(0.0, 1.0)):
        """A pipe along a line of points. shape: factors for the radius, rows by sides. With a tile the picture runs once round and along it,
        without one it is mapped in metres and closes round the trunk."""
        p = np.asarray(path, float)
        k = len(p)
        r = np.broadcast_to(np.asarray(radius, float), k)
        d = unit(np.gradient(p, axis=0))
        x = np.cross(d[0], [0, 0, 1.0] if abs(d[0][2]) < 0.9 else [1.0, 0, 0])
        X = np.empty((k, 3))
        for i in range(k):
            x = x - d[i] * (x @ d[i])
            x = x / max(np.linalg.norm(x), 1e-9)
            X[i] = x
        Z = np.cross(d, X)
        a = np.arange(sides + 1) / sides * TAU
        rr = np.repeat(r[:, None], sides + 1, 1)
        if shape is not None:
            rr = rr * np.concatenate([shape, shape[:, :1]], 1)
        ring = np.cos(a)[None, :, None] * X[:, None] + np.sin(a)[None, :, None] * Z[:, None]
        v = p[:, None] + ring * rr[..., None]
        run = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=1))])
        # normals from the surface itself, so that rings, flutes and the swollen foot catch the light
        du = np.roll(v[:, :-1], -1, 1) - np.roll(v[:, :-1], 1, 1)
        dv = np.gradient(v[:, :-1], axis=0)
        n = np.cross(dv, du)
        n = np.where((n * ring[:, :-1]).sum(-1, keepdims=True) < 0, -n, n)
        n = np.concatenate([n, n[:, :1]], 1)
        if tile:
            uv = tile_uv(tile, np.broadcast_to(a / TAU, (k, sides + 1)), np.repeat((along[0] + (along[1] - along[0]) * run / max(run[-1], 1e-9))[:, None], sides + 1, 1))
        else:
            times = max(1, round(TAU * float(np.median(r)) / metres))
            uv = np.stack([np.broadcast_to(a / TAU * times * metres, (k, sides + 1)), np.repeat(run[:, None], sides + 1, 1)], -1)
        i, j = np.meshgrid(np.arange(k - 1), np.arange(sides), indexing="ij")
        q = i * (sides + 1) + j
        f = np.concatenate([np.stack([q, q + sides + 2, q + 1], -1).reshape(-1, 3), np.stack([q, q + sides + 1, q + sides + 2], -1).reshape(-1, 3)])
        fv = v.reshape(-1, 3)
        g = np.cross(fv[f[:, 1]] - fv[f[:, 0]], fv[f[:, 2]] - fv[f[:, 0]])
        if (g * n.reshape(-1, 3)[f].sum(1)).sum() < 0:
            f = f[:, ::-1]
        spread = lambda value: np.repeat(np.broadcast_to(np.asarray(value, float), k)[:, None], sides + 1, 1).ravel()
        c = np.asarray(c, float)
        cc = np.repeat(c[:, None], sides + 1, 1).reshape(-1, 3) if c.ndim == 2 else np.repeat(spread(c)[:, None], 3, 1) if c.ndim == 1 and len(c) == k and k != 3 else c
        self.add(slot, fv, f, n.reshape(-1, 3), uv.reshape(-1, 2), cc, spread(sway), phase)
        if cap:
            for row, s in ((0, -1), (k - 1, 1)) if cap == "both" else ((k - 1, 1),):
                at = v[row, :-1]
                fan = np.array([(0, m, m + 1) for m in range(1, sides - 1)])
                g = np.cross(at[1] - at[0], at[2] - at[0]) @ (d[row] * s)
                w = float(np.broadcast_to(np.asarray(sway, float), k)[row])
                self.add(slot, at, fan if g > 0 else fan[:, ::-1], np.tile(d[row] * s, (sides, 1)), uv[row, :-1],
                         cc.reshape(k, sides + 1, 3)[row, :-1] if np.ndim(cc) == 2 else cc, w, phase)

    def leaves(self, kinds, at, along, up, size, c=1.0, sway=0.5, flutter=0.12, phase=None, slot="leaf", wide=1.0, count=True):
        """Puts leaves in place. kinds: a Leaf or several, taken in turn by chance. along: from foot to tip. up: where the upper side looks."""
        at = np.asarray(at, float).reshape(-1, 3)
        m = len(at)
        if not m:
            return
        kinds = kinds if isinstance(kinds, (list, tuple)) else [kinds]
        y = unit(np.broadcast_to(np.asarray(along, float), (m, 3)))
        z = np.broadcast_to(np.asarray(up, float), (m, 3))
        z = z - y * (z * y).sum(1, keepdims=True)
        weak = np.linalg.norm(z, axis=1) < 0.05
        if weak.any():
            z = z.copy()
            z[weak] = np.cross(y[weak], [0.31, 0.2, 0.93])
        z = unit(z)
        x = np.cross(y, z)
        size, wide = np.broadcast_to(np.asarray(size, float), m), np.broadcast_to(np.asarray(wide, float), m)
        c = np.asarray(c, float)
        c = np.broadcast_to(c if c.ndim != 1 or len(c) == 3 and m != 3 else c[:, None], (m, 3))
        sway, flutter = np.broadcast_to(np.asarray(sway, float), m), np.broadcast_to(np.asarray(flutter, float), m)
        phase = self.rng.random(m) if phase is None else np.broadcast_to(np.asarray(phase, float), m)
        which = self.rng.integers(len(kinds), size=m)
        for k, q in enumerate(kinds):
            s = np.nonzero(which == k)[0]
            if not len(s):
                continue
            e = len(q.v)
            v = q.v[None] * np.stack([size[s] * wide[s], size[s], size[s]], 1)[:, None]
            turn = lambda a: a[..., :1] * x[s][:, None] + a[..., 1:2] * y[s][:, None] + a[..., 2:] * z[s][:, None]
            n = q.n[None] / np.stack([wide[s], np.ones(len(s)), np.ones(len(s))], 1)[:, None]
            f = q.f[None] + (np.arange(len(s)) * e)[:, None, None]
            here = at[s][:, None] + turn(v)
            self.add(slot, here.reshape(-1, 3), f.reshape(-1, 3), turn(n).reshape(-1, 3), np.tile(q.uv, (len(s), 1)), np.repeat(c[s], e, 0),
                     np.minimum(sway[s][:, None] + flutter[s][:, None] * q.at, 1).ravel(), np.repeat(phase[s], e))
            if count:
                a, b, d = (here[:, q.f[:, i]] for i in range(3))
                self.leafy.append((here.mean(1), np.linalg.norm(np.cross(b - a, d - a), axis=-1).sum(1) / 2, c[s]))

    def ball(self, slot, at, r, c=1.0, tile="skin", squash=1.0, sway=0.0, phase=0.0, rings=5, sides=8, bump=0.0, axis=None):
        """A round fruit. squash: how long it is against its width. bump: how rough its skin is."""
        a, b = np.linspace(0, np.pi, rings + 1), np.arange(sides + 1) / sides * TAU
        s = np.sin(a)[:, None]
        o = np.stack([s * np.cos(b), np.repeat(np.cos(a)[:, None], sides + 1, 1), s * np.sin(b)], -1)
        k = 1 + (self.rng.uniform(-bump, bump, (rings + 1, sides + 1)) if bump else 0)
        if bump:
            k[:, -1] = k[:, 0]
            k[0], k[-1] = k[0].mean(), k[-1].mean()
        v = o * np.array([r, r * squash, r]) * np.asarray(k)[..., None] if bump else o * np.array([r, r * squash, r])
        if axis is not None:
            y = unit(np.asarray(axis, float))
            x = unit(np.cross(y, [0.3, 0.1, 0.95]))
            o = o[..., :1] * x + o[..., 1:2] * y + o[..., 2:] * np.cross(x, y)
            v = v[..., :1] * x + v[..., 1:2] * y + v[..., 2:] * np.cross(x, y)
        i, j = np.meshgrid(np.arange(rings), np.arange(sides), indexing="ij")
        q = i * (sides + 1) + j
        f = np.concatenate([np.stack([q, q + 1, q + sides + 2], -1).reshape(-1, 3), np.stack([q, q + sides + 2, q + sides + 1], -1).reshape(-1, 3)])
        fv = v.reshape(-1, 3)
        g = np.cross(fv[f[:, 1]] - fv[f[:, 0]], fv[f[:, 2]] - fv[f[:, 0]])
        keep = np.linalg.norm(g, axis=1) > 1e-10
        f, g = f[keep], g[keep]
        f = f if (g * fv[f].mean(1)).sum() > 0 else f[:, ::-1]
        uv = tile_uv(tile, np.broadcast_to(b / TAU, k.shape if bump else (rings + 1, sides + 1)), np.repeat((a / np.pi)[:, None], sides + 1, 1))
        self.add(slot, fv + np.asarray(at, float), f, o.reshape(-1, 3), uv.reshape(-1, 2), c, sway, phase)

    def triangles(self):
        return sum(len(p[1]) for s in self.slots.values() for p in s)

    def bounds(self):
        v = np.vstack([p[0] for s in self.slots.values() for p in s])
        return v.min(0), v.max(0)


# ---------------------------------------------------------------- branches

def lumps(rng, count, middle, half, size, flat=0.8, low=-0.5, fill=0.35):
    """Points in the shape of a crown: a pile of round clumps with sky between them, on the shell of an egg and some inside."""
    a = np.arange(count) * GOLDEN + rng.uniform(0, TAU)
    h = np.linspace(1, low, count) + rng.normal(0, 0.06, count)
    h = np.clip(h, -1, 1)
    r = np.sqrt(1 - h * h)
    far = np.where(rng.random(count) < fill, rng.uniform(0.25, 0.7, count), rng.uniform(0.72, 1.0, count))
    at = np.asarray(middle) + np.stack([np.cos(a) * r, h, np.sin(a) * r], 1) * far[:, None] * (np.asarray(half) - size * 0.6)
    s = size * rng.uniform(0.7, 1.25, count)
    return at, s, flat


def fill(rng, clumps, per):
    at, s, flat = clumps
    d = unit(rng.normal(size=(len(at) * per, 3))) * rng.random((len(at) * per, 1)) ** 0.45
    k = np.repeat(np.arange(len(at)), per)
    return at[k] + d * s[k][:, None] * np.array([1, flat, 1])


class Branches:
    """A skeleton: points with the point each one grew from. Parents always come first."""
    def __init__(self, at, parent):
        self.at, self.parent = np.asarray(at, float), np.asarray(parent, int)

    @staticmethod
    def grow(rng, start, targets, step, first=None, reach=None, stop=None, lift=0.0, wobble=0.12, rounds=160):
        """Branches grow from the line `start` (foot to top of the trunk) towards the targets until each has been reached. first: the lowest
        point of the trunk that may carry one."""
        at, parent = [np.asarray(p, float) for p in start], list(range(-1, len(start) - 1))
        reach, stop = reach or step * 14, stop or step * 1.5
        left = np.asarray(targets, float)
        first = len(start) // 2 if first is None else first
        for _ in range(rounds):
            if not len(left):
                break
            pts = np.array(at)
            d, near = cKDTree(pts[first:]).query(left)
            near = near + first
            ok = d < reach
            if not ok.any():
                k = int(np.argmin(d))
                ok[k] = True
            pull = np.zeros_like(pts)
            np.add.at(pull, near[ok], unit(left[ok] - pts[near[ok]]))
            who = np.unique(near[ok])
            go = unit(unit(pull[who]) + rng.normal(0, wobble, (len(who), 3)) + UP * lift)
            new = pts[who] + go * step
            dd, _ = cKDTree(pts).query(new)
            good = dd > step * 0.45
            if not good.any():
                left = left[~ok] if (~ok).any() else left[:0]
                continue
            for p, q in zip(new[good], who[good]):
                at.append(p); parent.append(int(q))
            d, _ = cKDTree(new[good]).query(left)
            left = left[d > stop]
        return Branches(at, parent)

    def finish(self, tip=0.006, power=2.3, trunk=None):
        """Works out how thick each part is from what it carries, and its way from the foot."""
        n = len(self.at)
        load = np.zeros(n)
        kids = np.bincount(self.parent[self.parent >= 0], minlength=n)
        load[kids == 0] = tip ** power
        for i in range(n - 1, 0, -1):
            load[i] += 1e-9
            load[self.parent[i]] += load[i] + tip ** power * 0.02
        self.r = load ** (1 / power)
        if trunk:
            self.r *= trunk / self.r[0]
            self.r = np.maximum(self.r, tip)
        for i in range(1, n):                               # a trunk gets thinner slowly, also above a fork
            q = self.parent[i]
            if self.r[i] > self.r[q] * 0.45:
                self.r[i] = max(self.r[i], self.r[q] * 0.90)
        self.ends = kids == 0
        self.dir = np.zeros((n, 3))
        self.far = np.zeros(n)
        for i in range(1, n):
            d = self.at[i] - self.at[self.parent[i]]
            self.dir[i] = d
            self.far[i] = self.far[self.parent[i]] + np.linalg.norm(d)
        self.dir[0] = self.dir[1]
        self.dir = unit(self.dir)
        self.back = np.zeros(n, int)                        # how many points it is from here to the nearest end
        self.back[:] = 9999
        self.back[self.ends] = 0
        for i in range(n - 1, 0, -1):
            self.back[self.parent[i]] = min(self.back[self.parent[i]], self.back[i] + 1)
        self.sway = np.clip((self.far / self.far.max()) ** 1.6 * 0.8, 0, 1)
        self.phase = np.zeros(n)
        kids = [[] for _ in range(n)]
        for i in range(1, n):
            kids[self.parent[i]].append(i)
        self.kids = kids
        return self

    def soften(self, times=2):
        """Takes the zigzag out of the branches."""
        for _ in range(times):
            new, count = self.at.copy(), np.ones(len(self.at))
            np.add.at(new, self.parent[1:], self.at[1:])
            np.add.at(count, self.parent[1:], 1)
            new[1:] += self.at[self.parent[1:]]
            count[1:] += 1
            new /= count[:, None]
            new[0] = self.at[0]
            self.at = new
        return self

    def sag(self, amount):
        """Long branches bend under their own weight."""
        out = np.hypot(self.at[:, 0] - self.at[0, 0], self.at[:, 2] - self.at[0, 2])
        self.at[:, 1] -= amount * out ** 2
        return self

    def draw(self, plant, slot, c=1.0, metres=1.0, thin=0.0, sides=(3, 14), foot=None, flute=None, low=0.0):
        """Tubes for all branches thicker than `thin`. foot(height) widens the trunk near the ground; flute gives rows by sides."""
        first = [0]
        rng = plant.rng
        while first:
            i = first.pop()
            line = [i] if self.parent[i] < 0 else [self.parent[i], i]
            while True:
                k = self.kids[line[-1]]
                if not k:
                    break
                k = sorted(k, key=lambda q: -self.r[q])
                first += k[1:]
                line.append(k[0])
            mine = rng.random()
            self.phase[line[1:] if self.parent[i] >= 0 else line] = mine
            keep = [q for q in line if self.r[q] >= thin] if thin else line
            if len(keep) < 2:
                continue
            p, r = self.at[keep], self.r[keep].copy()
            if self.parent[i] >= 0:
                r[0] = r[1]
            r[-1] *= 0.5
            n = int(np.clip(round(3 + r.max() * 45), *sides))
            shape = None
            if self.parent[i] < 0:
                n = sides[1]
                # the trunk gets more points near the ground
                t = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=1))])
                s = np.unique(np.concatenate([np.linspace(0, min(2.4, t[-1] * 0.5), 14), t[t > min(2.4, t[-1] * 0.5) + 0.05]]))
                sw = np.interp(s, t, self.sway[keep])
                p, r = np.stack([np.interp(s, t, p[:, a]) for a in range(3)], 1), np.interp(s, t, r)
                if foot:
                    r = r * foot(p[:, 1])
                p[0, 1] = -0.25                              # the foot goes into the ground, so that it never floats on a slope
                shape = flute(p[:, 1], n) if flute else None
                plant.tube(slot, p, r, n, c, metres, sway=sw, phase=mine, shape=shape)
                continue
            plant.tube(slot, p, r, n, c, metres, sway=self.sway[keep], phase=mine)


def shoots(b, per, back=2, spread=1.0, rng=None, thin=None):
    """Places for leaves on the last points of every branch: position, direction of the twig, a turn round it, and how near the tip (0 to 1)."""
    rng = rng or np.random.default_rng(1)
    who = np.nonzero((b.back <= back) & (b.parent >= 0) & (b.r < (thin or 1e9)))[0]
    k = np.repeat(who, per)
    j = np.tile(np.arange(per), len(who))
    t = (j + rng.uniform(0.2, 0.8, len(k))) / per
    p = b.at[b.parent[k]] + (b.at[k] - b.at[b.parent[k]]) * t[:, None]
    turn = j * GOLDEN + np.repeat(rng.uniform(0, TAU, len(who)), per)
    near = 1 - (b.back[k] + 1 - t) / (back + 1)
    d = b.dir[k]
    x = unit(np.cross(d, np.where(np.abs(d[:, 1:2]) < 0.95, UP, [1.0, 0, 0])))
    z = np.cross(d, x)
    side = x * np.cos(turn)[:, None] + z * np.sin(turn)[:, None]
    return p, d, side, near, b.sway[k], b.phase[k]


# ---------------------------------------------------------------- the light version

def turn_y(a):
    return np.array([(np.cos(a), 0, -np.sin(a)), (0, 1, 0), (np.sin(a), 0, np.cos(a))])


def light(name, plant, count, wood=(), dark=0.80, points=14, soft=0.55):
    """The same plant for far away: every clump of leaves becomes one closed lump of about the same outline. wood: trunk and big branches as
    (path, radius, slot, colour)."""
    far = Plant(name)
    at, area, c = (np.concatenate([p[k] for p in plant.leafy]) for k in range(3))
    rng = np.random.default_rng(5)
    if len(at) > 9000:
        s = rng.choice(len(at), 9000, replace=False)
        at, area, c = at[s], area[s], c[s]
    centre, which = kmeans2(at, count, seed=7, minit="++")
    lo, hi = at.min(0), at.max(0)
    middle, half = (lo + hi) / 2, np.maximum((hi - lo) / 2, 0.05)
    h = 1 - (np.arange(points) + 0.5) * 2 / points          # evenly round a ball, so that no lump is flat
    ball = np.stack([np.cos(np.arange(points) * GOLDEN) * np.sqrt(1 - h * h), h, np.sin(np.arange(points) * GOLDEN) * np.sqrt(1 - h * h)], 1)
    count = round(count * 0.8)
    for k in range(count):
        mine = at[which == k]
        if len(mine) < 6:
            continue
        o = mine.mean(0)
        look = ball @ turn_y(rng.uniform(0, TAU))
        d = mine - o
        reach = np.quantile(d @ look.T, 0.95, axis=0)
        reach = np.maximum(reach, reach.max() * 0.68)       # the lumps overlap, as the leaves do
        pts = o + look * reach[:, None] * rng.uniform(1.12, 1.42, (points, 1))
        try:
            hull = ConvexHull(pts)
        except Exception:                                   # a flat clump
            continue
        f = hull.simplices
        g = np.cross(pts[f[:, 1]] - pts[f[:, 0]], pts[f[:, 2]] - pts[f[:, 0]])
        f = np.where(((g * (pts[f].mean(1) - o)).sum(1) < 0)[:, None], f[:, ::-1], f)
        colour = (c[which == k] * area[which == k][:, None]).sum(0) / area[which == k].sum()
        n = unit(unit(pts - o) * (1 - soft) + unit((pts - middle) / half) * soft)
        deep = np.linalg.norm((pts - middle) / half, axis=1)
        shade = np.clip(0.55 + 0.35 * deep + 0.22 * (pts[:, 1] - middle[1]) / half[1], 0.55, 1.2) * dark * 2.2
        size = max(np.linalg.norm(reach), 0.4)
        uv = tile_uv("clump", 0.5 + (pts[:, 0] - o[0]) / size * 0.45, 0.5 + (pts[:, 1] * 0.7 + pts[:, 2] * 0.7 - o[1] * 0.7 - o[2] * 0.7) / size * 0.45)
        far.add("leaf", pts, f, n, uv, colour * shade[:, None], 0.35 + 0.4 * (o[1] / hi[1]), rng.random())
    # Loose flakes on the outside, so that the edge is ragged and not that of a heap of stones.
    k = rng.choice(len(at), min(count * 11, len(at)), replace=False, p=(w := np.linalg.norm((at - middle) / half, axis=1) ** 3) / w.sum())
    out = unit((at[k] - middle) / half)
    side = unit(np.cross(out, rng.normal(size=out.shape)))
    size = np.cbrt(np.prod(half)) * rng.uniform(0.05, 0.11, (len(k), 1))
    tip = unit(out + rng.normal(0, 0.45, out.shape))
    v = np.stack([at[k] - side * size - tip * size * 0.8, at[k] + side * size - tip * size * 0.8, at[k] + tip * size * 1.6], 1)
    shade = np.clip(0.72 + 0.35 * (at[k, 1:2] - middle[1]) / half[1], 0.5, 1.15) * dark * 2.2
    uv = tile_uv("clump", *(0.5 + rng.uniform(-0.4, 0.4, (len(k), 1)) + np.array(q)[None] * 0.08 for q in ((-1, 1, 0), (0, 0, 1))))
    far.add("leaf", v.reshape(-1, 3), np.arange(len(k) * 3).reshape(-1, 3), np.repeat(unit(out + UP * 0.4), 3, 0), uv.reshape(-1, 2), np.repeat(c[k] * shade, 3, 0), 0.6, rng.random())
    for path, radius, slot, colour in wood:
        far.tube(slot, path, radius, 5, colour)
    return far


# ---------------------------------------------------------------- files

def write_glb(path, plant):
    blob, views, accessors, primitives, slots = bytearray(), [], [], [], sorted(plant.slots)
    lo, hi = plant.bounds()

    def put(a, kind, component, target, bounds=False):
        while len(blob) % 4:
            blob.append(0)
        views.append(dict(buffer=0, byteOffset=len(blob), byteLength=a.nbytes, target=target))
        blob.extend(a.tobytes())
        x = dict(bufferView=len(views) - 1, componentType=component, count=len(a) if kind != "SCALAR" else a.size, type=kind)
        if component == 5121:
            x["normalized"] = True
        if bounds:
            x["min"], x["max"] = a.min(0).tolist(), a.max(0).tolist()
        accessors.append(x)
        return len(accessors) - 1

    for k, slot in enumerate(slots):
        pieces, base, faces = plant.slots[slot], 0, []
        for v, f, *_ in pieces:
            faces.append(f + base)
            base += len(v)
        v, n, uv, c, w = (np.vstack([p[i] for p in pieces]) for i in (0, 2, 3, 4, 5))
        f = np.vstack(faces)
        assert all(np.isfinite(a).all() for a in (v, n, uv, c, w)), (plant.name, slot)
        assert f.max() < len(v)
        attributes = dict(POSITION=put(v.astype("<f4"), "VEC3", 5126, 34962, True), NORMAL=put(n.astype("<f4"), "VEC3", 5126, 34962),
                          TEXCOORD_0=put(uv.astype("<f4"), "VEC2", 5126, 34962), TEXCOORD_1=put(np.clip(w, 0, 1).astype("<f4"), "VEC2", 5126, 34962),
                          COLOR_0=put((np.clip(np.column_stack([c * 0.5, np.ones(len(c))]), 0, 1) * 255).round().astype("u1"), "VEC4", 5121, 34962))
        primitives.append(dict(attributes=attributes, indices=put(f.astype("<u4").ravel(), "SCALAR", 5125, 34963), material=k))
    while len(blob) % 4:
        blob.append(0)
    head = dict(asset=dict(version="2.0", generator="Orbit trees.py"), scene=0, scenes=[dict(nodes=[0])], nodes=[dict(mesh=0, name=plant.name)],
                meshes=[dict(name=plant.name, primitives=primitives)], materials=[dict(name=s) for s in slots], buffers=[dict(byteLength=len(blob))],
                bufferViews=views, accessors=accessors)
    text = json.dumps(head, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    path.write_bytes(struct.pack("<III", 0x46546C67, 2, 28 + len(text) + len(blob)) + struct.pack("<II", len(text), 0x4E4F534A) + text +
                     struct.pack("<II", len(blob), 0x004E4942) + bytes(blob))
    return dict(slots=slots, lo=[round(float(a), 3) for a in lo], hi=[round(float(a), 3) for a in hi], triangles=plant.triangles())
