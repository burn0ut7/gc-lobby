"""Regression coverage for automatic authoring and merged-tree submission."""
from pathlib import Path
import json
import shutil
import subprocess
import tempfile
import unittest

from bulk_mission_metadata import run
from mission_runtime import affected_header, scan, submission
from test_build_mission_package import addon


class RuntimeTests(unittest.TestCase):
    def test_world_local_prefab_change(self):
        with tempfile.TemporaryDirectory() as folder:
            repo = Path(folder)
            world = repo / "worlds/Author/Example/Example.ent"
            world.parent.mkdir(parents=True)
            world.touch()
            header = repo / "Missions/Example.conf"
            header.parent.mkdir()
            header.write_text('GC_MissionHeader { World "{1234567890ABCDEF}worlds/Author/Example/Example.ent" }')
            self.assertEqual(affected_header(repo, ["worlds/Author/Example/Prefabs/Item.et"]), header)

    def test_submission_rescans_changed_layers_and_preserves_checkout(self):
        with tempfile.TemporaryDirectory() as folder:
            base = Path(folder)
            repo, stock, workshop = (base / name for name in ("repo", "stock", "workshop"))
            stock.mkdir()
            name = "Configs/Missions/Author/New.conf"
            header = repo / name
            owner, scenario, world, item, provider = [f"{i:016X}" for i in range(1, 6)]
            # Newly registered resources are not yet in the saved database.
            addon(repo, owner, {})
            addon(workshop / "Optional", provider, {"Item.et": item})
            header.parent.mkdir(parents=True)
            header.write_text(f'GC_MissionHeader {{ World "{{{world}}}New.ent" }}')
            Path(str(header) + ".meta").write_text(f'MetaFileClass {{ Name "{{{scenario}}}{name}" }}')
            (repo / "New.ent").write_text("World {}")
            (repo / "New.ent.meta").write_text(f'MetaFileClass {{ Name "{{{world}}}New.ent" }}')
            self.assertEqual(scan(header, [], stock, workshop), [owner])
            report = run(repo, [], stock, workshop, base / "cache", write=True)
            self.assertEqual(report["coverage"][name]["status"], "current")
            git = shutil.which("git")

            def command(*args):
                return subprocess.check_output([git, *args], cwd=repo).decode().strip()

            command("init", "-q")
            command("add", ".")
            before = command("write-tree")
            layer = repo / "New_Layers/Layer A.layer"
            layer.parent.mkdir()
            layer.write_text(f'Layer {{ Entity : "{{{item}}}Item.et" {{}} }}\n' +
                             'GC_LobbyGameMode { components { GC_LobbyManager { m_aBriefings { '
                             'GC_Briefing { m_sTitle "First" m_sContent "Candidate orders" } } } } }')
            command("add", ".")
            tree = command("write-tree")
            layer.write_text("Layer {}")
            report_path = base / "briefing.json"
            updated = submission(repo, git, before, tree, [], stock, workshop, report_path)
            self.assertIn("Candidate orders", json.loads(report_path.read_text(encoding="utf-8"))["markdown"])
            self.assertIn(provider, command("show", updated + ":" + name))
            self.assertNotIn(provider, header.read_text())
            self.assertEqual(command("write-tree"), tree)
            self.assertEqual(submission(repo, git, before, updated, [], stock, workshop), updated)
            # A catalogue-only submission can have correct roots and stale editor labels.
            sidecar = Path(str(header) + ".catalog")
            header.write_text(header.read_text().replace("World ", "m_bExternalCatalog 1 World "))
            sidecar.write_text(
                'GC_MissionHeader { m_GC_GeneratedMetadata GC_GeneratedMissionMetadata { '
                f'm_iSchemaVersion 3 m_sWorld "{{{world}}}New.ent" m_aLoadedAddons {{ '
                f'GC_MissionMetadataAddon {{ m_sGuid "{provider}" m_sTitle "Unused" }} }} }} }}')
            command("add", ".")
            candidate = command("write-tree")
            cleaned = submission(repo, git, before, candidate, [], stock, workshop)
            self.assertNotIn("Unused", command("show", cleaned + ":" + name + ".catalog"))
            self.assertIn("Unused", sidecar.read_text())
            self.assertEqual(command("write-tree"), candidate)
            layer.write_text('Layer { Entity : "{FFFFFFFFFFFFFFFF}Missing.et" {} }')
            command("add", ".")
            with self.assertRaisesRegex(ValueError, "Missing.et"):
                submission(repo, git, before, command("write-tree"), [], stock, workshop)
            header.unlink()
            with self.assertRaisesRegex(ValueError, "Create Mission Data"):
                affected_header(repo, ["New_Layers/Layer A.layer"])
