#!/usr/bin/env python3
"""Audit the MM8 GrayFace catalogue against acceptance records and the source tree."""

import argparse
from collections import Counter, defaultdict
from dataclasses import dataclass
import json
from pathlib import Path
import re
import sys
from urllib.parse import unquote

CATALOGUE = Path("docs/mm8-grayface-patch-reference.md")
CHECKLIST = Path("docs/mm8-full-implementation-todo.md")
EVIDENCE = Path("docs/mm8-checklist-evidence.md")
ALIASES = {"D19": "E6", "D20": "M31"}
IDS = tuple(f"{prefix}{number}" for prefix, count in
            (("S", 31), ("M", 44), ("E", 22), ("O", 39), ("K", 4), ("H", 14), ("D", 18), ("P", 17))
            for number in range(1, count + 1))
DISPOSITIONS = {"original-game bug", "patch feature", "platform replacement", "historical patch-only bug"}
ROW_ID = r"[A-Z][0-9]+"
LINK = re.compile(r"\[([^\[\]\n]+)\]\(([^()\s]+)\)")
FLAG = re.compile(r"\bfix_[a-z0-9_]+\b")
TEST_NAME = r"[A-Za-z_]\w*\.[A-Za-z_]\w*"
TEST_REF = re.compile(rf"`({TEST_NAME})`")
TEST_DECL = re.compile(r"^[ \t]*(?:GAME_TEST|UNIT_TEST|TEST|TEST_F)\s*\(\s*(\w+)\s*,\s*(\w+)\s*\)", re.M)
SOURCE_SITE = re.compile(r"(src/[\w./-]+\.(?:cpp|h))(?:[:](\d+)(?:[-–](\d+))?)?")
OUT_OF_SCOPE = {"n/a", "not ported"}
OPEN_STATUS = {"", "open", "partial", "unchecked", "differs"}


@dataclass
class Entry:
    kind: str
    disposition: str
    ours: str
    evidence: str
    change: str


def read_catalogue(text):
    entries = {}
    columns = []
    for line in text.splitlines():
        if not line.startswith("|"):
            columns = []
            continue
        cells = [cell.strip() for cell in re.split(r"(?<!\\)\|", line.strip().strip("|"))]
        if cells[0].lower() == "id":
            columns = cells if "Ours" in cells or "Disposition" in cells else []
        elif columns and re.fullmatch(ROW_ID, cells[0]):
            row_id = cells[0]
            if row_id in entries or len(cells) != len(columns):
                raise ValueError(f"duplicate or malformed catalogue row {row_id}")
            row = dict(zip(columns, cells))
            entries[row_id] = Entry(row.get("Class", "feature"), row.get("Disposition", ""),
                                    row.get("Ours", ""), row.get("Evidence", ""), row.get("Change", ""))
    return entries


def read_checklist(text):
    result = {}
    for mark, row_id in re.findall(rf"^- \[([ xX])\] \*\*GF-({ROW_ID})\*\*", text, re.M):
        if row_id in result:
            raise ValueError(f"duplicate checklist entry GF-{row_id}")
        result[row_id] = mark.lower() == "x"
    return result


def read_evidence(text):
    sections = defaultdict(list)
    parts = re.split(r"^#{1,6} (.+)\n", text, flags=re.M)
    for heading, section in zip(parts[1::2], parts[2::2]):
        if match := re.fullmatch(rf"GF-({ROW_ID})", heading.strip()):
            sections[match[1]].append(section)
    return {row_id: "\n".join(bodies) for row_id, bodies in sections.items()}


def catalogue_id(value):
    if not isinstance(value, str):
        raise ValueError("expected an evidence row ID")
    match = re.fullmatch(rf"GF-({ROW_ID})", value)
    return match[1] if match else None


