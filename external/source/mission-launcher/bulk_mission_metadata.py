"""Refresh shared GC mission runtime requirements from saved files, without starting Reforger."""

import argparse
import hashlib
import json
import os
import tempfile
import time
from functools import cache
from pathlib import Path

from build_mission_package import STOCK, build, load_catalogue, read_project, save_runtime_roots
from mission_launch import field, root, unquote


def digest(data):
    return hashlib.sha256(data).hexdigest()


def signature(path, layers=False):
    if layers:
        return digest(json.dumps(sorted(p.relative_to(path).as_posix() for p in path.rglob("*.layer"))).encode())
    return digest(path.read_bytes()) if path.is_file() else "missing"


def environment(sources, stock, workshop, faction_inputs):
    # Changes in project identity, resource ownership, or class declarations
    # can change a previously ambiguous or missing provider for any mission.
    files = set(Path(__file__).with_name(name) for name in
                ("bulk_mission_metadata.py", "build_mission_package.py", "mission_factions.py", "mission_launch.py"))
    files.update(faction_inputs)
    archives = []
    folders = list(sources)
    for root in (stock, workshop):
        folders.extend(p for p in root.iterdir() if (p / "resourceDatabase.rdb").is_file())
    for folder in folders:
        files.update(folder.glob("*.gproj"))
        files.update(folder.glob("*.gproj_*_manifest.json"))
        files.add(folder / "resourceDatabase.rdb")
        files.add(folder / "ServerData.json")
        for archive in sorted(folder.glob("*.pak")):
            stat = archive.stat()
            archives.append((str(archive), stat.st_size, stat.st_mtime_ns))
    for source in sources:
        files.update(source.glob("[sS]cripts/**/*.c"))
    return digest(json.dumps([sorted(archives), [(str(p), signature(p)) for p in sorted(files)]]).encode())


