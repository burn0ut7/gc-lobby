"""Draw labelled planning maps of a saved GC mission for its maker. Shows secrets: never give them to players.

    python -B mission_map.py <mission .ent file> --addons <folder> [<folder> ...] --out <folder>

Reads the saved layers, group and vehicle prefabs, and the installed terrain. Nothing is opened or changed.
Writes <mission>_1_overview.png, detail maps, <mission>_plan.png, <mission>_plan.md and plan.json.
plan.json keeps labels stable between runs and takes names, notes and views. Run again after editing it.
Needs Pillow and numpy.
"""
import argparse
import json
import math
import re
import sys
from collections import Counter, defaultdict
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

from terrain_data import Addons, Terrain, nice

# ---------------------------------------------------------------- saved files

TOKEN = re.compile(r'"((?:[^"\\]|\\.)*)"|([{}])|(\\?\r?\n)|([^\s{}"]+)')


class Node:
    """One line of an Enfusion text file, with its nested block."""
    __slots__ = ("head", "kids")

    def __init__(self, head):
        self.head, self.kids = head, None

    def get(self, key):
        """Block or line starting with key, directly inside this block."""
        return next((k for k in self.kids or () if k.head and k.head[0] == key), None)

    def value(self, key, default=""):
        node = self.get(key)
        return node.head[-1] if node and len(node.head) > 1 and node.kids is None else default

    def items(self, key):
        """Texts of an array block such as m_aStaticWaypoints."""
        node = self.get(key)
        return [t for k in node.kids or () if k.kids is None for t in k.head] if node else []

    def objects(self, key):
        node = self.get(key)
        return [k for k in node.kids or () if k.kids is not None] if node else []

    def walk(self):
        for kid in self.kids or ():
            yield kid
            yield from kid.walk()

    def kind(self):
        """Class of an object line: 'Class "{id}"' or 'field Class "{id}"'."""
        words = [w for w in self.head if not w.startswith("{") and w != "+"]
        return words[-1] if words else ""


def parse(text):
    root = Node([])
    root.kids = []
    stack, line = [root], []
    for quoted, brace, newline, word in TOKEN.findall(text):
        if brace == "{":
            node = Node(line)
            node.kids = []
            stack[-1].kids.append(node)
            stack.append(node)
            line = []
        elif brace or newline:
            if newline.startswith("\\"):
                continue
            if line:
                stack[-1].kids.append(Node(line))
                line = []
            if brace and len(stack) > 1:
                stack.pop()
        else:
            line = line + [word or quoted]
    if line:
        stack[-1].kids.append(Node(line))
    return root


class Entity:
    def __init__(self, name, cls, prefab, node, x, z, yaw, layer):
        self.name, self.cls, self.prefab, self.node, self.layer = name, cls, prefab, node, layer
        self.x, self.z, self.yaw = x, z, yaw
        self.key = name

    @property
    def at(self):
        return self.x, self.z


def number(text, default=0.0):
    try:
        return float(text)
    except (TypeError, ValueError):
        return default


def entities(root, layer, parent=(0.0, 0.0, 0.0)):
    """Placed entities with world X/Z, including children that are stored relative to their parent."""
    px, pz, turn = parent
    for node in root.kids:
        if node.kids is None:
            continue
        head = node.head
        many = bool(head) and head[0] == "$grp"
        words = head[1:] if many else head
        if not words:
            continue
        split = words.index(":") if ":" in words else len(words)
        prefab = words[split + 1] if split + 1 < len(words) else ""
        for item in node.kids if many else [node]:
            if item.kids is None:
                continue
            name = (item.head[0] if item.head else "") if many else (words[1] if split > 1 else "")
            at, angles = item.get("coords"), item.get("angles")
            x, z = (number(at.head[1]), number(at.head[3])) if at and len(at.head) > 3 else (0.0, 0.0)
            yaw = number(angles.head[2]) if angles and len(angles.head) > 2 else number(item.value("angleY", "0"))
            a = math.radians(turn)
            place = (px + x * math.cos(a) + z * math.sin(a), pz - x * math.sin(a) + z * math.cos(a), turn + yaw)
            yield Entity(name, words[0], prefab, item, *place, layer)
            for block in item.kids:
                if block.kids is not None and not block.head:
                    yield from entities(block, layer, place)


# ---------------------------------------------------------------- the mission

BLUE, RED, GREEN, PURPLE = "#1450aa", "#b21820", "#14703a", "#6e288c"
INK, MUTED, OBJECTIVE, EVENT = "#191919", "#5a6068", "#a85500", "#00707c"
SIDES = (("/BLUFOR/", BLUE), ("/OPFOR/", RED), ("/INDFOR/", GREEN), ("/CIV", PURPLE))
KINDS = {"S": "Player squads", "O": "Objectives", "G": "AI that holds a position", "P": "AI patrols and moves",
         "R": "Arrives during the mission", "V": "Vehicles", "W": "Emplaced weapons", "C": "Single AI soldiers",
         "T": "Trigger areas", "I": "Interactions", "M": "Map markers players can see"}


def pretty(text):
    text = re.sub(r"[_|]+", " ", text)
    text = re.sub(r"(?<=[a-z])(?=[A-Z])", " ", text)
    return re.sub(r"\s+", " ", text).strip()


def stem(reference):
    return re.sub(r"^\{\w+\}", "", reference).rsplit("/", 1)[-1].rsplit(".", 1)[0]


def clock(seconds):
    seconds = number(seconds)
    if seconds < 120:
        return f"{seconds:g} s"
    minutes = seconds / 60
    return f"{minutes:g} min" if minutes == int(minutes) else f"{int(minutes)} min {seconds % 60:g} s"


class Mark:
    """Something with a label on the map."""

    def __init__(self, letter, entity, text, side="", men=0):
        self.letter, self.entity, self.text, self.side, self.men = letter, entity, text, side, men
        self.key, self.at, self.count = entity.key, entity.at, 1
        self.route, self.cycle, self.radius, self.shape = [], False, 0.0, None
        self.star = False
        self.label = ""