def read_round(session):
    receipt_path = session.parent / "red-acceptance-batch1.json"
    plans_path = session / "agent-sol-redplan/reds.json"
    receipt = json.loads(receipt_path.read_text())
    if not isinstance(receipt["red"], list) or not isinstance(receipt["partial"], list):
        raise ValueError(f"{receipt_path.name} requires red and partial lists")
    red = {row_id for value in receipt["red"] if (row_id := catalogue_id(value))}
    partial = {row_id for item in receipt["partial"] if (row_id := catalogue_id(item[0]))}
    plans = defaultdict(list)
    for plan in json.loads(plans_path.read_text()):
        if row_id := catalogue_id(plan["row"]):
            plans[row_id].append(plan)
    bodies = defaultdict(list)
    files = sorted(session.glob("agent-*/bodies.json"))
    if not files:
        raise ValueError("no agent-*/bodies.json packages found")
    for path in files:
        for value, fields in json.loads(path.read_text()).items():
            if row_id := catalogue_id(value):
                if any(not isinstance(fields[key], str) or not fields[key].strip() for key in ("body", "red", "limits")):
                    raise ValueError(f"incomplete evidence body for GF-{row_id} in {path.parent.name}")
                bodies[row_id].append(fields)
    return red, partial, plans, bodies


def files_with_tests(root):
    paths = list((root / "test").rglob("*.cpp"))
    paths.extend(path for path in (root / "src").rglob("*.cpp") if "Tests" in path.relative_to(root).parts[:-1])
    names = set()
    for path in paths:
        text = re.sub(r"/\*.*?\*/", "", path.read_text(errors="replace"), flags=re.S)
        names.update(f"{suite}.{name}" for suite, name in TEST_DECL.findall(text))
    return names


def source_file(root, path):
    candidate = (root / path).resolve()
    relative = candidate.relative_to(root) if candidate.is_relative_to(root) else None
    if relative and relative.parts[0] == "src" and "Tests" not in relative.parts and candidate.is_file():
        return candidate
    return None


def source_link(root, label, target, require_anchor=False):
    path, _, anchor = unquote(target).partition("#")
    file = source_file(root, Path("docs") / path)
    if not file:
        return False
    if require_anchor:
        return label.strip("`").replace(r"\|", "|") in file.read_text(errors="replace")
    if not anchor:
        return True
    lines = re.fullmatch(r"L(\d+)(?:-L(\d+))?", anchor)
    return bool(lines and 1 <= int(lines[1]) <= int(lines[2] or lines[1]) <= len(file.read_text(errors="replace").splitlines()))


def source_site(root, match):
    path, start, end = match.groups()
    file = source_file(root, path)
    if not file:
        return False
    return not start or 1 <= int(start) <= int(end or start) <= len(file.read_text(errors="replace").splitlines())


def marked_items(text, label):
    for part in text.split("<br>"):
        marker = f"**{label}**"
        if marker in part:
            yield part.partition(marker)[2]


def reasons_for(root, entry, checked, notes, plans, bodies, red, partial, tests):
    problems = []
    status = entry.ours.lower()
    text = "\n".join([entry.evidence, notes] + [fields["body"] for fields in bodies])
    kind = entry.kind.lower()
    if entry.disposition not in DISPOSITIONS:
        problems.append("GF-08 missing or invalid disposition")
    if "port bug" in kind and (flags := sorted(set(FLAG.findall(f"{entry.change}\n{text}")))):
        problems.append(f"GF-04 port bug has {', '.join(flags)}")

    if status not in OUT_OF_SCOPE:
        if kind in {"data", "script"}:
            guards = list(marked_items(entry.evidence, "Original-only guard"))
            valid_guards = [source_link(root, label, link, require_anchor=True)
                            for guard in guards for label, link in LINK.findall(guard)]
            if not valid_guards or not all(valid_guards):
                problems.append("GF-05 missing exact-original patch guard")
            controls = {name for control in marked_items(entry.evidence, "Modified input") for name in TEST_REF.findall(control)}
            if not controls or not controls <= tests:
                problems.append("GF-05 missing modified-input test" + (f" ({', '.join(sorted(controls - tests))})" if controls else ""))

        witness_text = "\n".join([entry.evidence.split("<br>", 1)[0], notes] + [fields["body"] for fields in bodies])
        witnesses = {name for name in TEST_REF.findall(witness_text) if name.split(".")[1] not in {"cpp", "h", "exe", "log", "json"}}
        witnesses.update(name for plan in plans for name in plan["expect"] if re.fullmatch(TEST_NAME, name))
        if not witnesses & tests:
            missing = f" ({', '.join(sorted(witnesses))})" if witnesses else ""
            problems.append(f"GF-06 no named test resolves{missing}")
    elif not LINK.sub("", text).strip():
        problems.append("GF-10 missing explicit non-applicability evidence")

    links = [(label, link) for label, link in LINK.findall(text) if link.startswith("../src/")]
    if not (any(source_link(root, *link) for link in links)
            or any(source_site(root, match) for match in SOURCE_SITE.finditer(re.sub(LINK, "", text)))
            or any(source_site(root, match) for plan in plans for match in SOURCE_SITE.finditer(plan["mutation"]))):
        problems.append("GF-06 no source link resolves")

    if status in OPEN_STATUS:
        problems.append(f"catalogue disposition is {status or 'missing'}")
    if partial:
        problems.append("red receipt is partial")
    elif plans and not red:
        problems.append("red planned without a receipt")
    if not checked:
        problems.append("checklist unchecked" if checked is False else "missing checklist entry")
        if bodies:
            problems.append("evidence body awaits acceptance")
    return problems


