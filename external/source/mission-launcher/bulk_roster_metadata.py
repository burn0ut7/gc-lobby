"""Refresh every native mission roster from saved group placements and inherited game resources."""
import argparse
from collections import defaultdict
from functools import cache
import json
from pathlib import Path
import re
import tempfile

from build_mission_package import Index, read_project
from bulk_mission_metadata import write_json
from mission_factions import faction_archive_index, packed_faction_text
from mission_launch import QUALIFIED, unquote

AXES = ("Company", "Platoon", "Squad")
GROUP = r'(?P<packed>\$grp )?SCR_AIGroup(?: (?P<name>"[^"]+"|[\w.-]+))? : "(?P<parent>[^"]+)"'
SLOT = re.compile(r'(?ms)^(?P<indent> +)GC_MissionMetadataSlot "[^"]+" \{\n.*?^(?P=indent)\}')
RESOURCE = re.compile(r'"(\{[\da-fA-F]{16}\}[^"]+)"')


def reference(value):
    match = QUALIFIED.fullmatch(value)
    if not match:
        raise ValueError(f"Invalid resource {value}")
    name = match[2]
    if Path(name).anchor or ".." in Path(name).parts or ":" in name:
        raise ValueError(f"Invalid resource path {name}")
    return match[1].upper(), name


def objects(text, declaration):
    pattern = re.compile(r'^(?P<indent> *)' + declaration + r' *\{ *$', re.M)
    for match in pattern.finditer(text):
        end = re.compile('^' + match['indent'] + r'\} *$', re.M).search(text, match.end())
        if not end:
            raise ValueError(f"Unclosed {match[0].strip()}")
        yield match, text[match.end():end.start()]


def properties(text):
    """Direct scalar fields of an editor-serialized object, preserving explicit empty strings."""
    lines = [line for line in text.splitlines() if line.strip()]
    if not lines:
        return {}
    indent = min(len(line) - len(line.lstrip()) for line in lines)
    props = {}
    for line in lines:
        if line[indent:].startswith(' '):
            continue
        match = re.fullmatch(r'(\w+) ("(?:\\.|[^"\\])*"|-?\d+)', line[indent:])
        if match:
            value = match[2]
            props[match[1]] = unquote(value) if value.startswith('"') else value
    for match, body in objects(text, r'm_aUnitPrefabSlots (?P<append>\+ *)?'):
        if len(match['indent']) == indent:
            props['slots'] = tuple(reference(ref)[0] if ref else '' for ref in re.findall(r'"([^"]*)"', body))
            props['append'] = bool(match['append'])
    return props


def combine(base, overrides):
    result = base | overrides
    if overrides.get('append'):
        result['slots'] = base.get('slots', ()) + overrides['slots']
    return result


@cache
def packed_roster_paths(folder):
    paths = set()
    for pak in sorted(folder.glob('*.pak')):
        stat = pak.stat()
        entries, _, _ = faction_archive_index(pak, stat.st_size, stat.st_mtime_ns)
        paths.update(name for name in entries if name.endswith('.conf') or
                     ('groups/' in name or 'characters/' in name or 'faction' in name) and name.endswith('.et'))
    return paths


@cache
def packed_text(folder, name):
    return packed_faction_text(folder, name).replace('\r\n', '\n')


