"""Render the saved GC Lobby briefing for a mission pull request, without Workbench."""
import argparse
from collections import Counter, defaultdict
from html import escape, unescape
from pathlib import Path
import re
import sys

from mission_launch import block, field, root, tokens, unquote


def objects(values, kind):
    end = 0
    for i, token in enumerate(values):
        if i < end or token != kind:
            continue
        opening = values.index("{", i + 1)
        body, end = block(values, opening)
        yield values[i + 1:opening], body


def scalar(values, name, default=""):
    if name not in values:
        return default
    i = values.index(name) + 1
    if not values[i].startswith('"'):
        return values[i]
    lines = [unquote(values[i])]
    while i + 1 < len(values) and values[i + 1] == "\\":
        lines.append(unquote(values[i + 2]))
        i += 2
    return "\n".join(lines)


def readers(values, reveal=False):
    kind = scalar(values, "m_eAudience", "0")
    if reveal:
        kind = "1" if scalar(values, "m_bVisibleWithoutFaction") in ("1", "true") else "0"
    if kind in ("2", "ASSIGNED"):
        return "All assigned players"
    if kind in ("3", "HIDDEN"):
        return "Initially hidden"
    keys = [unquote(v) for v in field(values, "m_aFactions" if reveal else "m_aFactionKeys", True) if v != '""']
    if kind in ("1", "LISTED_AND_UNASSIGNED"):
        keys.append("Unassigned")
    elif kind not in ("0", "DEFAULT"):
        return "Check audience " + kind
    return " + ".join(dict.fromkeys(keys)) or "Everyone"


def timing(values):
    state = scalar(values, "m_eShowAtGameModeState", "0")
    name = {"0": "PREGAME", "1787356801": "SLOTTING", "1787356802": "BRIEFING",
            "1": "GAME", "2": "POSTGAME"}.get(state, state)
    phase = {"PREGAME": "pregame", "SLOTTING": "role selection", "BRIEFING": "briefing",
             "GAME": "match", "POSTGAME": "after-action report"}.get(name)
    if phase is None:
        return "Check phase " + state
    if scalar(values, "m_bInvertGameModeState") in ("1", "true"):
        return "Before " + phase + " only" if name != "PREGAME" else "Never visible"
    return "" if name == "PREGAME" else "From " + phase


def resource(repo, ref, suffix):
    name = re.sub(r"^\{[0-9a-fA-F]{16}\}", "", ref).replace("\\", "/")
    path = (repo / name).resolve()
    if not path.is_relative_to(repo) or path.suffix.lower() != suffix or ":" in name or ".." in name.split("/"):
        raise ValueError("Invalid mission resource path")
    return path


def saved_pages(repo, header):
    world = resource(repo, field(root(header)[1], "World"), ".ent")
    layers = world.with_name(world.stem + "_Layers")
    modes, reveals = [], defaultdict(list)

    def inspect_reveals(values):
        for _, action in objects(values, "GC_RevealBriefingScript"):
            reveals[int(scalar(action, "m_iBriefingOrder", "0"))].append(readers(action, True))

    for path in [world, *sorted(layers.rglob("*.layer"))]:
        text = path.read_text(encoding="utf-8-sig")
        if "GC_LobbyGameMode" in text or "GC_RevealBriefingScript" in text:
            values = tokens(text)
            inspect_reveals(values)
            modes.extend(objects(values, "GC_LobbyGameMode"))
    if len(modes) != 1:
        raise ValueError(f"Expected one saved GC Lobby mode, found {len(modes)}")

    # A layer may replace the list on the settings prefab or append to it.
    def resolve(declaration, body, seen):
        managers = [v for _, v in objects(body, "GC_LobbyManager") if "m_aBriefings" in v]
        if len(managers) > 1:
            raise ValueError("Ambiguous briefing lists")
        pages = []
        if managers:
            manager = managers[0]
            entries = field(manager, "m_aBriefings", True)
            pages = [page for _, page in objects(entries, "GC_Briefing")]
            if entries and not pages:
                raise ValueError("Unrecognized briefing entries")
            if manager[manager.index("m_aBriefings") + 1] != "+":
                return pages
        if ":" not in declaration:
            return pages
        ref = unquote(declaration[declaration.index(":") + 1])
        if ref.upper().startswith("{A79C4E0A43DEB821}"):  # Lobby's base mode has no authored tabs.
            return pages
        parent = resource(repo, ref, ".et")
        if parent in seen or not parent.is_file():
            raise ValueError("Unresolved or cyclic settings prefab")
        values = tokens(parent.read_text(encoding="utf-8-sig"))
        inspect_reveals(values)
        inherited, = objects(values, "GC_LobbyGameMode")
        return resolve(*inherited, seen | {parent}) + pages

    pages = resolve(*modes[0], set())
    return pages, reveals