class Mission:
    def __init__(self, world, addons, plan):
        self.addons, self.plan = addons, plan
        self.marks, self.unknown, self.warnings = [], [], []
        self.prefabs, self.missing = {}, set()
        folder = world.with_name(world.stem + "_Layers")
        layers = sorted(folder.rglob("*.layer"))
        if not layers:
            raise SystemExit(f"No saved layers in {folder}")
        self.entities = []
        for path in layers:
            text = path.read_text(encoding="utf-8-sig", errors="replace")
            self.entities += entities(parse(text), path.relative_to(folder).as_posix()[:-6])
        starts = Counter(e.name.split("_")[0] for e in self.entities if "_" in e.name)
        common, n = starts.most_common(1)[0] if starts else ("", 0)
        # A prefix shared by most names only repeats the mission's initials.
        self.prefix = common + "_" if n > 5 and n > .6 * sum(1 for e in self.entities if e.name) else ""
        names = Counter(e.name for e in self.entities if e.name)
        for e in self.entities:
            if not e.name or names[e.name] > 1:
                e.key = f"{e.name or e.cls}@{e.x:.0f},{e.z:.0f}"
        self.named = {}
        for e in self.entities:
            if e.name:
                self.named.setdefault(e.name, e)
        self.mode = [n for e in self.entities if "LobbyGameMode" in e.cls or "LobbyGameMode" in e.prefab
                     for n in [e.node, *self.chain(e.prefab)]]
        self.manager = [k for n in self.mode for k in n.walk() if k.kids is not None and k.head and k.head[0] == "GC_LobbyManager"]
        self.events, self.groups = [], {}
        for block in self.manager:
            for event in block.objects("m_aMissionEvents"):
                self._event(event, None)
        self.flags = {f.value("m_sName"): f for b in self.manager for f in b.objects("m_aMissionFlags")}
        self.collect()

    # -- prefabs
    def chain(self, prefab):
        """Entity blocks of a prefab and its parents, nearest first."""
        out, seen = [], set()
        while prefab and prefab.lower() not in seen and len(out) < 30:
            seen.add(prefab.lower())
            if prefab not in self.prefabs:
                text = self.addons.text(prefab)
                blocks = [k for k in parse(text).kids if k.kids is not None] if text else []
                self.prefabs[prefab] = blocks[0] if blocks else None
            node = self.prefabs[prefab]
            if node is None:
                if re.search(r"(?i)/(groups|characters|vehicles)/", prefab):
                    self.missing.add(re.sub(r"^\{\w+\}", "", prefab))
                break
            out.append(node)
            prefab = node.head[node.head.index(":") + 1] if ":" in node.head[:-1] else ""
        return out

    def field(self, nodes, *keys):
        """First non-empty value of a field anywhere in the blocks."""
        for node in nodes:
            for kid in node.walk():
                if kid.kids is None and len(kid.head) > 1 and kid.head[0] in keys and kid.head[-1]:
                    return kid.head[-1]
        return ""

    def flag(self, nodes, key):
        for node in nodes:
            found = node.value(key, None)
            if found is not None:
                return found == "1"
        return False

    def members(self, nodes):
        out = []
        for node in nodes:
            block = node.get("m_aUnitPrefabSlots")
            if block:
                out = [t for k in block.kids for t in k.head if "/" in t] + out
                if "+" not in block.head:
                    break
        return out

    def side(self, nodes, *prefabs):
        found = self.field(nodes, "m_faction", "faction affiliation")
        if found:
            return found
        for prefab in prefabs:
            found = self.field(self.chain(prefab), "m_faction", "faction affiliation")
            if found:
                return found
        text = " ".join(prefabs)
        return next((tag.strip("/") for tag, _ in SIDES if tag.lower() in text.lower()), "")

    def color(self, side, prefab=""):
        chosen = self.plan["sides"].get(side)
        if chosen:
            return tuple(chosen)
        if side not in self.groups:
            text = f"/{side}/ {prefab}".upper()
            found = next((c for tag, c in SIDES if tag in text), None)
            if found is None:
                return MUTED
            self.groups[side] = found
        return self.groups[side]

    # -- rules
    def _event(self, node, parent):
        if node.kind() == "GC_RandomEventGroup":
            for child in node.objects("m_aEvents"):
                self._event(child, node)
            return
        self.events.append((node.value("m_sName", "Unnamed event"), node, parent))

    def say(self, name):
        return pretty(name[len(self.prefix):] if self.prefix and name.lower().startswith(self.prefix.lower()) else name)

    def label_of(self, name):
        entity = self.named.get(name)
        mark = next((m for m in self.marks if entity is not None and m.key == entity.key), None)
        if mark and mark.label:
            return f"{mark.label} ({self.title(mark)})" if mark.letter in "OT" else mark.label
        return self.say(name) if name else "an unnamed place"

    def title(self, mark):
        base = re.sub(r"\s*\d+$", "", mark.text)
        series = base and mark.letter in "GPC" and sum(re.sub(r"\s*\d+$", "", m.text) == base for m in self.marks) > 3
        return self.plan["names"].get(mark.key, base if series else mark.text)

    def who(self, node):
        factions = node.items("m_aFactions")
        kind = {"1": "AI", "2": "players or AI"}.get(node.value("m_iWho", node.value("m_iCount", "0")), "players")
        return f"{'/'.join(factions)} {kind}" if factions else kind

    def amount(self, node, who):
        if node is None:
            return f"any {who}"
        kind = node.kind()
        if kind == "GC_LivingProportion":
            return f"{number(node.value('m_fRequiredProportion', '1')):.0%} of the living {who}"
        if kind == "GC_LocalFactionShare":
            share = number(node.value("m_fRequiredShare", "0.5"))
            return f"{who} making up {share:.0%} of everyone there" if share else f"any {who}"
        if kind == "GC_AreaCount":
            sign = {"1": "fewer than", "2": "exactly", "3": "not exactly"}.get(node.value("m_iComparison", "0"), "more than")
            n = node.value("m_iRequiredCount", "0")
            if (sign, n) == ("exactly", "0"):
                return f"no {who}"
            return f"any {who}" if (sign, n) == ("more than", "0") else f"{sign} {n} {who}"
        return f"enough {who}"

    def condition(self, node, depth=0):
        """One condition in plain words. Empty when it only says that the match is running."""
        kind, no = node.kind(), node.value("m_bRequireFalse") == "1"
        if kind == "GC_GameModeStateCondition":
            state = node.value("m_eGameModeState", "1")
            return "" if state == "1" else {"0": "in the lobby", "2": "after the match"}.get(state, "before the match")
        if kind == "GC_MissionFlagCondition":
            return f"{self.flag_text(node.value('m_sFlagName'), depth)}{' is not true' if no else ''}"
        if kind == "GC_MissionEventCondition":
            name = node.value("m_sEventName")
            source = next((e for e in self.events if e[0] == name), None)
            if no or source is None or depth > 2:
                return f"event '{self.say(name)}' has {'not ' if no else ''}happened"
            return self.when(source[1], depth + 1)
        if kind == "GC_AreaCondition":
            targets = node.get("m_Targets")
            names = targets.items("m_aNames") if targets else []
            who = ", ".join(map(self.label_of, names)) if names else self.who(targets) if targets else "players"
            amount = who if names and node.get("m_Requirement") is None else self.amount(node.get("m_Requirement"), who)
            text = f"{amount} {'outside' if node.value('m_bOutside') == '1' else 'in'} {self.label_of(node.value('m_sArea'))}"
            capture = node.get("m_Capture")
            seconds = number(capture.value("m_fSeconds", "0")) if capture else 0
            return text + (f" for {clock(seconds)}" if seconds else "")
        if kind == "GC_AreaControlCondition":
            sides = "/".join(node.items("m_aCaptureFactions")) or node.value("m_sFaction") or "one side"
            return f"{sides} controls {self.label_of(node.value('m_sArea'))} for {clock(node.value('m_fCaptureSeconds', '30'))}"
        if kind == "GC_TimerCondition":
            top = number(node.value("m_fRandomMaxSeconds", "0"))
            return f"{clock(node.value('m_fSeconds', '0'))}{f' to {clock(top)}' if top > number(node.value('m_fSeconds', '0')) else ''} have passed"
        if kind == "GC_CasualtiesCondition":
            return f"{'/'.join(node.items('m_aFactions')) or 'a side'} lost {number(node.value('m_fCasualtyRatio', '1')):.0%}"
        if kind == "GC_TotalDeathsCondition":
            return f"{'/'.join(node.items('m_aFactions')) or 'anyone'} lost {'more than ' + node.value('m_iRequiredDeaths') if number(node.value('m_iRequiredDeaths', '0')) else 'anyone'}"
        if kind == "GC_EntityDamageCondition":
            state = {"1": "is intact", "2": "is damaged"}.get(node.value("m_iCheck", "0"), "is destroyed")
            return f"{self.label_of(node.value('m_sEntityName'))} {state}"
        if kind == "GC_AIGroupCondition":
            return f"{self.label_of(node.value('m_sGroup'))} is in contact"
        if kind in ("GC_ConditionGroup", "GC_ConditionCount"):
            parts = [t for t in (self.condition(k, depth + 1) for k in node.objects("m_aConditions")) if t]
            if kind == "GC_ConditionCount":
                sign = {"1": "fewer than", "2": "exactly", "3": "not"}.get(node.value("m_iComparison", "0"), "more than")
                count = f"{sign} {node.value('m_iRequiredCount', '0')}"
                return f"({'at least 1' if count == 'more than 0' else count} of: {'; '.join(parts)})" if parts else ""
            mode = node.value("m_iMatch", "0")
            text = (" or " if mode in "12" else " and ").join(dict.fromkeys(parts))
            return f"not ({text})" if mode in "23" and text else f"({text})" if len(parts) > 1 else text
        script = node.get("m_Script")
        if script and script.kids is not None and script.kind() == "GC_PeakFactionPopulationCheck":
            below = "not " if script.value("m_bInvert") == "1" else ""
            return f"{script.value('m_sFaction')} has {below}lost {number(script.value('m_fRatio', '0.8')):.0%} of its largest number of players"
        return f"script {pretty(script.kind())}" if script and script.kids is not None else pretty(re.sub("^GC_|Condition$", "", kind))

    def flag_text(self, name, depth=0):
        own = self.flags.get(name)
        if own and own.objects("m_aConditions") and depth < 6:
            return self.when(own, depth + 1)
        carrier = next((e for e in self.entities for k in e.node.walk() if k.kids is not None and k.head
                        and k.head[0] == "GC_DestroyedEntityFlagComponent" and k.value("m_sFlag") == name), None)
        if carrier:
            return f"{self.label_of(carrier.name) if carrier.name else pretty(stem(carrier.prefab))} is destroyed"
        user = next((e for e in self.entities for k in e.node.walk() if k.kids is None and k.head[:1] == ["m_sCallFlag"]
                     and k.head[-1] == name), None)
        if user:
            return f"someone uses {self.label_of(user.name) if user.name else 'an object'}"
        setters = [e for e in self.events for a in e[1].objects("m_aActions")
                   if a.kind() == "GC_FlagAction" and a.value("m_sFlagName") == name and a.value("m_iOperation", "0") in "012"]
        if 0 < len(setters) < 4 and depth < 6:
            texts = list(dict.fromkeys(self.when(e[1], depth + 1) for e in setters))
            text = " or ".join(texts)
            # A flag stays set, so its cause may be long over.
            return f"(earlier: {text.replace('(earlier: ', '(')})"
        return f"'{self.say(name)}' is set"

    def when(self, event, depth=0):
        parts = [t for t in (self.condition(k, depth) for k in event.objects("m_aConditions")) if t]
        text = " and ".join(dict.fromkeys(parts)) or "the match starts"
        options = event.get("m_Advanced")
        if options:
            if number(options.value("m_fDelay", "0")):
                text += f", {clock(options.value('m_fDelay'))} later"
            if options.value("m_fRandomChance", "1") != "1":
                text += f" ({number(options.value('m_fRandomChance')):.0%} chance)"
        return text

    def disabled(self, event):
        options = event.get("m_Advanced")
        return bool(options) and options.value("m_bDisabled") == "1"

    # -- marks
    def route(self, names):
        """Waypoint positions in order. Cycles are opened up."""
        points, cycle, work, seen = [], False, list(names), set()
        defend = False
        while work:
            name = work.pop(0)
            e = self.named.get(name)
            if e is None:
                self.warnings.append(f"Waypoint {name} is not in the saved layers.")
            elif "Cycle" in e.cls:
                cycle = True
                if name not in seen:
                    seen.add(name)
                    work = [n for n in e.node.items("CycleWaypoints") if n not in seen] + work
            else:
                defend = defend or "Defend" in e.cls
                points.append(e.at)
        return points, cycle, defend

    def add(self, letter, entity, text, side="", men=0):
        if any(h in (entity.key, entity.name) for h in self.plan["hide"]):
            return None
        mark = Mark(letter, entity, text, side, men)
        self.marks.append(mark)
        return mark

    def group(self, letter, entity, nodes, prefab, waypoints):
        members = self.members(nodes)
        side = self.side(nodes, *members, prefab)
        self.color(side, " ".join([prefab, *members[:1]]))
        text = self.field([entity.node], "m_sGC_Description") if letter != "R" else ""
        kind = re.sub(r"(?i)^group[ _]", "", stem(prefab))
        mark = self.add(letter, entity, text or (self.say(entity.name) if entity.name and letter != "R" else pretty(kind)), side, len(members))
        if mark:
            mark.route, mark.cycle, defend = self.route(waypoints)
            away = [p for p in mark.route if math.dist(p, mark.at) > 30]
            if letter == "G" and away and not (defend and len(mark.route) == 1 and math.dist(mark.route[0], mark.at) < 100):
                mark.letter = "P"
            elif letter == "G" and not away:
                mark.route = []
        return mark

    def collect(self):
        areas = {}
        for e in self.entities:
            cls, path = e.cls, e.prefab.lower()
            nodes = [e.node, *self.chain(e.prefab)] if e.prefab else [e.node]
            if cls == "SCR_AIGroup" or cls.endswith("AIGroup"):
                playable = self.flag(nodes, "m_bPlayable")
                self.group("S" if playable else "G", e, nodes, e.prefab, e.node.items("m_aStaticWaypoints"))
            elif cls == "SCR_ChimeraCharacter":
                side = self.side(nodes, e.prefab)
                self.color(side, e.prefab)
                self.add("C", e, pretty(re.sub("(?i)^character_", "", stem(e.prefab))), side, 1)
            elif cls in ("Vehicle", "Tank") or (cls.endswith(("Tank", "Helicopter", "Vehicle")) and "/vehicles/" in path):
                side = self.side(nodes, e.prefab)
                self.color(side, e.prefab)
                mark = self.add("V", e, pretty(stem(e.prefab)), side)
                crew = next((k for k in e.node.walk() if k.kids is not None and k.head and k.head[0] == "GC_VehicleCrewComponent"), None)
                if mark and crew:
                    mark.text += ", crewed by AI"
                    mark.men = sum("/" in t for k in crew.walk() if k.kids is None and k.head[0].startswith("{") for t in k.head)
            elif cls == "Turret":
                self.add("W", e, pretty(stem(e.prefab)), self.side(nodes, e.prefab))
            elif cls in ("GC_RadiusAreaEntity", "GC_PolygonAreaEntity"):
                areas[e.name] = e
            elif cls in ("GC_AOLimitEntity", "GC_SetupZoneEntity"):
                self.add("AO" if "AO" in cls else "Z", e, "Play area limit" if "AO" in cls else "Setup zone",
                         "/".join(self.field_items(nodes, "m_aFactionKeys")))
            for part in e.node.walk():
                if part.kids is None or not part.head:
                    continue
                if part.head[0] == "GC_BriefingMarkerComponent":
                    text = re.sub("<[^>]+>|&#?\\w+;", " ", part.value("m_sDescription")).strip()
                    if text and not text.startswith("{"):
                        self.add("M", e, pretty(text)[:60])
                elif part.head[0] in ("GC_MissionInteractionComponent", "GC_TeleportInteractionComponent"):
                    self.add("I", e, pretty(part.value("m_sActionName")) or "Interaction", "/".join(part.items("m_aFactions")))
                    break
            if not self.prefabs.get(e.prefab) and re.match(r"[A-Z][A-Za-z]*_", cls) and not re.match(r"(GC|SCR|RHS|ACE|GMFX)_", cls):
                if e.name not in self.plan["hide"]:
                    self.unknown.append(f"{cls} {e.name}".strip())
        self.spawns(areas)
        self.objectives(areas)
        for m in self.marks:
            node = m.entity.node
            if m.entity.cls == "GC_RadiusAreaEntity":
                m.radius = number(node.value("m_fRadius", "10"), 10)
            elif node.get("Points"):
                a = math.radians(m.entity.yaw)
                at = [p.get("Position") for p in node.objects("Points")]
                local = [(number(p.head[1]), number(p.head[3])) if p else (0, 0) for p in at]
                m.shape = [(m.at[0] + x * math.cos(a) + z * math.sin(a), m.at[1] - x * math.sin(a) + z * math.cos(a)) for x, z in local]
        self.number()

    def field_items(self, nodes, key):
        return next((n.items(key) for n in nodes if n.get(key)), [])

    def spawns(self, areas):
        """Groups and vehicles that events create."""
        self.arrivals, merged, triggers = [], {}, set()
        for name, event, parent in self.events:
            if self.disabled(event):
                continue
            for action in event.objects("m_aActions"):
                if action.kind() == "GC_AssignWaypointsAction":
                    mark = next((m for m in self.marks if m.entity.name == action.value("m_sGroupName")), None)
                    if mark:
                        extra, cycle, _ = self.route(action.items("m_aWaypoints"))
                        self.arrivals.append((mark, event, parent, action, "gets new orders"))
                        mark.route, mark.cycle = mark.route or extra, mark.cycle or cycle
                        if mark.letter == "G" and mark.route:
                            mark.letter = "P"
                    triggers |= self.places(event)
                    continue
                spawn = action.get("m_Spawn")
                if action.kind() != "GC_SpawnAction" or spawn is None or spawn.kids is None:
                    continue
                prefab, place = spawn.value("m_sPrefab"), self.named.get(spawn.value("m_sLocation"))
                kind, nodes = spawn.kind(), self.chain(prefab)
                people = "/groups/" in prefab.lower() or any(n.get("m_aUnitPrefabSlots") for n in nodes)
                vehicle = kind == "GC_CrewedVehicleSpawn" or "/vehicles/" in prefab.lower()
                if place is None or not (people or vehicle):
                    if people or vehicle:
                        self.warnings.append(f"Event '{name}' spawns {pretty(stem(prefab))} at {spawn.value('m_sLocation') or 'no location'}, which is not in the saved layers.")
                    continue
                crews = spawn.objects("m_aCrewGroups")
                crew = [t for c in crews for k in c.walk() if k.kids is None for t in k.head if "/characters/" in t.lower()]
                orders = spawn.items("m_aWaypoints") or [w for c in crews for w in c.items("m_aWaypoints")]
                spot = Entity(place.name, place.cls, prefab, place.node, place.x, place.z, place.yaw, place.layer)
                spot.key = f"{prefab and stem(prefab)}@{place.key}"
                text = f"{self.when(event)}{self.orders(action)}{id(parent) if parent else ''}"
                same = merged.get((spot.key, text))
                if same:
                    same.count += 1
                    continue
                if any(m.key == spot.key for m in self.marks):
                    spot.key += f"#{len(merged)}"
                mark = self.group("R", spot, nodes, prefab, orders)
                if mark:
                    if vehicle:
                        mark.men = len(crew)
                        mark.side = self.side([], *crew[:1], prefab)
                        self.color(mark.side, " ".join([prefab, *crew[:1]]))
                    merged[spot.key, text] = mark
                    self.arrivals.append((mark, event, parent, action, "arrives"))
                    triggers |= self.places(event)
        for name in sorted(triggers):
            if name in areas:
                self.add("T", areas[name], self.say(name))

    def places(self, event, seen=None):
        """Names of areas and things that an event depends on, through its flags and other events."""
        seen = set() if seen is None else seen
        if id(event) in seen:
            return set()
        seen.add(id(event))
        out = set()
        conditions = event.get("m_aConditions")
        for k in conditions.walk() if conditions else ():
            if k.kids is not None:
                out.update(k.items("m_aNames"))
                continue
            if len(k.head) < 2:
                continue
            key, value = k.head[0], k.head[-1]
            if key in ("m_sArea", "m_sEntityName", "m_sGroup"):
                out.add(value)
            elif key == "m_sEventName":
                for e in self.events:
                    if e[0] == value:
                        out |= self.places(e[1], seen)
            elif key == "m_sFlagName":
                if value in self.flags:
                    out |= self.places(self.flags[value], seen)
                for e in self.events:
                    if any(a.kind() == "GC_FlagAction" and a.value("m_sFlagName") == value for a in e[1].objects("m_aActions")):
                        out |= self.places(e[1], seen)
                for e in self.entities:
                    if e.name and any(p.kids is None and p.head[0] in ("m_sFlag", "m_sCallFlag") and p.head[-1] == value for p in e.node.walk()):
                        out.add(e.name)
        return out

    def objectives(self, areas):
        """Everything that decides the result: end conditions and scored objectives."""
        self.endings = [(e, p, a) for _, e, p in self.events if not self.disabled(e) for a in e.objects("m_aActions")
                        if a.kind() in ("GC_EndMissionAction", "GC_EndMissionWithResultsAction")]
        if not any(a.value("m_bAnnounceOnly") != "1" for _, _, a in self.endings):
            told = set()
            for name, event, parent in self.events:
                for a in event.objects("m_aActions"):
                    text = f"{a.value('m_sTitle')} {a.value('m_sMessage')}".strip()
                    if a.kind() == "GC_MessageAction" and text not in told and not self.disabled(event) \
                            and re.search(r"(?i)\b(win|wins|won|victory|lose|loses|lost|defeat|draw|extract(ed|ion))\b", f"{pretty(name)} {text}"):
                        told.add(text)
                        self.endings.append((event, parent, a))
        names = set()
        for event, parent, _ in self.endings:
            names |= self.places(event)
        self.scored = []
        for part in self.mode:
            for side in part.walk():
                if side.kids is not None and side.kind() == "GC_ScoredSide":
                    self.scored.append(side)
                    for goal in side.objects("m_aObjectives"):
                        names.update(goal.items("m_aEntities"))
                        names.update(v for v in (goal.value("m_sArea"), goal.value("m_sGroup")) if v)
        for name in sorted(names):
            e = self.named.get(name)
            if e is None:
                continue
            mine = [m for m in self.marks if m.key == e.key]
            if not mine:
                self.add("O", e, self.say(name))
            for m in mine:
                m.star = True
                if m.letter in "TM":
                    m.letter = "O"

    def number(self):
        """Give labels. Known things keep theirs, removed ones are not reused."""
        labels = self.plan["labels"]
        used = set(labels.values())
        order = {k: i for i, k in enumerate(KINDS)}
        self.marks.sort(key=lambda m: (order.get(m.letter, 99), m.side, m.entity.layer))
        taken = set()
        for m in self.marks:
            if m.letter in ("AO", "Z"):
                continue
            key = f"{m.letter}:{m.key}"
            if key not in labels or key in taken:
                n = 1
                while f"{m.letter}{n}" in used:
                    n += 1
                labels[key] = f"{m.letter}{n}"
                used.add(labels[key])
            taken.add(key)
            m.label = labels[key]

    # -- text
    def orders(self, action):
        delay = number(action.value("m_fActionDelay", "0"))
        return f", {clock(delay)} later" if delay else ""

    def sheet(self):
        """The plan in words: list of (heading, [(label, colour, text)])."""
        out = []
        sides = defaultdict(Counter)
        for m in self.marks:
            if m.letter in "SGPCRV" and (m.men or m.letter == "V"):
                c = sides[m.side or "No side set"]
                c["players" if m.letter == "S" else "later" if m.letter == "R" else "placed"] += m.men * m.count
                c["squads"] += m.letter == "S"
                c["vehicles"] += m.letter == "V"
        rows = []
        for side, c in sorted(sides.items(), key=lambda s: -s[1]["players"]):
            bits = [f"{c['players']} player slots in {c['squads']} squads"] if c["players"] else []
            bits += [f"{c['placed']} AI placed"] if c["placed"] else []
            bits += [f"{c['later']} AI arriving later"] if c["later"] else []
            bits += [f"{c['vehicles']} vehicles"] if c["vehicles"] else []
            rows.append((side, self.color(side), ", ".join(bits)))
        out.append(("Sides", rows))
        rows = [("!", OBJECTIVE, t) for t in self.plan["extra"]]
        out.append(("From the mission maker", rows))
        rows = []
        for side in self.scored:
            key = side.value("m_sFaction")
            for goal in side.objects("m_aObjectives"):
                targets = goal.items("m_aEntities") + [v for v in (goal.value("m_sGroup"), goal.value("m_sArea")) if v]
                where = f" ({', '.join(map(self.label_of, targets))})" if targets else ""
                limit = f" within {goal.value('m_iMinutes')} min" if goal.value("m_iMinutes") else ""
                rows.append((key, self.color(key), f"{goal.value('m_sTitle')}{where}{limit}: {goal.value('m_iPoints', '0')} points"))
        objects = [m for m in self.marks if m.letter == "O" or (m.star and not self.scored)]
        rows += [(m.label, OBJECTIVE, self.describe(m)) for m in objects]
        out.append(("Objectives", rows))
        rows, said = [], {}
        for event, parent, action in self.endings:
            sides = "/".join(action.items("m_aWinningFactions"))
            if action.kind() == "GC_MessageAction":
                text = re.sub(r"\s+", " ", f"{action.value('m_sTitle')}: {action.value('m_sMessage')}").strip(": .")
                cause = self.when(event)
                # A code-like message and its readable follow-up share one cause. Keep the readable one.
                same = re.sub(r", [^,()]+ later$", "", cause) if parent is None else cause
                if same not in said or len(text) > len(said[same][0]):
                    said[same] = text, cause + self.orders(action)
                continue
            # Some layers store the shown name instead of the number.
            code = {"Mission complete": "0", "Faction victory": "1", "Faction defeat": "2", "Faction draw": "3",
                    "Mission failed": "4"}.get(action.value("m_iResult", "0"), action.value("m_iResult", "0"))
            result = {"0": "Mission complete", "1": f"{sides} wins", "2": f"{sides} loses", "3": "Draw", "4": "Mission failed"}.get(code, code) \
                if action.kind() == "GC_EndMissionAction" else action.value("m_sReason") or "Points decide"
            if action.value("m_bAnnounceOnly") == "1":
                result += " (announced, match goes on)"
            rows.append(("End", INK, f"{result.rstrip('.')}: when {self.when(event)}{self.orders(action)}."))
        rows += [("Says", INK, f'"{text[:140]}" when {cause}.') for text, cause in said.values()]
        out.append(("How it ends", rows))
        lines = defaultdict(list)
        for mark, event, parent, action, verb in self.arrivals:
            pick = f" (one of {len(parent.objects('m_aEvents'))}, picks {parent.value('m_iPickCount', '1')})" if parent and len(parent.objects('m_aEvents')) > 1 else ""
            start = self.when(parent) + " and " if parent and parent.objects("m_aConditions") else ""
            if start and self.when(event).startswith("the match starts"):
                start = start.replace("the match starts and ", "")
            lines[f"{verb} when {start}{self.when(event)}{self.orders(action)}{pick}."].append(mark)
        rows = []
        for text, marks in lines.items():
            what = "; ".join(dict.fromkeys(self.describe(m) for m in marks)) if "arrives" in text else ""
            rows.append((ranges([m.label for m in marks]), self.color(marks[0].side), f"{what + ' ' if what else ''}{text}"))
        out.append(("Reinforcements and new orders", rows))
        rows = []
        for m in self.marks:
            if m.letter in ("AO", "Z"):
                node = [m.entity.node, *self.chain(m.entity.prefab)]
                time = f", {clock(self.field(node, 'm_fDuration'))}" if m.letter == "Z" and self.field(node, "m_fDuration") else ""
                rows.append(("Zone", INK, f"{m.text} for {m.side or 'everyone'}{time}"))
        for block in self.manager:
            for r in block.objects("m_aAuthoredRespawns"):
                at = f" at {self.label_of(r.value('m_sAnchor'))}" if r.value("m_sAnchor") else ""
                rows.append(("Respawn", self.color(r.value("m_sFaction")), f"{r.value('m_sFaction')}: {r.value('m_iTickets', '0')} tickets, every {clock(number(r.value('m_iIntervalMs', '0')) / 1000)}{at}"))
        hour, minute = self.field(self.mode, "m_iStartingHours"), self.field(self.mode, "m_iStartingMinutes")
        if hour:
            sky = self.field(self.mode, "m_sWeatherPresetName")
            rows.append(("Start", INK, f"{int(number(hour)):02d}:{int(number(minute)):02d}{', ' + sky if sky else ''}"))
        limit = self.field(self.mode, "m_iTimeLimit")
        if limit:
            rows.append(("Limit", INK, f"{limit} min shown to players"))
        out.append(("Zones, respawns and time", rows))
        notes = [("!", RED, t) for t in dict.fromkeys(self.warnings)]
        if self.missing:
            some = sorted(map(stem, self.missing))
            notes.append(("!", RED, f"{len(some)} prefabs not found, so counts and sides may be wrong: {', '.join(some[:6])}{' and more' if len(some) > 6 else ''}. Add their addon folder or update it."))
        notes += [("?", RED, f"{t}: custom entity, not understood. Describe what it does under 'extra' in plan.json.") for t in dict.fromkeys(self.unknown)]
        out.append(("Check these", notes))
        return [(h, r) for h, r in out if r]

    def other_events(self):
        shown = {id(e) for e, _, _ in self.endings} | {id(e) for _, e, *_ in self.arrivals}
        return [f"{self.say(n)}: when {self.when(e)}, does {', '.join(pretty(re.sub('^GC_|Action$', '', a.kind())) for a in e.objects('m_aActions'))}"
                for n, e, _ in self.events if id(e) not in shown and not self.disabled(e)
                and any(a.kind() != "GC_MessageAction" for a in e.objects("m_aActions"))]

    def describe(self, m):
        text = self.title(m)
        if m.count > 1:
            text = f"{m.count} x {text}"
        if m.men and m.letter not in "C":
            text += f", {m.men} men" if m.men > 1 else ", 1 man"
        if m.radius:
            text += f", {m.radius:g} m"
        note = self.plan["notes"].get(m.label)
        return f"{text}. {note}" if note else text


