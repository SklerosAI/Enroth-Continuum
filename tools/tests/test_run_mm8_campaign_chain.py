import contextlib
import io
import json
import os
from pathlib import Path
import re
import tempfile
import unittest
from unittest.mock import patch

from tools import run_mm8_campaign_chain as chain


FAKE_GAME_TEST = """#!/usr/bin/env python3
import os
from pathlib import Path
import sys

flags = dict(arg.split("=", 1) for arg in sys.argv[1:] if "=" in arg)
root = Path(flags["--mm8-disposable-profile"])
name = flags["--gtest_filter"]
assert "--headless" in sys.argv
assert "--gtest_also_run_disabled_tests" in sys.argv
assert root.name.startswith("mm8-session-profile-")
assert root.stat().st_mode & 0o077 == 0
assert (root / ".codex-mm8-disposable-profile").read_text().strip() == "disposable-mm8-session-profile-v1"
assert "GTEST_FILTER" not in os.environ
assert "ENROTH_MM8_MOD_DIR" not in os.environ
assert os.environ["ENROTH_MM8_HORSESHOE_SKILL_POINT_CHOICE"] == "0"
assert len(list((root / "mods/mm8").glob("recruits.json"))) == (os.environ["EXPECT_RECRUITS"] == "1")

save = root / "saves/save000.mm8"
print(root)
print(save.read_text().strip() if save.exists() else "fresh")
if os.environ.get("FAKE_SKIP") == "1":
    print("[  PASSED  ] 0 tests.")
    print("[  SKIPPED ] 1 test.")
elif not name.endswith("ImportAndAcceptLetter"):
    save.parent.mkdir(exist_ok=True)
    save.write_text(name)
    (root / ".enroth-mm8-profile").write_text("Enroth Continuum MM8 profile v1")
    print("[  PASSED  ] 1 test.")
else:
    assert not save.exists()
    print("[  PASSED  ] 1 test.")
"""


class CampaignPlanTest(unittest.TestCase):
    def test_all_fresh_campaign_stages_and_four_ending_paths(self):
        plan = {profile.name: profile for profile in chain.build_plan("vanilla")}
        source = chain.REPO / "test/Bin/GameTest/GameTests_MM8FreshCampaignProfile.cpp"
        registered = set(re.findall(r"GAME_TEST\(MM8FreshCampaignProfile, (DISABLED_\w+)\)", source.read_text()))
        planned = {name.split(".", 1)[1] for profile in plan.values() for name in profile.filters if name.startswith("MM8FreshCampaignProfile.")}
        self.assertEqual(planned, registered)
        self.assertEqual(plan["campaign"].filters[-1], "MM8FreshCampaignProfile.DISABLED_02_DragonEgg")
        boat = plan["campaign"].filters.index("MM8FreshCampaignProfile.DISABLED_00_FirstBoatToRavenshore")
        self.assertEqual(plan["campaign"].filters[boat - 1:boat + 2:2], (
            "MM8EarlyQuestProfile.DISABLED_AcceptLetter", "MM8EarlyQuestProfile.DISABLED_DeliverLetter",
        ))
        for faction, before in (("necromancer", "03N_NecromancerAlliance"), ("sun", "04S_SunAlliance")):
            self.assertEqual(plan[faction].parent, "campaign")
            self.assertEqual(plan[faction].filters[-1], f"MM8FreshCampaignProfile.DISABLED_{before}")
            for ally, first in (("dragon", "05D_DragonAlliance"), ("hunter", "05H_HunterAlliance")):
                branch = plan[f"{faction}-{ally}"]
                self.assertEqual(branch.parent, faction)
                self.assertEqual(branch.filters[0], f"MM8FreshCampaignProfile.DISABLED_{first}")
                self.assertEqual(branch.filters[-1], "MM8FreshCampaignProfile.DISABLED_16_VerifyEnding")

    def test_import_isolated_and_mod_settings(self):
        for configuration in chain.CONFIGURATIONS:
            with self.subTest(configuration=configuration):
                plan = {profile.name: profile for profile in chain.build_plan(configuration)}
                self.assertIsNone(plan["import"].parent)
                self.assertIsNone(plan["import-offer"].parent)
                self.assertEqual(plan["import"].filters, (
                    "MM8EarlyQuestProfile.DISABLED_ImportAndDeliverLetter",
                    "MM8EarlyQuestProfile.DISABLED_ContinueImportedLetterReward",
                    "MM8EarlyQuestProfile.DISABLED_VerifyImportedAssignment",
                ))
                self.assertEqual("fortune-storage" in plan, configuration == "fortune-storage")
                env = chain.configuration_environment(configuration, "/originals", {
                    "PATH": "/bin", "GTEST_FILTER": "*", "ENROTH_MM8_MOD_DIR": "/installed", "ENROTH_RECORDING_PATH": "/installed",
                })
                self.assertEqual({flag for flag in chain.MOD_FLAGS if env[f"ENROTH_MM8_{flag}"] == "1"},
                                 set(chain.CONFIGURATIONS[configuration]))
                self.assertEqual(env["PATH"], "/bin")
                self.assertNotIn("ENROTH_RECORDING_PATH", env)
                self.assertNotIn("ENROTH_MM8_MOD_DIR", env)
                self.assertNotIn("GTEST_FILTER", env)