def safe(text):
    return escape(text, quote=False).replace("@", "&#64;").replace("\r", "").replace("\n", "<br>")


def prose(text):
    """Retain the player's words. Never pass mission-supplied HTML or links to GitHub."""
    links = []

    def tag(match):
        closing, name, attrs = match.groups()
        name = name.lower()
        if name in ("marker", "link", "action", "img") and not closing:
            target = re.search(r'\b(?:name|target|href|src)="([^"]*)"', attrs)
            value = target[1] if target else attrs.strip().rstrip("/").strip()
            links.append(name.capitalize() + " " + unescape(value))
        if name == "img":
            return "[Image]"
        if name in ("br", "p"):
            return "\n" if name == "br" or not closing else "\n\n"
        if name in ("h1", "h2", "h3"):
            return "</strong>\n" if closing else "\n<strong>"
        if name in ("b", "i"):
            return "<" + closing + ("strong" if name == "b" else "em") + ">"
        return ""

    markup = re.compile(r'<(/?)(h[123]|p|br|b|i|u|s|size|color|marker|link|action|img)\b([^<>]*)>', re.I)
    parts, start = [], 0
    for match in markup.finditer(text):
        parts.append(escape(unescape(text[start:match.start()]), quote=False))
        parts.append(tag(match))
        start = match.end()
    parts.append(escape(unescape(text[start:]), quote=False))
    text = re.sub(r"\n{3,}", "\n\n", "".join(parts)).strip()
    emphasis = re.compile(r"<(/?)(strong|em)>")
    plain = unescape(emphasis.sub("", text)).strip()
    # A mismatched rich-text tag must not style the next tab or the testing checklist.
    stack = []
    for closing, name in emphasis.findall(text):
        if not closing:
            stack.append(name)
        elif not stack or stack.pop() != name:
            stack.append("invalid")
            break
    if stack:
        text = emphasis.sub("", text)
    if not plain:
        text = plain = "(Empty tab)"
    return text.replace("@", "&#64;").replace("\n", "<br>"), plain, list(dict.fromkeys(links)), bool(stack)


def briefing_review(repo, header):
    groups = defaultdict(list)
    try:
        pages, reveals = saved_pages(repo.resolve(), header)
        counts = Counter(int(scalar(p, "m_iOrder", "0")) for p in pages)
        for page in sorted(pages, key=lambda p: int(scalar(p, "m_iOrder", "0"))):
            order = int(scalar(page, "m_iOrder", "0"))
            title = scalar(page, "m_sTitle", "BRIEFING").strip() or "(Untitled)"
            audience = readers(page)
            if audience == "Initially hidden" and reveals[order]:
                audience += " · On reveal → " + " or ".join(dict.fromkeys(reveals[order]))
            body, plain, links, malformed = prose(scalar(page, "m_sContent"))
            labels = [f"{order:02} {title}", timing(page), "Duplicate order" if counts[order] > 1 else "",
                      "Check formatting" if malformed else "", "Empty tab" if not scalar(page, "m_sContent").strip() else ""]
            groups[audience].append((" · ".join(filter(None, labels)), body, plain, links))
        note = (f"{len(pages)} saved {'tab' if len(pages) == 1 else 'tabs'} by audience. "
                "Scripts can change visibility or text during play." if pages else "No saved briefing tabs on the mission mode.")
    except (OSError, ValueError, IndexError, RecursionError):
        groups.clear()
        note = "Could not resolve the saved GC Lobby briefing. Check the mode, layers and settings prefab manually."

    return render(groups, note)


def render(groups, note):
    lines = ["<!-- gc-briefings:start -->", "## Briefing tabs", "", safe(note)]
    preview = [note]
    for audience, tabs in groups.items():
        index = " · ".join(safe(tab[0]) for tab in tabs)
        lines += ["", "<details>", f"<summary><strong>{safe(audience)}</strong> · {index}</summary>", ""]
        for title, body, plain, links in tabs:
            lines += ["<h4>" + safe(title) + "</h4>", "<p>" + body + "</p>"]
            preview += ["", audience + " | " + title, plain]
            if links:
                info = "References · " + " · ".join(links)
                lines.append("<p><em>" + safe(info) + "</em></p>")
                preview.append(info)
        lines += ["", "</details>"]
    lines += ["<!-- gc-briefings:end -->"]
    return {"markdown": "\n".join(lines), "preview": "\n".join(preview)}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("header", type=Path)
    header = parser.parse_args().header.resolve(strict=True)
    repo = next(p for p in header.parents if (p / "addon.gproj").is_file())
    sys.stdout.buffer.write(briefing_review(repo, header)["markdown"].encode("utf-8"))