def ranges(labels):
    """G1, G2, G3, G7 becomes G1-3, G7."""
    groups = defaultdict(list)
    for label in dict.fromkeys(labels):
        match = re.match(r"([A-Z]+)(\d+)$", label)
        groups[match[1] if match else label].append(int(match[2]) if match else 0)
    out = []
    for letter, numbers in groups.items():
        numbers.sort()
        start = last = numbers[0]
        for n in [*numbers[1:], None]:
            if n is not None and n == last + 1:
                last = n
                continue
            out.append(letter if not start else f"{letter}{start}" + (f"-{last}" if last > start else ""))
            start = last = n
    return ", ".join(out)


# ---------------------------------------------------------------- drawing

def font(size, bold=True):
    size = int(size)
    for name in (("arialbd.ttf", "DejaVuSans-Bold.ttf", "Arial Bold.ttf") if bold else ("arial.ttf", "DejaVuSans.ttf", "Arial.ttf")):
        try:
            return ImageFont.truetype(name, size)
        except OSError:
            pass
    return ImageFont.load_default(size)


def rgb(color):
    return tuple(int(color[i:i + 2], 16) for i in (1, 3, 5))


class Canvas:
    def __init__(self, terrain, bounds, long_side=2200):
        self.w, self.s, self.e, self.n = bounds
        self.k = long_side / max(self.e - self.w, self.n - self.s)
        self.W, self.H = round((self.e - self.w) * self.k), round((self.n - self.s) * self.k)
        self.boxes, self.grid = [], []
        self.im = self.ground(terrain)
        self.d = ImageDraw.Draw(self.im)
        if terrain and terrain.topo:
            self.geometry(terrain)
        step = nice((self.e - self.w) / 5)
        step = max(100, step)
        for axis, low, high in ((0, self.w, self.e), (1, self.s, self.n)):
            for v in np.arange(math.ceil(low / step) * step, high, step):
                x, y = self.p(v, v)
                self.d.line((x, 0, x, self.H) if axis == 0 else (0, y, self.W, y), fill=(130, 142, 160), width=1)
                self.grid.append(((x + 4, 4) if axis == 0 else (4, y + 3), f"{v / 100:03.0f}"))

    def p(self, x, z):
        return (x - self.w) * self.k, (self.n - z) * self.k

    def ground(self, t):
        if t is None:
            return Image.new("RGB", (self.W, self.H), (236, 232, 214))
        r0, r1 = (max(0, int((v - t.z0) / t.cell) - 2) for v in (self.s, self.n))
        c0, c1 = (max(0, int((v - t.x0) / t.cell) - 2) for v in (self.w, self.e))
        part = t.heights[r0:r1 + 6, c0:c1 + 6]
        top = t.z0 + (r0 + part.shape[0] - 1) * t.cell
        s = 1 / self.k / t.cell
        shift = lambda v: v + .5
        h = np.asarray(Image.fromarray(part[::-1].copy()).transform((self.W, self.H), Image.Transform.AFFINE, (
            s, 0, shift((self.w - t.x0) / t.cell - c0), 0, s, shift((top - self.n) / t.cell)), Image.Resampling.BILINEAR))
        gy, gx = np.gradient(h, 1 / self.k)
        color = np.empty((self.H, self.W, 3))
        color[:] = (236, 232, 214)
        if t.topo and len(t.trees):
            cell = max(8, 3 / self.k)
            n, _, _ = np.histogram2d(t.trees[:, 1], t.trees[:, 0], bins=[np.arange(self.s, self.n + cell, cell), np.arange(self.w, self.e + cell, cell)])
            n = np.clip(n[::-1] / (cell / 8) ** 2, 0, 1) * 255
            size = round(n.shape[1] * cell * self.k), round(n.shape[0] * cell * self.k)
            wood = Image.fromarray(n.astype("u1")).resize(size, Image.Resampling.BILINEAR)
            wood = wood.crop((0, size[1] - self.H, self.W, size[1])).filter(ImageFilter.GaussianBlur(cell * self.k * .7))
            wood = np.asarray(wood)[..., None] / 255 * .75
            color = color * (1 - wood) + np.array((170, 200, 146)) * wood
        color *= np.clip(1 - .32 * (gx + gy), .72, 1.12)[..., None]
        sea = h < 0
        color[sea] = (171, 209, 222)
        step = max(5, nice((h.max() - h.min()) / 12 or 5))
        level = np.floor(h / step)
        edge = np.zeros(h.shape, bool)
        edge[1:] |= level[1:] != level[:-1]
        edge[:, 1:] |= level[:, 1:] != level[:, :-1]
        edge &= ~sea
        color[edge] = color[edge] * .84 + np.array((140, 95, 55)) * .16
        return Image.fromarray(np.clip(color, 0, 255).astype("u1"))

    def inside(self, points, pad=0):
        return (points[:, 0].max() > self.w - pad and points[:, 0].min() < self.e + pad
                and points[:, 1].max() > self.s - pad and points[:, 1].min() < self.n + pad)

    def poly(self, points, **style):
        self.d.polygon([self.p(*q) for q in points], **style)

    def geometry(self, t):
        for mesh in t.water:
            flat = mesh.reshape(-1, 2)
            if len(flat) and self.inside(flat):
                for tri in mesh:
                    self.poly(tri, fill=(171, 209, 222))
        roads = []
        for quads in t.roads:
            if not self.inside(quads.reshape(-1, 2)):
                continue
            size = np.linalg.norm(quads - np.roll(quads, 1, 1), axis=2)
            width = float(np.median(np.minimum((size[:, 0] + size[:, 2]) / 2, (size[:, 1] + size[:, 3]) / 2)))
            roads.append((quads, width))
        for outline in (True, False):
            for quads, width in roads:
                tone = (95, 85, 75) if outline else (250, 214, 120) if width >= 6 else (250, 248, 240)
                line = max(1, round((3.2 if width >= 6 else 2.2) - width * self.k)) + (2 if outline else 0)
                for q in quads:
                    if self.inside(q):
                        self.poly(q, fill=tone, outline=tone, width=line)
        for shapes, tone in ((t.walls, (150, 142, 128)), (t.buildings, (112, 104, 100))):
            if tone[0] == 150 and self.k < .8:
                continue
            for b in shapes:
                if len(b) > 2 and self.inside(b):
                    self.poly(b, fill=tone, outline=(70, 64, 62))

    # marks
    def dashed(self, points, color, width, dash=0, close=False, arrows=False):
        q = [self.p(*a) for a in points]
        q += q[:1] if close else []
        for a, b in zip(q, q[1:]):
            n = math.dist(a, b)
            if n < 1:
                continue
            at = lambda o: (a[0] + (b[0] - a[0]) * o / n, a[1] + (b[1] - a[1]) * o / n)
            if dash:
                for k in np.arange(0, n, dash * 1.7):
                    self.d.line((*at(k), *at(min(n, k + dash))), fill=color, width=width)
            else:
                self.d.line((*a, *b), fill=color, width=width)
            if arrows and n > 45:
                t, m, r = math.atan2(b[1] - a[1], b[0] - a[0]), at(n * .55), width * 2.6
                self.d.polygon([(m[0] + r * math.cos(t + o), m[1] + r * math.sin(t + o)) for o in (0, 2.5, -2.5)], fill=color)

    def text(self, x, y, text, size, color=INK, anchor="mm"):
        self.d.text((x, y), text, fill=color, font=font(size), anchor=anchor, stroke_width=4, stroke_fill="white")

    def vehicle(self, m, color):
        a = math.radians(m.entity.yaw)
        x, y = self.p(*m.at)
        length, width = max(3.6 * self.k, 13), max(1.7 * self.k, 6)
        u, v = (math.sin(a), -math.cos(a)), (math.cos(a), math.sin(a))
        self.d.polygon([(x + u[0] * i * length + v[0] * j * width, y + u[1] * i * length + v[1] * j * width)
                        for i, j in ((1.3, 0), (.8, 1), (-1, 1), (-1, -1), (.8, -1))], fill=color, outline="white", width=2)

    def reserve(self, x, y, r):
        self.boxes.append((x - r, y - r, x + r, y + r))

    def tag(self, at, label, color, size, sub="", star=False):
        """Label with a leader line, placed where it covers the least."""
        X, Y = self.p(*at)
        f, small = font(size), font(size * .78)
        w, h = self.d.textlength(label, font=f) + size * .6, size * 1.25
        wide = self.d.textlength(sub, font=small) + 8 if sub else 0
        best = None
        for radius in (1.5, 2.3, 3.3, 4.6, 6.2, 8.5):
            for i in range(16):
                t = i * math.pi / 8 + .3
                x, y = X + math.cos(t) * size * radius * 1.25, Y + math.sin(t) * size * radius
                box = (x - w / 2 - 3, y - h / 2 - 3, x + w / 2 + wide + 3, y + h / 2 + 3)
                cost = radius * size * .6 + sum(max(0, min(box[2], b[2]) - max(box[0], b[0])) * max(0, min(box[3], b[3]) - max(box[1], b[1])) for b in self.boxes)
                cost += 1e6 * (box[0] < 0 or box[1] < 26 or box[2] > self.W or box[3] > self.H - 70)
                if best is None or cost < best[0]:
                    best = cost, x, y, box
            if best[0] < radius * size * .6 + 1:
                break
        _, x, y, box = best
        self.boxes.append(box)
        n = math.dist((X, Y), (x, y))
        edge = (X + (x - X) * 13 / n, Y + (y - Y) * 13 / n)
        self.d.line((*edge, x, y), fill=color, width=3)
        return lambda: self._tag(x, y, w, h, label, color, f, small, sub, star)

    def _tag(self, x, y, w, h, label, color, f, small, sub, star):
        self.d.rounded_rectangle((x - w / 2, y - h / 2, x + w / 2, y + h / 2), 8, fill=color, outline="#ffd21e" if star else "white", width=4 if star else 3)
        self.d.text((x, y), label, fill="white", font=f, anchor="mm")
        if sub:
            self.d.text((x + w / 2 + 6, y), sub, fill=color, font=small, anchor="lm", stroke_width=4, stroke_fill="white")

    def scale(self):
        for at, text in self.grid:
            self.d.text(at, text, fill=(60, 70, 100), font=font(20), stroke_width=3, stroke_fill=(236, 232, 214))
        length = nice((self.e - self.w) / 5)
        x, y, w = 40, self.H - 34, length * self.k
        self.d.rectangle((x - 14, y - 42, x + max(w, 290) + 14, y + 18), fill="white", outline=INK)
        self.d.rectangle((x, y, x + w, y + 8), fill=INK)
        self.d.text((x, y - 34), f"{length:g} m   north is up", fill=INK, font=font(24))


