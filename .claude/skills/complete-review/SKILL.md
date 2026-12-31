---
name: complete-review
description: Full pre-merge review of a branch or PR in Antares Simulator. Checks the merge gates (branch name, format, PR conventions, diff size, build, tests, CI), reviews the diff against the project checklist and architecture, verifies each finding and reports readiness. Use for "complete review", "full review", or before marking a PR ready. Not for a quick look at a diff or a single question about the code.
---

# Complete review (Antares Simulator)

Input: a PR number or a branch (default: the current branch). Read-only: never push, post, edit,
switch branches or modify the user's checkout unless asked.

## 1. Pin the target

- PR: `gh pr view <n> --json title,body,headRefName,headRefOid,baseRefName,isDraft`, then
  `git fetch origin <baseRefName> pull/<n>/head:refs/remotes/origin/pr/<n>`; `<base>` = `origin/<baseRefName>`,
  `<head>` = `git rev-parse origin/pr/<n>` (must equal `headRefOid`). Don't read `FETCH_HEAD`: it lists the base first.
  If `gh` is unreachable: fetch `develop` and the PR ref the same way, say the base is assumed to be
  `develop`, and mark the PR gates and CI UNAVAILABLE.
  Branch: `git fetch origin develop`; `<base>` = `origin/develop`, `<head>` = `git rev-parse <branch>`.
- Take the diff from the SHA, never from the PR number: `git diff <base>...<head>`. Reuse it.
  Every claim in the report is about `<head>`.
- After gathering PR evidence (body, checks), re-run `gh pr view <n> --json headRefOid`. If it
  moved, say so and keep reporting on `<head>`; PR-level evidence from after the push is not about it.

## 2. Merge gates

Check each gate in [gates.md](gates.md) and record its status and evidence.

## 3. Review the diff

Read each hunk in context at `<head>`. Apply `AGENTS.md` and the relevant sections of
`docs/developer-guide/reference/review-checklist.md`. Start with duplicated state or logic,
then check correctness, scope and test coverage for new branches and error paths.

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

1. Verdict, plus one sentence. Failures take precedence:
   - any hard gate FAIL or HIGH finding: *not ready*; other findings to fix: *ready after fixes*;
   - otherwise, if a hard gate is UNAVAILABLE: *readiness unverified (<gates>)*;
   - *ready* only when every hard gate is PASS or N/A.
2. Gate table at `<head>`.
3. Findings, most severe first: `file:line — [severity] claim — suggested fix`.
4. Open questions for the author.

If asked to post: one GitHub review (`gh api repos/<o>/<r>/pulls/<n>/reviews`, `event: COMMENT`,
`commit_id: <head>`), with inline comments only on lines inside the diff hunks.
