"""Build an isolated, reviewable mission addon from saved world references."""

import argparse
import copy
import json
import re
import shutil
import struct
import tempfile
import zlib
from collections import deque
from functools import cache
from pathlib import Path

from mission_factions import (FactionSelection, MissionRoster, faction_config_text, faction_resources, native_closure,
                             packed_entries, packed_faction_text, shared_factions, unit_slots)
from mission_launch import NATIVE, QUALIFIED, STOCK, TEXT, TOKEN, block, field, guid, native_field_span, root, tokens, unquote

# RadioShortage overrides other addons' resources with identical identities
# while its project declares only the base game. Authored requirements still
# select the override. Shared references resolve to their original providers.
OPTIONAL_OVERRIDES = {"5F0415B04485E3FB"}


def child_field_span(text, parent, child):
    outer = native_field_span(text, parent)
    if outer:
        inner = native_field_span(text[outer[0] : outer[1]], child)
        if inner:
            return outer[0] + inner[0], outer[0] + inner[1]
    return None


def native_scalar_span(text, name):
    depth = 0
    start = None
    found = None
    for match in TOKEN.finditer(text):
        value = match[0]
        if value.isspace() or value.startswith(("//", "/*")):
            continue
        if start is not None:
            if value in ("{", "}"):
                raise ValueError(f"Expected scalar {name}")
            found = start, match.end()
            start = None
        elif depth == 1 and value == name:
            if found:
                raise ValueError(f"Duplicate {name}")
            start = match.start()
        depth += (value == "{") - (value == "}")
    if start is not None or depth:
        raise ValueError(f"Malformed native container for {name}")
    return found


def read_project(folder):
    projects = list(folder.glob("*.gproj"))
    if len(projects) != 1:
        raise ValueError(f"Expected one project in {folder}")
    _, data = root(projects[0])
    return (
        guid(field(data, "GUID")),
        field(data, "ID"),
        # Some Workshop projects serialize an unused dependency slot as "".
        # Keep validating every nonempty ID and the project GUID itself.
        {guid(unquote(v)) for v in field(data, "Dependencies", True) if v != '""'},
    )


class Index:
    """Look up the GUID and path together in installed native RDBC v7 records."""

    def __init__(self, path):
        self.archive = path.with_name("data.pak")
        self.data = path.read_bytes()
        if self.data[:4] != b"FORM" or self.data[8:16] not in (
            b"RDBC\x07\0\0\0",
            b"RDBC\x06\0\0\0",
        ):
            raise ValueError(f"Unsupported resource database: {path}")
        self.folded = self.data.lower()
        self.guid_paths = {}

    def record(self, path):
        name = path.encode() + b"\0"
        pattern = name.lower()
        start = 32
        while True:
            idx = self.folded.find(pattern, start)
            if idx < 0:
                return None
            start = idx + 1
            if idx < 4 or self.data[idx - 4 : idx] != struct.pack("<I", len(name)):
                continue
            end = idx + len(name)
            if end >= len(self.data) or self.data[end] not in (4, 5, 6):
                continue
            kind = self.data[end]
            return self.data[idx - 4 : end + 14 + (8 if kind == 6 else 0)]

    def owns(self, key, path):
        return path.casefold() in (name.casefold() for name in self.paths(key))

    def paths(self, key):
        """Native resource records carry a length-prefixed path before the GUID."""
        if key in self.guid_paths:
            return self.guid_paths[key]
        guid_bytes = bytes.fromhex(key)[::-1]
        start = 0
        names = []
        while (offset := self.data.find(guid_bytes, start)) >= 0:
            start = offset + 1
            end = offset - 7
            if end < 4 or self.data[end] != 0 or not self.data[end + 1] & 2:
                continue
            # The high byte of the little-endian path length terminates before
            # the path's first character. Validate length before using the name.
            first = self.data.rfind(b"\0", max(0, end - 4096), end) + 1
            if first < 4 or struct.unpack_from("<I", self.data, first - 4)[0] != end - first + 1:
                continue
            try:
                names.append(self.data[first:end].decode("utf-8"))
            except UnicodeDecodeError:
                continue
        self.guid_paths[key] = names
        return names

    @cache
    def owns_packed_parent(self, key, path):
        # Published terrains can export the parent .ent as a path-only
        # placeholder. Verify its terrain payload and the full identity cited
        # by another registered subscene from the same package.
        terrain = Path(path)
        terrain_path = (terrain.with_suffix("") / terrain.with_suffix(".terr").name).as_posix()
        if not (self.record(path) and self.record(terrain_path) and self.archive.is_file()):
            return False
        try:
            with self.archive.open("rb") as archive:
                return packed_parent(archive, self, key, path, terrain_path)
        except (ValueError, OSError, struct.error, zlib.error):
            return False


