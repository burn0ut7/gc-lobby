"""Build an isolated, reviewable mission addon from saved world references."""

import argparse
import json
import re
import shutil
import struct
import tempfile
from collections import deque
from functools import cache
from pathlib import Path

from mission_launch import TEXT, TOKEN, block, field, guid, root, tokens, unquote

STOCK = {"5614BBCCBB55ED1C", "58D0FB3206B6F859", "6566A2D70498DA6B"}
NATIVE = {".conf", ".ent", ".et", ".layer", ".emat", ".gamemat", ".layout"}
QUALIFIED = re.compile(r"^\{([A-Fa-f0-9]{16})\}([^{}\r\n]+\.[\w]+)$")


def native_field_span(text, name, declaration=False):
    """Find a named object's braces without treating quoted GUIDs as braces."""
    # The caller supplies a single native container (including its outer braces).
    depth = 0
    found = None
    pending = False
    opening = None
    for token in TOKEN.finditer(text):
        value = token[0]
        if value == "{":
            if pending and depth == 1:
                opening = start if declaration else token.start()
                pending = False
            depth += 1
        elif value == "}":
            depth -= 1
            if depth == 1 and opening is not None:
                found = opening, token.end()
                opening = None
        elif depth == 1 and value == name:
            if pending or found:
                raise ValueError(f"Duplicate {name}")
            pending = True
            start = token.start()
    if depth or pending:
        raise ValueError(f"Malformed native container for {name}")
    return found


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
        {guid(unquote(v)) for v in field(data, "Dependencies", True)},
    )


class Index:
    """Look up the GUID and path together in installed native RDBC v7 records."""

    def __init__(self, path):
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


def load_catalogue(sources, stock, workshop, package_id=None, package_name=None, runtime=True):
    project_ids = {p: read_project(p)[0] for p in sources}
    source_ids = set(project_ids.values())
    release_names = {read_project(p)[1].casefold().removesuffix("dev") for p in sources}
    packages = {}
    for folder in (*stock.iterdir(), *workshop.iterdir()):
        db = folder / "resourceDatabase.rdb"
        if not db.is_file() or not list(folder.glob("*.gproj")):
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
    return project_ids, packages, indices


def build(args, out, *, catalogue=None, track=None):
    mission = args.mission.resolve(strict=True)
    owner = next((p for p in mission.parents if list(p.glob("*.gproj"))), None)
    if owner is None:
        raise ValueError(f"No owning addon project for {mission}")
    sources = [owner]
    sources.extend(p.resolve(strict=True) for p in args.assets)
    sources = list(dict.fromkeys(sources))
    if catalogue is None:
        catalogue = load_catalogue(sources, args.stock, args.workshop, args.id, args.name, out is None)
    project_ids, packages, indices = catalogue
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
    if not indices[sources[0]].owns(header_id, header_path):
        raise ValueError(f"Refresh the scenario resource database for {header_path}")
    queue = deque([(header_id, header_path, "mission header")])
    for key in args.require:
        require(key, "author requirement")
    header = mission.read_text(encoding="utf-8-sig")
    world = QUALIFIED.fullmatch(field(root(mission)[1], "World"))
    if not world or not world[2].lower().endswith(".ent"):
        raise ValueError(f"Expected a GUID-qualified world in {mission}")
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
    while queue:
        key, path, origin = queue.popleft()
        if (key, path) in visited:
            continue
        visited.add((key, path))
        if out is None:
            paths = {name for index in indices.values() for name in index.paths(key)}
            paths.update(name for _, _, index in packages.values() for name in index.paths(key))
            if paths and not any(name.casefold() == path.casefold() for name in paths):
                if len({name.casefold() for name in paths}) == 1:
                    path = next(iter(paths))
                else:
                    authored = [(project, name) for project, db in indices.items() for name in db.paths(key)]
                    installed = {k: db.paths(key) for k, (_, _, db) in packages.items() if db.paths(key)}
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
        # A GC variant can also be present in a legacy published mission bundle.
        # The explicitly supplied source owns staged content; stock wins for stock assets.
        stock = [k for k in providers if k in STOCK]
        # Rally can override a resource already supplied by the base game.
        if out is None and "58D0FB3206B6F859" in stock:
            stock = ["58D0FB3206B6F859"]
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
            if model:
                meta = source / (rel + ".meta")
                meta.resolve().relative_to(source)
                if track:
                    track(meta)
                identity = QUALIFIED.fullmatch(field(root(meta)[1], "Name")) if meta.is_file() else None
                if not identity or identity[1].upper() != key or identity[2].casefold() != rel.casefold():
                    raise ValueError(f"Missing or mismatched model metadata: {rel}")
                # Model materials are imported from these assignments. The
                # other metadata includes platform-specific import settings.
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
            for index, token in enumerate(serialized):
                if model and (not index or serialized[index - 1] != "AssignedMaterial"):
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
                    queue.append((match[1].upper(), hint, rel))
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
        return {key: sorted(origins) for key, origins in sorted(reasons.items()) if key not in STOCK}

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