class Resources:
    def __init__(self, sources, stock, workshop):
        self.sources = sources
        self.local = [(folder, Index(folder / 'resourceDatabase.rdb')) for folder in sources]
        self.packed = defaultdict(list)
        packages = {}
        for folder in [*stock.iterdir(), *workshop.iterdir(), *sources]:
            if folder.is_dir() and list(folder.glob('*.gproj')) and (folder / 'resourceDatabase.rdb').exists():
                guid, name, deps = read_project(folder)
                packages[guid] = (folder, deps)
        release_names = {read_project(p)[1].casefold().removesuffix('dev') for p in sources}
        self.packages = packages
        self.release_names = release_names

    @cache
    def scope(self, roots):
        folders = []
        visited = set()

        def visit(guid):
            if guid in visited or guid not in self.packages:
                return
            visited.add(guid)
            folder, deps = self.packages[guid]
            for dep in sorted(deps):
                visit(dep)
            if folder not in self.sources and read_project(folder)[1].casefold() not in self.release_names:
                folders.append(folder)

        for guid in roots:
            visit(guid)
        for folder in self.sources:
            visit(read_project(folder)[0])
        return tuple(folders)

    def activate(self, folders):
        self.packed.clear()
        self.texts.cache_clear()
        self.prefab.cache_clear()
        self.resource_name.cache_clear()
        for folder in folders:
            for name in packed_roster_paths(folder):
                self.packed[name].append(folder)

    @cache
    def texts(self, name):
        result = [packed_text(p, name) for p in self.packed.get(name.casefold(), ())]
        for folder in reversed(self.sources):
            path = folder / name
            if path.is_file():
                result.append(path.read_text(encoding='utf-8-sig'))
        return result

    @cache
    def resource_name(self, ref):
        guid, path = reference(ref)
        if self.texts(path):
            return path
        for _, db in self.local:
            names = db.paths(guid)
            if len(names) == 1 and self.texts(names[0]):
                return names[0]
        return path

    @cache
    def prefab(self, ref):
        guid, _ = reference(ref)
        sources = self.texts(self.resource_name(ref))
        result = {}
        for text in sources:
            declaration, _, body = text.partition('{\n')
            parent = RESOURCE.search(declaration)
            if parent and reference(parent[1])[0] != guid:
                result = self.prefab(parent[1]) | result
            result = combine(result, properties(body.rsplit('}', 1)[0]))
            for _, info in objects(body, r'm_UIInfo SCR_Editable(?:Group|Entity)UIInfo "[^"]+"(?: : "[^"]+")?'):
                ui = properties(info)
                if 'Name' in ui:
                    result['uiName'] = ui['Name']
                if 'Description' in ui:
                    result['uiDescription'] = ui['Description']
        return result


def placements(layers, resources):
    rows = defaultdict(list)
    for layer, text in layers:
        for match, body in objects(text, GROUP):
            parent = resources.prefab(match['parent'])
            instances = [(match['name'], body)]
            if match['packed']:
                instances = [(entry['name'], data) for entry, data in objects(body, r'(?:(?P<name>"[^"]+"|[\w.-]+) )?')
                             if len(entry['indent']) == len(match['indent']) + 1]
            for ordinal, (name, data) in enumerate(instances):
                row = combine(parent, properties(data))
                if row.get('m_bPlayable') == '0':
                    continue
                row['position'] = (match.start(), ordinal)
                rows[(name.strip('"') if name else '', row.get('slots', ()))].append((layer, row))
    return rows


def match_layer_sequences(rows, groups):
    """Identify whole layers by their contiguous sequence in the native slot snapshot."""
    by_layer = defaultdict(list)
    for (name, slots), placements in rows.items():
        for layer, row in placements:
            by_layer[layer].append((row['position'], name, slots, row))
    identities = list(groups)
    sequences = [tuple(reference(s['m_sPrefab'])[0] if s.get('m_sPrefab') else ''
                       for _, s in groups[identity]) for identity in identities]
    matches = defaultdict(list)
    for layer, entries in by_layer.items():
        ordered = sorted(entries, key=lambda entry: entry[0])
        if not ordered:
            continue
        starts = []
        for start in range(len(groups) - len(ordered) + 1):
            for offset, (_, name, slots, row) in enumerate(ordered):
                faction, group = identities[start + offset]
                if (slots != sequences[start + offset] or row.get('m_faction', faction) != faction or
                    (name or 'Group ' + str(start + offset + 1)) != group):
                    break
            else:
                starts.append(start)
        if len(starts) == 1:
            for offset, (_, _, _, row) in enumerate(ordered):
                matches[identities[starts[0] + offset]].append((layer, row))
    return matches


def callsign_info(data):
    result = {}
    for axis in AXES:
        for _, body in objects(data, 'm_a' + axis + r'Names(?: \+)?'):
            values = {}
            for m, entry in objects(body, r'SCR_CallsignInfo "(?P<id>[^"]+)"'):
                values[m['id']] = properties(entry).get('m_sCallsign')
            result[axis] = values
    fmt = properties(data).get('m_sCallsignGroupFormat')
    if fmt is not None:
        result['format'] = fmt
    return result