def packed_parent(archive, database, key, path, terrain_path):
    entries, data_start, data_end = packed_entries(archive, lambda name: name.endswith((".ent", ".terr")))
    placeholder = entries.get(path.casefold())
    terrain = entries.get(terrain_path.casefold())
    if (not placeholder or placeholder[1:3] != (0, 0)
            or not terrain or not (terrain[1] and terrain[2])
            or not data_start <= terrain[0] <= terrain[0] + terrain[1] <= data_end):
        return False
    reference = f'{{{key}}}{path}'.casefold()
    for name, (offset, stored, length, encoding) in entries.items():
        if not (name.endswith(".ent") and 0 < stored <= 65536 and 0 < length <= 65536
                and data_start <= offset and offset + stored <= data_end):
            continue
        record = database.record(name)
        if not record or not record[5 + len(name.encode())] & 2:
            continue
        archive.seek(offset)
        data = archive.read(stored)
        if encoding == 1:
            data = zlib.decompressobj().decompress(data, length + 1)
        if encoding not in (0, 1) or len(data) != length:
            continue
        parent = re.match(rb'\s*SubScene\s*\{\s*Parent\s+"([^"]+)"', data)
        if parent and parent[1].decode().casefold() == reference:
            return True
    return False


def load_catalogue(sources, stock, workshop, package_id=None, package_name=None, runtime=True, faction_inputs=None):
    project_ids = {p: read_project(p)[0] for p in sources}
    source_ids = set(project_ids.values())
    release_names = {read_project(p)[1].casefold().removesuffix("dev") for p in sources}
    packages = {}
    for folder in (*stock.iterdir(), *workshop.iterdir()):
        db = folder / "resourceDatabase.rdb"
        if not db.is_file() or not list(folder.glob("*.gproj")):
            continue
        # Workshop writes the resource database before the content archive
        # finishes downloading. ServerData identifies the completed install.
        if (folder.parent == workshop and not (folder / "ServerData.json").is_file()
                and any(folder.glob("*.gproj_*_manifest.json"))):
            continue
        key, name, deps = read_project(folder)
        if key == package_id and name != package_name:
            raise ValueError(f"Requested GUID belongs to {name}")
        if key in source_ids or key == package_id:
            continue
        if runtime and name.casefold() in release_names:
            continue
        if key in packages:
            raise ValueError(f"Duplicate installed package {key}: {folder}")
        packages[key] = (name, deps, Index(db))
    if not runtime and (package_id in source_ids or package_id in STOCK):
        raise ValueError("Choose a distinct addon GUID for this mission package")

    # This local test index contains only the staged files. Import the sources in
    # Workbench to generate platform data before publishing a standalone addon.
    indices = {p: Index(p / "resourceDatabase.rdb") for p in sources}
    if any(index.data[12] != 7 for index in indices.values()):
        raise ValueError(
            "Refresh authored resource databases to RDBC v7 before staging"
        )
    factions = ({}, {}, {}, None)
    if runtime:
        dependencies = {key: deps for key, (_, deps, _) in packages.items()}
        dependencies.update({key: read_project(folder)[2] for folder, key in project_ids.items()})
        factions = shared_factions(indices, packages, project_ids, dependencies,
                                   faction_inputs if faction_inputs is not None else set())
    return project_ids, packages, indices, factions


def dependency_evidence(references, dependencies):
    """Trace verified transitive addons back to their direct resource or declaration."""
    required_by = {}
    visited = set()
    pending = list(references)
    while pending:
        addon = pending.pop()
        if addon in visited or addon in STOCK:
            continue
        visited.add(addon)
        if addon not in dependencies:
            raise ValueError(f"Missing addon project for runtime dependency {addon}")
        for dependency in sorted(dependencies[addon] - STOCK):
            required_by.setdefault(dependency, set()).add(addon)
            pending.append(dependency)
    return {
        addon: {"references": references.get(addon, []), "requiredBy": sorted(required_by.get(addon, ()))}
        for addon in sorted(visited)
    }