class CampaignFakeBinaryTest(unittest.TestCase):
    def setUp(self):
        self.root = Path(self.enterContext(tempfile.TemporaryDirectory()))
        self.binary = self.root / "Fake GameTest"
        self.binary.write_text(FAKE_GAME_TEST)
        self.binary.chmod(0o700)
        self.originals = self.root / "originals"
        self.originals.mkdir()
        for name in ("autosave.dod", "save000.dod", "save002.dod"):
            (self.originals / name).write_text("fake fixture")
        self.data = self.root / "data"
        self.data.mkdir()
        self.manifest = self.root / "recruits.json"
        self.manifest.write_text('{"definitions": [{}], "instances": [{}]}')
        self.output = self.root / "output"
        self.args = ["runner", "--binary", str(self.binary), "--data-path", str(self.data), "--test-path", str(self.data),
                     "--native-save-dir", str(self.originals), "--output-dir", str(self.output), "--recruit-manifest", str(self.manifest)]

    def test_custom_recruit_run_forks_and_keeps_exact_filter_logs(self):
        with (patch("sys.argv", self.args + ["--configuration", "custom-recruits"]),
              patch.dict(os.environ, EXPECT_RECRUITS="1", GTEST_FILTER="*", ENROTH_MM8_MOD_DIR="/installed"),
              patch.object(chain, "require_free_space"), contextlib.redirect_stdout(io.StringIO())):
            self.assertEqual(chain.main(), 0)
        output = self.output / "custom-recruits"
        plan = chain.build_plan("custom-recruits")
        self.assertEqual(len(list(output.glob("*/*.log"))), sum(len(profile.filters) for profile in plan))
        metadata = json.loads((output / "plan.json").read_text())
        self.assertEqual(metadata["recruit_manifest"], str(self.manifest.resolve()))
        last_filter = {profile.name: profile.filters[-1] for profile in plan}
        used_roots = set()
        for profile in plan:
            previous = last_filter[profile.parent] if profile.parent else "fresh"
            profile_roots = set()
            for name in profile.filters:
                root, previous_save, _ = (output / profile.name / f"{name}.log").read_text().splitlines()
                self.assertEqual(previous_save, previous)
                self.assertFalse(Path(root).exists())
                profile_roots.add(root)
                previous = name
            self.assertEqual(len(profile_roots), 1)
            self.assertTrue(used_roots.isdisjoint(profile_roots))
            used_roots.update(profile_roots)

    def test_zero_passes_stops_the_chain(self):
        with (patch("sys.argv", self.args + ["--configuration", "vanilla"]),
              patch.dict(os.environ, EXPECT_RECRUITS="0", FAKE_SKIP="1"),
              patch.object(chain, "require_free_space"), contextlib.redirect_stderr(io.StringIO()) as output):
            self.assertEqual(chain.main(), 1)
        self.assertIn("did not pass exactly one test", output.getvalue())
        self.assertEqual(len(list(self.output.glob("*/*/*.log"))), 1)


if __name__ == "__main__":
    unittest.main()
