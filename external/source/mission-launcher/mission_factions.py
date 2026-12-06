"""Resolve faction keys and character identity resources in saved Reforger data."""

import io
import struct
import zlib
from functools import cache

from mission_launch import RESOURCE_EXTENSIONS, QUALIFIED, STOCK, block, field, native_field_span, tokens, unquote


def packed_entries(archive, select):
    if archive.read(4) != b"FORM":
        raise ValueError("Invalid PAC1 resource archive")
    archive.seek(8)
    if archive.read(4) != b"PAC1":
        raise ValueError("Invalid PAC1 resource archive")
    data_start, data_end = 0, 0
    while chunk := archive.read(8):
        tag, size = struct.unpack(">4sI", chunk)
        start = archive.tell()
        if tag == b"DATA":
            data_start, data_end = start, start + size
        if tag == b"FILE":
            break
        archive.seek(start + size)
    if not chunk or not data_start or size > 64 * 1024 * 1024:
        raise ValueError("Invalid PAC1 resource archive")
    index = io.BytesIO(archive.read(size))
    entries = {}

    def read_entry(parent, depth):
        kind, name_length = struct.unpack("BB", index.read(2))
        name = index.read(name_length).decode()
        name = f"{parent}/{name}" if parent else name
        if kind == 0 and depth < 128:
            count, = struct.unpack("<I", index.read(4))
            for _ in range(count):
                read_entry(name, depth + 1)
        elif kind == 1:
            offset, stored, length, _, _, encoding, _, _ = struct.unpack("<IIIIHBBI", index.read(24))
            if select(name.casefold()):
                entries[name.casefold()] = offset, stored, length, encoding
        else:
            raise ValueError("Unknown PAC1 entry")

    read_entry("", 0)
    return entries, data_start, data_end


# The editor faction manager is the shared registration point used by GC modes.
# World-local managers/configs are also followed by the normal resource walk.
EDITOR_FACTIONS = "4A188E44289B9A50"
AFFILIATION_FIELDS = {'"faction affiliation"', "m_faction", "m_AffiliatedFactionKey"}
FACTION_FIELDS = AFFILIATION_FIELDS | {"m_FactionKey", "m_sOwnerFactionKey", "m_sOutlineFactionKey",
                                      "m_sFaction", "m_sFactionKey", "m_factionKey", "m_sLoadoutFaction"}


@cache
def faction_archive_index(archive, size, mtime):
    with archive.open("rb") as stream:
        try:
            return packed_entries(stream, lambda name: name.endswith((".conf", ".et")))
        except (ValueError, struct.error) as error:
            raise ValueError(f"Cannot index faction resources in {archive}: {error}") from error


def packed_faction_text(folder, path):
    for archive in sorted(folder.glob("*.pak")):
        stat = archive.stat()
        entries, start, end = faction_archive_index(archive, stat.st_size, stat.st_mtime_ns)
        entry = entries.get(path.casefold())
        if entry is None:
            continue
        offset, stored, length, encoding = entry
        if not (start <= offset <= offset + stored <= end and
                0 < length <= 16 * 1024 * 1024 and stored <= 16 * 1024 * 1024 and encoding in (0, 1)):
            raise ValueError(f"Invalid packed faction resource {path} in {archive}")
        with archive.open("rb") as stream:
            stream.seek(offset)
            data = stream.read(stored)
        if encoding == 1:
            try:
                inflater = zlib.decompressobj()
                data = inflater.decompress(data, length + 1)
                if not inflater.eof:
                    raise ValueError(f"Incomplete faction resource {path} in {archive}")
            except zlib.error as error:
                raise ValueError(f"Invalid compressed resource {path} in {archive}") from error
        if len(data) != length:
            raise ValueError(f"Truncated faction resource {path} in {archive}")
        return data.decode("utf-8-sig")
    raise ValueError(f"Missing packed faction resource {path} in {folder}")


def faction_config_text(folder, path, loose):
    resource = (folder / path).resolve()
    resource.relative_to(folder.resolve())
    if loose:
        return resource.read_text(encoding="utf-8-sig")
    return packed_faction_text(folder, path)


def faction_entries(values):
    """Read each direct member of the manager's Factions array."""
    entries = field(block(values, values.index("{"))[0], "Factions", True)
    i = 0
    while i < len(entries):
        opening = entries.index("{", i)
        declaration = entries[i:opening]
        settings, i = block(entries, opening)
        yield declaration, settings