def build(args, out, *, catalogue=None, track=None, faction_notes=None, evidence=None):
    mission = args.mission.resolve(strict=True)
    owner = next((p for p in mission.parents if list(p.glob("*.gproj"))), None)
    if owner is None:
        raise ValueError(f"No owning addon project for {mission}")
    sources = [owner]
    sources.extend(p.resolve(strict=True) for p in args.assets)
    sources = list(dict.fromkeys(sources))
    if catalogue is None:
        catalogue = load_catalogue(sources, args.stock, args.workshop, args.id, args.name, out is None)
    project_ids, packages, indices, factions = catalogue
    source_ids = set(project_ids.values())

    @cache
    def closure(key):
        result, pending = set(), [key]
        while pending:
            item = pending.pop()
            if item in result:
                continue
            result.add(item)
            if out is None and item in source_ids:
                continue
            if item not in packages:
                raise ValueError(f"Missing installed dependency {item} of {key}")
            pending.extend(packages[item][1])
        return result

    records, copied, reasons, overrides = {}, {}, {}, {}
    staged_from = {}

    def stage(source, path):
        (source / path).resolve(strict=True).relative_to(source)
        if staged_from.setdefault(path.casefold(), source) != source:
            raise ValueError(f"Colliding authored resources at {path}")
        dest = out / path
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source / path, dest)
        meta = Path(str(source / path) + ".meta")
        if meta.exists():
            meta.resolve(strict=True).relative_to(source)
            shutil.copy2(meta, str(dest) + ".meta")
        for part in (Path(path), *Path(path).parents):
            rel = part.as_posix() if part != Path(".") else ""
            if rel not in records:
                record = indices[source].record(rel)
                if record is None:
                    raise ValueError(
                        f"Refresh the source resource database for {source / rel}"
                    )
                records[rel] = record

    dependencies = {key: deps for key, (_, deps, _) in packages.items()}
    dependencies.update({key: read_project(folder)[2] for folder, key in project_ids.items()})

    @cache
    def mounted(key):
        return native_closure(key, dependencies)

    def require(key, reason):
        closure(key)
        reasons.setdefault(key, set()).add(reason)

    header_path = mission.relative_to(sources[0]).as_posix()
    if track:
        track(mission)
        track(Path(str(mission) + ".meta"))
    header_resource = QUALIFIED.fullmatch(
        field(root(Path(str(mission) + ".meta"))[1], "Name")
    )
    if not header_resource:
        raise ValueError("Invalid scenario resource in header metadata")
    header_id, header_hint = (
        header_resource[1].upper(),
        header_resource[2].replace("\\", "/"),
    )
    if header_path.casefold() != header_hint.casefold():
        raise ValueError("Header and resource path disagree")
    index = indices[owner]
    # Workbench registers a new file before flushing the on-disk database.
    # Only accept the saved, matching .meta identity for an unindexed resource.
    pending = {}
    if out is None and not index.paths(header_id) and not index.record(header_path):
        pending[header_id] = [header_path]
    elif not index.owns(header_id, header_path):
        raise ValueError(f"Refresh the scenario resource database for {header_path}")
    queue = deque([(header_id, header_path, "mission header", "asset")])
    for key in args.require:
        require(key, "author requirement")
    header = mission.read_text(encoding="utf-8-sig")
    world = QUALIFIED.fullmatch(field(root(mission)[1], "World"))
    if not world or not world[2].lower().endswith(".ent"):
        raise ValueError(f"Expected a GUID-qualified world in {mission}")
    # The database can also hold the world's path without its GUID, when Workbench
    # flushed it before the world's .meta was saved. The .meta check below still applies.
    if out is None and not index.paths(world[1].upper()):
        meta = (owner / (world[2] + ".meta")).resolve()
        meta.relative_to(owner)
        if track:
            track(meta)
        if meta.is_file() and field(root(meta)[1], "Name").casefold() == world[0].casefold():
            pending[world[1].upper()] = [world[2]]
    if pending:
        # Keep unflushed identities local to this scan, including in bulk mode.
        local = copy.copy(index)
        local.guid_paths = {**index.guid_paths, **pending}
        indices = {**indices, owner: local}
    for prop in ("m_aRequiredAddonIds", "m_aRequiredAddonVersions"):
        span = (
            child_field_span(header, "m_GC_Catalog", prop)
            if prop == "m_aRequiredAddonIds"
            else native_field_span(header, prop)
        )
        if span:
            for item in tokens(header[span[0] + 1 : span[1] - 1]):
                require(guid(unquote(item).split("=")[0]), prop)
    declared = read_project(owner)[2] if out is None else set()
    used_types = set()
    visited = set()
    selection = FactionSelection(factions)
    slot_prefabs = set()
    roster = MissionRoster()
    while True:
        if not queue:
            if out is not None:
                break
            roster.select(selection)
            active = STOCK.union(*(mounted(addon) for addon in reasons))
            if not selection.expand(active, require, queue):
                break
            if not queue:
                continue
        key, path, origin, mode = queue.popleft()
        if (key, path, mode) in visited:
            continue
        visited.add((key, path, mode))
        if out is None:
            paths = {name for index in indices.values() for name in index.paths(key)}
            paths.update(name for _, _, index in packages.values() for name in index.paths(key))
            if paths and not any(name.casefold() == path.casefold() for name in paths):
                if len({name.casefold() for name in paths}) == 1:
                    path = next(iter(paths))
                else:
                    authored = [(project, name) for project, db in indices.items() for name in db.paths(key)]
                    installed = {k: db.paths(key) for k, (_, _, db) in packages.items() if db.paths(key)}
                    if set(installed) - OPTIONAL_OVERRIDES:
                        installed = {k: paths for k, paths in installed.items() if k not in OPTIONAL_OVERRIDES}
                    owners = [k for k in installed if all(other == k or k in closure(other) for other in installed)]
                    canonical = installed[owners[0]] if len(owners) == 1 else []
                    resolved = None
                    if len(canonical) == 1:
                        if not authored:
                            resolved = canonical[0]
                        elif len(authored) == 1 and project_ids[authored[0][0]] in reasons:
                            # A selected source project can move an override while its
                            # metadata still identifies the original installed resource.
                            project, override = authored[0]
                            meta = (project / (override + ".meta")).resolve()
                            meta.relative_to(project)
                            if track:
                                track(meta)
                            identity = QUALIFIED.fullmatch(field(root(meta)[1], "Name")) if meta.is_file() else None
                            if identity and identity[1].upper() == key and identity[2].casefold() == canonical[0].casefold():
                                resolved = override
                    if not resolved:
                        raise ValueError(f"Ambiguous resource path for {{{key}}}{path} from {origin}")
                    path = resolved
                if any(part in ("", ".", "..") for part in path.split("/")) or ":" in path or "\\" in path:
                    raise ValueError(f"Unsafe indexed resource path: {path}")
        sources_here = []
        for project in sources:
            if indices[project].owns(key, path):
                asset = project / path
                if track:
                    track(asset)
                if asset.is_file():
                    sources_here.append(project)
        providers = [k for k, (_, _, db) in packages.items() if db.owns(key, path)]
        if out is None and mode == "terrain-parent" and not (providers or sources_here or paths):
            providers = [k for k, (_, _, db) in packages.items() if db.owns_packed_parent(key, path)]
        if out is None and (sources_here or set(providers) - OPTIONAL_OVERRIDES):
            providers = [k for k in providers if k not in OPTIONAL_OVERRIDES]
        # A GC variant can also be present in a legacy published mission bundle.
        # The explicitly supplied source owns staged content; stock wins for stock assets.
        stock = [k for k in providers if k in STOCK]
        # Rally can override a resource already supplied by the base game.
        if out is None and "58D0FB3206B6F859" in stock:
            stock = ["58D0FB3206B6F859"]
        if mode in {"faction", "roster"} and providers:
            active = STOCK.union(*(mounted(addon) for addon in reasons))
            sources_here = [source for source in sources_here if project_ids[source] in active]
        if mode == "faction":
            # Include selected shared-library overlays even when stock owns the GUID.
            # Walk the original packed definition as well as its authored changes.
            original = stock or [addon for addon in providers if addon not in OPTIONAL_OVERRIDES and
                                 all(other == addon or addon in closure(other) for other in providers)]
            if len(original) > 1 or len(sources_here) > 1:
                raise ValueError(f"Ambiguous faction resource {path} from {origin}")
            definitions = [(source, project_ids[source], True) for source in sources_here]
            selected = set(providers) & active if providers else set()
            if not original and not sources_here and len(selected) > 1:
                raise ValueError(f"Ambiguous faction providers for {path} from {origin}: {sorted(selected)}")
            if original and (not sources_here or original[0] in selected):
                selected.add(original[0])
            for addon in sorted(selected):
                definitions.append((packages[addon][2].archive.parent, addon, False))
            if not definitions:
                raise ValueError(f"Unresolved faction resource {{{key}}}{path} from {origin}")
            for folder, addon, loose in definitions:
                require(addon, f"{origin} -> {path}")
                text = faction_config_text(folder, path, loose)
                for child, hint in faction_resources(text, path):
                    queue.append((child, hint, path, "faction" if hint.lower().endswith(".conf") else "asset"))
            continue
        if stock or not sources_here:
            candidates = stock or [
                k
                for k in providers
                if not any(other in closure(k) for other in providers if other != k)
            ]
            if out is None and len(candidates) > 1:
                # The owner explicitly depends on one release of this same GC library.
                pinned = [k for k in candidates if k in declared]
                if len(pinned) == 1 and all(packages[k][0].casefold().removesuffix("dev") ==
                                            packages[pinned[0]][0].casefold().removesuffix("dev") for k in candidates):
                    candidates = pinned
            if len(candidates) != 1:
                raise ValueError(
                    f"Unresolved/ambiguous owner of {{{key}}}{path} from {origin}: {candidates}"
                )
            require(candidates[0], f"{origin} -> {path}")
            # Packed rosters can inherit affiliation through several character
            # or group parents, including prefabs outside conventional folders.
            parts = "/" + path.casefold()
            if (out is None and parts.endswith(".et") and
                    (mode == "roster" or key in slot_prefabs or "/prefabs/groups/" in parts or
                     "/characters/factions/" in parts)):
                packed = packages[candidates[0]][2].archive.parent
                values = tokens(packed_faction_text(packed, path))
                selection.record(values, path)
                slot_prefabs.update(roster.inspect(values, path, key))
                slot_prefabs.update(unit_slots(values))
                declaration = values[:values.index("{")]
                if ":" in declaration:
                    parent = QUALIFIED.fullmatch(unquote(declaration[declaration.index(":") + 1]))
                    if not parent:
                        raise ValueError(f"Unresolved roster parent in {path}")
                    queue.append((parent[1].upper(), parent[2], path, "roster"))
                # Slot templates embedded in a packed group can themselves
                # select a different faction from that group.
                for token in values:
                    ref = QUALIFIED.fullmatch(unquote(token)) if token.startswith('"') else None
                    if ref and ref[1].upper() in slot_prefabs:
                        queue.append((ref[1].upper(), ref[2], path, "roster"))
            if len(providers) + len(sources_here) > 1:
                overrides[path] = [
                    packages[k][0] for k in providers if k != candidates[0]
                ] + [p.name for p in sources_here]
            continue
        if len(sources_here) != 1:
            raise ValueError(f"Ambiguous authored source {path}")
        source = sources_here[0]
        if out is None:
            require(project_ids[source], f"{origin} -> {path}")
        inputs = [Path(path)]
        if Path(path).suffix.lower() == ".ent":
            layers = (
                (source / path).with_suffix("").with_name(Path(path).stem + "_Layers")
            )
            if track:
                track(layers, layers=True)
            if layers.exists():
                inputs.extend(
                    p.relative_to(source) for p in sorted(layers.rglob("*.layer"))
                )
        for file in inputs:
            if track:
                track(source / file)
            rel = file.as_posix()
            (source / file).resolve(strict=True).relative_to(source)
            if out is None and file.suffix.lower() in {".edds", ".png", ".tga", ".jpg", ".wav", ".ogg"}:
                continue
            model = out is None and file.suffix.lower() == ".xob"
            empty_topology = out is None and file.suffix.lower() == ".topo" and (source / file).stat().st_size == 0
            if model or empty_topology:
                meta = source / (rel + ".meta")
                meta.resolve().relative_to(source)
                if track:
                    track(meta)
                identity = QUALIFIED.fullmatch(field(root(meta)[1], "Name")) if meta.is_file() else None
                if not identity or identity[1].upper() != key or identity[2].casefold() != rel.casefold():
                    raise ValueError(f"Missing or mismatched resource metadata: {rel}")
                # Model material assignments and empty topology metadata
                # describe the runtime references of these owned resources.
                text = meta.read_text(encoding="utf-8-sig")
            elif file.suffix.lower() not in (TEXT if out is None else NATIVE):
                raise ValueError(
                    f"Opaque authored asset needs its owning package: {rel}"
                )
            else:
                text = (source / file).read_text(encoding="utf-8-sig")
            if out is not None:
                stage(source, rel)
            copied[rel] = origin
            if rel == header_path:
                span = native_field_span(text, "m_GC_GeneratedMetadata")
                if span:
                    text = text[: span[0]] + "{}" + text[span[1] :]
            serialized = tokens(text)
            if out is None:
                serialized = selection.declarations(serialized, project_ids[source], track)
                selection.record(serialized, rel)
                slot_prefabs.update(roster.inspect(serialized, rel, key))
                slot_prefabs.update(unit_slots(serialized))
            for index, token in enumerate(serialized):
                if model and (not index or serialized[index - 1] != "AssignedMaterial"):
                    continue
                if empty_topology and index and serialized[index - 1] == "Name":
                    continue
                if not token.startswith('"'):
                    used_types.add(token)
                    continue
                value = unquote(token)
                if out is None and index and serialized[index - 1] == "TargetStorage":
                    # Inventory slot routes name equipped containers by filename.
                    # Their actual providers come from the equipped items.
                    continue
                match = QUALIFIED.fullmatch(value)
                if match:
                    hint = match[2].replace("\\", "/")
                    if (
                        any(p in ("", ".", "..") for p in hint.split("/"))
                        or ":" in hint
                    ):
                        raise ValueError(f"Unsafe resource path {hint}")
                    world_parent = (file.suffix.lower() == ".ent" and hint.lower().endswith(".ent")
                                    and index == 3 and serialized[:3] == ["SubScene", "{", "Parent"])
                    child_mode = "terrain-parent" if world_parent else "asset"
                    if out is None and (match[1].upper() in slot_prefabs or (
                            mode == "roster" and index < serialized.index("{") and hint.lower().endswith(".et"))):
                        child_mode = "roster"
                    queue.append((match[1].upper(), hint, rel, child_mode))
                elif (out is None and file.suffix.lower() == ".layer"
                      and index and serialized[index - 1] in {"{", "}"}
                      and index + 1 < len(serialized) and serialized[index + 1] == "{"
                      and not any(mark in value for mark in ("{", "/", "\\"))):
                    # A quoted object name can precede its layer block.
                    continue
                elif value.lower().endswith(tuple(NATIVE)) or re.match(
                    r"^\{[A-Fa-f0-9]{16}\}.+", value
                ):
                    raise ValueError(
                        f"Unresolved resource expression in {rel}: {value}"
                    )
    selection.check(faction_notes)
    # Assets which reference project-owned script classes require a separate packaging decision.
    for source in sources:
        for script in source.glob("[sS]cripts/**/*.c"):
            for modded, typ in re.findall(
                r"(?m)^\s*(modded\s+)?class\s+([A-Za-z_]\w*)",
                script.read_text(encoding="utf-8-sig", errors="replace"),
            ):
                if typ in used_types:
                    if out is None:
                        if not modded:
                            require(project_ids[source], f"script class {typ}")
                        continue
                    raise ValueError(
                        f"The mission uses {typ} from {script}; package its script module first"
                    )

    if out is None:
        # The shared projects keep their native identities. Only the selected
        # world's content providers become additional server roots.
        references = {key: sorted(origins) for key, origins in sorted(reasons.items()) if key not in STOCK}
        # Verify native dependencies of shared source projects even on the single-header path.
        verified = dependency_evidence(references, dependencies)
        if evidence is not None:
            evidence.update(verified)
        return references

    owner = args.id
    required = sorted(reasons)
    deps = " ".join(f'"{k}"' for k in required)
    (out / "addon.gproj").write_text(
        f'GameProject {{\n ID "{args.name}"\n GUID "{owner}"\n TITLE "{args.name}"\n Dependencies {{ {deps} }}\n}}\n',
        encoding="utf8",
    )
    # The standalone project's native dependency declarations now carry the selected set.
    # Do not let the source collection's old editor snapshot add all its optional addons back.
    span = child_field_span(header, "m_GC_GeneratedMetadata", "m_aReferencedAddonIds")
    if span:
        header = header[:span[0]] + "{}" + header[span[1]:]
    marker = native_scalar_span(header, "m_bExternalCatalog")
    if marker and tokens(header[marker[0]:marker[1]])[1] == "1":
        shutil.copyfile(str(mission) + ".catalog", str(out / header_path) + ".catalog")
    (out / header_path).write_text(header, encoding="utf8")
    records["addon.gproj"] = indices[sources[0]].record("addon.gproj")
    if records["addon.gproj"] is None:
        raise ValueError("Missing addon.gproj record in the authored resource database")
    data = b"".join(records[k] for k in sorted(records))
    size = 32 + len(data)
    (out / "resourceDatabase.rdb").write_bytes(
        b"FORM"
        + struct.pack(">I", size - 8)
        + b"RDBC"
        + struct.pack("<IIIII", 7, size, 0, 0, len(records))
        + data
    )
    return {
        "scenario": f"{{{header_id}}}{header_path}",
        "owner": owner,
        "resources": copied,
        "direct": {k: sorted(v) for k, v in reasons.items()},
        "closure": {
            k: packages[k][0]
            for k in sorted(set().union(*(closure(k) for k in required)))
        },
        "otherResourceProviders": overrides,
    }


