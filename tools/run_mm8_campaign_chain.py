#!/usr/bin/env python3
"""Run MM8 campaign and original-import checkpoints in fresh headless processes."""

import argparse
from contextlib import ExitStack
from dataclasses import asdict, dataclass
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


REPO = Path(__file__).resolve().parents[1]
PROFILE_MARKER = ".codex-mm8-disposable-profile"
NATIVE_MARKER = ".enroth-mm8-profile"
CONFIG_FILE = "enroth-continuum-mm8.ini"
MOD_FLAGS = (
    "MONSTER_LOOT_REROLL", "CHEST_REROLL", "ALL_ARTIFACTS", "STORAGE", "HORSESHOE_SKILL_POINT_CHOICE",
    "VENDOR_REFRESH_ON_ENTRY", "DRAGOON_CLASS", "ENHANCED_MINOTAUR", "PRIVATE_PORTRAITS", "ARMOR_OVERRIDES",
)
CONFIGURATIONS = {
    "vanilla": (),
    "fortune-storage": ("MONSTER_LOOT_REROLL", "ALL_ARTIFACTS", "STORAGE"),
    "enhanced-minotaur": ("ENHANCED_MINOTAUR",),
    "custom-recruits": (),
}


def filters(suite, *stages):
    return tuple(f"{suite}.DISABLED_{stage}" for stage in stages)


CAMPAIGN_SUITE = "MM8FreshCampaignProfile"
OPENING = (
    filters("MM8JourneyProfile", "WriteProfile", "ContinueProfile", "VerifyRetainedProfile")
    + filters("MM8RegionalJourneyProfile", "BeginRegional", "ContinueRegional", "VerifyRegional")
    + filters("MM8DungeonJourneyProfile", "BeginDungeon", "ContinueDungeon", "VerifyDungeon")
    + filters("MM8EarlyQuestProfile", "AcceptLetter")
    + filters(CAMPAIGN_SUITE, "00_FirstBoatToRavenshore")
    + filters("MM8EarlyQuestProfile", "DeliverLetter", "TrainProgress", "VerifyProgress")
    + filters("MM8CampaignEarnedProfile", "A_BlackmailOffer", "B_BlackmailHandin", "C_BlackmailReward", "D_AlvarReport",
              "E_WitnessErrand", "F_VerifyWitnessErrand", "H_ElevenNativeOffers", "G_EarnedLessons", "I_VerifyEarnedLessons")
    + filters("MM8SystemsJourney", "A_EarnRemainsObjective", "B_WitnessRewardAndFullRefusal", "C_MakeRoomAndRecruitWitness",
              "D_CouncilMembershipCapabilityAndReward", "E_VerifyCouncilAndEnterUnlockedGuild")
)
THROUGH_EGG = filters(CAMPAIGN_SUITE, "01_MinotaurAlliance", "02_DragonEgg")
FINALE = filters(CAMPAIGN_SUITE, "06_CouncilFormed", "07_PirateKeyToRegna", "08_RegnanFleetSunk", "09_CouncilRewardAndHeartsQuest",
                 "10_FireAndAirHearts", "11_WaterAndEarthHearts", "12_ConfluxKeyAndCrystal", "13_EscatonsRiddles", "14_FourLords",
                 "15_Ending", "16_VerifyEnding")
IMPORT_OFFER = filters("MM8EarlyQuestProfile", "ImportAndAcceptLetter")[0]
IMPORT_CHAIN = filters("MM8EarlyQuestProfile", "ImportAndDeliverLetter", "ContinueImportedLetterReward", "VerifyImportedAssignment")
FORTUNE_STORAGE = filters("MM8FortuneStorageProfile", "WriteProfile", "ContinueProfile", "VerifyRetainedProfile")


@dataclass(frozen=True)
class ProfilePlan:
    name: str
    filters: tuple[str, ...]
    parent: str | None = None