def native_closure(key, dependencies):
    result = set()
    pending = [key]
    while pending:
        addon = pending.pop()
        if addon not in result:
            result.add(addon)
            pending.extend(dependencies.get(addon, ()))
    return result


def shared_factions(indices, packages, project_ids, dependencies, inputs):
    """Index actual editor-manager registrations and the keys their configs inherit."""
    databases = [(folder, db, project_ids[folder], True) for folder, db in indices.items()]
    databases.extend((db.archive.parent, db, addon, False) for addon, (_, _, db) in packages.items())
    registry = {}
    slots = {}
    overlays = {}

    def read(folder, name, loose):
        if loose:
            inputs.add(folder / name)
        return faction_config_text(folder, name, loose)

    def config_keys(guid, owners, seen):
        if guid in seen:
            raise ValueError(f"Cyclic faction config inheritance at {guid}")
        keys = set()
        parents = set()
        providers = [(folder, db, owner, loose) for folder, db, owner, loose in databases if db.paths(guid)]
        # An authoring library can register a config in an optional Workshop
        # package without declaring that package as a project-wide dependency.
        preferred = [row for row in providers if row[2] in owners]
        for folder, db, owner, loose in preferred or providers:
            for name in db.paths(guid):
                values = tokens(read(folder, name, loose))
                opening = values.index("{")
                key = field(block(values, opening)[0], "FactionKey")
                if key:
                    keys.add(key)
                elif ":" in values[:opening]:
                    parent = QUALIFIED.fullmatch(unquote(values[values.index(":") + 1]))
                    if parent:
                        parents.add(parent[1].upper())
        if not keys:
            for parent in parents:
                keys.update(config_keys(parent, owners, seen | {guid}))
        return keys

    for folder, db, owner, loose in databases:
        for manager in db.paths(EDITOR_FACTIONS):
            owners = set(project_ids.values()) | STOCK
            owners.update(native_closure(owner, dependencies))
            values = tokens(read(folder, manager, loose))
            for declaration, settings in faction_entries(values):
                key = field(settings, "FactionKey")
                ref = None
                if ":" in declaration:
                    ref = QUALIFIED.fullmatch(unquote(declaration[declaration.index(":") + 1]))
                    if not ref:
                        raise ValueError(f"Invalid faction registration in {folder / manager}")
                keys = {key} if key else set()
                if ref and not keys:
                    keys = config_keys(ref[1].upper(), owners, set())
                refs = [unquote(v) for v in settings if v.startswith('"') and QUALIFIED.fullmatch(unquote(v))]
                if ref:
                    refs.append(ref[0])
                elif not key and len(declaration) >= 2 and refs:
                    overlays.setdefault(declaration[1], {}).setdefault(owner, set()).update(refs)
                for key in keys:
                    identity = declaration[1] if len(declaration) >= 2 else f"{manager}:{key}"
                    registry.setdefault(key, {}).setdefault(identity, {}).setdefault(owner, set()).update(refs)
                    if len(declaration) >= 2:
                        slots.setdefault(declaration[1], set()).add(key)
    return registry, slots, overlays


FACTION_ARRAYS = {"m_aFactionKeys", "m_aVisibleFactionKeys", "m_factionKeys", "m_aJipFactions",
                  "m_aWinningFactions", "m_aIgnoredFactions", "m_aFactions"}


def faction_usage(values):
    """Yield scalar and array consumers. Only quoted strings in a flat array are keys."""
    for i, name in enumerate(values[:-1]):
        if name in FACTION_FIELDS and values[i + 1].startswith('"'):
            yield unquote(values[i + 1]), name
        elif name in FACTION_ARRAYS:
            opening = i + 1 + (values[i + 1] == "+")
            if opening < len(values) and values[opening] == "{":
                members, _ = block(values, opening)
                if all(v.startswith('"') for v in members):
                    for value in members:
                        yield unquote(value), name


