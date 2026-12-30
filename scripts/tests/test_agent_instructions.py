#!/usr/bin/env python3
"""Keeps AGENTS.md in step with the documents under rules/.

AGENTS.md routes a coding agent to rules/abi-safe-type-design.md and to
rules/running-abi-safe-type-design-check.md, and lists the titles of the rules
of the first, so that the agent has them before it opens the document. That
list and the block that says what to do with the result of the check are kept
identical in the AGENTS.md of dali-adaptor and dali-ui, which are compared when
they are checked out beside this repository.
"""

import re
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
AGENTS = REPO / "AGENTS.md"
RULES_DOCUMENT = REPO / "rules" / "abi-safe-type-design.md"
CHECK_DOCUMENT = REPO / "rules" / "running-abi-safe-type-design-check.md"

# Repositories beside this one that keep the same blocks in their AGENTS.md.
SIBLINGS = ("dali-adaptor", "dali-ui")
SHARED_BLOCKS = ("abi-rules", "abi-check")
# A rule that is named by its place goes wrong when the rules are reordered; name it by its title.
# The words can be on two lines of a paragraph.
RULE_BY_PLACE = re.compile(
    r"\b(?:first|second|third|fourth|fifth|sixth|seventh|eighth|ninth|tenth|last|next|previous)(?:\s+\w+)?\s+rules?\b",
    re.IGNORECASE,
)


def shared_block(text, name):
    """The text between the begin and end markers of a shared block, or None."""
    pattern = r"^<!-- %s: begin\b.*?-->\n(.*?)^<!-- %s: end -->$" % (name, name)
    match = re.search(pattern, text, re.DOTALL | re.MULTILINE)
    return match.group(1) if match else None


def listed_rule_titles(text):
    """The titles that the abi-rules block lists."""
    return re.findall(r"^- (.+)$", shared_block(text, "abi-rules") or "", re.MULTILINE)


def rule_titles(document):
    """The titles of the rules of the rule document, in order."""
    return re.findall(r"^## Rule: (.+)$", document, re.MULTILINE)


class AgentInstructionsTest(unittest.TestCase):
    def test_shared_blocks_are_there(self):
        text = AGENTS.read_text(encoding="utf-8")
        for name in SHARED_BLOCKS:
            self.assertTrue(shared_block(text, name), name)

    def test_both_documents_are_named(self):
        text = AGENTS.read_text(encoding="utf-8")
        for path in (RULES_DOCUMENT, CHECK_DOCUMENT):
            self.assertTrue(path.is_file(), path.name)
            self.assertIn("(rules/%s)" % path.name, text)

    def test_listed_rule_titles_are_those_of_the_document(self):
        titles = rule_titles(RULES_DOCUMENT.read_text(encoding="utf-8"))
        self.assertTrue(titles)
        self.assertEqual(listed_rule_titles(AGENTS.read_text(encoding="utf-8")), titles)

    def test_rules_are_named_by_title(self):
        for path in (AGENTS, RULES_DOCUMENT, CHECK_DOCUMENT):
            self.assertEqual(RULE_BY_PLACE.findall(path.read_text(encoding="utf-8")), [], path.name)

    def test_shared_blocks_are_those_of_the_repositories_beside_this_one(self):
        siblings = [REPO.parent / name / "AGENTS.md" for name in SIBLINGS]
        siblings = [path for path in siblings if path.is_file()]
        if not siblings:
            self.skipTest("no dali-adaptor or dali-ui with an AGENTS.md beside this repository")
        text = AGENTS.read_text(encoding="utf-8")
        for path in siblings:
            other = path.read_text(encoding="utf-8")
            for name in SHARED_BLOCKS:
                self.assertEqual(shared_block(other, name), shared_block(text, name), "%s: %s" % (path.parent.name, name))
            self.assertEqual(RULE_BY_PLACE.findall(other), [], path.parent.name)


if __name__ == "__main__":
    unittest.main()
