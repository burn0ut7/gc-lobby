"""Exercise dependency selection with small native resource database fixtures."""

import struct
import tempfile
import unittest
from argparse import Namespace
from pathlib import Path

from build_mission_package import Index, build, save_runtime_roots


def addon(path, key, resources, dependencies=()):
    path.mkdir(parents=True)
    deps = " ".join(f'"{dep}"' for dep in dependencies)
    (path / "addon.gproj").write_text(
        f'GameProject {{ ID "{path.name}" GUID "{key}" Dependencies {{ {deps} }} }}'
    )
    rows = []
    for name, guid in {"": None, "addon.gproj": None, **resources}.items():
        encoded = name.encode() + b"\0"
        tail = (
            bytes((6,)) + bytes(5) + bytes.fromhex(guid)[::-1] + bytes(8)
            if guid
            else bytes((4,)) + bytes(13)
        )
        rows.append(struct.pack("<I", len(encoded)) + encoded + tail)
    data = b"".join(rows)
    size = len(data) + 32
    (path / "resourceDatabase.rdb").write_bytes(
        b"FORM"
        + struct.pack(">I", size - 8)
        + b"RDBC"
        + struct.pack("<IIIII", 7, size, 0, 0, len(rows))
        + data
    )


class WorldDependencyTests(unittest.TestCase):
    def test_packed_terrain_parent_requires_identity_and_payload(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp) / "Terrain"
            parent = "Worlds/Base.ent"
            terrain = "Worlds/Base/Base.terr"
            identity = "AAAAAAAAAAAAAAAA"
            addon(folder, "1111111111111111", {
                parent: None, terrain: "2222222222222222", "Worlds/GM.ent": "3333333333333333",
            })

            def archive(terrain_data):
                data = bytearray()

                def entry(name, payload):
                    encoded = name.encode()
                    row = bytes((1, len(encoded))) + encoded
                    row += struct.pack("<IIIIHBBI", 20 + len(data), len(payload), len(payload), 0, 0, 0, 0, 0)
                    data.extend(payload)
                    return row

                subscene = f'SubScene {{ Parent "{{{identity}}}{parent}" }}'.encode()
                tree = b"\0\0" + struct.pack("<I", 1) + b"\0\x06Worlds" + struct.pack("<I", 3)
                tree += entry("GM.ent", subscene) + entry("Base.ent", b"")
                tree += b"\0\x04Base" + struct.pack("<I", 1) + entry("Base.terr", terrain_data)
                body = b"PAC1DATA" + struct.pack(">I", len(data)) + data
                body += b"FILE" + struct.pack(">I", len(tree)) + tree
                (folder / "data.pak").write_bytes(b"FORM" + struct.pack(">I", len(body)) + body)
                return Index(folder / "resourceDatabase.rdb")

            installed = archive(b"terrain")
            self.assertTrue(installed.owns_packed_parent(identity, parent))
            self.assertFalse(installed.owns_packed_parent("BBBBBBBBBBBBBBBB", parent))
            self.assertFalse(archive(b"").owns_packed_parent(identity, parent))

    def test_runtime_scan_follows_model_material_and_renamed_override(self):
        with tempfile.TemporaryDirectory() as tmp:
            base = Path(tmp)
            source, stock, workshop = (base / name for name in ("missions", "stock", "workshop"))
            mission_id, world_id, model_id, material_id, owner, material_mod, override = (
                f"{i:016X}" for i in range(1, 8)
            )
            topology = "CCCCCCCCCCCCCCCC"
            addon(source, owner, {"Mission.conf": mission_id, "World.ent": world_id,
                                  "Model.xob": model_id, "Map.topo": topology})
            addon(stock / "Reforger", "58D0FB3206B6F859", {"Base.emat": material_id})
            addon(workshop / "Override", override, {"Override.emat": material_id}, ["58D0FB3206B6F859"])
            addon(workshop / "Materials", material_mod, {"Custom.emat": "AAAAAAAAAAAAAAAA"})
            mission = source / "Mission.conf"
            mission.write_text(f'GC_MissionHeader {{ World "{{{world_id}}}World.ent" }}')
            (source / "Mission.conf.meta").write_text(f'MetaFileClass {{ Name "{{{mission_id}}}Mission.conf" }}')
            (source / "World.ent").write_text(f'World {{ Model "{{{model_id}}}Model.xob" Map "{{{topology}}}Map.topo" }}')
            (source / "Map.topo").write_bytes(b"")
            (source / "Map.topo.meta").write_text(f'MetaFileClass {{ Name "{{{topology}}}Map.topo" }}')
            (source / "Model.xob").write_bytes(b"\xff")
            (source / "Model.xob.meta").write_text(
                f'MetaFileClass {{ Name "{{{model_id}}}Model.xob" '
                f'AssignedMaterial "{{{material_id}}}Old.emat" '
                'AssignedMaterial "{AAAAAAAAAAAAAAAA}Custom.emat" }'
            )
            args = Namespace(mission=mission, assets=[], require=[], workshop=workshop, stock=stock, id=None, name=None)
            (workshop / "Materials/addon.gproj_1.0.0_manifest.json").write_text("{}")
            with self.assertRaisesRegex(ValueError, "Custom.emat"):
                build(args, None)
            (workshop / "Materials/ServerData.json").write_text("{}")
            self.assertEqual(set(build(args, None)), {owner, material_mod})
            addon(workshop / "Unrelated", "BBBBBBBBBBBBBBBB", {"Other.emat": material_id})
            with self.assertRaisesRegex(ValueError, "Ambiguous resource path"):
                build(args, None)

    def test_renamed_stock_override_requires_matching_authored_meta(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)
            source, stock, workshop = path/"missions", path/"stock", path/"workshop"
            header_id, world_id, radio, gear, gear_id, owner = [f"{i:016X}" for i in range(1, 7)]
            addon(source, owner, {"Mission.conf":header_id, "World.ent":world_id, "Moved.et":radio})
            addon(stock/"Reforger", "58D0FB3206B6F859", {"Stock.et":radio})
            addon(workshop/"Gear", gear_id, {"Gear.et":gear})
            mission = source/"Mission.conf"
            mission.write_text(f'GC_MissionHeader {{ World "{{{world_id}}}World.ent" }}')
            (source/"Mission.conf.meta").write_text(f'MetaFileClass {{ Name "{{{header_id}}}Mission.conf" }}')
            (source/"World.ent").write_text(f'World {{ Item "{{{radio}}}Stale.et" }}')
            (source/"Moved.et").write_text(f'Item {{ Inventory "{{{gear}}}Gear.et" }}')
            args = Namespace(mission=mission, assets=[], require=[], workshop=workshop, stock=stock, id=None, name=None)
            with self.assertRaisesRegex(ValueError, "Ambiguous resource path"):
                build(args, None)
            (source/"Moved.et.meta").write_text(f'MetaFileClass {{ Name "{{{radio}}}Stock.et" }}')
            self.assertEqual(set(build(args, None)), {owner, gear_id})

    def test_removes_legacy_capture_when_refreshing_header(self):
        with tempfile.TemporaryDirectory() as tmp:
            header = Path(tmp) / "Mission.conf"
            header.write_text(
                'GC_MissionHeader { m_sCapturedWorldGuid "AAAAAAAAAAAAAAAA" '
                'm_aCapturedAddonIds { "2222222222222222" } '
                'World "{AAAAAAAAAAAAAAAA}World.ent" }'
            )
            save_runtime_roots(header, header.read_bytes(), ["1111111111111111"])
            self.assertNotIn("m_aCapturedAddonIds", header.read_text())
            self.assertNotIn("m_sCapturedWorldGuid", header.read_text())
            self.assertIn("m_aRuntimeAddonIds", header.read_text())
            save_runtime_roots(header, header.read_bytes(), None)
            self.assertNotIn("m_aRuntimeAddonIds", header.read_text())
            self.assertIn('World "{AAAAAAAAAAAAAAAA}World.ent"', header.read_text())

    def test_compaction_preserves_catalogue_and_header_boundaries(self):
        with tempfile.TemporaryDirectory() as tmp:
            header = Path(tmp) / "Mission.conf"
            sidecar = Path(str(header) + ".catalog")
            world = "{1111111111111111}Test.ent"
            addon_id = "2222222222222222"
            original = (f'\ufeffGC_MissionHeader {{\r\n World "{world}"\r\n'
                        ' m_sDescription "keep m_aPrefabs { here }"\r\n'
                        ' m_GC_GeneratedMetadata GC_GeneratedMissionMetadata {\r\n'
                        f'  m_sWorld "{world}"\r\n  m_aPlayerSlots {{\r\n'
                        '   GC_MissionMetadataSlot { m_sCallsign "Atlas" m_sRoleDescription "Leads the squad" }\r\n'
                        '  }\r\n'
                        '  m_aPrefabs { A { value "unused" } }\r\n'
                        '  m_aResourceReferences { R { m_sOrigin "unused" } }\r\n'
                        ' }\r\n m_iPlayerCount 24\r\n}').encode()
            header.write_bytes(original)
            sidecar.write_bytes(b"other data")
            with self.assertRaisesRegex(ValueError, "Conflicting"):
                save_runtime_roots(header, original, [addon_id], compact=True)
            self.assertEqual(original, header.read_bytes())
            sidecar.unlink()
            save_runtime_roots(header, original, [addon_id], compact=True)
            saved = header.read_bytes()
            self.assertIn(b'keep m_aPrefabs { here }', saved)
            self.assertIn(b'\r\n m_iPlayerCount 24', saved)
            self.assertNotIn(b'GC_GeneratedMissionMetadata', saved)
            summary = sidecar.read_bytes()
            self.assertIn(b'm_aPlayerSlots', summary)
            self.assertIn(b'm_sCallsign "Atlas" m_sRoleDescription "Leads the squad"', summary)
            self.assertNotIn(b'unused', summary)
            save_runtime_roots(header, saved, [addon_id], compact=True)
            self.assertEqual(saved, header.read_bytes())
            self.assertEqual(summary, sidecar.read_bytes())
            sidecar.unlink()
            with self.assertRaisesRegex(ValueError, "Missing catalogue"):
                save_runtime_roots(header, saved, [addon_id], compact=True)

    def test_placed_nested_resource_changes_native_dependencies(self):
        with tempfile.TemporaryDirectory() as tmp:
            base = Path(tmp)
            source = base / "missions"
            stock, workshop = base / "stock", base / "workshop"
            stock.mkdir()
            mission_id, world_id, wrapper, asset, addon_id, parent, target, original = [
                f"{i:016X}" for i in range(1, 9)
            ]
            addon(
                source,
                original,
                {
                    "Race.conf": mission_id,
                    "Race.ent": world_id,
                    "Race_Layers": None,
                    "Race_Layers/objects.layer": None,
                    "Wrapper.et": wrapper,
                },
            )
            addon(workshop / "Trees", addon_id, {"Birch.et": asset}, [parent])
            addon(workshop / "Materials", parent, {})
            header = source / "Race.conf"
            header.write_text(
                f'GC_MissionHeader {{ World "{{{world_id}}}Race.ent" m_GC_GeneratedMetadata GC_GeneratedMissionMetadata {{ m_aReferencedAddonIds {{ "OldBundle" }} }} }}'
            )
            (source / "Race.conf.meta").write_text(
                f'MetaFileClass {{ Name "{{{mission_id}}}Race.conf" }}'
            )
            (source / "Race.ent").write_text("World {}")
            (source / "Race_Layers").mkdir()
            layer = source / "Race_Layers/objects.layer"
            layer.write_text("Layer {}")
            (source / "Wrapper.et").write_text(f'Entity : "{{{asset}}}Birch.et" {{}}')
            args = Namespace(
                mission=header,
                assets=[],
                require=[],
                workshop=workshop,
                stock=stock,
                id=target,
                name="Race",
            )

            def stage(name):
                out = base / name
                out.mkdir()
                return build(args, out)

            self.assertEqual(stage("clean")["closure"], {})
            self.assertEqual(set(build(args, None)), {original})
            layer.write_text(f'Layer {{ Entity : "{{{wrapper}}}Wrapper.et" {{}} }}')
            plan = stage("placed")
            self.assertEqual(set(plan["direct"]), {addon_id})
            self.assertEqual(set(plan["closure"]), {addon_id, parent})
            self.assertIn("Wrapper.et", plan["resources"])
            shared = build(args, None)
            self.assertEqual(set(shared), {original, addon_id})
            save_runtime_roots(header, header.read_bytes(), shared)
            saved = header.read_bytes()
            save_runtime_roots(header, saved, build(args, None))
            self.assertEqual(header.read_bytes(), saved)
            self.assertIn(b'"OldBundle"', saved)
            layer.write_text(f'Layer {{ Entity : "{{{wrapper}}}Wrapper.et" {{ "tree.et" {{}} }} }}')
            self.assertEqual(set(build(args, None)), {original, addon_id})
            layer.write_text(f'Layer {{ Entity : "{{{wrapper}}}Wrapper.et" {{}} }}')
            # Shared libraries resolve a renamed resource by GUID. A storage
            # route names a slot and may contain several prefab filenames.
            (source / "Wrapper.et").write_text(
                f'Entity : "{{{asset}}}Old/Birch.et" {{ TargetStorage "Vest/Pouch.et" }}'
            )
            self.assertEqual(set(build(args, None)), {original, addon_id})
            (source / "Wrapper.et").write_text(f'Entity : "{{{asset}}}Birch.et" {{}}')
            optional_override = "5F0415B04485E3FB"
            addon(workshop / "RadioShortage", optional_override, {"Birch.et": asset})
            self.assertEqual(set(build(args, None)), {original, addon_id})
            args.require = [optional_override]
            self.assertEqual(set(build(args, None)), {original, addon_id, optional_override})
            args.require = []
            addon(workshop / "Unrelated", "AAAAAAAAAAAAAAAA", {"Birch.et": asset})
            with self.assertRaisesRegex(ValueError, "ambiguous owner"):
                stage("ambiguous")
            layer.write_text('Layer { Entity : "{BBBBBBBBBBBBBBBB}Missing.et" {} }')
            with self.assertRaisesRegex(ValueError, "Missing.et"):
                stage("missing")


if __name__ == "__main__":
    unittest.main()