def faction_resources(text, origin):
    # A spawnable entity catalogue describes possible purchases/spawns. The
    # character's faction selection consumes its identity, flags, callsigns etc.
    # Placed and explicitly referenced equipment still takes the normal path.
    span = native_field_span(text, "m_aEntityCatalogs")
    if span:
        text = text[:span[0]] + "{}" + text[span[1]:]
    for token in tokens(text):
        if token.startswith('"'):
            value = unquote(token)
            ref = QUALIFIED.fullmatch(value)
            if ref:
                hint = ref[2].replace("\\", "/")
                if ":" in hint or any(part in ("", ".", "..") for part in hint.split("/")):
                    raise ValueError(f"Unsafe faction resource {hint} in {origin}")
                yield ref[1].upper(), hint
            elif value.lower().endswith(tuple(RESOURCE_EXTENSIONS)):
                raise ValueError(f"Unresolved faction resource {value} in {origin}")


def unit_slots(values):
    for i, name in enumerate(values):
        if name == "m_aUnitPrefabSlots":
            slots, _ = block(values, values.index("{", i))
            for token in slots:
                ref = QUALIFIED.fullmatch(unquote(token)) if token.startswith('"') else None
                if ref:
                    yield ref[1].upper()


class FactionSelection:
    def __init__(self, registry, header_path):
        self.factions, self.slots, self.overlays = registry
        self.header = header_path
        self.pending = {}
        self.bindings = {}
        self.local_keys = set()
        self.local_configs = set()
        self.unmatched = {}
        self.selected = set()

    def record(self, serialized, rel):
        for faction, prop in faction_usage(serialized):
            if not faction:
                continue
            if prop not in FACTION_ARRAYS and rel != self.header:
                self.pending.setdefault(faction, rel)
            if prop in AFFILIATION_FIELDS:
                self.bindings.setdefault(faction, rel)
            if faction not in self.factions:
                self.unmatched.setdefault(faction, set()).add(f"{rel} ({prop})")
        for i, token in enumerate(serialized):
            if token != "SCR_Faction":
                continue
            opening = serialized.index("{", i)
            body, _ = block(serialized, opening)
            declaration = serialized[i:opening]
            if ":" in declaration:
                ref = QUALIFIED.fullmatch(unquote(declaration[declaration.index(":") + 1]))
                if ref:
                    self.local_configs.add(ref[1].upper())
            local = field(body, "FactionKey")
            if local:
                self.local_keys.add(local)
                # An instance can rename an inherited manager entry by stable
                # object ID without repeating its config or its original key.
                if ":" not in serialized[i:opening] and i + 1 < opening:
                    for inherited in self.slots.get(serialized[i + 1], ()):
                        self.pending.setdefault(inherited, rel)

    def expand(self, active, require, queue):
        # Add assets of active overrides of the same manager entry. An
        # installed override alone must not activate a new optional addon.
        ambiguous = []
        changed = False
        for faction, rel in sorted(self.pending.items()):
            if faction not in self.factions:
                continue
            candidates = self.factions[faction]
            live = {slot: {owner: refs for owner, refs in owners.items() if owner in active}
                    for slot, owners in candidates.items()}
            live = {slot: owners for slot, owners in live.items() if owners}
            choices = live or candidates
            if len(choices) != 1 or (not live and len(next(iter(choices.values()))) != 1):
                ambiguous.append(f"Ambiguous registered faction {faction} from {rel}: {sorted(candidates)}")
                continue
            slot, owners = next(iter(choices.items()))
            registrations = list(owners.items())
            registrations.extend((addon, refs) for addon, refs in self.overlays.get(slot, {}).items() if addon in active)
            for addon, references in registrations:
                registration = (faction, slot, addon, frozenset(references))
                if registration in self.selected:
                    continue
                self.selected.add(registration)
                reason = f"{rel} selects faction {faction}"
                require(addon, reason)
                changed = True
                for reference in sorted(references):
                    ref = QUALIFIED.fullmatch(reference)
                    mode = "faction" if ref[2].lower().endswith(".conf") else "asset"
                    queue.append((ref[1].upper(), ref[2], reason, mode))
        if ambiguous and not changed:
            raise ValueError(ambiguous[0])
        return changed

    def check(self, faction_notes):
        if faction_notes is not None:
            for key, reasons in self.unmatched.items():
                if key not in self.local_keys:
                    faction_notes[key] = sorted(reasons)
        for faction, rel in sorted(self.bindings.items()):
            if faction not in self.local_keys and faction not in self.factions:
                raise ValueError(f"Unresolved faction affiliation {faction} from {rel}")
