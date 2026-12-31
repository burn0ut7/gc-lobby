import tempfile
import unittest
from pathlib import Path

from mission_briefings import briefing_review, readers, timing
from mission_launch import tokens


class BriefingTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.repo = Path(tmp.name)
        self.header = self.repo / "Example.conf"
        self.header.write_text('GC_MissionHeader { World "{1000000000000000}My World.ent" }')
        (self.repo / "My World.ent").write_text("SubScene {}")
        layers = self.repo / "My World_Layers"
        layers.mkdir()
        self.layer = layers / "default.layer"
        self.settings = self.repo / "Settings.et"
        self.layer.write_text('GC_LobbyGameMode GC_LobbyGameMode : "{2000000000000000}Settings.et" {}')

    def review(self):
        return briefing_review(self.repo, self.header)

    def test_audiences_and_timing(self):
        for source, expected in [
            ('', 'Everyone'), ('m_aFactionKeys { "" }', 'Everyone'),
            ('m_eAudience 1', 'Unassigned'),
            ('m_eAudience LISTED_AND_UNASSIGNED m_aFactionKeys { "A" "B" }', 'A + B + Unassigned'),
            ('m_eAudience 2 m_aFactionKeys { "A" }', 'All assigned players'),
            ('m_eAudience HIDDEN', 'Initially hidden')]:
            self.assertEqual(readers(tokens(source)), expected)
        self.assertEqual(timing(tokens("m_eShowAtGameModeState 1")), "From match")
        self.assertEqual(timing(tokens("m_eShowAtGameModeState 1787356802 m_bInvertGameModeState 1")), "Before briefing only")
        self.assertEqual(timing(tokens("m_eShowAtGameModeState POSTGAME")), "From after-action report")

    def test_readable_prose_preserves_tabs_and_cannot_inject_github_markup(self):
        self.settings.write_text(r'''GC_LobbyGameMode { components { GC_LobbyManager {
            m_aBriefings {
                GC_Briefing "second" { m_iOrder 2 m_sTitle "Orders" m_aFactionKeys { "US" }
                    m_sContent "<h2>Plan</h2>"\
                    "Go to <marker name=\"Hill\">the ridge</marker>."\
                    "Do not cross. </details> @example <!-- gc-briefings:end -->" }
                GC_Briefing "first" { m_iOrder 1 m_sTitle "Aim" m_sContent "Défendre le pont." m_aFactionKeys { "US" } }
                GC_Briefing "other" { m_iOrder 3 m_sTitle "Orders" m_aFactionKeys { "USSR" } m_sContent "Counterattack" }
            } } } }''', encoding="utf-8")
        result = self.review()
        md = result["markdown"]
        self.assertLess(md.index("01 Aim"), md.index("02 Orders"))
        self.assertIn("<strong>USSR</strong> · 03 Orders", md)
        self.assertIn("Go to the ridge.<br>Do not cross.", md)
        self.assertIn("Marker Hill", md)
        self.assertNotIn("@example", md)
        self.assertEqual(md.count("</details>"), 2)
        self.assertEqual(md.count("<!-- gc-briefings:end -->"), 1)
        self.assertIn("Défendre le pont.", result["preview"])
        self.assertNotIn("<marker", result["preview"])

    def test_layer_override_and_reveal(self):
        self.settings.write_text('GC_LobbyGameMode { GC_LobbyManager { m_aBriefings { GC_Briefing { m_sContent "Old" } } } }')
        self.layer.write_text('''GC_LobbyGameMode : "{2000000000000000}Settings.et" {
            GC_LobbyManager { m_aBriefings { GC_Briefing { m_eAudience 3 m_iOrder 9 m_sTitle "Intel" } }
            GC_RevealBriefingScript { m_iBriefingOrder 9 m_aFactions { "FIA" } } } }''')
        result = self.review()["markdown"]
        self.assertNotIn("Old", result)
        self.assertIn("Initially hidden · On reveal → FIA", result)
        self.assertIn("(Empty tab)", result)
        self.layer.write_text(self.layer.read_text().replace("m_aBriefings {", "m_aBriefings + {"))
        self.assertIn("Old", self.review()["markdown"])

    def test_bad_emphasis_and_duplicate_order_are_flagged(self):
        self.layer.write_text('''GC_LobbyGameMode { GC_LobbyManager { m_aBriefings {
            GC_Briefing { m_sContent "<b>Keep it" }
            GC_Briefing { m_sContent "Next" }
        } } }''')
        md = self.review()["markdown"]
        self.assertIn("Check formatting", md)
        self.assertIn("Duplicate order", md)
        self.assertIn("<p>Keep it</p>", md)
        self.assertEqual(md.count("<strong>"), md.count("</strong>"))

    def test_unresolved_mode_is_explicit(self):
        self.assertIn("manually", self.review()["preview"])
        self.layer.write_text("GC_LobbyGameMode { GC_LobbyManager { m_aBriefings {} } }")
        self.assertIn("No saved briefing tabs", self.review()["preview"])
