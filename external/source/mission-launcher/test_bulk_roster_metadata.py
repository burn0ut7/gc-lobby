import unittest

from bulk_roster_metadata import Factions, combine, match_layer_sequences, overlay, properties


class BulkRosterTests(unittest.TestCase):
    def test_append_to_inherited_roster(self):
        inherited = {'slots': ('AAAAAAAAAAAAAAAA',)}
        placed = properties(' m_aUnitPrefabSlots +{\n  "{BBBBBBBBBBBBBBBB}Units/Medic.et"\n }\n m_iGC_CallsignSquad "0"')
        effective = combine(inherited, placed)
        self.assertEqual(effective['slots'], ('AAAAAAAAAAAAAAAA', 'BBBBBBBBBBBBBBBB'))
        self.assertEqual(effective['m_iGC_CallsignSquad'], '0')

    def test_table_patch_and_empty_component(self):
        factions = object.__new__(Factions)
        factions.strings, factions.folded = {}, {}
        base = {'format': '%1%2 %3', 'Company': {'c': '2'}, 'Platoon': {'p': '1'}, 'Squad': {'a': 'HQ', 'b': 'Alpha'}}
        patched = overlay(base, {'Platoon': {'p': ''}, 'Squad': {'b': None}})
        self.assertEqual(factions.label(patched, ['0', '0', '1']), '2 Alpha')
        self.assertEqual(factions.label(patched, ['0', '0', '2']), '2 2')
        self.assertEqual(base['Platoon']['p'], '1')
        self.assertEqual(factions.label(base, ['', '0', '1']), '')

    def test_adjacent_layers_share_identical_anonymous_loadouts(self):
        a, b = 'AAAAAAAAAAAAAAAA', 'BBBBBBBBBBBBBBBB'
        rows = {('', (a,)): [('west', {'position': (0, 0)}), ('east', {'position': (1, 0)})],
                ('HQ', (b,)): [('east', {'position': (0, 0)})]}
        groups = {('f', name): [(None, {'m_sPrefab': '{' + guid + '}Units/Test.et'})]
                  for name, guid in [('Group 1', a), ('HQ', b), ('Group 3', a)]}
        matches = match_layer_sequences(rows, groups)
        self.assertEqual(matches['f', 'Group 3'][0][0], 'east')
        self.assertFalse(matches['f', 'Group 1'])