def audit(root, session, ids=IDS, aliases=None):
    root = root.resolve()
    aliases = ALIASES if aliases is None else aliases
    catalogue = read_catalogue((root / CATALOGUE).read_text())
    checklist = read_checklist((root / CHECKLIST).read_text())
    notes = read_evidence((root / EVIDENCE).read_text())
    red, partial, plans, bodies = read_round(session)
    tests = files_with_tests(root)
    expected = set(ids)
    errors = [f"unexpected GF-{row_id} in {label}" for label, keys in
              (("catalogue", set(catalogue) - aliases.keys()), ("checklist", set(checklist)),
               ("red receipt", red | partial), ("red plans", set(plans)), ("bodies", set(bodies)))
              for row_id in sorted(keys - expected)]
    for alias, owner in aliases.items():
        entry, canonical = catalogue.get(alias), catalogue.get(owner)
        if not entry or not canonical or (entry.disposition, entry.ours) != (canonical.disposition, canonical.ours):
            errors.append(f"GF-{alias} must mirror GF-{owner}")

    states = {}
    for row_id in ids:
        entry = catalogue.get(row_id)
        problems = (reasons_for(root, entry, checklist.get(row_id), notes.get(row_id, ""), plans[row_id], bodies[row_id],
                                row_id in red, row_id in partial, tests) if entry else ["missing catalogue entry"])
        receipt = "red recorded" if row_id in red else "partial red" if row_id in partial else "red planned" if plans[row_id] else "no batch red"
        state = "OPEN" if problems else "CLOSED"
        detail = " / ".join(problems) if problems else ("explicit disposition" if entry.ours.lower() in OUT_OF_SCOPE else "accepted evidence resolves")
        states[row_id] = (state, receipt, detail)
    return states, errors


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo", type=Path, default=Path(__file__).resolve().parents[1])
    parser.add_argument("--session", type=Path, required=True, help="round directory containing the agents' evidence packages")
    args = parser.parse_args()
    try:
        states, errors = audit(args.repo.resolve(), args.session)
    except (OSError, ValueError, KeyError, IndexError, TypeError, AttributeError) as exc:
        print(f"Invalid ledger input: {exc}", file=sys.stderr)
        return 2
    for row_id, (state, receipt, detail) in states.items():
        print(f"GF-{row_id} | {state} | {receipt} | {detail}")
    for error in errors:
        print(f"ERROR | {error}")
    counts = Counter(state for state, _, _ in states.values())
    print(f"{len(states)} entries | {counts['CLOSED']} closed | {counts['OPEN']} open | {len(errors)} catalogue or input errors")
    return int(bool(errors or counts["OPEN"]))


if __name__ == "__main__":
    sys.exit(main())
