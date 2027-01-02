"""Read addon files and terrain straight from disk. No Workbench, game or network.

Covers loose addon folders and PAC1 archives, TOPO map geometry (roads, buildings, water, trees)
and native terrain heights. Unknown layouts raise an error instead of drawing something wrong.
"""
import math
import os
import re
import struct
import zlib
from pathlib import Path

import numpy as np

SKIP = {".git", "node_modules", "__pycache__", "external"}


def pak_entries(path):
    """Yield (path, offset, stored size, compression) for each file in a PAC1 archive."""
    with open(path, "rb") as f:
        size = f.seek(0, 2)
        f.seek(0)
        head = f.read(12)
        if head[:4] != b"FORM" or head[8:] != b"PAC1":
            raise ValueError(f"Not a PAC1 archive: {path}")
        table, pos = None, 12
        while pos + 8 <= size:
            f.seek(pos)
            kind, length = struct.unpack(">4sI", f.read(8))
            if kind == b"FILE":
                table = f.read(length)
            pos += 8 + length
    if table is None:
        raise ValueError(f"No file table: {path}")
    out, pos = [], 0

    def node(parent, depth):
        nonlocal pos
        if depth > 64:
            raise ValueError(f"Archive tree too deep: {path}")
        kind, n = table[pos], table[pos + 1]
        name = table[pos + 2:pos + 2 + n].decode("utf-8")
        pos += 2 + n
        full = f"{parent}/{name}" if parent else name
        if kind == 0:
            count, = struct.unpack_from("<I", table, pos)
            pos += 4
            for _ in range(count):
                node(full, depth + 1)
        elif kind == 1:
            offset, stored, _ = struct.unpack_from("<3I", table, pos)
            compression, = struct.unpack_from(">I", table, pos + 16)
            pos += 24
            out.append((full, offset, stored, compression))
        else:
            raise ValueError(f"Unknown archive node: {path}")

    node("", 0)
    return out


class Addons:
    """Case-insensitive view of several addon folders. Earlier folders win."""

    def __init__(self, roots):
        self.files, self.addons, self.trees, self.guids = {}, [], {}, None
        for root in roots:
            root = Path(root)
            if not root.is_dir():
                raise ValueError(f"Addon folder not found: {root}")
            projects = [root] if any(root.glob("*.gproj")) else sorted(
                {p.parent for pattern in ("*/*.gproj", "*/*/*.gproj") for p in root.glob(pattern)})
            for addon in projects:
                if addon not in self.addons:
                    self.addons.append(addon)
                    self._index(addon)
        if not self.addons:
            raise ValueError("No addon.gproj found in the given folders")

    def only(self, addons):
        """The same files limited to some addons, for names that several addons share."""
        view = object.__new__(Addons)
        view.addons, view.trees, view.files, view.guids = list(addons), self.trees, {}, None
        for addon in addons:
            view.files = {**self.trees[addon], **view.files}
        return view

    def _index(self, addon):
        tree = self.trees[addon] = {}
        for folder, dirs, names in os.walk(addon):
            dirs[:] = [d for d in dirs if d not in SKIP]
            for name in names:
                full = os.path.join(folder, name)
                if name.lower().endswith(".pak"):
                    for path, *where in pak_entries(full):
                        tree[path.lower()] = (addon, path, full, where)
                else:
                    path = os.path.relpath(full, addon).replace("\\", "/")
                    tree[path.lower()] = (addon, path, full, None)
        for path, item in tree.items():
            self.files.setdefault(path, item)

    def read(self, path):
        item = self.files.get(path.lower())
        if item is None:
            return None
        _, _, full, where = item
        with open(full, "rb") as f:
            if where is None:
                return f.read()
            offset, stored, compression = where
            f.seek(offset)
            data = f.read(stored)
        if compression not in (0, 262):
            raise ValueError(f"Unknown compression in {full}: {path}")
        return zlib.decompress(data) if compression else data

    def text(self, reference):
        """Text of a '{GUID}path' or plain path reference, or None."""
        guid, path = re.match(r"(\{\w+\})?(.*)", reference).groups()
        data = self.read(path)
        if data is None and guid:
            # Moved resources keep their GUID while old references keep the old path.
            data = self.read(self.moved().get(guid.upper(), ""))
        return None if data is None else data.decode("utf-8-sig", "replace")

    def moved(self):
        """GUID to current path, from the .meta files of loose addons. Read only when a path is stale."""
        if self.guids is None:
            self.guids = {}
            for key, (_, path, full, where) in self.files.items():
                if where is None and key.endswith(".et.meta"):
                    with open(full, "rb") as f:
                        match = re.search(rb'Name "(\{\w+\})', f.read(400))
                    if match:
                        self.guids[match[1].decode().upper()] = path[:-5]
        return self.guids

    def under(self, prefix):
        prefix = prefix.lower()
        return [v for k, v in self.files.items() if k.startswith(prefix)]


