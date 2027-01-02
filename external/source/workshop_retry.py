"""Retry publishing one existing Workshop addon. Without --publish, only inspect."""
import argparse
import json
from pathlib import Path
import re
import subprocess
import tempfile
import time
import urllib.request
import http.client
import uuid

import workshop_release as lobby

WB = Path(r"C:\Program Files (x86)\Steam\steamapps\common\Arma Reforger Tools\Workbench\ArmaReforgerWorkbenchSteamDiag.exe")
PROFILE = Path.home() / "Documents/My Games/ArmaReforgerWorkbench"
LOBBY = "6A115D5DFF7ED870"


def report(message):
    print(time.strftime("%H:%M:%S"), message, flush=True)


def identity(project):
    text = project.read_text(encoding="utf-8-sig")
    match = re.search(r'(?im)^\s*GUID\s+"([0-9a-f]{16})"', text)
    if not match:
        raise ValueError(f"No Workshop GUID in {project}")
    return match[1].upper()


def latest(guid):
    request = urllib.request.Request(
        f"https://reforger.armaplatform.com/workshop/{guid}/changelog",
        headers={"User-Agent": "Mozilla/5.0 GCWorkshopRetry/1.0", "Cache-Control": "no-cache"})
    with urllib.request.urlopen(request, timeout=20) as response:
        html = response.read().decode()
    match = re.search(r'<script id="__NEXT_DATA__"[^>]*>(.*?)</script>', html, re.S)
    if not match:
        raise ValueError("Workshop changelog unavailable")
    page = json.loads(match[1])["props"]["pageProps"]
    if page["asset"]["id"] != guid:
        raise RuntimeError("Unexpected Workshop item")
    row = page["changelogs"]["rows"][0]
    if not (row["approved"] and row["published"] and row["processing"] == "SUCCESS"):
        raise ValueError("Workshop processing still pending")
    return row["version"], row["changelog"] or ""


def check_version(guid, expected, marker):
    while True:
        try:
            version, notes = latest(guid)
            break
        except (OSError, http.client.HTTPException, ValueError, KeyError, IndexError, TypeError) as exc:
            report(f"Waiting for a confirmed Workshop version ({exc})")
            time.sleep(60)
    if version == expected:
        return False
    if not marker or marker not in notes:
        raise RuntimeError(f"Workshop changed to {version}, possibly via the website. Check it before continuing.")
    report(f"Published and verified {guid} version {version}")
    return True


def outcome(line):
    if re.search(r"(?i)WorkshopApi/.*Error Code:(401|403)\b|not logged in|invalid credentials|permission denied|publishing canceled by user", line):
        return "stop"
    if "assetVersionUploadPending" in line:
        return "pending"
    if re.search(r"(?i)Uploading failed|Addon processing on Workshop side failed|publishing failed|failed to (upload|publish)", line):
        return "retry"
    if re.search(r"(?i)Project uploaded successfully|Uploading finished|Checking addon processing status|Uploading status: 100%", line):
        return "processing"
    if re.search(r"(?i)Uploading status:|Publishing project to Workshop", line):
        return "progress"


def monitor(child, logs, previous, timeout):
    deadline = time.monotonic() + timeout
    log = None
    offset = 0
    pending = b""
    seen = set()
    processing = False
    while True:
        status = child.poll()
        if log is None:
            fresh = set(logs.glob("*/console.log")) - previous
            if len(fresh) > 1:
                raise RuntimeError("Ambiguous Workbench logs")
            if fresh:
                log = fresh.pop()
                report(str(log))
        if log:
            with log.open("rb") as stream:
                stream.seek(offset)
                lines = (pending + stream.read()).split(b"\n")
                offset = stream.tell()
            pending = lines.pop()
            if status is not None:
                lines.append(pending)
            for raw in lines:
                line = raw.decode(errors="replace").strip()
                event = outcome(line)
                if event == "stop":
                    raise RuntimeError(line)
                if event in ("retry", "pending"):
                    report(line)
                    wait = re.search(r"Approximately (\d+) minute", line)
                    if event == "pending":
                        return int(wait[1]) * 60 if wait else timeout
                    return 0
                if event and event != "processing" and line.split(": ")[-1] not in seen:
                    seen.add(line.split(": ")[-1])
                    deadline = time.monotonic() + timeout
                    report(line)
                if event == "processing" and not processing:
                    processing = True
                    report("Upload transferred. Waiting for Workshop processing.")
                    deadline = time.monotonic() + timeout
        if status is not None:
            report(f"Workbench exited with code {status}")
            return max(0, deadline - time.monotonic()) if processing or status == 0 else 0
        if time.monotonic() >= deadline:
            report("No upload progress within timeout")
            return False
        time.sleep(2)


def addon_dirs(args):
    game = args.game_addons or args.workbench.parents[2] / "Arma Reforger" / "addons"
    if not (game / "data/ArmaReforger.gproj").is_file():
        raise ValueError(f"Base game missing in {game}. Set --game-addons to the game's addons folder.")
    return f"{game.resolve()},{args.addons}"


def packing_error(root, status):
    logs = list((root / "packing").glob("logs/*/console.log"))
    if not logs:
        return f"Packing failed (exit {status}). See {root / 'packing'}"
    log = max(logs, key=lambda path: path.stat().st_mtime)
    errors = [line for line in log.read_text(errors="replace").splitlines() if "(E)" in line]
    return "\n".join([f"Packing failed (exit {status}). See {log}", *errors[:6]])