def wrap(draw, text, f, width):
    lines, line = [], ""
    for word in text.split():
        if line and draw.textlength(f"{line} {word}", font=f) > width:
            lines.append(line)
            line = word
        else:
            line = f"{line} {word}".strip()
    return lines + [line] if line else lines


def panel(sections, height, width, title, footer=""):
    """Text columns no taller than height. Returns an image."""
    probe = ImageDraw.Draw(Image.new("RGB", (8, 8)))
    body, bold, head = font(23, False), font(23), font(27)
    blocks = []
    for heading, rows in sections:
        first = True
        for label, color, text in rows:
            tab = 0
            if label:
                tab = max(66, probe.textlength(label, font=bold) + 26)
                own = tab > width * .42
            lines = wrap(probe, text, body, width - (12 if label and own else tab))
            tall = max(len(lines), 1) * 28 + 10 + (34 if label and own else 0)
            blocks.append((heading if first else None, label, color, lines, tab, tall + (46 if first else 0), bool(label) and own))
            first = False
    top, x, y, columns = 74, 0, 74, [[]]
    for b in blocks:
        if y + b[5] > height - 40 and columns[-1]:
            columns.append([])
            y = top
        columns[-1].append(b)
        y += b[5]
    im = Image.new("RGB", (len(columns) * (width + 36) + 16, height), "white")
    d = ImageDraw.Draw(im)
    d.text((26, 20), title, fill=INK, font=font(36))
    for i, column in enumerate(columns):
        x, y = 26 + i * (width + 36), top
        for heading, label, color, lines, tab, tall, own in column:
            if heading:
                d.text((x, y + 8), heading, fill=INK, font=head)
                y += 46
                tall -= 46
            if label:
                w = d.textlength(label, font=bold) + 16
                d.rounded_rectangle((x, y, x + w, y + 30), 7, fill=color)
                d.text((x + w / 2, y + 15), label, fill="white", font=bold, anchor="mm")
            for j, line in enumerate(lines):
                d.text((x + (12 if own else tab), y + 1 + j * 28 + (34 if own else 0)), line, fill=INK, font=body)
            y += tall
    if footer:
        d.text((26, height - 32), footer, fill=RED, font=font(20))
    return im