def overlay(table, patch):
    result = table.copy()
    for axis, value in patch.items():
        if axis == 'format':
            result[axis] = value
        else:
            entries = result.get(axis, {}).copy()
            for key, label in value.items():
                if label is not None or key not in entries:
                    entries[key] = label
            result[axis] = entries
    return result


INFO = r'm_CallsignInfo SCR_FactionCallsignInfo "(?P<id>[^"]+)"(?: : "(?P<ref>[^"]+)")?'
SIDE = r'SCR_Faction "(?P<id>[^"]+)"(?: : "(?P<ref>[^"]+)")?'


@cache
def english(data):
    data = re.sub(r'"\\\n *"', '', data.replace('\r\n', '\n'))
    ids, sep, words = data.partition(' Texts {')
    if sep:
        strings = lambda text: [unquote(v) for v in re.findall(r'^  (".*")$', text, re.M)]
        return dict(zip(strings(ids), strings(words), strict=True))
    return {}


class Factions:
    def __init__(self, resources):
        self.resources = resources
        self.strings = {}
        names = {name for name in resources.packed if name.startswith('language/') and name.endswith('.en_us.conf')}
        for source in resources.sources:
            names.update(p.relative_to(source).as_posix().lower() for p in (source / 'Language').rglob('*.en_us.conf'))
        for name in sorted(names):
            for data in resources.texts(name):
                self.strings.update(english(data))
        self.folded = {key.casefold(): value for key, value in self.strings.items()}
        self.sides = {}
        self.tables = {}
        self.read_manager('Prefabs/MP/Managers/Factions/FactionManager_Editor.et', set())

    def translate(self, value):
        if not value.startswith('#'):
            return value
        token = re.match(r'#([\w.-]+)(.*)', value, re.S)
        if token:
            label = self.strings.get(token[1], self.folded.get(token[1].casefold()))
            if label is not None:
                return label + token[2]
        return value

    def role_label(self, value):
        label = self.translate(value)
        if label.startswith('#'):
            # Legacy prefabs occasionally name a role absent from the installed string tables.
            match = re.fullmatch(r'#[\w.-]+-Role_([\w]+)(.*)', label)
            if match:
                words = re.sub(r'(?<=[a-z])(?=[A-Z])', ' ', match[1].replace('_', ' '))
                return words + match[2]
        return label

    def patch_info(self, table, text):
        for m, body in objects(text, INFO):
            if m['ref']:
                table = {}
                for data in self.resources.texts(reference(m['ref'])[1]):
                    table = overlay(table, callsign_info(data.partition('{\n')[2].rsplit('}', 1)[0]))
            table = overlay(table, callsign_info(body))
        return table

    @cache
    def config(self, name):
        key, table = '', {}
        for text in self.resources.texts(name):
            declaration, _, body = text.partition('{\n')
            parent = RESOURCE.search(declaration)
            if parent and reference(parent[1])[1].casefold() != name.casefold():
                base_key, base = self.config(reference(parent[1])[1])
                key, table = key or base_key, overlay(base, table)
            key = properties(body.rsplit('}', 1)[0]).get('FactionKey', key)
            table = self.patch_info(table, body)
        return key, table

    def read_manager(self, name, visited):
        if name.casefold() in visited:
            return
        visited.add(name.casefold())
        for text in self.resources.texts(name):
            parent = RESOURCE.search(text.partition('{\n')[0])
            if parent:
                self.read_manager(reference(parent[1])[1], visited)
            self.apply_sides(text, self.sides, self.tables)

    def apply_sides(self, text, sides, tables):
        for m, body in objects(text, SIDE):
            key = sides.get(m['id'], '')
            table = tables.get(key, {})
            if m['ref']:
                key, table = self.config(self.resources.resource_name(m['ref']))
            key = properties(body).get('FactionKey', key)
            if key:
                sides[m['id']] = key
                tables[key] = self.patch_info(table, body)

    def label(self, table, indices):
        fmt = self.translate(table.get('format', ''))
        for n, (axis, index) in enumerate(zip(AXES, indices), 1):
            placeholder = '%' + str(n)
            if placeholder not in fmt:
                continue
            values = list(table.get(axis, {}).values())
            if not index.isdecimal() or axis not in table:
                return ''
            # SCR_FactionCallsignInfo uses the decimal index for overflow entries.
            part = self.translate((values[int(index)] or '') if int(index) < len(values) else index)
            if part.startswith('#'):
                return ''
            fmt = fmt.replace(placeholder, part)
        return fmt.strip()


