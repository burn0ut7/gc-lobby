"""Stage GC Lobby from committed game files or check a Workbench PAC1 archive."""

import argparse
import io
from pathlib import Path, PurePosixPath
import re
import struct
import subprocess
import zipfile
import zlib

ROOT = Path(__file__).resolve().parents[2]
INPUTS = ("addon.gproj", "thumbnail.png", "Configs", "Language", "Prefabs",
          "scripts/Game", "scripts/GameCode", "Sounds", "UI", "worlds")
CONNECTION = "scripts/game/lobby/gc_missionserverconnection.c"
PAYLOAD = "scripts/game/lobby/gc_missionclientpayload.c"
WELCOME = "scripts/game/player/gc_firstvisitcontroller.c"
REVIEW = "scripts/game/ui/gc_missionreviewpanel.c"
ACCOUNT_CALL = b'platform.OpenBrowser("https://new.globalconflicts.net/account.html#connections");'
INVITE_HOST = b'protected static const string GC_DISCORD_HOST = "discord.globalconflicts.net";'
INVITE_CALL = b'platform.OpenBrowser("https://" + GC_DISCORD_HOST + "/");'
SECRET = re.compile(rb"""(?ix)
    bearer\s+[a-z0-9._~-]{16,}
    | (?:api[_-]?key|clientsecret|access_token)["']?\s*[:=]\s*["']?[^\s"']{8,}
    | -----BEGIN\s+(?:RSA\s+)?PRIVATE\s+KEY-----
""")


def check(entries):
    seen = set()
    for name, data in entries:
        key = name.replace("\\", "/").lower()
        path = PurePosixPath(key)
        if (key in seen or str(path) != key or path.is_absolute() or ".." in path.parts
                or ":" in key or "external" in path.parts or "workbenchgame" in path.parts
                or path.name in {"gclobby.json", "lobby2voting.json", ".env"}
                or path.suffix in {".pem", ".pfx", ".key", ".dll", ".exe", ".ps1", ".bat", ".py"}):
            raise ValueError(f"Forbidden release entry: {name}")
        seen.add(key)
        if SECRET.search(data):
            raise ValueError(f"Possible credential in {name}")
        if path.suffix in {".c", ".layout", ".conf", ".et"}:
            # Allow one exact, fixed destination at each of the two user-initiated links.
            web_data = data
            if key == WELCOME and INVITE_HOST in data and data.lower().count(b"gc_discord_host") == 3:
                web_data = data.replace(INVITE_CALL, b"", 1)
            elif key == REVIEW:
                web_data = data.replace(ACCOUNT_CALL, b"", 1)
            if re.search(rb"OpenBrowser|SCR_BrowserLinkComponent|allowLocalTest", web_data, re.I):
                raise ValueError(f"Forbidden web access in {name}")
            if key != CONNECTION and re.search(rb"GetRestApi|SetHeaders\s*\(", data, re.I):
                raise ValueError(f"Unexpected HTTP entry point in {name}")
        if key == CONNECTION:
            guard = b"!Replication.IsServer() || RplSession.Mode() != RplMode.Dedicated"
            if not (0 <= data.find(guard) < data.find(b"$profile:")
                    and b'url.StartsWith("https://")' in data):
                raise ValueError("Missing dedicated HTTPS guard")
    if not {CONNECTION, PAYLOAD} <= seen:
        raise ValueError("Missing Lobby connection or response filter")
    return len(seen)


def stage(destination):
    if destination.resolve().is_relative_to(ROOT):
        raise ValueError("Stage outside the addon")
    archive = subprocess.check_output(
        ["git", "archive", "--format=zip", "HEAD", "--", *INPUTS], cwd=ROOT)
    with zipfile.ZipFile(io.BytesIO(archive)) as files:
        count = check((f.filename, files.read(f)) for f in files.infolist() if not f.is_dir())
        destination.mkdir(parents=True, exist_ok=False)
        files.extractall(destination)
    return count


def packed_entries(path):
    # Workbench PAC1 v3. Refuse unknown formats and incomplete directory trees.
    data = path.read_bytes()
    if (data[:4] != b"FORM" or data[8:16] != b"PAC1HEAD" or data[20:22] != b"\x03\x00"
            or int.from_bytes(data[4:8], "big") != len(data) - 8):
        raise ValueError("Unsupported or incomplete PAC1 archive")
    offset = 12
    while data[offset:offset + 4] in (b"HEAD", b"DATA"):
        offset += 8 + struct.unpack_from(">I", data, offset + 4)[0]
    if (data[offset:offset + 4] != b"FILE"
            or offset + 8 + struct.unpack_from(">I", data, offset + 4)[0] != len(data)):
        raise ValueError("Missing or unsupported file index")
    index = io.BytesIO(data[offset + 8:])

    def walk(prefix):
        kind, length = struct.unpack("BB", index.read(2))
        name = index.read(length).decode("utf-8")
        if kind == 0:
            count, = struct.unpack("<I", index.read(4))
            for _ in range(count):
                yield from walk(prefix + name + "/" if name else prefix)
        elif kind == 1:
            start, size, original, compressed = struct.unpack("<III6xB5x", index.read(24))
            if start + size > offset or compressed not in (0, 1):
                raise ValueError("Unsupported packed entry")
            content = data[start:start + size]
            if compressed:
                content = zlib.decompress(content)
            if len(content) != original:
                raise ValueError("Incomplete packed entry")
            yield prefix + name, content
        else:
            raise ValueError("Unknown PAC1 directory entry")

    yield from walk("")
    if index.read(1):
        raise ValueError("Unexpected data after file index")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    command = parser.add_mutually_exclusive_group(required=True)
    command.add_argument("--stage", type=Path, help="New directory outside the repository")
    command.add_argument("--check", type=Path, help="Packed Lobby data.pak")
    args = parser.parse_args()
    try:
        total = stage(args.stage) if args.stage else check(packed_entries(args.check))
    except (ValueError, OSError, struct.error, zlib.error) as error:
        parser.error(str(error))
    print(f"Verified {total} Lobby release files")