def verified_snapshot(snapshot, newline, roots, world):
    """Keep the native fields consumed by the catalogue and legacy readers."""
    def omit(text, span):
        start, end = span
        line = text.rfind("\n", 0, start) + 1
        next_line = text.find("\n", end)
        if next_line >= 0 and not text[line:start].strip() and not text[end:next_line].strip():
            return text[:line] + text[next_line+1:]
        return text[:start] + text[end:]

    values = tokens(snapshot)
    fields, _ = block(values, values.index("{"))
    if field(fields, "m_sWorld") != world:
        raise ValueError("Catalogue snapshot and mission world disagree; refresh the snapshot")
    schema = native_scalar_span(snapshot, "m_iSchemaVersion")
    if schema and tokens(snapshot[schema[0]:schema[1]])[1] not in ("1", "2", "3"):
        raise ValueError("Unknown embedded catalogue schema")
    if schema:
        snapshot = snapshot[:schema[0]] + "m_iSchemaVersion 3" + snapshot[schema[1]:]
    else:
        opening = snapshot.index("{") + 1
        snapshot = snapshot[:opening] + newline + "  m_iSchemaVersion 3" + snapshot[opening:]
    for name in ("m_aResourceReferences", "m_aPrefabs", "m_aReferencedAddonIds", "m_aLimitations"):
        span = native_field_span(snapshot, name, declaration=True)
        if span:
            snapshot = omit(snapshot, span)
    for name in ("m_sResourceCoverage", "m_iUnexpandedResourceCount", "m_iOmittedVanillaResourceCount"):
        span = native_scalar_span(snapshot, name)
        if span:
            snapshot = omit(snapshot, span)
    span = native_field_span(snapshot, "m_aLoadedAddons")
    if span:
        source = snapshot[span[0]+1:span[1]-1]
        items = [m for m in TOKEN.finditer(source) if not m[0].isspace() and not m[0].startswith(("//", "/*"))]
        values = [m[0] for m in items]
        rows = []
        seen = set()
        pos = 0
        while pos < len(values):
            if values[pos] != "GC_MissionMetadataAddon":
                raise ValueError("Unknown catalogue addon record")
            opening = values.index("{", pos)
            row, end = block(values, opening)
            key = field(row, "m_sGuid").upper()
            if key in roots and key not in seen:
                seen.add(key)
                rows.append("   " + source[items[pos].start():items[end-1].end()])
            pos = end
        snapshot = snapshot[:span[0]] + newline.join(["{", *rows, "  }"]) + snapshot[span[1]:]
    return snapshot


