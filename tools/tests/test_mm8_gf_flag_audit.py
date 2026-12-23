import contextlib
import io
import json
from pathlib import Path
import tempfile
import unittest

from tools import mm8_gf_flag_audit as audit


class FlagAuditTest(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.config = """
class GameConfig {
    class Gameplay : public ConfigSection {
        Bool FixExample = {this, "fix_example", true, "MM8 only. "
            "Keep the sample available."};
        Bool FixTrash = {this, "fix_mm8_trash_perception", true, "MM8 only. Requires fix_mm8_event_skills."};
        Bool FixSecret = {this, "fix_mm8_secret_perception", true, "MM8 only. Requires fix_mm8_event_skills."};
        Bool FixSkills = {this, "fix_mm8_event_skills", true, "MM8 only. Enable the sample check."};
    };
    class Other {
        Bool FixOther = {this, "fix_other", false, "MM6 only."};
    };
};
"""
        self.write(audit.CONFIG, self.config)
        self.write(audit.CATALOG, "| Id | Feature |\n| P1 | Example |\n")
        self.write("src/Engine/Resources/ResourceManager.cpp", """
void Provider::open(bool mm8TrashPerception, bool mm8SecretPerception, bool mm8EventSkills) {
    _mm8TrashPerception = mm8TrashPerception && mm8EventSkills;
    _mm8SecretPerception = mm8SecretPerception && mm8EventSkills;
}
""")
        self.write("src/Engine/MM8/Fixture.cpp", """
void useFixtures() {
    resolve(gameplay.FixTrash.value());
    resolve(gameplay.FixSecret.value());
    resolve(gameplay.FixSkills.value());
}
""")
        self.write("src/Shared.cpp", """
void useFeature() {
    if (engine->gameTitle() != GameTitle::MM8)
        return;
    resolve(gameplay.FixExample.value());
}
""")
        self.test_path = "test/Tests.cpp"
        self.write(self.test_path, "".join(f"""
GAME_TEST(MM8Fixture, {member}) {{
    for (bool fixed : {{false, true}}) {{
        gameplay.{member}.setValue(fixed);
        EXPECT_EQ(observe(), fixed ? 42 : 21);
    }}
}}
""" for member in ("FixExample", "FixTrash", "FixSecret", "FixSkills")))
        self.policy = {"features": {"P1": {"default": "Enabled", "settings": {"fix_example": "true"}}}}

    def write(self, path, content):
        target = self.root / path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(content, encoding="utf-8")

    def run_audit(self):
        return audit.Audit(self.root, self.policy).run()

    def findings(self):
        return [(clause, key) for clause, key, status, _ in self.run_audit() if status == "FINDING"]

    def test_clean_source_evidence(self):
        self.assertEqual(self.findings(), [])
        off_routes = [key for clause, key, status, _ in self.run_audit() if clause == "GF-02" and status == "SOURCE"]
        self.assertEqual(len(off_routes), 4)

    def test_required_scope_catches_a_retargeted_flag(self):
        self.policy["required_scopes"] = {"fix_example": ["MM8"]}
        self.assertEqual(self.findings(), [])
        self.write(audit.CONFIG, self.config.replace('"MM8 only. "', '"MM6 only. "'))
        self.write("src/Shared.cpp", """
void useFeature() {
    if (engine->gameTitle() == GameTitle::MM6 && gameplay.FixExample.value()) use();
}
""")
        self.assertIn(("GF-07", "fix_example/scope"), self.findings())

    def test_config_scope_comments_strings_and_duplicate_keys(self):
        parsed = audit.parse_config(self.config)
        self.assertEqual(parsed[0].description, "MM8 only. Keep the sample available.")
        self.assertEqual([entry.member for entry in parsed], ["FixExample", "FixTrash", "FixSecret", "FixSkills"])
        self.write(audit.CONFIG, self.config.replace("class Gameplay : public ConfigSection {", """
    class Gameplay : public ConfigSection {
        // Bool FixComment = {this, "fix_comment", false, "MM8 only."};
        Bool FixDuplicate = {this, "fix_example", true, "MM8 only."};
"""))
        self.assertIn(("GF-02", "fix_example/key"), self.findings())

    def test_unparsed_declaration_is_an_input_error(self):
        with self.assertRaisesRegex(ValueError, "unparsed fix key"):
            audit.parse_config(self.config.replace('"fix_example", true,', '"fix_example", makeDefault(1, 2),'))

    def test_default_exception_is_specific_and_cites_decision(self):
        self.write(audit.CONFIG, self.config.replace('"fix_example", true,', '"fix_example", false,'))
        self.policy["features"]["P1"]["settings"]["fix_example"] = "false"
        self.assertIn(("GF-02", "fix_example/default=false"), self.findings())
        self.policy["exceptions"] = {
            "GF-02/fix_example/default=false": {"decision": "Fixture decision 1", "reason": "Opt-in sample"}
        }
        self.assertEqual(self.findings(), [])
        self.write(audit.CONFIG, self.config)
        self.assertIn(("GF-02", "GF-02/fix_example/default=false"), self.findings())
        self.policy["exceptions"]["GF-02/fix_example/default=false"]["decision"] = ""
        self.write(audit.POLICY, json.dumps(self.policy))
        with self.assertRaisesRegex(ValueError, "cited decision"):
            audit.load_policy(self.root / audit.POLICY)

    def test_disjoint_guards_and_unrelated_checks(self):
        cases = [
            ("if (engine->gameTitle() == GameTitle::MM8 && gameplay.FixExample.value()) use();", True),
            ("if (engine->gameTitle() != GameTitle::MM8 || gameplay.FixExample.value()) use();", True),
            ("if (engine->gameTitle() == GameTitle::MM7 || (engine->gameTitle() == GameTitle::MM8 && gameplay.FixExample.value())) use();", True),
            ("if (engine->gameTitle() == GameTitle::MM8) { use(); } resolve(gameplay.FixExample.value());", False),
            ("if (engine->gameTitle() == GameTitle::MM8 || gameplay.FixExample.value()) use();", False),
            ("if (engine->gameTitle() == GameTitle::MM8 || ready()) resolve(gameplay.FixExample.value());", False),
            ("if (engine->gameTitle() == GameTitle::MM8 || ready()) { resolve(gameplay.FixExample.value()); }", False),
            ("resolve(engine->gameTitle() == GameTitle::MM8 && ready() ? 42 : gameplay.FixExample.value());", False),
        ]
        for code, guarded in cases:
            with self.subTest(code=code):
                self.write("src/Shared.cpp", f"void useFeature() {{ {code} }}")
                self.assertEqual(("GF-07", "fix_example@src/Shared.cpp") not in self.findings(), guarded)

    def test_comments_and_literals_are_not_flags_or_title_gates(self):
        self.write("src/Shared.cpp", '''
void useFeature() {
    // if (engine->gameTitle() != GameTitle::MM8) return;
    trace("gameplay.FixComment.value()");
    resolve(gameplay.FixExample.value());
}
''')
        findings = self.findings()
        self.assertIn(("GF-07", "fix_example@src/Shared.cpp"), findings)
        self.assertNotIn(("GF-02", "FixComment"), findings)

    def test_description_and_mm7_authorization(self):
        self.write("src/Shared.cpp", """
void useFeature() {
    if (engine->gameTitle() == GameTitle::MM6) return;
    resolve(gameplay.FixExample.value());
}
""")
        self.write(audit.CONFIG, self.config.replace("MM8 only. ", "MM7 and MM8 only. ", 1))
        self.assertEqual(self.findings(), [("GF-03", "fix_example")])
        self.policy["mm7_flags"] = {"fix_example": "Fixture owner decision 2"}
        self.assertEqual(self.findings(), [])
        self.write(audit.CONFIG, self.config.replace("MM8 only. ", "", 1))
        self.assertIn(("GF-07", "fix_example/description"), self.findings())

    def test_all_three_titles_still_needs_owner_approval(self):
        self.write(audit.CONFIG, self.config.replace("MM8 only. ", "All three titles. ", 1))
        self.write("src/Shared.cpp", "void useFeature() { resolve(gameplay.FixExample.value()); }")
        self.assertEqual(audit.parse_config((self.root / audit.CONFIG).read_text())[0].titles, audit.TITLES)
        self.assertIn(("GF-03", "fix_example"), self.findings())
        self.policy["mm7_flags"] = {"fix_example": "Fixture owner decision 3"}
        self.assertEqual(self.findings(), [])

    def test_off_setting_and_assertion_need_same_test(self):
        path = self.root / self.test_path
        source = path.read_text()
        self.write(self.test_path, source.replace(
            "gameplay.FixExample.setValue(fixed);\n        EXPECT_EQ(observe(), fixed ? 42 : 21);",
            "gameplay.FixExample.setValue(true);\n        EXPECT_EQ(observe(), 42);"
        ) + """
GAME_TEST(MM8Fixture, RestoreOnly) {
    MM_AT_SCOPE_EXIT({
        gameplay.FixExample.setValue(false);
    });
    EXPECT_EQ(observe(), 42);
}
GAME_TEST(MM8Fixture, SetupOnly) {
    gameplay.FixExample.setValue(false);
}
""")
        self.assertIn(("GF-02", "fix_example/off"), self.findings())

    def test_reviewed_off_route_detects_removed_observation(self):
        self.policy["off_routes"] = {
            "fix_example": {
                "test": "MM8Fixture.FixExample",
                "setup": {"path": self.test_path, "code": "gameplay.FixExample.setValue(fixed);"},
                "checks": ["EXPECT_EQ(observe(), fixed ? 42 : 21);"],
            }
        }
        source = (self.root / self.test_path).read_text()
        self.write(self.test_path, source.replace("EXPECT_EQ(observe(), fixed ? 42 : 21);", "EXPECT_EQ(observe(), 42);", 1))
        self.assertIn(("GF-02", "fix_example/off"), self.findings())

    def test_shared_fix_needs_decision_and_live_source_anchor(self):
        self.policy["shared_fixes"] = {
            "example-unflagged-fix": {"path": "src/Shared.cpp", "code": "resolve(gameplay.FixExample.value());", "change": "Example"}
        }
        self.assertIn(("GF-03", "example-unflagged-fix"), self.findings())
        self.policy["shared_fixes"]["example-unflagged-fix"]["decision"] = "Fixture owner decision 4"
        self.assertEqual(self.findings(), [])
        self.write("src/Shared.cpp", (self.root / "src/Shared.cpp").read_text().replace("resolve", "invoke"))
        self.assertIn(("GF-03", "example-unflagged-fix"), self.findings())

    def test_catalog_default_and_dependency_drift(self):
        self.write(audit.CATALOG, "| P1 | Example |\n| P2 | Another |\n")
        path = "src/Engine/Resources/ResourceManager.cpp"
        self.write(path, (self.root / path).read_text().replace("mm8SecretPerception && mm8EventSkills", "mm8SecretPerception || mm8EventSkills"))
        self.assertEqual(self.findings(), [("GF-09", "P2"), ("GF-09", "fix_mm8_secret_perception")])
        self.policy["features"]["P1"]["settings"]["fix_example"] = "false"
        self.assertIn(("GF-09", "P1"), self.findings())

    def test_cli_table_status(self):
        self.write(audit.POLICY, json.dumps(self.policy))
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            self.assertEqual(audit.main(["--root", str(self.root)]), 0)
            self.write(audit.CATALOG, "| P2 | Missing |\n")
            self.assertEqual(audit.main(["--root", str(self.root)]), 1)
        self.assertIn("Clause | Subject | Status | Evidence", output.getvalue())
        self.assertIn("GF-09 | P2 | FINDING", output.getvalue())


if __name__ == "__main__":
    unittest.main()
