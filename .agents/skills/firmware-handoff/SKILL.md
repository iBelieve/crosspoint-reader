---
name: firmware-handoff
description: Final checks and the PR test plan for completed firmware/build changes, then the reviews once the owner approves. Use after implementation and self-review, before marking a PR ready, and again when the owner approves it; excludes read-only audits and reviewer tasks.
---

# Firmware handoff

Run steps 1-3 after implementation and self-review; a draft PR may already be
open. Run steps 5-8 only after the owner approves the PR; upstream sync PRs do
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

Leave the review items open and say that the reviews run after approval. Wait for
green CI on the pushed head before marking the PR ready or telling the owner that
an edit is ready to try. Never claim a hardware result.

**Done when:** the PR is marked ready with green CI on its pushed head, the description covers the
points above, and the owner has been told it is ready to try.

## 4. Wait for the owner's approval

The owner tries the change and may ask for edits. For each edit, repeat steps
1-3 on the new diff. Do not start steps 5-7 until the owner approves the PR (for
example, "ship it"). Upstream sync PRs skip this step.

**Done when:** the owner has approved the PR.

## 5. One independent review

Launch one read-only reviewer subagent with a fresh context. Give it the
requirement, repository path, base, the pinned diff and revision, check
results, and these four checklists, applying only those relevant to the
change. Give it the needed discussion but not your own analysis or verdict:

- [review-correctness](../review-correctness/SKILL.md)
- [review-architecture](../review-architecture/SKILL.md)
- [review-embedded](../review-embedded/SKILL.md)
- [review-i18n-docs](../review-i18n-docs/SKILL.md)

Include this scope: "Inspect code, diffs, history, and recorded checks only. No
file writes, tests, builds, or new diagnostics; request needed checks from the
main agent." For a large or risky change (new app, memory ownership, HAL or
storage format changes), you may split the checklists across up to four
reviewers.

Keep the candidate unchanged until the review returns.

If the environment cannot run subagents, do a second, separate self-review
pass against the same checklists and say so in the PR.

**Done when:** the review result is recorded against the candidate.

## 6. Resolve findings

Verify each finding against reachable code. Fix the real ones together, explain
rejected ones, and rerun the checks affected by the fixes. Ask the reviewer to
re-check only when a fix changes behavior, ownership, resource use, an
interface, or a stored format. Stop after two review rounds. Convert the PR to
draft and report to the owner, instead of starting a third round, when a
verified finding is still open or a fix after round two changed behavior,
ownership, resource use, an interface, or a stored format without review.

**Done when:** no verified finding is unaddressed and checks pass on the final
diff.

## 7. Code review

Commit all fixes and push, then run the code review from the
[verification rules](../../../AGENTS.md#verification-is-not-optional), at the
effort they give for this change, on the pushed PR head. Fix real findings,
rerun the checks affected by the fixes, commit, push, and run it again on the
new head. After two rounds that still find real issues, convert the PR to draft
and report to the owner.

**Done when:** a code review at that effort has run on the pushed final
head with no unaddressed real finding. Make no further commits before step 8.

## 8. Merge

Wait for CI on the reviewed head. If CI fails, fix it and go back to step 7 for
the new head. Update the PR description with the review results.

Ask the owner to approve again if a fix since approval changed what the feature
does, or changed something only a device test can confirm, such as timing, memory
or task lifetime, stored data, or HAL use. List the device checks to repeat.

Merge following the [git rules](../../rules/git-workflow.md) if the owner asked
for the merge; "ship it" does. Otherwise tell them that the PR is reviewed and
ready to merge. For an upstream sync PR, the "Who merges" conditions in
[Syncing With Upstream](../../rules/git-workflow.md#syncing-with-upstream)
decide instead, including when to ask the owner.

**Done when:** the PR is merged from a reviewed head with green CI, or is waiting
for the owner to ask for the merge, and the owner has been told.
