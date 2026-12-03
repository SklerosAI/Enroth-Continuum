#!/usr/bin/env python3
"""Check SSD count freedom and the smaller offline checkout policy."""

import contextlib
import importlib.util
import io
from pathlib import Path
import subprocess
import sys
import unittest
from unittest.mock import patch

sys.dont_write_bytecode = True
spec = importlib.util.spec_from_file_location('worktree_budget', Path(__file__).resolve().parents[1] / 'check_worktree_budget.py')
budget = importlib.util.module_from_spec(spec)
spec.loader.exec_module(budget)


def records(count, detached=False):
    return '\n\n'.join('worktree /test/tree' + str(i) + '\n' +
                       ('detached' if detached else 'branch refs/heads/codex/lane' + str(i)) for i in range(count)) + '\n'


class WorktreeBudgetTests(unittest.TestCase):
    def invoke(self, count, ssd, detached=False, code=0):
        output = io.StringIO()
        result = subprocess.CompletedProcess([], code, records(count, detached), 'git unavailable' if code else '')
        with patch.object(sys, 'argv', ['check_worktree_budget.py', '--agent', 'codex']), \
             patch.object(Path, 'is_mount', return_value=ssd), patch.object(Path, 'is_dir', return_value=ssd), \
             patch.object(budget.subprocess, 'run', return_value=result), \
             contextlib.redirect_stdout(output), contextlib.redirect_stderr(output):
            return budget.main(), output.getvalue()

    def test_ssd_accepts_many_owned_checkouts(self):
        code, output = self.invoke(40, True)
        self.assertEqual(code, 0)
        self.assertIn('40 (no count cap within the shared 128 GB SSD budget)', output)

    def test_ssd_reports_detached_checkouts_without_a_count_cap(self):
        code, output = self.invoke(20, True, detached=True)
        self.assertEqual(code, 0)
        self.assertEqual(output.count('unassigned worktree:'), 20)

    def test_without_ssd_the_legacy_floor_still_refuses_another_checkout(self):
        self.assertEqual(self.invoke(4, False)[0], 0)
        self.assertEqual(self.invoke(5, False)[0], 1)

    def test_git_inventory_failure_is_not_a_free_slot(self):
        code, output = self.invoke(0, True, code=1)
        self.assertEqual(code, 2)
        self.assertIn('git unavailable', output)


if __name__ == '__main__':
    unittest.main()
