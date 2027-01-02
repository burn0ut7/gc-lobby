import copy
import hashlib
import json
from pathlib import Path
import tempfile
import unittest

from mission_launch import digest
from server_plan import canonical, make_plan, projects


class ServerPlanTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.base = Path(self.temp.name)
        self.paths = []
        for number, name, dependencies in [
            (1, "Core", [2]), (2, "CoreDependency", []), (3, "Mission", []),
            (4, "Equipment", [5]), (5, "Content", [4]), (6, "Unused", [])]:
            directory = self.base / name
            directory.mkdir()
            project = directory / "addon.gproj"
            deps = " ".join(f'"{x:016X}"' for x in dependencies)
            project.write_text(f'GameProject {{ ID "{name}" GUID "{number:016X}" Dependencies {{ {deps} }} }}')
            self.paths.append(project)
        header = self.base / "Mission" / "Mission.conf"
        header.write_text('GC_MissionHeader { World "{1111111111111111}Worlds/Test.ent" }')
        self.scenario = "{2222222222222222}Mission.conf"
        header.with_suffix(".conf.meta").write_text(f'MetaFileClass {{ Name "{self.scenario}" }}')
        (header.parent / "Worlds").mkdir()
        (header.parent / "Worlds/Test.ent.meta").write_text('MetaFileClass { Name "{1111111111111111}Worlds/Test.ent" }')
        self.assignment = {"requestId": "00000000-0000-0000-0000-000000000001",
                           "missionId": "00000000-0000-0000-0000-000000000002",
                           "manifest": {"scenario": self.scenario,
                                        "source": {"repository": "test/mission", "sourceHash": "revision"},
                                        "requiredAddonIds": ["0000000000000004"],
                                        "dependencyResolution": "authored_container_graph_partial"}}
        self.deployment = {"missionId": self.assignment["missionId"],
                           "scenario": self.scenario, "source": copy.deepcopy(self.assignment["manifest"]["source"]),
                           "missionAddonId": "0000000000000003", "headerSha256": digest(header)}
        self.deployment["manifestSha256"] = hashlib.sha256(canonical(self.assignment["manifest"])).hexdigest()
        self.installed = projects(self.paths)

    def plan(self, mode="local"):
        return make_plan(self.assignment, self.deployment, self.installed, ["0000000000000001"],
                         {"bindPort": 2010, "game": {"name": "test", "mods": [{"modId": "OLD"}]}}, mode)

    def test_only_empty_project_dependency_slots_are_ignored(self):
        original = self.paths[0].read_text()
        self.paths[0].write_text(original.replace('Dependencies {', 'Dependencies { ""').replace(' } }', ' "" } }'))
        self.assertEqual(projects(self.paths)["0000000000000001"]["dependencies"], ["0000000000000002"])
        for bad in ('" "', '"invalid"'):
            self.paths[0].write_text(original.replace('Dependencies {', 'Dependencies { ' + bad))
            with self.assertRaisesRegex(ValueError, "Invalid addon GUID"):
                projects(self.paths)

    def test_ace_and_rhs_do_not_add_compat_patch(self):
        ace, rhs, patch = "65AD7D0D9941A380", "595F2BF2F44836FB", "69D0C0E789FF456C"
        for key in (ace, rhs):
            self.installed[key] = dict(self.installed["0000000000000006"], id=key)
        self.installed["0000000000000005"]["dependencies"][:] = [ace, rhs]
        for mode in ("workshop", "local"):
            self.assertNotIn(patch, [mod["modId"] for mod in self.plan(mode)["mods"]])

    def test_zagoria_fix_follows_required_bmp2(self):
        bmp, fix = "6730D59067916E3D", "68C322898FDCBBEA"
        for key, deps in [(bmp, []), (fix, [bmp])]:
            self.installed[key] = dict(self.installed["0000000000000006"], id=key, dependencies=deps)
        self.assertNotIn(fix, [m["modId"] for m in self.plan()["mods"]])
        self.installed["0000000000000005"]["dependencies"][:] = [bmp]
        for mode in ("local", "workshop"):
            mods = [m for m in self.plan(mode)["mods"] if m["modId"] == fix]
            self.assertEqual([m["reasons"] for m in mods], [["compatibility for " + bmp]])
        self.deployment["supplementalAddonIds"] = [fix]
        self.assertEqual([m["modId"] for m in self.plan()["mods"]].count(fix), 1)
        self.deployment["supplementalAddonIds"] = []
        del self.installed[fix]
        with self.assertRaisesRegex(ValueError, fix):
            self.plan()

    def test_selected_closure_and_cycles(self):
        plan = self.plan()
        self.assertEqual([m["modId"] for m in plan["mods"]], [f"{x:016X}" for x in range(1, 6)])
        self.assertEqual(plan["config"]["bindPort"], 2010)
        self.assertEqual(plan["config"]["game"]["scenarioId"], self.scenario)
        self.assertEqual(plan["config"]["game"]["mods"], [])
        self.assertEqual(plan["mode"], "local")
        self.assertEqual(plan["planSha256"], self.plan()["planSha256"])

    def test_missing_transitive_mod_blocks(self):
        del self.installed["0000000000000005"]
        with self.assertRaisesRegex(ValueError, "not installed"):
            self.plan()

    def test_stale_header_blocks(self):
        (self.base / "Mission" / "Mission.conf").write_text("changed")
        with self.assertRaisesRegex(ValueError, "header changed"):
            self.plan()

    def test_wrong_catalogue_revision_blocks(self):
        self.assignment["manifest"]["source"]["sourceHash"] = "new revision"
        with self.assertRaisesRegex(ValueError, "catalogue revision"):
            self.plan()

    def test_wrong_scenario_identity_blocks(self):
        (self.base / "Mission" / "Mission.conf.meta").write_text('MetaFileClass { Name "{3333333333333333}Mission.conf" }')
        with self.assertRaisesRegex(ValueError, "identity changed"):
            self.plan()

    def test_collection_blocks(self):
        self.installed["0000000000000004"]["id"] = "GlobalConflictsWorkshop"
        with self.assertRaisesRegex(ValueError, "Authoring collections"):
            self.plan()

    def test_duplicate_install_blocks(self):
        duplicate = self.base / "duplicate.gproj"
        duplicate.write_bytes(self.paths[0].read_bytes())
        with self.assertRaisesRegex(ValueError, "Ambiguous"):
            projects([*self.paths, duplicate])

    def test_path_escape_blocks(self):
        self.assignment["manifest"]["scenario"] = "{2222222222222222}../Mission.conf"
        self.deployment["manifestSha256"] = hashlib.sha256(canonical(self.assignment["manifest"])).hexdigest()
        with self.assertRaisesRegex(ValueError, "Invalid resource path"):
            self.plan()

    def test_changed_metadata_blocks(self):
        self.assignment["manifest"]["requiredAddonIds"] = []
        with self.assertRaisesRegex(ValueError, "metadata does not match"):
            self.plan()

    def test_workshop_preserves_only_selected_template_pins(self):
        owner = self.deployment["missionAddonId"]
        mods = [{"modId": owner, "version": "1.0.19"},
                {"modId": "FFFFFFFFFFFFFFFF", "version": "2.0.0"}]
        def resolve():
            return make_plan(self.assignment, self.deployment, self.installed, ["0000000000000001"],
                             {"game": {"mods": mods}}, "workshop")["config"]["game"]["mods"]
        self.assertEqual([m for m in resolve() if "version" in m],
                         [{"modId": owner, "required": True, "version": "1.0.19"}])
        mods[0]["version"] = "latest"
        with self.assertRaisesRegex(ValueError, "Invalid Workshop version"):
            resolve()

    def test_workshop_does_not_pin_from_installed_versions(self):
        for version in ("", "1.2.3"):
            for mod in self.installed.values():
                mod["version"] = version
            mods = self.plan("workshop")["config"]["game"]["mods"]
            self.assertTrue(mods)
            self.assertTrue(all("version" not in mod for mod in mods))

    def test_header_pin_requires_the_exact_installed_version(self):
        header = self.paths[2].with_name("Mission.conf")
        header.write_text('GC_MissionHeader { World "{1111111111111111}Worlds/Test.ent" '
                          'm_aRequiredAddonVersions { "0000000000000006=1.0.25" } }')
        self.deployment["headerSha256"] = digest(header)
        for project in self.paths:
            identity = next(mod_id for mod_id, row in self.installed.items() if row["project"] == str(project))
            version = "1.0.25" if identity.endswith("6") else "1.2.3"
            project.with_name("ServerData.json").write_text(json.dumps(
                {"id": identity, "revision": {"version": version}}))
        self.installed = projects(self.paths)

        identity = "0000000000000006"
        local = self.plan()
        self.assertEqual(local["requiredAddonVersions"], {identity: "1.0.25"})
        workshop = self.plan("workshop")
        self.assertNotIn("requiredAddonVersions", workshop)
        self.assertIn({"modId": identity, "required": True}, workshop["config"]["game"]["mods"])
        for version in ("", "1.0.43"):
            self.installed[identity]["version"] = version
            with self.assertRaisesRegex(ValueError, "Installed addon version mismatch"):
                self.plan()

    def test_duplicate_header_pins_are_rejected(self):
        header = self.paths[2].with_name("Mission.conf")
        header.write_text('GC_MissionHeader { World "{1111111111111111}Worlds/Test.ent" '
                          'm_aRequiredAddonVersions { "0000000000000006=1.0.25" "0000000000000006=1.0.43" } }')
        self.deployment["headerSha256"] = digest(header)
        with self.assertRaisesRegex(ValueError, "Duplicate"):
            self.plan()


if __name__ == "__main__":
    unittest.main()