SECRET = "For the mission maker only, not for players."


def draw(mission, terrain, view, details, path):
    bounds = view["bounds"]
    c = Canvas(terrain, bounds)
    w, s, e, n = bounds
    inside = lambda q: w <= q[0] <= e and s <= q[1] <= n
    marks = [m for m in mission.marks if inside(m.at) or any(map(inside, m.route))]
    color = lambda m: OBJECTIVE if m.letter == "O" else EVENT if m.letter in "TI" else MUTED if m.letter == "M" else mission.color(m.side)
    covered = lambda m: any(d["bounds"][0] <= m.at[0] <= d["bounds"][2] and d["bounds"][1] <= m.at[1] <= d["bounds"][3] for d in details)
    for m in mission.marks:
        if m.letter in ("AO", "Z") and m.shape:
            c.dashed(m.shape, INK if m.letter == "AO" else mission.color(m.side.split("/")[0]), 5 if m.letter == "AO" else 4, 22, close=True)
    for m in marks:
        if m.letter in "OT" and (m.radius or m.shape):
            if m.shape:
                c.dashed(m.shape, color(m), 4, 0 if m.letter == "O" else 10, close=True)
            else:
                x, y = c.p(*m.at)
                r = m.radius * c.k
                c.d.ellipse((x - r, y - r, x + r, y + r), outline=color(m), width=4 if m.letter == "O" else 2)
    for line in mission.plan["lines"]:
        c.dashed(line["points"], tuple(line.get("color", BLUE)), 6, 16)
    for m in marks:
        if m.route:
            points = m.route if m.cycle else [m.at, *m.route]
            c.dashed(points, color(m), 4, 14 if m.letter == "R" else 0, close=m.cycle and len(points) > 2, arrows=True)
    numbered = view["detail"] or not details
    for m in marks:
        x, y = c.p(*m.at)
        if m.letter == "V" or (m.letter == "R" and "/vehicles/" in m.entity.prefab.lower()):
            c.vehicle(m, color(m))
            c.reserve(x, y, 12)
        elif m.letter == "M":
            c.d.polygon([(x, y - 9), (x + 9, y), (x, y + 9), (x - 9, y)], fill="white", outline=color(m), width=3)
        elif m.letter not in ("AO", "Z"):
            r = 5 if m.letter == "C" else 8
            c.d.ellipse((x - r, y - r, x + r, y + r), fill=color(m), outline="white", width=2)
            c.reserve(x, y, r + 2)
        if numbered and m.letter == "P" and len(m.route) > 1:
            for i, q in enumerate(m.route[:30]):
                X, Y = c.p(*q)
                c.d.ellipse((X - 12, Y - 12, X + 12, Y + 12), fill="white", outline=color(m), width=3)
                c.d.text((X, Y), str(i + 1), fill=color(m), font=font(15), anchor="mm")
                c.reserve(X, Y, 13)
    for x, z, name in mission.plan["places"]:
        if inside((x, z)):
            c.text(*c.p(x, z), name, 32)
    for i, d in enumerate(details):
        a, b = c.p(d["bounds"][0], d["bounds"][3]), c.p(d["bounds"][2], d["bounds"][1])
        c.d.rectangle((*a, *b), outline=INK, width=4)
        c.text(b[0] - 8, b[1] - 22, f"Map {i + 2}", 28, anchor="rm")
        c.reserve(b[0] - 60, b[1] - 22, 40)
    show = [m for m in marks if m.label and inside(m.at)]
    here = [m for m in show if view["detail"] or not covered(m) or m.letter in "SOP" or (m.letter == "R" and len(show) < 40)]
    size = 28 if len(here) < 35 else 23 if len(here) < 80 else 18
    stacks = defaultdict(list)
    for m in here:
        if m.letter in "CM" and len(here) > 60:
            continue
        spot = tuple(round(v * c.k / 14) for v in m.at)
        stacks[spot, color(m)].append(m)
    jobs = []
    for (_, tone), group in sorted(stacks.items(), key=lambda g: g[1][0].letter not in "SO"):
        first = group[0]
        sub = mission.title(first)[:26] if len(group) == 1 and len(here) < 26 and first.letter not in "CM" else ""
        jobs.append(c.tag(first.at, ranges([m.label for m in group]), tone, size, sub, any(m.star for m in group)))
    for job in jobs:  # after all leader lines
        job()
    c.scale()
    sections = []
    rest = Counter()
    for letter, heading in KINDS.items():
        rows = {}
        for m in show:
            if m.letter != letter:
                continue
            if m not in here:
                rest[KINDS[letter]] += 1
                continue
            rows.setdefault((color(m), mission.describe(m)), []).append(m.label)
        if rows:
            sections.append((heading, [(ranges(labels), tone, text) for (tone, text), labels in rows.items()]))
    for note in view.get("notes", []):
        sections.append(("Notes" if note == view["notes"][0] else "", [("", INK, note)]))
    if rest:
        sections.append(("On the detail maps", [("", INK, f"{n} more under {k}") for k, n in rest.items()]))
    if any(m.star for m in here):
        sections.append(("Signs", [("", INK, "Yellow outline: decides the result. Dashed black: play area. Dashed coloured outline: setup zone. Arrows: route.")]))
    if terrain is None or not terrain.topo:
        sections.append(("Terrain", [("", RED, "Terrain map data not found. Roads and buildings are missing, not absent.")]))
    side = panel(sections, c.H, 560, view["title"], SECRET)
    im = Image.new("RGB", (c.W + side.width, c.H), "white")
    im.paste(c.im, (0, 0))
    im.paste(side, (c.W, 0))
    im.save(path)


