# SPDX-License-Identifier: GPL-3.0-or-later
import unittest

from _load import load

budget = load("budget")

GOOD = """<!-- budget id=a capacity=100 margin=10 total=30 expect=fits -->
| Line | Kind | Bytes | Basis | Source | HW |
|---|---|---|---|---|---|
| x | heap | 30 | ESTIMATED | s | H2 |

<!-- budget id=b includes=a capacity=100 margin=10 total=95 expect=over -->
| Line | Kind | Bytes | Basis | Source | HW |
|---|---|---|---|---|---|
| y | stack | 65 | CALCULATED | s | - |
"""


class Budget(unittest.TestCase):
    def problems(self, old=None, new=None):
        return budget.check(GOOD if old is None else GOOD.replace(old, new, 1))[0]

    def test_good(self):
        self.assertEqual(budget.check(GOOD), ([], {"a": 30, "b": 95}))

    def test_rejects(self):
        for old, new in (("total=30", "total=31"), ("expect=fits", "expect=over"), ("ESTIMATED", "GUESSED"),
                         ("| heap |", "| misc |"), ("| H2 |", "|  |"), ("| 30 |", "| ? |"),
                         ("includes=a", "includes=zz"), ("id=b", "id=a")):
            with self.subTest(new=new):
                self.assertTrue(self.problems(old, new))

    def test_no_table(self):
        self.assertTrue(budget.check("# nothing")[0])

    def test_repository_document(self):
        with open(budget.DOCUMENT, encoding="utf-8") as f:
            problems, totals = budget.check(f.read())
        self.assertEqual(problems, [])
        self.assertEqual(set(totals), {"ride", "ride-radio-linked", "ride-routing", "radio-peak", "psram", "flash"})


if __name__ == "__main__":
    unittest.main()