def catalog_summary(snapshot, newline, roots, world):
    snapshot = verified_snapshot(snapshot, newline, roots, world)
    return ("GC_MissionHeader {" + newline + " " + snapshot + newline + "}" + newline).encode("utf-8")


def save_runtime_roots(mission, original, roots, compact=False):
    """Atomically replace the header after preserving its external catalogue."""
    source = original.decode("utf-8")
    kind = source.lstrip("\ufeff \r\n\t").split(None, 1)[0]
    if kind not in {"GC_MissionHeader", "GC_ScenarioFrameworkMissionHeader"}:
        raise ValueError(f"Expected a GC mission header: {mission}")
    newline = "\r\n" if "\r\n" in source else "\n"
    if compact:
        marker = native_scalar_span(source, "m_bExternalCatalog")
        external = marker and tokens(source[marker[0]:marker[1]])[1] == "1"
        span = native_field_span(source, "m_GC_GeneratedMetadata", declaration=True)
        sidecar = Path(str(mission) + ".catalog")
        if span:
            if external:
                raise ValueError("Header declares both embedded and external catalogue data")
            if marker:
                source = source[:marker[0]] + source[marker[1]:]
                span = native_field_span(source, "m_GC_GeneratedMetadata", declaration=True)
            header_tokens = tokens(source)
            fields, _ = block(header_tokens, header_tokens.index("{"))
            summary = catalog_summary(source[span[0]:span[1]], newline, roots, field(fields, "World"))
            # A retry after interruption may find the identical completed sidecar.
            if sidecar.exists() and sidecar.read_bytes() != summary:
                raise ValueError(f"Conflicting catalogue summary: {sidecar}")
            if not sidecar.exists():
                with tempfile.NamedTemporaryFile(dir=mission.parent, delete=False) as handle:
                    path = Path(handle.name)
                try:
                    path.write_bytes(summary)
                    # Hard link creation cannot overwrite another writer's file.
                    sidecar.hardlink_to(path)
                finally:
                    path.unlink(missing_ok=True)
            source = source[:span[0]] + "m_bExternalCatalog 1" + source[span[1]:]
        elif external:
            if not sidecar.is_file():
                raise ValueError(f"Missing catalogue summary: {sidecar}")
            heading, catalog = root(sidecar)
            summary = field(catalog, "m_GC_GeneratedMetadata", True)
            if (heading != ["GC_MissionHeader"] or not summary
                    or field(summary, "m_sWorld") != field(root(mission)[1], "World")):
                raise ValueError(f"Invalid catalogue summary for this world: {sidecar}")
    # Refresh existing labels on every verified save, including sidecars that
    # were compacted in an earlier session. A missing title falls back to its
    # runtime GUID in the catalogue. Never infer membership from editor labels.
    if roots:
        marker = native_scalar_span(source, "m_bExternalCatalog")
        external = marker and tokens(source[marker[0]:marker[1]])[1] == "1"
        sidecar = Path(str(mission) + ".catalog")
        before = sidecar.read_bytes() if external else original
        text = before.decode("utf-8") if external else source
        span = native_field_span(text, "m_GC_GeneratedMetadata", declaration=True)
        if external and not span:
            raise ValueError(f"Missing generated metadata: {sidecar}")
        if span:
            world = field(root(mission)[1], "World")
            summary = verified_snapshot(text[span[0]:span[1]], "\r\n" if "\r\n" in text else "\n", roots, world)
            text = text[:span[0]] + summary + text[span[1]:]
            if external:
                replace_if_unchanged(sidecar, before, text)
            else:
                source = text
    target = "m_aRuntimeAddonIds"
    obsolete = [
        native_scalar_span(source, "m_sCapturedWorldGuid"),
        native_field_span(source, "m_aCapturedAddonIds", declaration=True),
    ]
    if roots is None:
        obsolete.append(native_field_span(source, target, declaration=True))
    for start, end in sorted((span for span in obsolete if span), reverse=True):
        if source[start-1:start] == " " and source.startswith(newline, end):
            start -= 1
            end += len(newline)
        source = source[:start] + source[end:]
    updated = source
    if roots is not None:
        values = "{" + newline + "".join(f'  "{key}"{newline}' for key in sorted(roots)) + " }"
        span = native_field_span(source, target)
        if span:
            updated = source[:span[0]] + values + source[span[1]:]
        else:
            opening = source.index("{") + 1
            updated = source[:opening] + newline + " " + target + " " + values + source[opening:]
    replace_if_unchanged(mission, original, updated)


