## Git Workflow

- Branches and PRs target `develop`, in `iBelieve/crosspoint-reader` only. Pass
  the repository explicitly (`gh pr create -R iBelieve/crosspoint-reader`, or
  the REST API where GraphQL is blocked), since tools may pick the upstream
  parent. Never push to upstream.
- Name branches `<type>/<short-description>` unless your environment assigns a
  name. CI checks that PR titles follow Conventional Commits. Types: `feat`,
  `fix`, `refactor`, `docs`, `test`, `chore`, `perf`.
- Never force-push a branch with an open PR unless you created it and no one
  else has pushed to it.
- When adapting another person's work, credit the original human author with
  `Co-Authored-By`.
- Open the PR as a draft while work is in progress, and fill in the
  [PR template](../../.github/PULL_REQUEST_TEMPLATE.md). Reviews and merging
  follow [AGENTS.md](../../AGENTS.md#reviews-and-merging).

### Syncing With Upstream

Upstream merges into `develop` are their own PR, with no other changes. ruff
and clang-tidy skip upstream's code, so do not reformat or tidy it. If another
required check fails on upstream's code (for example a compiler warning), make
the smallest fix and list it in the PR. Paths below are from the repository
root.

- **Fork-owned; keep the fork's version:** `AGENTS.md`, `SCOPE.md`,
  `.github/PULL_REQUEST_TEMPLATE.md`, `.github/ISSUE_TEMPLATE/`,
  `.agents/rules/git-workflow.md`, `.agents/rules/testing-debugging.md`,
  `.clang-tidy`, `bin/clang-tidy-check`, `ruff.toml`, `eslint.config.mjs`,
  `package.json`, and `package-lock.json`. Read upstream's change for technical
  facts worth porting, but do not take its policy.
- **Deleted in the fork; keep deleted:** `.agents/skills/`,
  `.agents/README.md`, and `.agents/rules/environment.md`. If upstream changes
  one, port any new technical fact to the matching rules file.
- **Fork edits in shared files:** keep the fork's edits in
  `.agents/rules/ui-activities.md`, `.agents/rules/hardware-resources.md`
  (memory facts, "Resource target", x4c size comparison), `.agents/rules/architecture-hal.md`
  (framebuffer and build lines), `.github/workflows/ci.yml` (x4c-only build matrix,
  `all-boards` label, concurrency, x4c cppcheck),
  `.github/scripts/pr-firmware-comment.js` and `firmware-size-comparison.js`
  (built-board list, cancelled and superseded runs, missing-baseline wording),
  `test/firmware_comment.test.js` (tests for those), `README.md` (scope links, x4c
  pre-PR and flash commands), `docs/contributing/` (x4c commands, CI coverage in
  `touch-and-ui.md`, x4c target in `architecture.md`), `ROADMAP.md`
  (note and upstream links), and `GOVERNANCE.md` (upstream scope link). Take
  upstream's other changes in these files.
- **Fork releases:** keep `.github/workflows/fork-release.yml`, the fork's
  release URL in `src/network/OtaUpdater.cpp`, and the fork build numbers in
  `src/network/OtaVersion.h`. Taking upstream's URL would make the reader
  replace the fork with upstream's firmware.
- **Fork jobs in `.github/workflows/ci.yml`:** keep the `clang-tidy`
  (with its `fetch-depth: 0`), `ruff`, `eslint`, `sanitizers`, and
  `simulator-smoke` jobs and their entries under the Test Status job's
  `needs:`, and the fork edits listed above (x4c-only build matrix,
  `all-boards` label, concurrency, x4c cppcheck). Take upstream's other changes
  to the workflow.
- **Everything else** in `.agents/` is upstream technical guidance. Take
  upstream's version, but adapt or drop any upstream policy wording in it
  (human approval for commits, no agent PRs, interactive apps out of scope).
- **Merge method:** merge a sync PR with a merge commit, never a squash, so
  git records the upstream parent. Without it, the same conflicts return at the
  next sync and `bin/clang-tidy-check` treats upstream's new code as the fork's.
  Squash-merge every other PR.
- **Who merges:** an agent may merge a sync PR without asking when all of these
  hold. Afterwards, report the merge and what to watch for when flashing.
  - The owner's agents opened it from this repository, and it merges a commit
    from upstream's `develop`.
  - The head contains the current `develop`. The `xhigh` review, plus the check
    of any fixes, covers the sync and the changes behind each submodule,
    platform, or library pin that moved.
  - CI is green on the head with the `all-boards` label, with a passing build
    job for every board in the head's `all-boards` list. The PR's firmware
    comment leaves out boards that the sync adds.
  - Nothing needs the owner's attention or decision. Leave the PR for them if it
    involves any of these:
    - a real choice about a fork feature;
    - possible loss of data or an unsafe rollback;
    - upstream changes from a sync that was reverted;
    - on `x4c`, a change to partitions, the bootloader (including one from a
      platform bump), or code that flashes firmware or recovers a device;
    - a new workflow trigger, permission, or use of a secret, or a change to a
      workflow job or `.github/scripts/` file that uses a secret or write
      permission, other than adding release boards. Look for these before
      pushing the branch, and if you find one, ask the owner before you push:
      PR workflows run with the fork's secrets as soon as the PR opens;
    - a finding you cannot fix, or a check you cannot pass without weakening it.
- **Undoing a sync:** prefer a fix on `develop`. If you revert the merge commit,
  git still counts its upstream commits as merged, so the next sync PR must
  first revert that revert.

When upstream adds a release board, add it to the `all-boards` list in
`ci.yml` and to `allBuilds` in `pr-firmware-comment.js`.

If you edit another file for fork policy, add it to this list. Then run the
full verification list.