def build_plan(configuration):
    if configuration not in CONFIGURATIONS:
        raise ValueError(f"Unknown MM8 configuration: {configuration}")
    plan = [ProfilePlan("campaign", OPENING + THROUGH_EGG)]
    for faction, stages in (("necromancer", ("03N_NecromancerAlliance",)), ("sun", ("03S_SunOfferAndDyson", "04S_SunAlliance"))):
        plan.append(ProfilePlan(faction, filters(CAMPAIGN_SUITE, *stages), "campaign"))
        for ally, stage in (("dragon", "05D_DragonAlliance"), ("hunter", "05H_HunterAlliance")):
            plan.append(ProfilePlan(f"{faction}-{ally}", filters(CAMPAIGN_SUITE, stage) + FINALE, faction))
    plan.extend([ProfilePlan("import-offer", (IMPORT_OFFER,)), ProfilePlan("import", IMPORT_CHAIN)])
    if configuration == "fortune-storage":
        plan.append(ProfilePlan("fortune-storage", FORTUNE_STORAGE))
    return plan


def configuration_environment(configuration, native_save_dir, ambient):
    env = {
        key: value for key, value in ambient.items()
        if not key.startswith(("GTEST_", "MM8_", "ENROTH_MM8_")) and key != "ENROTH_RECORDING_PATH"
    }
    enabled = CONFIGURATIONS[configuration]
    env.update({f"ENROTH_MM8_{flag}": "1" if flag in enabled else "0" for flag in MOD_FLAGS})
    env["ENROTH_MM8_NATIVE_SAVE_DIR"] = str(native_save_dir)
    return env


def require_file(path):
    if path.is_symlink() or not path.is_file() or path.stat().st_size == 0:
        raise ValueError(f"Expected a nonempty ordinary file: {path}")
    return path


def require_free_space(*directories):
    for directory in directories:
        if shutil.disk_usage(directory).free < 10 * 1024 ** 3:
            raise RuntimeError(f"MM8 campaign needs 10 GiB free on {directory}")


def create_profile(cleanup, temp_root, manifest, parent=None):
    profile = Path(cleanup.enter_context(tempfile.TemporaryDirectory(prefix="mm8-session-profile-", dir=temp_root)))
    (profile / PROFILE_MARKER).write_text("disposable-mm8-session-profile-v1\n", encoding="ascii")
    if manifest is not None:
        destination = profile / "mods/mm8/recruits.json"
        destination.parent.mkdir(parents=True)
        destination.write_bytes(manifest)
    if parent is not None:
        require_file(parent / "saves/save000.mm8")
        shutil.copy2(require_file(parent / NATIVE_MARKER), profile / NATIVE_MARKER)
        if (parent / CONFIG_FILE).exists():
            shutil.copy2(require_file(parent / CONFIG_FILE), profile / CONFIG_FILE)
        saves = profile / "saves"
        saves.mkdir()
        for save in (parent / "saves").iterdir():
            shutil.copy2(require_file(save), saves / save.name)
    return profile


def run_filter(args, profile, name, log, env):
    command = [
        str(args.binary), "--game", "mm8", "--headless", f"--data-path={args.data_path}", f"--test-path={args.test_path}",
        f"--mm8-disposable-profile={profile}", "--gtest_also_run_disabled_tests", f"--gtest_filter={name}",
        "--gtest_color=no", "--log-level=warning",
    ]
    try:
        with log.open("xb") as output:
            result = subprocess.run(command, env=env, stdout=output, stderr=subprocess.STDOUT, timeout=args.timeout, check=False)
    except subprocess.TimeoutExpired as error:
        raise RuntimeError(f"{name} timed out after {args.timeout} seconds. See {log}") from error
    with log.open("rb") as output:
        passed = sum(line.rstrip(b"\r\n") == b"[  PASSED  ] 1 test." for line in output)
    if result.returncode != 0 or passed != 1:
        raise RuntimeError(f"{name} did not pass exactly one test (exit {result.returncode}). See {log}")
    if name != IMPORT_OFFER:
        require_file(profile / "saves/save000.mm8")
    print(f"{log.parent.parent.name}/{log.parent.name} {name} passed", flush=True)