def frame(points, margin, least, limits, ratio=(.55, 1.6)):
    """Bounds around points, not too thin, inside the terrain."""
    xs, zs = zip(*points)
    w, s, e, n = min(xs), min(zs), max(xs), max(zs)
    pad = max(e - w, n - s) * margin
    wide, tall = max(e - w + 2 * pad, least), max(n - s + 2 * pad, least)
    wide, tall = max(wide, tall * ratio[0]), max(tall, wide / ratio[1])
    x, z = (w + e) / 2, (s + n) / 2
    box = [x - wide / 2, z - tall / 2, x + wide / 2, z + tall / 2]
    if limits:
        for i, j, low, high in ((0, 2, limits[0], limits[2]), (1, 3, limits[1], limits[3])):
            size = min(box[j] - box[i], high - low)
            box[i] = min(max(box[i], low), high - size)
            box[j] = box[i] + size
    return [round(v, 1) for v in box]


def views(mission, limits):
    """Whole mission, plus a closer map wherever many labels sit close together."""
    solid = [m for m in mission.marks if m.label]
    points = [q for m in solid for q in [m.at, *m.route]]
    if not points:
        raise SystemExit("Nothing to draw: the saved layers contain no groups, vehicles or objectives.")
    whole = {"title": "Whole mission", "bounds": frame(points, .07, 400, limits), "detail": False}
    span = max(whole["bounds"][2] - whole["bounds"][0], whole["bounds"][3] - whole["bounds"][1])
    if span < 700 or len(solid) < 8:
        whole["detail"] = True
        return whole, []
    reach = min(max(span * .05, 60), 220)
    left, clusters = [m for m in solid if m.letter != "M"], []
    while left:
        group, edge = [left.pop()], 0
        while edge < len(group):
            near = [m for m in left if math.dist(m.at, group[edge].at) < reach]
            left = [m for m in left if m not in near]
            group += near
            edge += 1
        clusters.append(group)
    clusters = sorted((g for g in clusters if len(g) >= 5), key=len, reverse=True)[:5]
    out = []
    for group in clusters:
        box = frame([m.at for m in group], .12, 160, limits)
        if max(box[2] - box[0], box[3] - box[1]) < span * .6:
            out.append({"title": f"Detail {len(out) + 1}", "bounds": box, "detail": True})
    return whole, out


