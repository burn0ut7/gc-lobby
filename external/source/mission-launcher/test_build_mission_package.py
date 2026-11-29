"""Exercise dependency selection with small native resource database fixtures."""

import struct
import tempfile
import unittest
from argparse import Namespace
from pathlib import Path

from build_mission_package import build, save_runtime_roots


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
    def test_compaction_preserves_catalogue_and_header_boundaries(self):
        with tempfile.TemporaryDirectory() as tmp:
            header = Path(tmp) / "Mission.conf"
            sidecar = Path(str(header) + ".catalog")
            world = "{1111111111111111}Test.ent"
            addon_id = "2222222222222222"
            original = (f'\ufeffGC_MissionHeader {{\r\n World "{world}"\r\n'
                        ' m_sDescription "keep m_aPrefabs { here }"\r\n'
                        ' m_GC_GeneratedMetadata GC_GeneratedMissionMetadata {\r\n'
                        f'  m_sWorld "{world}"\r\n  m_aPlayerSlots {{}}\r\n'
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
            # Shared libraries resolve a renamed resource by GUID. A storage
            # route names a slot and may contain several prefab filenames.
            (source / "Wrapper.et").write_text(
                f'Entity : "{{{asset}}}Old/Birch.et" {{ TargetStorage "Vest/Pouch.et" }}'
            )
            self.assertEqual(set(build(args, None)), {original, addon_id})
            (source / "Wrapper.et").write_text(f'Entity : "{{{asset}}}Birch.et" {{}}')
            addon(workshop / "Unrelated", "AAAAAAAAAAAAAAAA", {"Birch.et": asset})
            with self.assertRaisesRegex(ValueError, "ambiguous owner"):
                stage("ambiguous")
            layer.write_text('Layer { Entity : "{BBBBBBBBBBBBBBBB}Missing.et" {} }')
            with self.assertRaisesRegex(ValueError, "Missing.et"):
                stage("missing")


if __name__ == "__main__":
    unittest.main()
