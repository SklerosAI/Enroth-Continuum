#!/usr/bin/env python3
"""Audit source evidence for MM8 GrayFace flag policy.

Run from any directory with --root pointing to the checkout. The adjacent
JSON records decisions and reviewed evidence that needs human interpretation.
An off-route is source evidence and still needs an actual game-test run.
"""
import argparse
from collections import Counter, defaultdict
from dataclasses import dataclass
import json
from pathlib import Path
import re
import sys


TITLES = frozenset({"MM6", "MM7", "MM8"})
CONFIG = "src/Application/GameConfig.h"
CATALOG = "docs/mm8-grayface-patch-reference.md"
POLICY = "tools/mm8_gf_flag_allowlist.json"
MEMBER = r"\b(Fix\w+)\s*\.\s*value\s*\(\s*\)"
KEY = r"fix_[a-z0-9_]+"
STRING = r'"(?:\\.|[^"\\])*"'
LEXEME = re.compile(r'//[^\n]*|/\*[\s\S]*?\*/|' + STRING + r"|'(?:\\.|[^'\\\n])*'")
ENTRY = re.compile(
    rf'\b(\w+)\s+(\w+)\s*=\s*\{{\s*this\s*,\s*"([^"]+)"\s*,\s*([^,]+),'
    rf'\s*((?:{STRING}\s*)+)\}}\s*;'
)
TEST = re.compile(r"\b(?:GAME_TEST|UNIT_TEST|TEST|TEST_F)\s*\(\s*(\w+)\s*,\s*(\w+)\s*\)\s*\{")
ASSERTION = r"\b(?:ASSERT|EXPECT)_[A-Z_]+\s*\("
COMPARE_TITLE = re.compile(r"(?:[\w.>\-]*gameTitle\(\)|_?gameTitle|_?title)\s*(==|!=)\s*GameTitle::(MM[678])")
TITLE_PREFIX = re.compile(r"(?:^|\.\s+(?:Applies to )?)(MM[678](?:\s*(?:/|,\s*(?:and\s+)?|and)\s*MM[678])*)(?:\s+only)?[.]")
ALL_TITLES = re.compile(r"(?:^|\.\s+)All three titles\.")
B26 = {
    "fix_mm8_trash_perception": "_mm8TrashPerception = mm8TrashPerception && mm8EventSkills;",
    "fix_mm8_secret_perception": "_mm8SecretPerception = mm8SecretPerception && mm8EventSkills;",
}


@dataclass(frozen=True)
class Entry:
    member: str
    key: str
    default: str
    description: str
    line: int
    titles: frozenset


def blank(match):
    return re.sub(r"[^\n]", " ", match[0])


def strip_cpp(source, keep_literals=False):
    return LEXEME.sub(lambda m: m[0] if keep_literals and not m[0].startswith("/") else blank(m), source)


def line_at(source, offset):
    return source.count("\n", 0, offset) + 1


def parse_config(source, gameplay_only=True):
    source = strip_cpp(source, keep_literals=True)
    code = strip_cpp(source)
    section = re.search(r"\b(?:class|struct)\s+Gameplay\b[^;{]*\{", code)
    if not section:
        raise ValueError(f"{CONFIG} has no recognizable Gameplay section")
    beginning = section.end()
    ending = paired_delimiters(code).get(beginning - 1)
    if ending is None:
        raise ValueError(f"{CONFIG} has an unclosed Gameplay section")
    entries = []
    parsed_entries = list(ENTRY.finditer(source))
    for match in parsed_entries:
        kind, member, key, default, strings = match.groups()
        if key.startswith("fix_") and (kind != "Bool" or not re.fullmatch(KEY, key)):
            raise ValueError(f"{CONFIG} has unsupported fix entry {member}")
        description = "".join(s[1:-1] for s in re.findall(STRING, strings))
        scope = TITLE_PREFIX.search(description)
        if ALL_TITLES.search(description):
            titles = TITLES
        elif scope:
            titles = frozenset(re.findall(r"MM[678]", scope[1]))
        else:
            titles = frozenset()
        if not gameplay_only or beginning <= match.start() < ending:
            entries.append(Entry(member, key, default.strip(), description, line_at(source, match.start()), titles))
    for match in re.finditer(r'"(fix_\w+)"\s*,', source[beginning:ending]):
        offset = beginning + match.start()
        if not any(match.start() <= offset < match.end() for match in parsed_entries):
            raise ValueError(f"{CONFIG}:{line_at(source, offset)} has an unparsed fix key")
    return entries


