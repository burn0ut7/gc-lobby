"""Shared saved-file verifier for Create Mission Data and the reviewed Git tree."""
import argparse
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

from build_mission_package import build, save_runtime_roots
from mission_briefings import briefing_review, render
from mission_launch import field, root


def game_addons():
    import winreg
    with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE,
                        r"SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\Steam App 1874880") as key:
        return Path(winreg.QueryValueEx(key, "InstallLocation")[0]) / "addons"


def scan(header, assets, stock, workshop):
    args = argparse.Namespace(mission=header, assets=assets, stock=stock, workshop=workshop,
                              require=[], id=None, name=None)
    roots = sorted(build(args, None))
    if not roots:
        raise ValueError("No runtime providers resolved")
    return roots


def affected_header(repo, changes):
    worlds, headers = set(), set()
    assets = []
    for name in changes:
        path = repo / name
        if name.lower().startswith("worlds/") and name.lower().endswith((".et", ".conf", ".topo")):
            assets.append(path)
        match = re.match(r"^(.+?)_Layers/|^(.+)\.ent(?:\.meta)?$", name, re.I)
        if match:
            world = (match[1] or match[2]) + ".ent"
            if (repo / world).is_file() or path.is_file():
                worlds.add(world.casefold())
        match = re.fullmatch(r"((?:Configs/)?Missions/.+\.conf)(?:\.catalog|\.meta)?", name, re.I)
        if match and (repo / match[1]).is_file():
            headers.add(repo / match[1])
    # An edit to a world-local prefab can change the required providers even
    # when the layer retaining its resource GUID is byte-for-byte identical.
    if not worlds and not headers:
        for asset in assets:
            for folder in asset.parents:
                if folder == repo or folder.parent == repo:
                    break
                nearby = list(folder.glob("*.ent"))
                if nearby:
                    worlds.update(p.relative_to(repo).as_posix().casefold() for p in nearby)
                    break
    if worlds:
        for folder in (repo / "Missions", repo / "Configs/Missions"):
            for header in folder.rglob("*.conf"):
                if header == repo / "Missions/0_LobbyHeader_Base.conf":
                    continue
                world = field(root(header)[1], "World").split("}")[-1]
                if world.casefold() in worlds:
                    headers.add(header)
        if len(worlds) != 1 or not headers:
            raise ValueError("Expected one mission header for the changed world. Run Create Mission Data.")
    if len(headers) > 1:
        raise ValueError("Submit one mission header at a time.")
    if not headers:
        return None
    header = headers.pop()
    if worlds and field(root(header)[1], "World").split("}")[-1].casefold() not in worlds:
        raise ValueError("The changed header and world disagree.")
    return header


def submission(repo, git, base, tree, assets, stock, workshop, briefings=None):
    # Build from the exact merge result, without changing the author's files or index.
    with tempfile.TemporaryDirectory(prefix="gc-runtime-") as directory:
        temp = Path(directory)
        env = dict(os.environ, GIT_INDEX_FILE=str(temp / "index"))

        def run(*args):
            return subprocess.check_output([git, "-c", "core.longpaths=true", *args],
                                           cwd=repo, env=env, stderr=subprocess.PIPE).decode().rstrip("\n")

        changes = run("diff", "--no-renames", "--name-only", "-z", base, tree).split("\0")
        run("read-tree", tree)
        if any(row and not row.startswith("100") for row in run("ls-files", "-s", "-z").split("\0")):
            raise ValueError("Expected regular files in the mission submission")
        candidate = temp / "mission"
        candidate.mkdir()
        run("checkout-index", "--all", "--prefix=" + candidate.as_posix() + "/")
        header = affected_header(candidate, changes)
        if briefings:
            review = briefing_review(candidate, header) if header else render(
                {}, "No single saved mission header identified. Check briefing coverage manually.")
            briefings.write_text(json.dumps(review, ensure_ascii=False), encoding="utf-8")
        if not header:
            return tree
        shutil.copyfile(repo / "resourceDatabase.rdb", candidate / "resourceDatabase.rdb")
        sidecar = Path(str(header) + ".catalog")
        original = {header: header.read_bytes()}
        if sidecar.is_file():
            original[sidecar] = sidecar.read_bytes()
        roots = scan(header, assets, stock, workshop)
        save_runtime_roots(header, original[header], roots)
        for path, before in original.items():
            if path.read_bytes() == before:
                continue
            name = path.relative_to(candidate).as_posix()
            blob = run("hash-object", "-w", "--path=" + name, "--", str(path))
            run("update-index", "--add", "--cacheinfo", "100644", blob, name)
        return run("write-tree")


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("-Lobby2", type=Path, required=True)
    for addon in ("Core", "Units", "Missions", "Workshop"):
        cli.add_argument("-GlobalConflicts" + addon, type=Path)
    cli.add_argument("--stock", type=Path)
    cli.add_argument("--workshop", type=Path, default=Path.home() / "Documents/My Games/ArmaReforger/addons")
    cli.add_argument("--receipt", type=Path, required=True)
    cli.add_argument("--briefings", type=Path, help="Write the reviewed mission's briefing Markdown and author preview")
    mode = cli.add_mutually_exclusive_group(required=True)
    mode.add_argument("--header", type=Path)
    mode.add_argument("--submission", nargs=4, metavar=("REPO", "GIT", "BASE", "TREE"))
    args = cli.parse_args()
    try:
        assets = [p.resolve(strict=True).parent for p in
                  (args.Lobby2, args.GlobalConflictsCore, args.GlobalConflictsUnits) if p]
        stock = args.stock or game_addons()
        if args.header:
            result = "\n".join(scan(args.header, assets, stock, args.workshop))
        else:
            repo, git, base, tree = args.submission
            result = submission(Path(repo), git, base, tree, assets, stock, args.workshop, args.briefings)
    except Exception as error:
        args.receipt.write_text("ERROR: " + str(error), encoding="utf-8")
        raise SystemExit(1)
    args.receipt.write_text(result, encoding="utf-8")


if __name__ == "__main__":
    main()
