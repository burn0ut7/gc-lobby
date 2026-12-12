"""Regression coverage for automatic authoring and merged-tree submission."""
from pathlib import Path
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
            layer.write_text(f'Layer {{ Entity : "{{{item}}}Item.et" {{}} }}')
            command("add", ".")
            tree = command("write-tree")
            layer.write_text("Layer {}")
            updated = submission(repo, git, before, tree, [], stock, workshop)
            self.assertIn(provider, command("show", updated + ":" + name))
            self.assertNotIn(provider, header.read_text())
            self.assertEqual(command("write-tree"), tree)
            self.assertEqual(submission(repo, git, before, updated, [], stock, workshop), updated)
            layer.write_text('Layer { Entity : "{FFFFFFFFFFFFFFFF}Missing.et" {} }')
            command("add", ".")
            with self.assertRaisesRegex(ValueError, "Missing.et"):
                submission(repo, git, before, command("write-tree"), [], stock, workshop)
            header.unlink()
            with self.assertRaisesRegex(ValueError, "Create Mission Data"):
                affected_header(repo, ["New_Layers/Layer A.layer"])