def paired_delimiters(code):
    stack = []
    pairs = {}
    for match in re.finditer(r"[(){}\[\]]", code):
        token = match[0]
        if token in "({[":
            stack.append(match)
        elif stack and {"(": ")", "{": "}", "[": "]"}[stack[-1][0]] == token:
            pairs[stack.pop().start()] = match.start()
    return pairs


def title_constraint(expression, truth=True):
    expression = expression.strip()
    pairs = paired_delimiters(expression)
    if pairs.get(0) == len(expression) - 1 and expression.startswith("("):
        return title_constraint(expression[1:-1], truth)
    for operator in (r"\|\|", "&&"):
        cuts = [m.start() for m in re.finditer(operator, expression)
                if not any(start < m.start() < end for start, end in pairs.items())]
        if cuts:
            starts = [0] + [cut + 2 for cut in cuts]
            children = [title_constraint(expression[start:end], truth)
                        for start, end in zip(starts, cuts + [len(expression)])]
            if (operator == "&&") == truth:
                return TITLES.intersection(*children)
            return frozenset().union(*children)
    comparison = COMPARE_TITLE.fullmatch(expression)
    if comparison:
        titles = frozenset({comparison[2]})
        return titles if (comparison[1] == "==") == truth else TITLES - titles
    return TITLES


def following_statement(code, offset, pairs):
    start = re.match(r"\s*", code[offset:]).end() + offset
    if code[start:start + 1] == "{" and start in pairs:
        return start + 1, pairs[start], pairs[start] + 1
    cursor = start
    while cursor < len(code) and code[cursor] not in ";{}":
        cursor = pairs.get(cursor, cursor) + 1
    return start, cursor, cursor + 1


def branch_guards(code, pairs):
    for match in re.finditer(r"\bif\s*\(", code):
        opening = match.end() - 1
        if opening not in pairs:
            continue
        closing = pairs[opening]
        condition = code[opening + 1:closing]
        positive = title_constraint(condition)
        negative = title_constraint(condition, False)
        start, end, after = following_statement(code, closing + 1, pairs)
        if positive != TITLES:
            yield start, end, positive
        otherwise = re.match(r"\s*else\b", code[after:])
        if otherwise and negative != TITLES:
            start_else, end_else, _ = following_statement(code, after + otherwise.end(), pairs)
            yield start_else, end_else, negative
        if negative != TITLES and re.fullmatch(r"\s*return\b[^;{}]*;?\s*", code[start:end]):
            enclosing = [right for left, right in pairs.items() if left < opening < right and code[left] == "{"]
            previous = code[max(code.rfind(c, 0, match.start()) for c in ";{}") + 1:match.start()]
            if enclosing and not previous.strip():
                boundary = re.search(r"\b(?:case|default)\b[^;{}]*:", code[after:min(enclosing)])
                yield after, after + boundary.start() if boundary else min(enclosing), negative


def local_title_constraint(code, position):
    start = max(code.rfind(delimiter, 0, position) for delimiter in ";{}") + 1
    end = min((index for c in ";{}" if (index := code.find(c, position)) >= 0), default=len(code))
    return operand_constraint(code[start:end], position - start)


