"""Bulk and incremental runtime metadata regression checks."""
import tempfile
import unittest
from pathlib import Path

from bulk_mission_metadata import run
from test_build_mission_package import addon


class BulkMetadataTests(unittest.TestCase):
    def test_incremental_graph_and_guarded_writes(self):
        with tempfile.TemporaryDirectory() as directory:
            base = Path(directory)
            repo, stock, workshop = (base / name for name in ("repo", "stock", "workshop"))
            stock.mkdir()
            ids = [f"{i:016X}" for i in range(1, 10)]
            owner, a, b, world_a, world_b, loadout, gear, item, new_item = ids
            resources = {"Missions/A.conf": a, "Missions/B.conf": b, "A.ent": world_a,
                         "B.ent": world_b, "Loadout.et": loadout}
            addon(repo, owner, resources)
            transitive = "EEEEEEEEEEEEEEEE"
            addon(workshop / "Gear", gear, {"Item.et": item}, [transitive])
            addon(workshop / "Materials", transitive, {})
            (repo / "Missions").mkdir()
            for name in ("A", "B"):
                path = f"Missions/{name}.conf"
                header = repo / path
                header.write_text(f'GC_MissionHeader {{ World "{{{resources[name+".ent"]}}}{name}.ent" }}')
                Path(str(header) + ".meta").write_text(f'MetaFileClass {{ Name "{{{resources[path]}}}{path}" }}')
                (repo / f"{name}.ent").write_text("World {}")
            (repo / "A_Layers").mkdir()
            layer = repo / "A_Layers/players.layer"
            layer.write_text(f'Layer {{ Entity : "{{{loadout}}}Loadout.et" {{}} }}')
            (repo / "Loadout.et").write_text(f'Entity : "{{{item}}}Item.et" {{}}')

            def refresh(**kwargs):
                return run(repo, [], stock, workshop, base / "cache", **kwargs)

            header = repo / "Missions/A.conf"
            original = header.read_bytes()
            first = refresh()
            self.assertEqual((first["scanned"], first["resolved"]), (2, 2))
            self.assertEqual(first["current"], 0)
            self.assertEqual(first["missions"]["Missions/A.conf"]["roots"], sorted([owner, gear]))
            evidence = first["missions"]["Missions/A.conf"]["dependencyEvidence"]
            self.assertEqual(evidence[gear]["references"], ["Loadout.et -> Item.et"])
            self.assertEqual(evidence[transitive], {"references": [], "requiredBy": [gear]})
            self.assertEqual(header.read_bytes(), original)
            self.assertEqual(refresh()["reused"], 2)
            written = refresh(write=True)
            self.assertEqual((written["changed"], written["current"]), (2, 2))
            self.assertEqual(refresh(write=True)["reused"], 2)
            (repo / "Loadout.et").write_text(f'Entity : "{{{new_item}}}NewItem.et" {{}}')
            failed = refresh(write=True)
            self.assertEqual((failed["scanned"], failed["unresolved"]), (1, 1))
            self.assertEqual(failed["coverage"]["Missions/A.conf"]["status"], "unresolved")
            self.assertNotIn(b'm_aRuntimeAddonIds', header.read_bytes())
            self.assertIn(b'World', header.read_bytes())
            addon(workshop / "New", "FFFFFFFFFFFFFFFF", {"NewItem.et": new_item})
            self.assertEqual(refresh()["resolved"], 2)
            layer.unlink()
            removed = refresh()
            self.assertEqual((removed["scanned"], removed["reused"]), (1, 1))
            self.assertEqual(removed["missions"]["Missions/A.conf"]["roots"], [owner])
            layer.write_text(f'Layer {{ Entity : "{{{loadout}}}Loadout.et" {{}} }}')
            self.assertEqual(refresh()["scanned"], 1)