def run_configuration(args, configuration, output, temp_root, manifest):
    plan = build_plan(configuration)
    env = configuration_environment(configuration, args.native_save_dir, os.environ)
    output.mkdir(mode=0o700)
    (output / "plan.json").write_text(json.dumps({
        "binary": str(args.binary),
        "data_path": str(args.data_path),
        "test_path": str(args.test_path),
        "environment": {key: value for key, value in env.items() if key.startswith("ENROTH_MM8_")},
        "recruit_manifest": str(args.recruit_manifest) if manifest is not None else None,
        "profiles": [asdict(step) for step in plan],
    }, indent=2) + "\n", encoding="utf-8")

    with ExitStack() as cleanup:
        profiles = {}
        for branch in plan:
            profile = create_profile(cleanup, temp_root, manifest, profiles.get(branch.parent))
            profiles[branch.name] = profile
            logs = output / branch.name
            logs.mkdir()
            for name in branch.filters:
                require_free_space(output, temp_root)
                run_filter(args, profile, name, logs / f"{name}.log", env)


def parse_args():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, required=True, help="Existing OpenEnroth_GameTest executable")
    parser.add_argument("--data-path", type=Path, required=True, help="Original MM8 game data directory")
    parser.add_argument("--test-path", type=Path, default=REPO / "test/Data")
    parser.add_argument("--output-dir", type=Path, required=True, help="New private log directory outside the repository")
    parser.add_argument("--native-save-dir", type=Path, default=os.environ.get("ENROTH_MM8_NATIVE_SAVE_DIR"),
                        help="Read-only directory with the three owner-provided original MM8 saves")
    parser.add_argument("--recruit-manifest", type=Path, help="Standalone native-compatible custom recruits.json")
    parser.add_argument("--configuration", action="append", choices=CONFIGURATIONS, help="Repeat to select multiple. Default runs all four")
    parser.add_argument("--timeout", type=int, default=900, help="Seconds allowed per child process")
    args = parser.parse_args()
    args.configuration = list(dict.fromkeys(args.configuration or CONFIGURATIONS))
    if args.native_save_dir is None:
        parser.error("--native-save-dir or ENROTH_MM8_NATIVE_SAVE_DIR is required")
    if "custom-recruits" in args.configuration and args.recruit_manifest is None:
        parser.error("custom-recruits requires --recruit-manifest")
    if args.timeout <= 0:
        parser.error("--timeout must be positive")
    return args


def main():
    args = parse_args()
    try:
        for key in ("binary", "data_path", "test_path", "native_save_dir"):
            setattr(args, key, getattr(args, key).resolve(strict=True))
        if not args.binary.is_file() or not os.access(args.binary, os.X_OK):
            raise ValueError(f"Expected an executable GameTest binary: {args.binary}")
        for directory in (args.data_path, args.test_path, args.native_save_dir):
            if not directory.is_dir():
                raise ValueError(f"Expected a directory: {directory}")
        for slot in ("autosave.dod", "save000.dod", "save002.dod"):
            require_file(args.native_save_dir / slot)
        manifest = None
        if "custom-recruits" in args.configuration:
            path = require_file(args.recruit_manifest.absolute())
            if path.stat().st_size > 1024 * 1024:
                raise ValueError("The custom recruit manifest exceeds 1 MiB")
            manifest = path.read_bytes()
            pack = json.loads(manifest)
            if not isinstance(pack, dict) or not pack.get("definitions") or not pack.get("instances"):
                raise ValueError("The custom recruit manifest needs definitions and instances")
            args.recruit_manifest = path.resolve()
        temp_root = Path(tempfile.gettempdir()).resolve(strict=True)
        output = args.output_dir.resolve()
        if any(output.is_relative_to(path) for path in (REPO, args.data_path, args.test_path, args.native_save_dir)):
            raise ValueError("The output directory must be outside the repository and all input directories")
        require_free_space(output.parent, temp_root)
        output.mkdir(mode=0o700)
    except (OSError, RuntimeError, ValueError) as error:
        print(f"MM8 campaign stopped: {error}", file=sys.stderr, flush=True)
        return 1

    failed = False
    for configuration in args.configuration:
        try:
            run_configuration(args, configuration, output / configuration, temp_root,
                              manifest if configuration == "custom-recruits" else None)
        except (OSError, RuntimeError, ValueError) as error:
            print(f"MM8 campaign stopped in {configuration}: {error}", file=sys.stderr, flush=True)
            failed = True
    return int(failed)


if __name__ == "__main__":
    raise SystemExit(main())
