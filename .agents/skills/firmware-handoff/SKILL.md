---
name: firmware-handoff
description: Final checks and the PR test plan for completed firmware/build changes, then the code review once the owner approves. Use after implementation and self-review, before marking a PR ready, and again when the owner approves it; excludes read-only audits and reviewer tasks.
---

# Firmware handoff

Run steps 1-3 after implementation and self-review; a draft PR may already be
open. Run steps 5-7 only after the owner approves the PR; upstream sync PRs do
not wait for approval. The main agent owns the result; reviewer output is
evidence, not authority.

## 1. Prepare the candidate

Record the requirement, comparison base (`develop`), changed files, and diff,
including uncommitted work and any SDK submodule changes. Account for every
hunk. Leave unrelated work (especially the owner's uncommitted edits) out of
the commit; never revert it. Self-review against the four review checklists below.

**Done when:** every hunk is explained and the self-review is done.

## 2. Run every check

Run the [verification list](../../../AGENTS.md#verification-is-not-optional):
format, host tests, `pio check -e x4c`, `bin/clang-tidy-check`, firmware builds for affected boards, and any
other job in `.github/workflows/ci.yml`. Follow the
[testing rule](../../rules/testing-debugging.md) for build logs.

- New or changed logic has host tests, and they pass.
- The change adds no compiler warnings, cppcheck or clang-tidy findings, or lint findings.
- Record each command and its outcome. A check that could not run is reported
  with its reason; it is not a pass.

**Done when:** all checks pass, or each unavailable check is recorded with its
reason and CI is relied on for it.

## 3. Mark the PR ready

Commit and push every change, then mark the PR ready following the
[git rules](../../rules/git-workflow.md). In the PR description, give:

- old and new behavior, and who owns any new state or memory;
- the main design tradeoff, if there is one;
- checks run and results, including any that could not run;
- a device test plan: steps, expected results, likely failure signs, and the
  orientations, resources, and caches affected;
- any change to partitions, bootloader, OTA/recovery code, the HAL, or the SDK
  pin, with its update and rollback risk.

Leave the review item open and say that the review runs after approval. Wait for
green CI on the pushed head before marking the PR ready or telling the owner that
an edit is ready to try. Never claim a hardware result.

**Done when:** the PR is marked ready with green CI on its pushed head, the description covers the
points above, and the owner has been told it is ready to try.

## 4. Wait for the owner's approval

The owner tries the change and may ask for edits. For each edit, repeat steps
1-3 on the new diff. Do not start step 5 until the owner approves the PR (for
example, "ship it"). Upstream sync PRs skip this step.

**Done when:** the owner has approved the PR.

## 5. Run one full code review

Run the code review from the
[verification rules](../../../AGENTS.md#verification-is-not-optional) on the
pushed PR head, at the effort they give for this change. This is the only review
of the whole diff. Have it apply the checklists that fit the change:

- [review-correctness](../review-correctness/SKILL.md)
- [review-architecture](../review-architecture/SKILL.md)
- [review-embedded](../review-embedded/SKILL.md)
- [review-i18n-docs](../review-i18n-docs/SKILL.md)

Give reviewers the requirement, the base, the pinned revision, and the check
results, but not your own analysis or verdict. Include this scope: "Inspect code,
diffs, history, and recorded checks only. No file writes, tests, builds, or new
diagnostics; request needed checks from the main agent." Keep the candidate
unchanged until the review returns.

If the environment cannot run subagents, do a second, separate self-review
against the same checklists and say so in the PR.

**Done when:** the review result is recorded against the candidate.

## 6. Fix the findings, then check the fixes once

Verify each finding against reachable code. Fix the real bugs together, explain
rejected findings, and note small oddities on the PR instead of holding it up.
Rerun the checks affected by the fixes, commit, and push.

Then run one check of just the fixes: give a read-only reviewer the findings and
the diff since the reviewed head. Skip it if nothing was fixed.

A serious bug is one that could lose data, crash the reader, or block an update.

- If the check finds a serious bug, fix it and check that fix too. Never merge
  with a known serious bug: if you cannot fix it, convert the PR to draft and
  report to the owner.
- For anything else the check finds, make a small, safe fix or note it on the
  PR. Do not run another review.

**Done when:** the fixes have been checked, no serious bug is open, the other
open findings are noted on the PR, and the affected checks pass on the final
head.

## 7. Merge

Wait for CI on the final head. If CI fails, fix it and check just that fix.
Update the PR description with the review results.

Ask the owner to approve again if a fix since approval changed what the feature
does, or changed something only a device test can confirm, such as timing, memory
or task lifetime, stored data, or HAL use. List the device checks to repeat.

Merge following the [git rules](../../rules/git-workflow.md) if the owner asked
for the merge; "ship it" does. Otherwise tell them that the PR is reviewed and
ready to merge. For an upstream sync PR, the "Who merges" conditions in
[Syncing With Upstream](../../rules/git-workflow.md#syncing-with-upstream)
decide instead, including when to ask the owner.

**Done when:** the PR is merged with green CI after steps 5 and 6, or is waiting
for the owner to ask for the merge, and the owner has been told.
