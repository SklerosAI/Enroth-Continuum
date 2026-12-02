#!/usr/bin/env python3
"""Refuse a new worktree when the applicable checkout budget is used up.

With the owner's SSD mounted, all integration and temporary worktrees share six
slots, including detached or unassigned checkouts. Without it, retain the legacy
five-per-agent check. Agent counts are informational in SSD mode.

Usage: check_worktree_budget.py --agent claude|codex
"""

import argparse
import pathlib
import subprocess
import sys


LIMIT_PER_AGENT = 5
SSD_TOTAL_LIMIT = 6
SSD_VOLUME = pathlib.Path("/Volumes/EnrothDev")
ROOT = pathlib.Path(__file__).resolve().parents[1]


def owner(branch: str) -> str | None:
    if branch.startswith("refs/heads/codex/"):
        return "codex"
    if branch.startswith("refs/heads/claude/"):
        return "claude"
    return None


def worktree_records(output: str) -> list[dict[str, str]]:
    records = []
    for block in output.strip().split("\n\n"):
        record = {}
        for line in block.splitlines():
            key, _, value = line.partition(" ")
            record[key] = value
        if "worktree" in record:
            records.append(record)
    return records


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--agent", choices=["claude", "codex"], required=True)
    args = parser.parse_args()

    result = subprocess.run(
        ["git", "-C", str(ROOT), "worktree", "list", "--porcelain"],
        capture_output=True,
        text=True,
        check=False,
    )
    if result.returncode:
        print(result.stderr.strip() or "Could not list Git worktrees.", file=sys.stderr)
        return 2
    paths = worktree_records(result.stdout)
    ssd_mode = SSD_VOLUME.is_mount() and (SSD_VOLUME / "Enroth-Continuum/tools/enroth-tools").is_dir()
    counts = {"claude": 0, "codex": 0}
    unassigned = []
    for record in paths:
        path = pathlib.Path(record["worktree"])
        if record.get("branch") == "refs/heads/master":
            continue
        assigned_owner = owner(record.get("branch", ""))
        if assigned_owner:
            counts[assigned_owner] += 1
        else:
            unassigned.append(path)
    for agent, count in counts.items():
        print(f"{agent} worktrees: {count}" + ("" if ssd_mode else f"/{LIMIT_PER_AGENT}"))
    for path in unassigned:
        print(f"unassigned worktree: {path}")
    if ssd_mode:
        print(f"Total SSD development worktrees: {len(paths)}/{SSD_TOTAL_LIMIT}")
    if (ssd_mode and len(paths) >= SSD_TOTAL_LIMIT) or (not ssd_mode and counts[args.agent] >= LIMIT_PER_AGENT):
        print("Reuse or clean up a finished worktree before creating another.", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