def refresh(path, repo, resources, factions):
    raw = path.read_bytes()
    text = raw.decode('utf-8-sig').replace('\r\n', '\n')
    groups = defaultdict(list)
    for match in SLOT.finditer(text):
        slot = properties(match[0].partition('{\n')[2].rsplit('}', 1)[0])
        groups[slot.get('m_sFaction', ''), slot['m_sGroup']].append((match, slot))
    if text.count('GC_MissionMetadataSlot "') != sum(map(len, groups.values())):
        raise ValueError(f'Unsupported slot serialization in {path}')
    if not groups:
        return raw, raw, []
    world = reference(re.search(r'^ +m_sWorld "([^"]+)"', text, re.M)[1])[1]
    directory = (repo / world).with_suffix('')
    directory = directory.with_name(directory.name + '_Layers')
    if not directory.is_dir():
        raise ValueError(f'Missing saved layers for {world}')
    layers = [(p, p.read_text(encoding='utf-8-sig')) for p in sorted(directory.rglob('*.layer'))]
    rows = placements(layers, resources)
    by_sequence = match_layer_sequences(rows, groups)
    tables, sides = factions.tables.copy(), factions.sides.copy()
    for _, layer in layers:
        factions.apply_sides(layer, sides, tables)
    signatures = defaultdict(list)
    for identity, entries in groups.items():
        signature = tuple(reference(slot['m_sPrefab'])[0] if slot.get('m_sPrefab') else '' for _, slot in entries)
        signatures[signature].append(identity)
    edits, audit = [], []
    for signature, identities in signatures.items():
        for faction, group in identities:
            entries = groups[faction, group]
            candidates = rows.get((group, signature), [])
            candidates = [r for r in candidates if r[1].get('m_faction', faction) == faction]
            if not candidates and re.fullmatch(r'Group \d+', group):
                candidates = [r for r in rows.get(('', signature), ()) if r[1].get('m_faction', faction) == faction]
                peers = [g for f, g in identities if f == faction and re.fullmatch(r'Group \d+', g)]
                if len(candidates) != len(peers):
                    candidates = []
                elif len({p for p, _ in candidates}) == 1:
                    candidates = [candidates[sorted(peers, key=lambda g: int(g.split()[1])).index(group)]]
            if len(candidates) != 1 and len(by_sequence[faction, group]) == 1:
                candidates = by_sequence[faction, group]
            fields = {}
            if len(candidates) == 1:
                data = candidates[0][1]
                indices = [data.get('m_iGC_Callsign' + axis, '') for axis in AXES]
                fields = {'m_sCallsign' + axis + 'Index': value for axis, value in zip(AXES, indices)}
                fields['m_sGroupDescription'] = factions.translate(data.get('m_sGC_Description') or data.get('uiName', ''))
                fields['m_sCallsign'] = data.get('m_sGC_ManualCallsign') or factions.label(tables.get(faction, {}), indices)
            audit.append({'faction': faction, 'group': group, 'slots': len(entries), 'matched': len(candidates) == 1,
                          'indices': [fields.get('m_sCallsign' + axis + 'Index') for axis in AXES],
                          'callsign': fields.get('m_sCallsign')})
            for match, slot in entries:
                changes = fields.copy()
                prefab = resources.prefab(slot['m_sPrefab']) if slot.get('m_sPrefab') else {}
                for prop, source in [('m_sName', 'uiName'), ('m_sRoleDescription', 'uiDescription')]:
                    value = prefab.get(source) or slot.get(prop)
                    if value:
                        changes[prop] = factions.role_label(value) if prop == 'm_sName' else factions.translate(value)
                body = match[0]
                for key, value in changes.items():
                    if value == slot.get(key, ''):
                        continue
                    quoted = json.dumps(value, ensure_ascii=False)
                    indent = match['indent'] + ' '
                    line = indent + key + ' ' + quoted
                    if not value:
                        body = re.sub(r'^' + indent + key + r' .*\n', '', body, flags=re.M)
                    elif key in slot:
                        body = re.sub(r'^' + indent + key + ' .*$', lambda _: line, body, flags=re.M)
                    else:
                        body = body[:body.rindex('\n')] + '\n' + line + '\n' + match['indent'] + '}'
                if body != match[0]:
                    edits.append((match.start(), match.end(), body))
    for start, end, replacement in sorted(edits, reverse=True):
        text = text[:start] + replacement + text[end:]
    if b'\r\n' in raw:
        text = text.replace('\n', '\r\n')
    return raw, text.encode('utf-8-sig' if raw.startswith(b'\xef\xbb\xbf') else 'utf-8'), audit