def catalog_summary(snapshot, newline, roots, world):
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
    if schema and tokens(snapshot[schema[0]:schema[1]])[1] not in ("1", "2"):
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
        pos = 0
        while pos < len(values):
            if values[pos] != "GC_MissionMetadataAddon":
                raise ValueError("Unknown catalogue addon record")
            opening = values.index("{", pos)
            row, end = block(values, opening)
            if field(row, "m_sGuid").upper() in roots:
                rows.append("   " + source[items[pos].start():items[end-1].end()])
            pos = end
        snapshot = snapshot[:span[0]] + newline.join(["{", *rows, "  }"]) + snapshot[span[1]:]
    return ("GC_MissionHeader {" + newline + " " + snapshot + newline + "}" + newline).encode("utf-8")


def captured_addons(header, owner):
    """Reproduce the legacy launcher's name-to-GUID mapping without certifying it."""
    _, fields = root(header)
    if field(fields, "m_aRuntimeAddonIds", True):
        raise ValueError("Cannot replace an existing reviewed list with captured evidence")
    captured = field(fields, "m_aCapturedAddonIds", True)
    if captured:
        return {guid(unquote(v)) for v in captured}
    saved = field(fields, "m_GC_GeneratedMetadata", True)
    if (field(saved, "m_sResourceCoverage") != "authored_container_graph_partial"
            or field(saved, "m_sWorld") != field(fields, "World")):
        raise ValueError("No matching schema-2 editor capture")
    rows = field(saved, "m_aLoadedAddons", True)
    names = {}
    pos = 0
    while pos < len(rows):
        if rows[pos] != "GC_MissionMetadataAddon":
            raise ValueError("Unknown captured addon row")
        row, pos = block(rows, rows.index("{", pos))
        name = field(row, "m_sId").casefold()
        key = guid(field(row, "m_sGuid"))
        if not name or name in names or key in names.values():
            raise ValueError("Ambiguous captured addon identity")
        names[name] = key
    ids = {owner[0]}
    for value in field(saved, "m_aReferencedAddonIds", True):
        name = unquote(value).casefold()
        if name not in names:
            raise ValueError("Unknown captured addon: " + name)
        if name != owner[1].casefold():
            ids.add(names[name])
    return ids - STOCK


def save_runtime_roots(mission, original, roots, compact=False, captured=False):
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
    captured_world = native_scalar_span(source, "m_sCapturedWorldGuid")
    if captured:
        world = QUALIFIED.fullmatch(field(root(mission)[1], "World"))
        if not world:
            raise ValueError("Invalid capture world identity")
        if captured_world:
            previous_guid = unquote(tokens(source[captured_world[0]:captured_world[1]])[1])
            if previous_guid.upper() != world[1].upper():
                raise ValueError("Captured addon list belongs to a different world")
        else:
            opening = source.index("{") + 1
            source = source[:opening] + newline + f' m_sCapturedWorldGuid "{world[1].upper()}"' + source[opening:]
    elif captured_world:
        start, end = captured_world
        if source[start-1:start] == " " and source.startswith(newline, end):
            start -= 1
            end += len(newline)
        source = source[:start] + source[end:]
    values = "{" + newline + "".join(f'  "{key}"{newline}' for key in sorted(roots)) + " }"
    target = "m_aCapturedAddonIds" if captured else "m_aRuntimeAddonIds"
    if not captured:
        previous = native_field_span(source, "m_aCapturedAddonIds", declaration=True)
        if previous:
            if native_field_span(source, target):
                raise ValueError("Mission has competing captured and reviewed addon lists")
            source = source[:previous[0]] + target + source[previous[0]+len("m_aCapturedAddonIds"):]
    span = native_field_span(source, target)
    if span:
        updated = source[:span[0]] + values + source[span[1]:]
    else:
        opening = source.index("{") + 1
        updated = source[:opening] + newline + " " + target + " " + values + source[opening:]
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