def _hulls(quads):
    """Order the four corners of each road quad around its centre."""
    centre = quads.mean(1, keepdims=True)
    angle = np.arctan2(quads[..., 1] - centre[..., 1], quads[..., 0] - centre[..., 0])
    return np.take_along_axis(quads, np.argsort(angle, 1)[..., None], 1)


class Terrain:
    """Heights and map geometry of one terrain, in world X/Z metres."""

    def __init__(self, addons, world):
        chain, seen = [world], {world.lower()}
        while True:
            match = re.search(r'Parent\s+"(\{\w+\})?([^"]+\.ent)"', addons.text(chain[-1]) or "")
            if not match or match[2].lower() in seen:
                break
            chain.append(match[2])
            seen.add(match[2].lower())
        self.world = chain[-1]
        if self.world.lower() not in addons.files:
            raise ValueError(f"Terrain world {self.world} is not in the given addon folders")
        owners = {addons.files[w.lower()][0] for w in chain[1:] or chain if w.lower() in addons.files}
        addons = addons.only(owners)
        entity, origin = "", (0.0, 0.0, 0.0)
        for _, path, *_ in addons.under(self.world[:-4] + "_layers/"):
            match = re.search(r"^GenericTerrainEntity (\w+)[^{]*\{(.*?)^\}", addons.text(path) if path.endswith(".layer") else "", re.M | re.S)
            if match:
                entity = match[1]
                at = re.search(r"^ coords (\S+) (\S+) (\S+)", match[2], re.M)
                origin = tuple(map(float, at.groups())) if at else origin
        self.x0, self.y0, self.z0 = origin

        def candidates(suffix):
            words = self.world.lower()[:-4].split("/")

            def score(path):
                parts = path.lower().split("/")
                shared = sum(1 for p in parts[:-1] if p in words)
                return (parts[-1] == entity.lower() + suffix, words[-1] in parts[-1], shared, -len(path))
            found = [v[1] for k, v in addons.files.items() if k.endswith(suffix)]
            return sorted(found, key=score, reverse=True)

        self.heights = self.topo = self.problem = None
        terr = candidates(".terr")
        if not terr:
            raise ValueError(f"No terrain heights found for {self.world}")
        self._heights(addons, terr[0])
        for path in candidates(".topo"):
            data = addons.read(path)
            try:
                if data and self._topo(data):
                    self.topo = path
                    break
            except (ValueError, KeyError, struct.error) as error:
                self.problem = f"{path}: {error}"

    def _heights(self, addons, path):
        data = addons.read(path)
        at = data.find(b"HEAD\0\0\0 ")
        if at < 0:
            raise ValueError(f"Unknown terrain layout: {path}")
        nx, nz, block, blocks = struct.unpack_from("<4I", data, at + 8)
        cell, scale, offset = struct.unpack_from("<3f", data, at + 24)
        side = (block - 1) * blocks
        if side <= 0 or (nx - 1) % side or (nz - 1) % side or not 0 < cell < 100 or nx * nz > 4e8:
            raise ValueError(f"Unknown terrain layout: {path}")
        columns, expected = (nx - 1) // side, (nx - 1) * (nz - 1) // side ** 2
        grid, found = np.zeros((nz, nx), "f4"), 0
        for _, name, *_ in addons.under(path.rsplit("/", 1)[0] + "/.data/"):
            match = re.search(r"_(\d+)\.ttile$", name)
            if not match or int(match[1]) >= expected:
                continue
            tile = addons.read(name)
            at = tile.find(b"HGHT")
            length, = struct.unpack_from(">I", tile, at + 4)
            if at < 0 or length != 2 * (side + 1) ** 2:
                raise ValueError(f"Unknown terrain tile: {name}")
            row, column = divmod(int(match[1]), columns)
            values = np.frombuffer(tile, "<u2", (side + 1) ** 2, at + 8).reshape(side + 1, side + 1)
            grid[row * side:(row + 1) * side + 1, column * side:(column + 1) * side + 1] = values * scale + offset
            found += 1
        if found != expected:
            raise ValueError(f"{path}: found {found} of {expected} terrain tiles")
        self.heights, self.cell = grid + self.y0, cell
        self.width, self.depth = (nx - 1) * cell, (nz - 1) * cell
        self.terr = path

    def _topo(self, data):
        """Read the most detailed geometry. Returns False when the file belongs to another terrain."""
        if data[:4] != b"TOPO" or data[-4:] != b"_EOF":
            return False
        chunks, pos = {}, 20
        while pos < len(data) - 4:
            tag, version, length, end = struct.unpack_from("<4sIIQ", data, pos)
            if end != pos + 20 + length:
                raise ValueError("Unknown TOPO layout")
            chunks[tag.decode()] = (version, pos + 20)
            pos = end

        def start(tag, wanted):
            nonlocal pos
            version, pos = chunks[tag]
            if version != wanted:
                raise ValueError(f"Unknown {tag} version {version}")

        def u32():
            nonlocal pos
            pos += 4
            return struct.unpack_from("<I", data, pos - 4)[0]

        def points():
            nonlocal pos
            n = u32()
            values = np.frombuffer(data, "<f4", n * 2, pos).reshape(n, 2).astype("f8")
            pos += n * 8
            # Map Y points south, world Z points north.
            return np.column_stack((values[:, 0] + self.x0, self.depth - values[:, 1] + self.z0))

        self.roads, self.buildings, self.walls, self.water = [], [], [], []
        start("ROAD", 2)
        pos += 32
        if u32():
            for _ in range(u32()):
                pos += 1
                line = points()
                skip = u32()
                pos += skip * 4
                if len(line) % 4:
                    raise ValueError("Unknown road layout")
                if len(line):
                    self.roads.append(_hulls(line.reshape(-1, 4, 2)))
        start("BULD", 1)
        for kind in range(u32()):
            for _ in range(u32()):
                (self.walls if kind in (2, 3) else self.buildings).append(points())
            skip = u32()
            pos += skip * 20
        start("WATR", 1)
        if u32():
            for _ in range(u32()):
                pos += 5
                mesh, n = points(), u32()
                index = np.frombuffer(data, "<u4", n, pos)
                pos += n * 4
                if n % 3 or (n and index.max() >= len(mesh)):
                    raise ValueError("Unknown water layout")
                self.water.append(mesh[index].reshape(-1, 3, 2))
        self.trees = np.zeros((0, 2))
        if "AREA" in chunks:
            start("AREA", 1)
            pos += 56
            self.trees = points()
        everything = [r.reshape(-1, 2) for r in self.roads] + self.buildings
        if not everything:
            return True
        extent = np.vstack(everything)
        # A map of another size would be mirrored around the wrong edge.
        middle = np.percentile(extent, [2, 98], axis=0)
        return bool((middle[0] >= (self.x0 - 50, self.z0 - 50)).all()
                    and (middle[1] <= (self.x0 + self.width + 50, self.z0 + self.depth + 50)).all())

    def height(self, x, z):
        i = min(max(int(round((x - self.x0) / self.cell)), 0), self.heights.shape[1] - 1)
        j = min(max(int(round((z - self.z0) / self.cell)), 0), self.heights.shape[0] - 1)
        return float(self.heights[j, i])

    def bounds(self):
        return self.x0, self.z0, self.x0 + self.width, self.z0 + self.depth


def nice(value):
    """Largest 1, 2 or 5 step not above value."""
    power = 10 ** math.floor(math.log10(value))
    return max(s * power for s in (1, 2, 5) if s * power <= value)
