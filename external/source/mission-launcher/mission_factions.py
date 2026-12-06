"""Resolve faction keys and character identity resources in saved Reforger data."""

import io
import struct
import zlib
from functools import cache
from dataclasses import dataclass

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


def faction_entries(entries):
    i = 0
    while i < len(entries):
        opening = entries.index("{", i)
        declaration = entries[i:opening]
        settings, i = block(entries, opening)
        yield declaration, settings


def add_entry(registry, slots, overlays, declaration, settings, owner, get_keys):
    slot = declaration[1]
    key = field(settings, "FactionKey")
    ref = None
    if ":" in declaration:
        ref = QUALIFIED.fullmatch(unquote(declaration[declaration.index(":") + 1]))
        if not ref:
            raise ValueError(f"Invalid registration for faction slot {slot}")
    keys = {key} if key else set()
    if ref and not keys:
        keys = get_keys(ref[1].upper())
    refs = {unquote(v) for v in settings if v.startswith('"') and QUALIFIED.fullmatch(unquote(v))}
    if ref:
        refs.add(ref[0])
    elif not key and refs:
        overlays.setdefault(slot, {}).setdefault(owner, set()).update(refs)
    for key in keys:
        registry.setdefault(key, {}).setdefault(slot, {}).setdefault(owner, set()).update(refs)
        slots.setdefault(slot, set()).add(key)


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

    def config_keys(guid, owners, seen, track=None):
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
                if loose and track:
                    track(folder / name)
                values = tokens(faction_config_text(folder, name, loose) if track else read(folder, name, loose))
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
                keys.update(config_keys(parent, owners, seen | {guid}, track))
        return keys

    for folder, db, owner, loose in databases:
        for manager in db.paths(EDITOR_FACTIONS):
            owners = set(project_ids.values()) | STOCK
            owners.update(native_closure(owner, dependencies))
            values = tokens(read(folder, manager, loose))
            entries = field(block(values, values.index("{"))[0], "Factions", True)
            for declaration, settings in faction_entries(entries):
                add_entry(registry, slots, overlays, declaration, settings, owner,
                          lambda guid: config_keys(guid, owners, set()))

    def local_config_keys(guid, owner, track):
        return config_keys(guid, set(project_ids.values()) | STOCK | native_closure(owner, dependencies), set(), track)

    return registry, slots, overlays, local_config_keys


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


ACTORS = {"SCR_ChimeraCharacter", "ChimeraCharacter", "SCR_AIGroup", "AIGroup"}


@dataclass(frozen=True)
class RosterEntry:
    kind: str
    parent: str
    faction: str
    slots: tuple | None
    append: bool
    origin: str
    variants: tuple
    default_variant: bool | None


def roster_entry(kind, parent, body, origin):
    faction = field(body, "m_faction") if kind.endswith("Group") else ""
    if not faction:
        faction = next((key for key, prop in faction_usage(body)
                        if prop in AFFILIATION_FIELDS and key), "")
    slots = None
    append = False
    if "m_aUnitPrefabSlots" in body:
        start = body.index("m_aUnitPrefabSlots")
        append = body[start + 1] == "+"
        slots = tuple(unit_slots(body[start:]))
    variants = []
    default = None
    for i, token in enumerate(body):
        if token == "m_bRandomizeDefaultVariant":
            default = body[i + 1] != "0"
        if token == "SCR_EditableEntityVariant":
            row, _ = block(body, body.index("{", i))
            ref = field(row, "m_sVariantPrefab")
            target = None
            if "m_sVariantPrefab" in row:
                match = QUALIFIED.fullmatch(ref)
                if ref and not match:
                    raise ValueError(f"Unresolved roster variant {ref} in {origin}")
                target = match[1].upper() if match else ""
            enabled = row[row.index("m_bEnabled") + 1] != "0" if "m_bEnabled" in row else None
            variants.append((body[i + 1], target, enabled))
    return RosterEntry(kind, parent, faction, slots, append, origin, tuple(variants), default)


