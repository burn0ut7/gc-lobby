"""Regression cases for implicit faction edges in the runtime scanner."""

import struct
import tempfile
import unittest
from argparse import Namespace
from pathlib import Path

from build_mission_package import build
from bulk_mission_metadata import run
from mission_factions import EDITOR_FACTIONS, FactionSelection
from mission_launch import tokens
from test_build_mission_package import addon


def flat_archive(path, files):
    """A native PAC1 with actual text payloads and a root directory."""
    data = bytearray()
    tree = bytearray(bytes(2) + struct.pack("<I", len(files)))
    for name, text in files.items():
        name, payload = name.encode(), text.encode()
        tree.extend(bytes((1, len(name))) + name)
        tree.extend(struct.pack("<IIIIHBBI", 20 + len(data), len(payload), len(payload), 0, 0, 0, 0, 0))
        data.extend(payload)
    body = b"PAC1DATA" + struct.pack(">I", len(data)) + data + b"FILE" + struct.pack(">I", len(tree)) + tree
    path.write_bytes(b"FORM" + struct.pack(">I", len(body)) + body)


class MissionFactionTests(unittest.TestCase):
    def test_packed_roster_and_inherited_identity(self):
        with tempfile.TemporaryDirectory() as tmp:
            base = Path(tmp)
            repo, stock, mods = (base / name for name in ("missions", "stock", "mods"))
            stock.mkdir()
            mission, world, unit, parent, config, identity, body = (f"{i:016X}" for i in range(1, 8))
            owner, characters, factions, heads = (f"{i:016X}" for i in range(10, 14))
            other, group = "DDDDDDDDDDDDDDDD", "EEEEEEEEEEEEEEEE"
            addon(repo, owner, {"Missions/Test.conf": mission, "World.ent": world,
                                "Other.et": other, "Group.et": group})
            (repo / "Other.et").write_text('SCR_ChimeraCharacter { "faction affiliation" "OTHER" }')
            (repo / "Group.et").write_text(f'SCR_AIGroup {{ m_aUnitPrefabSlots {{ "{{{unit}}}OddName.et" }} }}')
            (repo / "Missions").mkdir()
            header = repo / "Missions/Test.conf"
            header.write_text(f'GC_MissionHeader {{ World "{{{world}}}World.ent" }}')
            Path(str(header) + ".meta").write_text(f'MetaFileClass {{ Name "{{{mission}}}Missions/Test.conf" }}')
            world_file = repo / "World.ent"
            world_file.write_text(f'World {{ SCR_AIGroup {{ m_aUnitPrefabSlots {{ "{{{unit}}}OddName.et" }} }} }}')
            addon(mods / "Characters", characters, {"OddName.et": unit, "Parent.et": parent})
            flat_archive(mods / "Characters/data.pak", {
                "OddName.et": f'SCR_ChimeraCharacter : "{{{parent}}}Parent.et" {{}}',
                "Parent.et": 'SCR_ChimeraCharacter { "faction affiliation" "TEST" }',
            })
            addon(mods / "Faces", heads, {"CustomBody.et": body})
            addon(mods / "Registry", factions, {"Registry.et": EDITOR_FACTIONS})
            flat_archive(mods / "Registry/data.pak", {
                "Registry.et": f'SCR_FactionManager {{ Factions {{ SCR_Faction "slot" : "{{{config}}}UnrelatedName.conf" {{}} }} }}',
            })
            faction_data = "CCCCCCCCCCCCCCCC"
            addon(mods / "Definitions", faction_data, {"UnrelatedName.conf": config, "Visual.conf": identity})
            flat_archive(mods / "Definitions/data.pak", {
                "UnrelatedName.conf": f'SCR_Faction {{ FactionKey "TEST" "Identity of soldiers" FactionIdentity : "{{{identity}}}Visual.conf" {{}}'
                                       ' m_aEntityCatalogs { Item "{EEEEEEEEEEEEEEEE}UnusedShopItem.et" } }',
                "Visual.conf": f'FactionIdentity {{ Body "{{{body}}}CustomBody.et" }}',
            })
            args = Namespace(mission=header, assets=[], require=[], id=None, name=None, stock=stock, workshop=mods)
            reasons = build(args, None)
            self.assertEqual(set(reasons), {owner, characters, factions, faction_data, heads})
            self.assertIn("Visual.conf -> CustomBody.et", reasons[heads])
            self.assertTrue(any("selects faction TEST" in reason for reason in reasons[factions]))
            manager = (f'Factions {{ SCR_Faction "local" : "{{{config}}}UnrelatedName.conf" '
                       '{ FactionKey "LOCAL" } SCR_Faction "other" { FactionKey "OTHER" } }')
            for scene in ('', 'm_sFaction "TEST" m_aFactionKeys + { "TEST" }',
                          'SCR_AIGroup { m_faction "TEST" m_aUnitPrefabSlots {} }',
                          'SCR_AIGroup { m_faction "OTHER" } SCR_ChimeraCharacter { "faction affiliation" "OTHER" }'):
                world_file.write_text("World { " + manager + " " + scene + " }")
                self.assertEqual(set(build(args, None)), {owner}, scene)
            for operator, needs_faces in (("", False), ("+", True)):
                world_file.write_text("World { " + manager + f' SCR_AIGroup : "{{{group}}}Group.et" '
                                      f'{{ m_aUnitPrefabSlots {operator} {{ "{{{other}}}Other.et" }} }} }}')
                self.assertEqual(heads in build(args, None), needs_faces)
            world_file.write_text("World { " + manager + ' SCR_ChimeraCharacter { "faction affiliation" "LOCAL" } }')
            self.assertEqual(set(build(args, None)), {owner, faction_data, heads})
            world_file.write_text("World { " + manager + f' SCR_ChimeraCharacter : "{{{unit}}}OddName.et" '
                                  '{ "faction affiliation" "OTHER" } }')
            self.assertEqual(set(build(args, None)), {owner, characters})
            world_file.write_text(f'World {{ GC_SpawnCrewStation {{ m_aCharacters {{ "{{{unit}}}OddName.et" }} }} }}')
            self.assertIn(heads, build(args, None))
            for enabled in (0, 1):
                (repo / "Other.et").write_text(
                    'SCR_ChimeraCharacter { "faction affiliation" "OTHER" m_aVariants { '
                    f'SCR_EditableEntityVariant "v" {{ m_bEnabled {enabled} m_sVariantPrefab "{{{unit}}}OddName.et" }} }} }}')
                world_file.write_text("World { " + manager + f' SCR_AIGroup {{ m_aUnitPrefabSlots {{ "{{{other}}}Other.et" }} }} }}')
                self.assertEqual(heads in build(args, None), bool(enabled))
            world_file.write_text('World { SCR_ChimeraCharacter { "faction affiliation" "UNKNOWN" } }')
            with self.assertRaisesRegex(ValueError, "Unresolved faction affiliation UNKNOWN from World.ent"):
                build(args, None)

    def test_world_local_and_ambiguous_registrations(self):
        registry = {"A": {'"slot"': {"base": set(), "overlay": set()}},
                    "B": {"one": {"left": set()}, "two": {"right": set()}}}
        selected = FactionSelection((registry, {'"slot"': {"A"}}, {}, None))
        selected.declarations(tokens('Factions { SCR_Faction "slot" { FactionKey "LOCAL" } }'), "mission", None)
        owners = []
        self.assertFalse(selected.expand({"base"}, lambda owner, _: owners.append(owner), []))
        selected.character("LOCAL", "Unit.et")
        selected.check({})
        selected.expand({"base"}, lambda owner, _: owners.append(owner), [])
        self.assertCountEqual(owners, ["mission", "base"])
        selected.expand({"base", "overlay"}, lambda owner, _: owners.append(owner), [])
        self.assertCountEqual(owners, ["mission", "base", "overlay"])
        selected.character("B", "Unit.et")
        with self.assertRaisesRegex(ValueError, "Ambiguous registered faction B"):
            selected.expand({"base", "overlay", "left", "right"}, lambda *_: None, [])

    def test_bulk_invalidates_custom_registration_path(self):
        with tempfile.TemporaryDirectory() as tmp:
            base = Path(tmp)
            repo, mods, stock = (base / name for name in ("source", "mods", "stock"))
            mods.mkdir()
            stock.mkdir()
            owner, mission, world, config, parent = (f"{i:016X}" for i in range(1, 6))
            addon(repo, owner, {"Missions/Test.conf": mission, "World.ent": world,
                                "Custom.et": EDITOR_FACTIONS, "Odd.conf": config, "Base.conf": parent})
            (repo / "Missions").mkdir()
            header = repo / "Missions/Test.conf"
            header.write_text(f'GC_MissionHeader {{ World "{{{world}}}World.ent" }}')
            Path(str(header) + ".meta").write_text(f'MetaFileClass {{ Name "{{{mission}}}Missions/Test.conf" }}')
            (repo / "World.ent").write_text('World { SCR_ChimeraCharacter { "faction affiliation" "NEW" } }')
            (repo / "Custom.et").write_text(f'SCR_FactionManager {{ Factions {{ SCR_Faction "x" : "{{{config}}}Odd.conf" {{}} }} }}')
            (repo / "Odd.conf").write_text(f'SCR_Faction : "{{{parent}}}Base.conf" {{}}')
            definition = repo / "Base.conf"
            definition.write_text('SCR_Faction { FactionKey "OLD" }')

            def scan():
                return run(repo, [], stock, mods, base / "cache")
            self.assertEqual(scan()["unresolved"], 1)
            self.assertEqual(scan()["reused"], 1)
            definition.write_text('SCR_Faction { FactionKey "NEW" }')
            self.assertEqual(scan()["resolved"], 1)
            definition.write_text('SCR_Faction { FactionKey "NEW" Body "{FFFFFFFFFFFFFFFF}MissingBody.et" }')
            failed = scan()["missions"]["Missions/Test.conf"]
            self.assertIn("MissingBody.et", failed["unresolved"])
