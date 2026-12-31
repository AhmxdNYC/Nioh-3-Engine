"""walkmap.py - the game's own walk maps: where can one go? (user 2026-12-30: the added bosses stood on ground behind the walls)

The game keeps one path-finder mesh per part of the open field and per mission in package/root.rdb (resource type D7F47FB1, first bytes
"FP1G" 01 00 02 02), 35 in all, in world centimetres. After unpacking the resource:
  header   28 u32: [6] layers, [7] vertices, [8] edges, [10] polygons, [11] [12] clusters, [13] portals; the vertices start at 0x70 + 36 * (layers - 1)
  vertices f32 x, z
  edges    i32 vertex, edge by edge; then i32 polygon on the other side, edge by edge, -1 = the rim (wall, drop, end of the map)
  polygons 36 bytes: i32 first edge, count, first edge, cluster; f32 -, normal x y z, height at the polygon's first vertex
  portals  4 * (7 * [11] + 2 * [12]) bytes after the polygons, 32 bytes each: i32 polygon, polygon, link, -, -, -; f32 x, z.
           second polygon -1 = a jump, drop or ladder; link = the portal at its other end
The heights are not in the vertices: y = height - (nx * (x - x0) + nz * (z - z0)) / ny.

Usage: load the unpacked bytes, Map(data), flood([(x, y, z) ...]) from the shrines, at(x, y, z) -> polygon. In the flood = one can walk there.
Checked 2026-12-30: 1825 of 1829 logged places of a player are in it; the five places nobody could reach are not."""
import heapq, math, struct
from collections import defaultdict


class Map:
    def __init__(self, d):
        h = struct.unpack_from("<28I", d)
        if d[:8] != b"FP1G\1\0\2\2": raise ValueError("not a walk map")
        nv, ne, np = h[7], h[8], h[10]; o = 0x70 + 36 * (h[6] - 1)
        v = struct.unpack_from("<%df" % (2 * nv), d, o); self.v = list(zip(v[::2], v[1::2])); o += 8 * nv
        self.vi = struct.unpack_from("<%di" % ne, d, o); o += 4 * ne; self.ad = struct.unpack_from("<%di" % ne, d, o); o += 4 * ne
        self.pl = [struct.unpack_from("<4i5f", d, o + 36 * i) for i in range(np)]; o += 36 * np + 4 * (7 * h[11] + 2 * h[12])
        p = [struct.unpack_from("<6i2f", d, o + 32 * i) for i in range(h[13])]; self.link = defaultdict(list)
        for q in p:
            if q[1] == -1: t = p[q[2]]; self.link[q[0]].append((t[0], q[6], q[7], t[6], t[7]))
        self.grid = defaultdict(list)
        for i in range(np):
            c = self.poly(i); xs, zs = [a for a, _ in c], [b for _, b in c]
            for a in range(int(min(xs) // 1000), int(max(xs) // 1000) + 1):
                for b in range(int(min(zs) // 1000), int(max(zs) // 1000) + 1): self.grid[a, b].append(i)

    def poly(self, i): f, n = self.pl[i][:2]; return [self.v[self.vi[e]] for e in range(f, f + n)]

    def y(self, i, x, z): p = self.pl[i]; a, b = self.v[self.vi[p[0]]]; return p[8] - (p[5] * (x - a) + p[7] * (z - b)) / max(p[6], 0.05)

    def inside(self, i, x, z):
        c = False; p = self.poly(i)
        for (a, b), (e, f) in zip(p, p[1:] + p[:1]):
            if (b > z) != (f > z) and x < (e - a) * (z - b) / (f - b) + a: c = not c
        return c

    def at(self, x, y, z, tol=250):
        c = [(abs(self.y(i, x, z) - y), i) for i in self.grid.get((int(x // 1000), int(z // 1000)), ()) if self.inside(i, x, z)]
        return min(c)[1] if c and min(c)[0] <= tol else None

    def flood(self, seeds, up=250):
        """polygon -> cm on foot from the nearest seed; links: up to `up` cm upwards, any depth downwards"""
        dist = {}; q = [(0.0, i, x, z) for x, y, z in seeds for i in [self.at(x, y, z)] if i is not None]; heapq.heapify(q)
        while q:
            d, i, x, z = heapq.heappop(q)
            if i in dist: continue
            dist[i] = d; f, n = self.pl[i][:2]
            for e in range(f, f + n):
                j = self.ad[e]
                if j < 0 or j in dist: continue
                a, b = self.v[self.vi[e]], self.v[self.vi[f + (e - f + 1) % n]]; s, t = b[0] - a[0], b[1] - a[1]; k = max(.1, min(.9, ((x - a[0]) * s + (z - a[1]) * t) / ((s * s + t * t) or 1)))
                p = (a[0] + k * s, a[1] + k * t); heapq.heappush(q, (d + math.hypot(p[0] - x, p[1] - z), j) + p)
            for j, ax, az, bx, bz in self.link[i]:
                rise = self.y(j, bx, bz) - self.y(i, ax, az)
                if j not in dist and rise <= up: heapq.heappush(q, (d + math.hypot(ax - x, az - z) + math.hypot(bx - ax, bz - az) + abs(rise), j, bx, bz))
        return dist