def write_json(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as handle:
        temp = Path(handle.name)
    try:
        temp.write_text(json.dumps(data, indent=2), encoding="utf-8")
        temp.replace(path)
    finally:
        temp.unlink(missing_ok=True)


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


def run(repo, assets, stock, workshop, directory, selected=(), write=False, compact=False):
    start = time.monotonic()
    sources = [repo, *assets]
    identity = json.dumps(list(map(str, [*sources, stock, workshop])))
    directory = directory / digest(identity.encode())[:20]
    statefile = directory / "cache.json"
    reportfile = directory / "report.json"
    faction_inputs = set()
    catalogue = load_catalogue(sources, stock, workshop, faction_inputs=faction_inputs)
    revision = environment(sources, stock, workshop, faction_inputs)
    state = json.loads(statefile.read_text(encoding="utf-8")) if statefile.exists() else {}
    rows = state.get("missions", {}) if state.get("environment") == revision else {}
    header_dir = repo / "Missions"
    headers = sorted(p for folder in (header_dir, repo / "Configs/Missions")
                     for p in folder.rglob("*.conf") if p != header_dir / "0_LobbyHeader_Base.conf")
    named = {p.relative_to(repo).as_posix(): p for p in headers}
    if not named:
        raise ValueError(f"No GC mission headers found under {header_dir}")
    if set(selected) - named.keys():
        raise ValueError(f"Unknown mission paths: {sorted(set(selected) - named.keys())}")
    rows = {name: value for name, value in rows.items() if name in named}
    current = cache(signature)
    dependencies = None
    results = {}
    coverage = {}
    scanned = reused = changed = 0
    for name in sorted(set(selected) or named):
        header = named[name]
        row = rows.get(name)
        if (row and (not write or row.get("applied"))
                and (not compact or row.get("compact"))
                and all(current(Path(p), layers) == sha for p, layers, sha in row["inputs"])):
            reused += 1
        else:
            if dependencies is None:
                source_ids, packages, _, _ = catalogue
                dependencies = {key: row[1] for key, row in packages.items()}
                dependencies.update({key: read_project(path)[2] for path, key in source_ids.items()})
            scanned += 1
            tracked = {}

            def track(path, layers=False):
                tracked[path, layers] = current(path, layers)

            track(header)
            if compact:
                sidecar = Path(str(header) + ".catalog")
                track(sidecar)
            options = argparse.Namespace(mission=header, assets=assets, stock=stock, workshop=workshop,
                                         require=[], id=None, name=None)
            original = header.read_bytes() if write else None
            applied = False
            try:
                _, fields = root(header)
                authored = field(fields, "m_GC_Catalog", True)
                if field(authored, "m_sMissionType").upper() == "BROKEN":
                    roots = None
                    result = {"broken": True}
                else:
                    try:
                        notes = {}
                        references = build(options, None, catalogue=catalogue, track=track, faction_notes=notes)
                        result = {"roots": sorted(references), "dependencyEvidence": dependency_evidence(references, dependencies)}
                        if notes:
                            result["unmatchedFactionKeys"] = notes
                        roots = references
                    except (ValueError, FileNotFoundError) as error:
                        result = {"unresolved": str(error)}
                        roots = None
                if write:
                    if any(signature(p, layers) != sha for (p, layers), sha in tracked.items()):
                        raise OSError(f"Inputs changed while scanning {name}; retry after saving.")
                    if roots is not None or any(field(fields, name, True)
                                                for name in ("m_aRuntimeAddonIds", "m_aCapturedAddonIds")):
                        save_runtime_roots(header, original, roots, compact and roots is not None)
                    if compact:
                        tracked[sidecar, False] = signature(sidecar)
                    if header.read_bytes() != original:
                        changed += 1
                        tracked[header, False] = signature(header)
                    applied = True
            except (ValueError, FileNotFoundError) as error:
                result = {"unresolved": str(error)}
            row = {"result": result, "applied": applied, "compact": compact,
                   "inputs": [(str(p), layers, sha) for (p, layers), sha in tracked.items()]}
            rows[name] = row
        results[name] = row["result"]
        try:
            _, fields = root(header)
        except (OSError, ValueError) as error:
            fields = []
            results[name] = {"unresolved": str(error)}
        saved = sorted(unquote(value).upper() for value in field(fields, "m_aRuntimeAddonIds", True))
        if "unresolved" in results[name]:
            status = "unresolved"
        elif results[name].get("broken"):
            status = "broken"
        elif saved == row["result"]["roots"]:
            status = "current"
        else:
            status = "stale" if saved else "unreviewed"
        coverage[name] = {
            "status": status,
            "savedRuntimeRoots": saved,
            "editorCapture": bool(field(fields, "m_aCapturedAddonIds", True)),
        }
    report = {"scanned": scanned, "reused": reused, "changed": changed,
              "resolved": sum("roots" in row for row in results.values()),
              "unresolved": sum("unresolved" in row for row in results.values()),
              "current": sum(row["status"] == "current" for row in coverage.values()),
              "broken": sum(row["status"] == "broken" for row in coverage.values()),
              "editorCaptures": sum(row["editorCapture"] for row in coverage.values()),
              "coverage": coverage, "missions": results}
    write_json(statefile, {"environment": revision, "missions": rows})
    write_json(reportfile, report)
    print(f"{len(results)} missions, {scanned} scanned, {reused} reused, {report['resolved']} resolved, "
          f"{report['unresolved']} unresolved, {changed} headers written in {time.monotonic()-start:.1f}s\n"
          f"{report['current']} current runtime lists, {report['broken']} marked broken, "
          f"{report['editorCaptures']} editor captures\n{reportfile}")
    return report


def main():
    addons = Path(__file__).resolve().parents[4]
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--repo", type=Path, default=addons / "gc-reforger-missions")
    cli.add_argument("--assets", action="append", type=Path, help="Shared asset source (default: sibling GC Units and Core)")
    cli.add_argument("--stock", type=Path, default=Path("C:/Program Files (x86)/Steam/steamapps/common/Arma Reforger Server/addons"))
    cli.add_argument("--workshop", type=Path, default=Path.home() / "Documents/My Games/ArmaReforger/addons")
    cli.add_argument("--cache-dir", type=Path, default=Path(os.getenv("LOCALAPPDATA", tempfile.gettempdir())) / "GC/mission-metadata")
    cli.add_argument("--mission", action="append", default=[], help="Limit refresh to this repo-relative header (repeatable)")
    mode = cli.add_mutually_exclusive_group()
    mode.add_argument("--write", action="store_true", help="Refresh resolved headers and clear unverified lists")
    mode.add_argument("--check", action="store_true", help="Exit unsuccessfully if any runtime list is stale, unreviewed or unresolved")
    cli.add_argument("--compact", action="store_true", help="With --write, move the website summary out of resolved mission headers")
    cli.add_argument("--all-metadata", action="store_true",
                     help="Refresh the complete catalog's runtime requirements and slotting metadata in one batch")
    args = cli.parse_args()
    if args.all_metadata and (args.mission or not (args.write or args.check)):
        cli.error("--all-metadata requires --write or --check and covers every mission")
    if args.compact and not args.write:
        cli.error("--compact requires --write")
    repo = args.repo.resolve(strict=True)
    assets = [p.resolve(strict=True) for p in (args.assets or
              [repo.parent / "gc-reforger-units", repo.parent / "gc-reforger-core", Path(__file__).parents[3]])]
    try:
        report = run(repo, assets, args.stock.resolve(strict=True), args.workshop.resolve(strict=True),
                     args.cache_dir.resolve(), args.mission, args.write, args.compact)
        if args.all_metadata:
            from bulk_roster_metadata import Resources, run as refresh_rosters
            sources = [repo, *assets]
            lobby = Path(__file__).resolve().parents[3]
            if lobby not in sources:
                sources.append(lobby)
            roster_changes = refresh_rosters(repo, Resources(sources, args.stock, args.workshop),
                                             args.cache_dir / "roster-coverage.json", args.write)
            if args.check and roster_changes:
                cli.exit(1, "Mission rosters have changed. Run the bulk update with --write.\n")
    except (ValueError, OSError) as error:
        cli.exit(1, f"Refresh failed: {error}\n")
    if args.check and report["current"] + report["broken"] != len(report["missions"]):
        cli.exit(1, "Some mission runtime lists could not be confirmed current. See the report.\n")


if __name__ == "__main__":
    main()