def run_wb(args, project, packed, notes, root):
    # Use the linked Workbench profile only for publishing.
    listing = subprocess.check_output(["tasklist.exe", "/FO", "CSV", "/NH"])
    if b"armareforgerworkbench" in listing.lower():
        raise RuntimeError("Close other Workbench instances before publishing")
    command = [str(args.workbench), "-gproj", str(project), "-addonsDir", addon_dirs(args),
               "-wbModule=ResourceManager"]
    if args.warp:
        command.append("-enableWARP")
    if notes:
        command += ["-publishAddon", "-publishAddonDir", str(packed),
                    "-publishAddonChangeNoteFile", str(notes)]
    else:
        command += ["-profile", str(root / "packing"), "-forceSettings", str(root / "settings.ini"),
                    "-packAddon", "-packAddonDir", str(packed)]
    if not notes:
        (root / "packing").mkdir()
    previous = set(args.logs.glob("*/console.log"))
    child = subprocess.Popen(command, cwd=args.workbench.parent)
    try:
        if notes:
            return monitor(child, args.logs, previous, args.timeout * 60)
        status = child.wait(timeout=args.timeout * 60)
        if status or not (packed / "addon.gproj").is_file():
            raise RuntimeError(packing_error(root, status))
    finally:
        if child.poll() is None:
            try:
                child.wait(timeout=5)
            except subprocess.TimeoutExpired:
                child.terminate()
            child.wait(timeout=15)


def publish(args, guid):
    root = Path(tempfile.mkdtemp(prefix="WorkshopRetry-"))
    report(f"Working directory: {root}")
    project = args.project
    if guid == LOBBY:
        if project != lobby.ROOT / "addon.gproj":
            raise ValueError("Use the Lobby checkout's addon.gproj for clean staging")
        lobby.stage(root / "addon")
        project = root / "addon/addon.gproj"
    packed = root / "packed"
    run_wb(args, project, packed, None, root)
    if identity(packed / "addon.gproj") != guid:
        raise RuntimeError("Packed GUID mismatch")
    # ResourceManager -packAddon can succeed without a publishing manifest.
    for name in ("resourceDatabase.rdb", "data.pak"):
        if not (packed / name).stat().st_size:
            raise RuntimeError(f"Empty {name}")
    if guid == LOBBY:
        if list(packed.rglob("*.pak")) != [packed / "data.pak"]:
            raise RuntimeError("Unexpected split Lobby package")
        lobby.check(lobby.packed_entries(packed / "data.pak"))
    if args.pack_only:
        report(f"Package checked. No upload requested. See {packed}")
        return
    marker = "Local " + uuid.uuid4().hex[:12]
    notes = root / "changes.txt"
    notes.write_text(args.notes.strip() + "\n\n" + marker, encoding="utf-8")
    attempt = 0
    while True:
        if check_version(guid, args.from_version, marker):
            return
        attempt += 1
        report(f"Publishing {guid}, attempt {attempt}")
        wait_seconds = run_wb(args, project, packed, notes, root)
        # A clean exit can precede backend processing by many minutes.
        until = time.monotonic() + max(wait_seconds, args.delay)
        report(f"Checking Workshop for up to {max(wait_seconds, args.delay):.0f}s before retry")
        while time.monotonic() < until:
            time.sleep(min(30, max(0, until - time.monotonic())))
            if time.monotonic() < until and check_version(guid, args.from_version, marker):
                return


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--project", type=Path, default=lobby.ROOT / "addon.gproj")
    parser.add_argument("--workbench", type=Path, default=WB)
    parser.add_argument("--game-addons", type=Path, help="Arma Reforger installation addons folder")
    parser.add_argument("--addons", type=Path, default=PROFILE / "addons")
    parser.add_argument("--logs", type=Path, default=PROFILE / "logs")
    parser.add_argument("--timeout", type=int, default=30, help="Idle minutes")
    parser.add_argument("--delay", type=int, default=60, help="Retry delay in seconds")
    parser.add_argument("--from-version")
    parser.add_argument("--notes")
    parser.add_argument("--warp", action="store_true", help="Allow CPU rendering via DirectX WARP")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--pack-only", action="store_true", help="Build and check without uploading")
    mode.add_argument("--publish", action="store_true")
    args = parser.parse_args()
    args.project = args.project.resolve(strict=True)
    guid = identity(args.project)
    report(f"{args.project} ({guid})")
    if not args.publish and not args.pack_only:
        report(f"Current Workshop version {latest(guid)[0]}. No upload requested.")
        return
    if min(args.timeout, args.delay) <= 0 or (args.publish and (not args.from_version or not (args.notes or "").strip())):
        parser.error("Supply --from-version, --notes and positive timeout/delay")
    args.workbench = args.workbench.resolve(strict=True)
    args.addons = args.addons.resolve(strict=True)
    args.logs = args.logs.resolve(strict=True)
    report(f"Addon search paths: {addon_dirs(args)}")
    if args.publish:
        check_version(guid, args.from_version, "")
    publish(args, guid)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        raise SystemExit("Stopped. Check Workshop before restarting.")
    except (RuntimeError, ValueError, OSError, subprocess.SubprocessError) as error:
        raise SystemExit(str(error))