def operand_constraint(expression, position):
    pairs = paired_delimiters(expression)
    for operator in (r",|(?<![=!<>])=(?!=)", r"\?", r"\|\|", "&&"):
        cuts = [match.span() for match in re.finditer(operator, expression)
                if not any(start < match.start() < end for start, end in pairs.items())]
        if not cuts:
            continue
        if operator == r"\?":
            condition_end = cuts[0][0]
            if position < condition_end:
                return operand_constraint(expression[:condition_end], position)
            return TITLES
        starts = [0] + [end for _, end in cuts]
        ends = [start for start, _ in cuts] + [len(expression)]
        scope = TITLES
        for start, end in zip(starts, ends):
            term = expression[start:end]
            if start <= position <= end:
                return scope & operand_constraint(term, position - start)
            if operator in (r"\|\|", "&&") and "?" not in term:
                scope &= title_constraint(re.sub(r"^\s*return\b", "", term), operator == "&&")
    for start, end in sorted(pairs.items()):
        if start < position < end and expression[start] == "(":
            return operand_constraint(expression[start + 1:end], position - start - 1)
    return TITLES


def file_titles(path):
    parts = Path(path).parts
    for part in parts[1:]:
        match = re.fullmatch(r"MM[678]", part)
        if match:
            return frozenset({match[0]})
    if path.startswith("src/GUI/UI/") and parts[-1] != "MM7SessionMods.cpp":
        match = re.match(r"(MM[68])[A-Z]", parts[-1])
        if match:
            return frozenset({match[1]})
    return TITLES


def source_files(root, directory):
    for path in sorted((root / directory).rglob("*")):
        if path.suffix in {".cpp", ".h", ".cc", ".hpp", ".inl"} and path.is_file():
            yield path.relative_to(root).as_posix(), path.read_text(encoding="utf-8", errors="replace")


def test_cases(path, source):
    code = strip_cpp(source)
    pairs = paired_delimiters(code)
    for match in TEST.finditer(code):
        end = pairs.get(match.end() - 1)
        if end is not None:
            yield f"{match[1]}.{match[2]}", path, line_at(code, match.start()), source[match.end():end]


def off_route_signal(body, entry):
    if entry.member not in body and entry.key not in body:
        return None
    source = strip_cpp(body, keep_literals=True)
    code = strip_cpp(body)
    aliases = re.findall(rf"\bauto\s*&\s*(\w+)\s*=\s*[^;]*\b{entry.member}\s*;", code)
    member = "|".join([entry.member] + aliases)
    direct = rf'\b(?:{member})\s*\.\s*setValue\(\s*(\w+)\s*\)'
    dynamic = rf'entry\(\s*"{entry.key}"\s*\)\s*->\s*setString\(\s*"(false)"\s*\)'
    pairs = paired_delimiters(code)
    restorations = [match.span()[1] - 1 for match in re.finditer(r"MM_AT_SCOPE_EXIT\s*\(", code)]
    for write in re.finditer(f"{direct}|{dynamic}", source):
        if any(start < write.start() < pairs.get(start, start) for start in restorations):
            continue
        value = write[1] or write[2]
        tail = code[write.end():]
        if not re.search(ASSERTION, tail):
            continue
        if value == "false":
            return "off write and later assertion"
        domain = re.search(rf"\bbool\s+{value}\s*:\s*\{{\s*(?:false\s*,\s*true|true\s*,\s*false)\s*\}}", code[:write.start()])
        if domain:
            expected = re.search(rf"{ASSERTION}[^;]*\b{value}\s*\?", tail)
            conditional = re.search(
                rf"\bif\s*\(\s*(?:!\s*{value}\s*\)\s*\{{?\s*{ASSERTION}|"
                rf"{value}\s*\)\s*\{{[^{{}}]*\}}\s*else\s*\{{?\s*{ASSERTION})", tail
            )
            if expected or conditional:
                return "both values and a policy-dependent expectation"
    return None