DEFAULTS = {"title": "", "names": {}, "notes": {}, "extra": [], "sides": {}, "hide": [], "places": [], "lines": [], "views": [], "labels": {}}


def main():
    cli = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    cli.add_argument("world", type=Path, help="saved mission world (.ent)")
    cli.add_argument("--addons", type=Path, nargs="+", required=True, help="addon folders, or folders holding addons. Include the mission's own, the game's and the terrain's")
    cli.add_argument("--out", type=Path, required=True)
    args = cli.parse_args()
    if args.world.suffix.lower() != ".ent" or not args.world.is_file():
        cli.error("Give the mission's saved .ent file")
    args.out.mkdir(parents=True, exist_ok=True)
    plan_path = args.out / "plan.json"
    plan = json.loads(plan_path.read_text(encoding="utf-8-sig")) if plan_path.exists() else {}
    unknown = set(plan) - set(DEFAULTS)
    if unknown:
        cli.error(f"Unknown keys in plan.json: {', '.join(sorted(unknown))}")
    plan = {k: plan.get(k, type(v)(v)) for k, v in DEFAULTS.items()}
    addons = Addons(args.addons)
    own = args.world.resolve()
    home = next((p for p in own.parents if any(p.glob("*.gproj"))), None)
    if home is None or not any(home.samefile(a) for a in addons.addons):
        cli.error("--addons must include the addon that holds this mission")
    mission = Mission(own, addons, plan)
    terrain = None
    try:
        terrain = Terrain(addons, own.relative_to(home).as_posix())
    except ValueError as error:
        mission.warnings.append(f"Terrain: {error}")
    if terrain and not terrain.topo:
        mission.warnings.append(f"No usable map geometry. {terrain.problem or 'Roads and buildings are not drawn.'}")
    title = plan["title"] or pretty(args.world.stem)
    name = re.sub(r"\W+", "", args.world.stem)
    whole, details = views(mission, terrain.bounds() if terrain else None)
    if plan["views"]:
        details = [{"title": v["title"], "bounds": v["bounds"], "notes": v.get("notes", []), "detail": True} for v in plan["views"]]
    whole["title"] = title
    for old in args.out.glob(f"{name}_*.png"):
        if re.fullmatch(rf"{name}_(\d+_(overview|detail)|plan)\.png", old.name):
            old.unlink()
    files = [args.out / f"{name}_1_overview.png"]
    draw(mission, terrain, whole, details, files[0])
    for i, view in enumerate(details, 2):
        files.append(args.out / f"{name}_{i}_detail.png")
        draw(mission, terrain, view, [], files[-1])
    sheet = mission.sheet()
    files.append(args.out / f"{name}_plan.png")
    panel(sheet, 1700, 820, f"{title}: the plan", SECRET).save(files[-1])
    text = [f"# {title}: the plan", "", SECRET]
    for heading, rows in sheet:
        text += ["", f"## {heading}", ""] + [f"- **{label}** {line}" for label, _, line in rows]
    text += ["", "## Everything on the maps", ""] + [f"- **{m.label}** {mission.describe(m)} [{m.key}] at {m.at[0]:.0f}, {m.at[1]:.0f}{', ' + m.side if m.side else ''}" for m in mission.marks if m.label]
    others = mission.other_events()
    if others:
        text += ["", "## Other events", ""] + [f"- {line}" for line in others]
    files.append(args.out / f"{name}_plan.md")
    files[-1].write_text("\n".join(text) + "\n", encoding="utf-8")
    plan_path.write_text(json.dumps(plan, indent=1, ensure_ascii=False) + "\n", encoding="utf-8")
    counts = Counter(m.letter for m in mission.marks)
    print("Labels:", ", ".join(f"{n} {KINDS[k].lower()}" for k, n in counts.items() if k in KINDS))
    for line in dict.fromkeys(mission.warnings):
        print("Check:", line)
    if mission.missing:
        print(f"Check: {len(mission.missing)} prefabs not found:", ", ".join(sorted(mission.missing)[:10]))
    for line in dict.fromkeys(mission.unknown):
        print("Not understood, describe under 'extra':", line)
    print("Views:", json.dumps([{"title": v["title"], "bounds": v["bounds"]} for v in details]))
    for f in files:
        print("Wrote", f)


if __name__ == "__main__":
    sys.stdout.reconfigure(errors="replace")
    main()