def replace_if_unchanged(mission, original, updated):
    if updated.encode("utf-8") == original:
        return
    with tempfile.NamedTemporaryFile(dir=mission.parent, delete=False) as handle:
        temporary = Path(handle.name)
    try:
        temporary.write_bytes(updated.encode("utf-8"))
        if original != mission.read_bytes():
            raise ValueError(f"Header changed during scan: {mission}")
        temporary.replace(mission)
    finally:
        temporary.unlink(missing_ok=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mission", type=Path)
    parser.add_argument(
        "--assets",
        action="append",
        default=[],
        type=Path,
        help="Owned data project allowed to contribute individual authored resources",
    )
    parser.add_argument("--workshop", required=True, type=Path)
    parser.add_argument("--stock", required=True, type=Path)
    parser.add_argument("--id", type=guid)
    parser.add_argument("--name")
    parser.add_argument(
        "--require",
        action="append",
        default=[],
        type=guid,
        help="Runtime or intentional override addon",
    )
    outputs = parser.add_mutually_exclusive_group(required=True)
    outputs.add_argument("--out", type=Path)
    outputs.add_argument("--runtime-roots", action="store_true",
                         help="Report shared addon GUIDs and their saved-resource evidence")
    outputs.add_argument("--save-runtime-roots", action="store_true",
                         help="Refresh m_aRuntimeAddonIds in the saved GC mission header")
    args = parser.parse_args()
    if args.runtime_roots or args.save_runtime_roots:
        try:
            original = args.mission.read_bytes()
            roots = build(args, None)
            if args.save_runtime_roots:
                save_runtime_roots(args.mission, original, roots)
            print(json.dumps(roots, indent=2))
        except (OSError, ValueError) as error:
            parser.exit(1, f"Cannot resolve mission requirements: {error}\n")
        return
    if not args.id or not args.name or not re.fullmatch(r"[A-Za-z][A-Za-z0-9_]{0,63}", args.name) or args.out.exists():
        parser.error("Use a project identifier and a new output directory")
    with tempfile.TemporaryDirectory(dir=args.out.parent) as tmp:
        result = Path(tmp) / "result"
        pkg = result / "addon"
        pkg.mkdir(parents=True)
        try:
            plan = build(args, pkg)
        except (ValueError, OSError) as error:
            parser.exit(1, f"Cannot build mission package: {error}\n")
        (result / "plan.json").write_text(json.dumps(plan, indent=2), encoding="utf8")
        result.rename(args.out)
    print(
        f"{plan['scenario']}: {len(plan['resources'])} staged resources/layers, {len(plan['direct'])} direct package requirements; see {args.out / 'plan.json'}"
    )


if __name__ == "__main__":
    main()
