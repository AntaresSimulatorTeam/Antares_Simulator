---
name: complete-review
description: Full pre-merge review of a branch or PR in Antares Simulator. Checks the merge gates (branch name, format, PR conventions, diff size, build, tests, CI), reviews the diff against the project checklist and architecture, verifies each finding and reports readiness. Use for "complete review", "full review", or before marking a PR ready. Not for a quick look at a diff or a single question about the code.
---

# Complete review (Antares Simulator)

Input: a PR number or a branch (default: the current branch). Read-only: never push, post, edit,
switch branches or modify the user's checkout unless asked.

## 1. Pin the target

- PR: `gh pr view <n> --json title,body,headRefName,headRefOid,baseRefName,isDraft`.
  Branch: `git fetch origin develop`, then `<base>` = `origin/develop`, `<head>` = `git rev-parse <branch>`.
- Record `<head>` (SHA). Get the diff once (`gh pr diff <n>` or `git diff <base>...<head>`) and reuse
  it. Every claim in the report is about `<head>`.

## 2. Merge gates

Read [gates.md](gates.md) and check each gate. Report PASS / FAIL / UNAVAILABLE / N/A with evidence.
Missing evidence is UNAVAILABLE, never PASS and never FAIL.

## 3. Review the diff

Review inline. Read the files around each hunk, not only the hunk. Apply, in this order:
1. `docs/developer-guide/reference/review-checklist.md`. Its first section (duplicated data or
   logic) usually gives the biggest finding. For `src/solver/` changes that add state, also read
   `architecture.md` in the same folder.
2. Correctness: wrong results, UB, lifetime issues, missing resets, edge cases of the new branches.
3. Scope (`AGENTS.md`): unrelated changes, unused abstractions, new code that duplicates an existing
   implementation (grep for it).
4. Tests: every new branch and error path covered; values asserted; nothing weakened.

Delegate only a bounded, independent question (e.g. "does anything else in `src/` already store X?"
or one large file's correctness) to a single subagent, with the diff excerpt and the question.
Do not split the whole review into parallel passes.

## 4. Verify before reporting

For each finding: re-read the cited line at `<head>` (`git show <head>:<path>`) and quote what the
code actually does. Before keeping a style NIT, grep sibling files; drop it if they do the same.
Check every spelling variant of a pattern so lists are complete. Drop what you cannot confirm, or
mark it "unverified".
Severity: **HIGH** (wrong results, UB, weakened test, failing hard gate), **MED**, **NIT**.

## 5. Report

1. Verdict: *ready*, *ready after fixes* or *not ready*, plus one sentence. Readiness requires every
   hard gate PASS. If any gate is UNAVAILABLE, say "ready pending <gate>".
2. Gate table at `<head>`.
3. Findings, most severe first: `file:line — [severity] claim — suggested fix`.
4. Open questions for the author.

If asked to post: one GitHub review (`gh api repos/<o>/<r>/pulls/<n>/reviews`, `event: COMMENT`,
`commit_id: <head>`), with inline comments only on lines inside the diff hunks.