class Audit:
    def __init__(self, root, policy):
        self.root = root
        self.policy = policy
        self.rows = []
        self.used_exceptions = set()

    def row(self, clause, subject, status, evidence):
        self.rows.append((clause, subject, status, evidence))

    def finding(self, clause, subject, evidence):
        key = f"{clause}/{subject}"
        exception = self.policy.get("exceptions", {}).get(key)
        if exception:
            self.used_exceptions.add(key)
            self.row(clause, subject, "EXCEPTION", f"{evidence} [{exception['decision']}] {exception['reason']}")
        else:
            self.row(clause, subject, "FINDING", evidence)

    def anchor(self, record):
        path = record["path"]
        needle = " ".join(record["code"].split())
        if not (self.root / path).is_file():
            return None
        source = strip_cpp((self.root / path).read_text(encoding="utf-8"), keep_literals=True)
        pattern = r"\s+".join(re.escape(word) for word in needle.split())
        matches = list(re.finditer(pattern, source))
        if not matches or len(matches) != record.get("count", 1):
            return None
        return ", ".join(f"{path}:{line_at(source, match.start())}" for match in matches)

    def reviewed_gates(self):
        gates = {}
        for record in self.policy.get("reviewed_gates", []):
            read = self.anchor(record["read"])
            gate = self.anchor(record["gate"])
            subject = f"{record['flag']}@{record['read']['path']}"
            if read and gate:
                gates[(record["flag"], read)] = (frozenset(record["titles"]), gate)
            else:
                self.finding("GF-07", subject, "Review the indirect read and its gate anchors")
        return gates

    def run(self):
        config = (self.root / CONFIG).read_text(encoding="utf-8")
        entries = parse_config(config)
        flags = {entry.member: entry for entry in entries if entry.key.startswith("fix_")}
        if not flags:
            raise ValueError(f"{CONFIG} has no fix entries")
        by_key = {entry.key: entry for entry in entries}
        defaults = Counter(entry.key for entry in entries)
        read_scopes = defaultdict(list)
        tests = {}
        reviewed_gates = self.reviewed_gates()

        for path, source in source_files(self.root, "src"):
            if path == CONFIG:
                continue
            if "/Tests/" in path or path.endswith("_ut.cpp"):
                tests.update({case[0]: case for case in test_cases(path, source)})
                continue
            code = strip_cpp(source)
            literals = strip_cpp(source, keep_literals=True)
            reads = [(m.start(), m[1]) for m in re.finditer(MEMBER, code)]
            reads.extend((m.start(), by_key[m[1]].member if m[1] in by_key else m[1])
                         for m in re.finditer(rf'\bgameplay\s*(?:\.|->)\s*entry\(\s*"({KEY})"\s*\)', literals))
            if not reads:
                continue
            pairs = paired_delimiters(code)
            guards = list(branch_guards(code, pairs))
            for position, member in reads:
                if member not in flags:
                    self.finding("GF-02", member, f"Unknown fix read at {path}:{line_at(code, position)}")
                    continue
                flag = flags[member]
                scopes = [titles for start, end, titles in guards if start <= position < end]
                scope = file_titles(path).intersection(local_title_constraint(code, position), *scopes)
                location = f"{path}:{line_at(code, position)}"
                key = f"{flag.key}@{path}"
                gate = reviewed_gates.pop((flag.key, location), None)
                if gate:
                    scope = gate[0]
                    location += f" via {gate[1]}"
                read_scopes[flag.key].append((scope, location, key))

        for (flag, location) in reviewed_gates:
            self.finding("GF-07", flag, f"{location} no longer identifies the reviewed read")
        for path, source in source_files(self.root, "test"):
            tests.update({case[0]: case for case in test_cases(path, source)})
        mm8_tests = {name: case for name, case in tests.items() if name.startswith("MM8")}
        approvals = self.policy.get("mm7_flags", {})
        required_scopes = self.policy.get("required_scopes", {})
        scope_decisions = self.policy.get("scope_decisions", {})
        for key in sorted(required_scopes.keys() - {flag.key for flag in flags.values()}):
            self.finding("GF-07", f"{key}/scope", "Required scoped flag is missing")
        for entry in sorted(flags.values(), key=lambda flag: flag.key):
            key = entry.key
            scope_records = read_scopes[key]
            location = f"{CONFIG}:{entry.line}"
            if defaults[key] != 1 or sum(flag.key == key for flag in flags.values()) != 1:
                self.finding("GF-02", f"{key}/key", f"{location} registers {defaults[key]} entries under this key")
            if entry.default != "true":
                self.finding("GF-02", f"{key}/default={entry.default}", location)
            else:
                self.row("GF-02", f"{key}/default", "OK", f"true at {location}")
            if not entry.titles:
                self.finding("GF-07", f"{key}/description", f"{location} needs an explicit title list")
            if not scope_records:
                self.finding("GF-07", f"{key}/read", "No production read located")
            for scope, site, site_key in scope_records:
                expected = entry.titles
                if not scope or (expected and not scope <= expected):
                    self.finding("GF-07", site_key, f"{site} scope {'/'.join(sorted(scope)) or 'empty'} differs from description")
                elif scope == TITLES:
                    decision = approvals.get(key)
                    inherited = self.policy.get("inherited_mm7_flags", {}).get(key)
                    if (decision or inherited) and expected == TITLES:
                        decision = decision or inherited
                        self.row("GF-07", key, "DECIDED", f"{site} applies to all three titles [{decision}]")
                    else:
                        self.finding("GF-07", site_key, f"{site} has no recognized title check")
                else:
                    status = "REVIEWED" if " via " in site else "OK"
                    self.row("GF-07", key, status, f"{site} supports {'/'.join(sorted(scope))}")
            possible = frozenset().union(*(scope for scope, _, _ in scope_records))
            if key in required_scopes:
                required = frozenset(required_scopes[key])
                if possible != required or entry.titles != required:
                    self.finding("GF-07", f"{key}/scope",
                                 f"Expected {'/'.join(sorted(required))} scope in both config and production reads")
                elif decision := scope_decisions.get(key):
                    self.row("GF-07", f"{key}/scope", "DECIDED", decision)
            if "MM7" in possible:
                approval = approvals.get(key)
                if approval:
                    self.row("GF-03", key, "DECIDED", approval)
                elif inherited := self.policy.get("inherited_mm7_flags", {}).get(key):
                    self.row("GF-03", key, "INHERITED", inherited)
                else:
                    self.finding("GF-03", key, "MM7 is in the possible read scope. Separate owner decision required")
            else:
                self.row("GF-03", key, "SCOPED", f"Read sites restrict this flag to {'/'.join(sorted(possible)) or 'no recognized titles'}")
            if "MM8" in possible:
                self.off_route(entry, mm8_tests)

        for fix, record in self.policy.get("shared_fixes", {}).items():
            location = self.anchor(record)
            decision = record.get("decision")
            if not location or not decision:
                self.finding("GF-03", fix, f"{location or record['path']} | {record['change']} | " +
                             ("Review source anchor" if not location else "Separate owner decision required"))
            else:
                self.row("GF-03", fix, "DECIDED", f"{location} | {record['change']} [{decision}]")
        self.features({entry.key: entry for entry in parse_config(config, gameplay_only=False)}, tests)
        for effect, record in self.policy.get("effects", {}).items():
            case = tests.get(record["test"])
            if case and all(" ".join(check.split()) in " ".join(strip_cpp(case[3], keep_literals=True).split())
                            for check in record["checks"]):
                self.row("GF-07", effect, "REVIEWED", f"{case[0]} {case[1]}:{case[2]}")
            else:
                self.finding("GF-07", effect, "Missing persistence or campaign witness")
        for key in sorted(set(self.policy.get("exceptions", {})) - self.used_exceptions):
            self.row(key.split("/")[0], key, "FINDING", "Unused exception")
        return self.rows

    def off_route(self, entry, tests):
        key = entry.key
        reviewed = self.policy.get("off_routes", {}).get(key)
        if reviewed:
            case = tests.get(reviewed["test"])
            setup = self.anchor(reviewed["setup"])
            case_code = " ".join(strip_cpp(case[3], keep_literals=True).split()) if case else ""
            checks = reviewed["checks"]
            observations = [self.anchor(record) for record in reviewed.get("observations", [])]
            if case and setup and None not in observations and checks and all(" ".join(code.split()) in case_code for code in checks):
                evidence = f"{case[0]} {case[1]}:{case[2]} via {setup}"
                if observations:
                    evidence += " observing " + ", ".join(observations)
                self.row("GF-02", f"{key}/off", "REVIEWED", evidence)
                return
            self.finding("GF-02", f"{key}/off", f"Review the setup or observation for {reviewed['test']}")
            return
        candidates = [(signal, f"{name} {path}:{line}") for name, path, line, body in tests.values()
                      if (signal := off_route_signal(body, entry))]
        if candidates:
            signals = [location for signal, location in candidates if signal.startswith("both values")]
            if signals:
                self.row("GF-02", f"{key}/off", "SOURCE", signals[0])
            else:
                self.finding("GF-02", f"{key}/off", f"Review vanilla expectation in {candidates[0][1]}")
        else:
            self.finding("GF-02", f"{key}/off", "No MM8 off-route comparison located")

    def features(self, entries, tests):
        catalog = (self.root / CATALOG).read_text(encoding="utf-8")
        ids = re.findall(r"^\| (P\d+) \|", catalog, re.MULTILINE)
        if not ids:
            raise ValueError(f"{CATALOG} has no recognizable P rows")
        features = self.policy.get("features", {})
        for feature in ids:
            record = features.get(feature)
            if not record or not record.get("default"):
                self.finding("GF-09", feature, "Missing stated default")
                continue
            problems = [f"{key} expected {default}" for key, default in record.get("settings", {}).items()
                        if key not in entries or entries[key].default != default]
            anchors = [self.anchor(anchor) for anchor in record.get("anchors", [])]
            if None in anchors:
                problems.append("Review feature source anchor")
            feature_test = record.get("test")
            if feature_test:
                case = tests.get(feature_test)
                if case:
                    anchors.append(f"{case[0]} {case[1]}:{case[2]}")
                else:
                    problems.append(f"Missing feature test {feature_test}")
            if not (record.get("settings") or anchors):
                problems.append("No source for the stated default")
            if record.get("open"):
                problems.append(record["open"])
            settings = [f"{key}={entries[key].default} {CONFIG}:{entries[key].line}"
                        for key in record.get("settings", {}) if key in entries]
            evidence = " | ".join([record["default"]] + settings + [anchor for anchor in anchors if anchor] + problems)
            if problems:
                self.finding("GF-09", feature, evidence)
            else:
                self.row("GF-09", feature, "OK", evidence)
        for feature in sorted(features.keys() - set(ids)):
            self.finding("GF-09", feature, "Feature absent from catalog")
        for key, assignment in B26.items():
            dependency = "fix_mm8_event_skills"
            location = self.anchor({"path": "src/Engine/Resources/ResourceManager.cpp", "code": assignment})
            if location and key in entries and dependency in entries and dependency in entries[key].description:
                self.row("GF-09", key, "OK", f"{location} requires {dependency} [2026-12-22 B26]")
            else:
                self.finding("GF-09", key, f"Missing documented or enforced B26 dependency on {dependency}")


def load_policy(path):
    policy = json.loads(path.read_text(encoding="utf-8"))
    for subject, record in policy.get("exceptions", {}).items():
        if not record["decision"].strip() or not record["reason"].strip():
            raise ValueError(f"{subject} needs a cited decision and reason")
    return policy


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[1])
    parser.add_argument("--allowlist", type=Path, help=f"Decision file relative to --root. Defaults to {POLICY}")
    args = parser.parse_args(argv)
    try:
        policy = load_policy(args.root / (args.allowlist or POLICY))
        rows = Audit(args.root, policy).run()
    except (OSError, ValueError, KeyError, TypeError) as error:
        print(f"Audit input error: {error}", file=sys.stderr)
        return 2
    print("Clause | Subject | Status | Evidence")
    for row in rows:
        print(" | ".join(row))
    counts = Counter(row[2] for row in rows)
    print("Totals | " + " | ".join(f"{status} {count}" for status, count in sorted(counts.items())))
    return int(bool(counts["FINDING"]))


if __name__ == "__main__":
    sys.exit(main())