class MissionRoster:
    """Apply placed-instance and prefab overrides before selecting character identities."""

    def __init__(self):
        self.prefabs = {}
        self.placements = set()
        self.spawn_prefabs = {}

    def inspect(self, values, path, resource_id):
        referenced = set()
        for i, kind in enumerate(values):
            if kind in {"GC_SpawnCrewStation", "GC_SpawnCrewGroup", "GC_PrefabSpawn", "GC_AIGroupSpawn",
                        "GC_StagingPlayableGroupSpawn", "GC_AreaSpawnEntry"}:
                body, _ = block(values, values.index("{", i))
                characters = field(body, "m_aCharacters", True)
                prefab = field(body, "m_sPrefab")
                refs = [unquote(v) for v in characters if v.startswith('"')]
                if prefab:
                    refs.append(prefab)
                for name in refs:
                    ref = QUALIFIED.fullmatch(name)
                    if ref:
                        key = ref[1].upper()
                        referenced.add(key)
                        self.spawn_prefabs[key] = path
            if kind == "m_sVariantPrefab" and values[i + 1].startswith('"'):
                ref = QUALIFIED.fullmatch(unquote(values[i + 1]))
                if ref:
                    referenced.add(ref[1].upper())
            if kind not in ACTORS:
                continue
            opening = values.index("{", i)
            declaration = values[i:opening]
            parent = ""
            if ":" in declaration:
                ref = QUALIFIED.fullmatch(unquote(declaration[declaration.index(":") + 1]))
                if not ref:
                    raise ValueError(f"Unresolved roster prefab in {path}")
                parent = ref[1].upper()
                referenced.add(parent)
            body, _ = block(values, opening)
            if i == 0 and path.lower().endswith(".et"):
                self.prefabs[resource_id] = roster_entry(kind, parent, body, path)
            elif i > 0 and values[i - 1] == "$grp":
                for _, instance in faction_entries(body):
                    self.placements.add(roster_entry(kind, parent, instance, path))
            else:
                self.placements.add(roster_entry(kind, parent, body, path))
        return referenced

    def select(self, selection):
        @cache
        def effective(entry, seen):
            faction, slots = entry.faction, entry.slots
            variants = {}
            default = entry.default_variant
            if entry.parent:
                if entry.parent in seen:
                    raise ValueError(f"Cyclic roster inheritance in {entry.origin}")
                parent = self.prefabs.get(entry.parent)
                if parent:
                    inherited, base_slots, base_variants, base_default = effective(parent, seen | {entry.parent})
                    variants.update(base_variants)
                    if default is None:
                        default = base_default
                    faction = faction or inherited
                    if slots is None or entry.append:
                        slots = base_slots + (slots or ())
            for variant, target, enabled in entry.variants:
                base_target, base_enabled = variants.get(variant, ("", True))
                variants[variant] = (base_target if target is None else target,
                                     base_enabled if enabled is None else enabled)
            return faction, slots or (), variants, default is not False

        def visit(entry, group_faction, seen, randomize=False):
            faction, slots, variants, default = effective(entry, frozenset())
            if entry.kind.endswith("Group"):
                for key in slots:
                    if key in seen:
                        raise ValueError(f"Cyclic roster slots in {entry.origin}")
                    member = self.prefabs.get(key)
                    if not member:
                        raise ValueError(f"Unresolved roster member {key} in {entry.origin}")
                    visit(member, faction, seen | {key}, randomize=True)
            else:
                if randomize:
                    targets = {target for target, enabled in variants.values() if target and enabled}
                    for key in sorted(targets):
                        member = self.prefabs.get(key)
                        if not member:
                            raise ValueError(f"Unresolved roster variant {key} in {entry.origin}")
                        visit(member, group_faction, seen)
                    if targets and not default:
                        return
                selection.character(faction or group_faction, entry.origin)

        for key in sorted(self.spawn_prefabs):
            entry = self.prefabs.get(key)
            if entry:  # Generic spawn actions can also create vehicles and props.
                visit(entry, "", {key})
        for entry in sorted(self.placements, key=lambda e: (e.origin, e.parent, e.faction, e.slots or ())):
            visit(entry, "", set())


class FactionSelection:
    def __init__(self, registry):
        self.factions, self.slots, self.overlays, self.lookup = registry
        self.local = {}
        self.local_slots = {}
        self.local_overlays = {}
        self.aliases = {}
        self.pending = {}
        self.bindings = {}
        self.unmatched = {}
        self.selected = set()

    def declarations(self, values, owner, track):
        """Remove manager entries from the unconditional resource walk."""
        filtered = []
        i = 0
        while i < len(values):
            if values[i] == "Factions":
                opening = i + 1 + (values[i + 1:i + 2] == ["+"])
                if values[opening:opening + 1] == ["{"] and opening + 1 < len(values) and values[opening + 1].endswith("Faction"):
                    entries, i = block(values, opening)
                    for declaration, settings in faction_entries(entries):
                        slot = declaration[1]
                        alias = field(settings, "FactionKey")
                        if alias and ":" not in declaration and slot in self.slots:
                            # Renaming or restating an inherited entry retains its
                            # supplying config and any local property overrides.
                            self.aliases[alias] = slot
                            refs = {unquote(v) for v in settings if v.startswith('"') and QUALIFIED.fullmatch(unquote(v))}
                            self.local_overlays.setdefault(slot, {}).setdefault(owner, set()).update(refs)
                        else:
                            add_entry(self.local, self.local_slots, self.local_overlays, declaration, settings,
                                      owner, lambda guid: self.lookup(guid, owner, track))
                    continue
            filtered.append(values[i])
            i += 1
        return filtered

    def record(self, serialized, rel):
        for faction, prop in faction_usage(serialized):
            if faction and faction not in self.factions:
                self.unmatched.setdefault(faction, set()).add(f"{rel} ({prop})")

    def character(self, faction, rel):
        if faction:
            self.pending.setdefault(faction, rel)
            self.bindings.setdefault(faction, rel)

    def expand(self, active, require, queue):
        # Add assets of active overrides of the same manager entry. An
        # installed override alone must not activate a new optional addon.
        ambiguous = []
        changed = False
        requests = dict(self.pending)
        for key, rel in self.pending.items():
            for inherited in self.slots.get(self.aliases.get(key), ()):
                requests.setdefault(inherited, rel)
        for faction, rel in sorted(requests.items()):
            candidates = self.local.get(faction) or self.factions.get(faction)
            if not candidates:
                continue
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
            registrations.extend(self.local_overlays.get(slot, {}).items())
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
                if key not in self.local and key not in self.aliases:
                    faction_notes[key] = sorted(reasons)
        for faction, rel in sorted(self.bindings.items()):
            if faction not in self.local and faction not in self.aliases and faction not in self.factions:
                raise ValueError(f"Unresolved faction affiliation {faction} from {rel}")
