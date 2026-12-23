import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import mm8_gf_ledger as ledger


class GrayFaceLedgerTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name) / "repo"
        self.session = Path(temp.name) / "round" / "session"
        self.write(self.session.parent / "red-acceptance-batch1.json", {"red": [], "partial": []})
        self.write(self.session / "agent-sol-redplan/reds.json", [])
        self.write(self.session / "agent-example/bodies.json", {})
        self.write(self.root / ledger.EVIDENCE, "# Evidence\n")
        self.write(self.root / "src/Room.cpp", "bool recognized = original == expected;\n")
        self.write(self.root / "test/Room.cpp", "GAME_TEST(Room, Opens) {}\n")
        self.write(self.root / "src/Room/Tests/Room_ut.cpp", "UNIT_TEST(RoomData, KeepsModified) {}\n")

    def write(self, path, value):
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(value if isinstance(value, str) else json.dumps(value))

    def catalogue(self, rows, checked=None):
        lines = ["| Id | Bug | Class | Disposition | Ours | Evidence |", "| --- | --- | --- | --- | --- | --- |"]
        checkboxes = []
        for row, fields in rows.items():
            values = ["engine", "original-game bug", "shared", "[Source](../src/Room.cpp#L1) `Room.Opens`"]
            for index, field in fields.items():
                values[index] = field
            lines.append("| " + " | ".join([row, "Example"] + values) + " |")
            mark = "x" if checked is None or row in checked else " "
            if row not in ledger.ALIASES:
                checkboxes.append(f"- [{mark}] **GF-{row}** Assess room")
        self.write(self.root / ledger.CATALOGUE, "\n".join(lines) + "\n")
        self.write(self.root / ledger.CHECKLIST, "\n".join(checkboxes) + "\n")

    def audit(self, *rows):
        states, errors = ledger.audit(self.root, self.session, ids=rows, aliases={})
        self.assertEqual(errors, [])
        return states

    def test_receipt_and_body_do_not_accept_an_unchecked_row(self):
        self.catalogue({"S1": {}, "S2": {2: "unchecked"}}, checked={"S1"})
        self.write(self.session.parent / "red-acceptance-batch1.json", {"red": ["GF-S2"], "partial": []})
        self.write(self.session / "agent-example/bodies.json",
                   {"GF-S2": {"body": "The door opened.", "red": "Opening was refused.", "limits": "One door."}})
        states = self.audit("S1", "S2")
        self.assertEqual(states["S1"][0], "CLOSED")
        self.assertEqual(states["S2"][:2], ("OPEN", "red recorded"))
        self.assertIn("catalogue disposition is unchecked", states["S2"][2])
        self.assertIn("evidence body awaits acceptance", states["S2"][2])

    def test_plan_resolves_a_source_and_test_and_partial_red_stays_open(self):
        self.catalogue({"S1": {3: ""}}, checked=set())
        self.write(self.session / "agent-sol-redplan/reds.json",
                   [{"row": "GF-S1", "mutation": "src/Room.cpp:1", "expect": ["Room.Opens"]}])
        self.write(self.session.parent / "red-acceptance-batch1.json", {"red": [], "partial": [["GF-S1", 1, 2]]})
        state = self.audit("S1")["S1"]
        self.assertEqual(state, ("OPEN", "partial red", "red receipt is partial / checklist unchecked"))
        self.write(self.session.parent / "red-acceptance-batch1.json", {"red": [], "partial": []})
        self.assertIn("red planned without a receipt", self.audit("S1")["S1"][2])
        self.catalogue({"S1": {3: ""}})
        self.assertEqual(self.audit("S1")["S1"][0], "OPEN")

    def test_port_bug_flag_and_missing_disposition_are_rejected(self):
        self.catalogue({"S1": {0: "port bug"}, "S2": {0: "port bug (MM8-Rel.exe already right)", 1: ""}})
        self.write(self.root / ledger.EVIDENCE, "### GF-S2\nThe linked behavior uses `gameplay.fix_room`.\n")
        states = self.audit("S1", "S2")
        self.assertEqual(states["S1"][0], "CLOSED")
        self.assertIn("GF-04 port bug has fix_room", states["S2"][2])
        self.assertIn("GF-08 missing or invalid disposition", states["S2"][2])

    def test_overlay_needs_both_a_live_original_guard_and_modified_file_control(self):
        binding = ("[Source](../src/Room.cpp) `Room.Opens`"
                   " <br> **Original-only guard** [`original == expected`](../src/Room.cpp)"
                   " <br> **Modified input** `RoomData.KeepsModified`.")
        self.catalogue({"D1": {0: "data", 3: binding}, "D2": {0: "script"}})
        states = self.audit("D1", "D2")
        self.assertEqual(states["D1"][0], "CLOSED")
        self.assertIn("GF-05 missing modified-input test", states["D2"][2])
        self.write(self.root / "src/Room.cpp", "bool recognized = true;\n")
        self.write(self.root / "src/Room/Tests/Room_ut.cpp", "UNIT_TEST(RoomData, RecognizesNative) {}\n")
        state = self.audit("D1", "D2")["D1"]
        self.assertIn("GF-05 missing exact-original patch guard", state[2])
        self.assertIn("GF-05 missing modified-input test (RoomData.KeepsModified)", state[2])

    def test_source_and_test_must_resolve_in_the_expected_trees(self):
        self.catalogue({"S1": {3: "[Broken](../src/Room.cpp#L3) `Room.Missing`"},
                        "S2": {2: "n/a", 3: "The retired Windows path has no counterpart. [Source](../src/Room.cpp)"},
                        "S3": {2: "n/a", 3: ""}})
        self.write(self.root / "src/Room.cpp", "GAME_TEST(Room, Missing) {}\n")
        states = self.audit("S1", "S2", "S3")
        self.assertIn("GF-06 no named test resolves (Room.Missing)", states["S1"][2])
        self.assertIn("GF-06 no source link resolves", states["S1"][2])
        self.assertEqual(states["S2"][0], "CLOSED")
        self.assertIn("missing explicit non-applicability evidence", states["S3"][2])

    def test_duplicate_catalogue_id_and_missing_checklist_are_detected(self):
        self.catalogue({"S1": {}})
        path = self.root / ledger.CATALOGUE
        text = path.read_text()
        path.write_text(text + text.splitlines()[-1] + "\n")
        with self.assertRaisesRegex(ValueError, "duplicate or malformed catalogue row S1"):
            self.audit("S1")
        path.write_text(text)
        self.write(self.root / ledger.CHECKLIST, "")
        self.assertIn("missing checklist entry", self.audit("S1")["S1"][2])

    def test_main_checks_all_189_and_returns_nonzero_until_closed(self):
        rows = dict.fromkeys((*ledger.IDS, *ledger.ALIASES), {})
        command = [sys.executable, ledger.__file__, "--repo", str(self.root), "--session", str(self.session)]
        for checked, code, count in [(set(ledger.IDS) - {"P17"}, 1, "188 closed | 1 open"), (set(ledger.IDS), 0, "189 closed | 0 open")]:
            self.catalogue(rows, checked)
            result = subprocess.run(command, capture_output=True, text=True, check=False)
            self.assertEqual(result.returncode, code, result.stderr)
            self.assertEqual(len([line for line in result.stdout.splitlines() if line.startswith("GF-")]), 189)
            self.assertIn(count, result.stdout)


if __name__ == "__main__":
    unittest.main()