def run(repo, resources, report, write):
    plan, coverage = {}, {}
    by_scope = defaultdict(list)
    roots = [repo / 'Missions', repo / 'Configs' / 'Missions']
    for header_path in sorted(p for root in roots for p in root.rglob('*.conf')):
        header = header_path.read_text(encoding='utf-8-sig')
        if not re.match(r'GC_(?:ScenarioFramework)?MissionHeader\b', header):
            continue
        if re.search(r'^ +m_bExternalCatalog 1$', header, re.M):
            path = Path(str(header_path) + '.catalog')
            if not path.is_file():
                raise ValueError(f'Missing companion catalog for {header_path}')
        elif 'm_GC_GeneratedMetadata ' in header:
            path = header_path
        else:
            continue
        required = re.search(r'm_aRuntimeAddonIds \{([^}]+)\}', header)
        ids = re.findall(r'"([0-9a-fA-F]{16})"', required[1]) if required else []
        by_scope[resources.scope(tuple(ids))].append(path)
    for folders, paths in by_scope.items():
        resources.activate(folders)
        Factions.config.cache_clear()
        factions = Factions(resources)
        for path in paths:
            before, after, groups = refresh(path, repo, resources, factions)
            coverage[path.relative_to(repo).as_posix()] = groups
            if before != after:
                plan[path] = before, after
    write_json(report, coverage)
    if not coverage:
        raise ValueError('No mission catalogs found')
    if any(not group['matched'] for groups in coverage.values() for group in groups):
        raise ValueError(f'Roster identities changed or are ambiguous. See {report}')
    if write:
        for path, (before, _) in plan.items():
            if path.read_bytes() != before:
                raise ValueError(f'Catalog changed during refresh: {path}')
        for path, (before, after) in plan.items():
            if path.read_bytes() != before:
                raise ValueError(f'Catalog changed during refresh: {path}')
            with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as handle:
                temp = Path(handle.name)
                handle.write(after)
            try:
                temp.replace(path)
            finally:
                temp.unlink(missing_ok=True)
    all_groups = [g for groups in coverage.values() for g in groups]
    print(f'{len(coverage)} catalogs; {len(all_groups)} groups; {sum(g["slots"] for g in all_groups)} slots; '
          f'{sum(g["matched"] for g in all_groups)} matched; {len(plan)} catalogs {"updated" if write else "differ"}')
    return len(plan)


if __name__ == '__main__':
    addons = Path(__file__).resolve().parents[4]
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--repo', type=Path, default=addons / 'gc-reforger-missions')
    cli.add_argument('--assets', type=Path, action='append')
    cli.add_argument('--stock', type=Path, default=Path('C:/Program Files (x86)/Steam/steamapps/common/Arma Reforger Server/addons'))
    cli.add_argument('--workshop', type=Path, default=Path.home() / 'Documents/My Games/ArmaReforger/addons')
    cli.add_argument('--report', type=Path, default=Path(tempfile.gettempdir()) / 'gc-bulk-roster-report.json')
    cli.add_argument('--write', action='store_true')
    args = cli.parse_args()
    sources = [args.repo, *(args.assets or [args.repo.parent / name for name in ('gc-reforger-units', 'gc-reforger-core', 'gc-lobby')])]
    changed = run(args.repo, Resources(sources, args.stock, args.workshop), args.report, args.write)
    raise SystemExit(1 if changed and not args.write else 0)
