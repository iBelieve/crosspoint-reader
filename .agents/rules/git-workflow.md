## Git Workflow

- PRs target `develop`, in `iBelieve/crosspoint-reader` only. Pass the
  repository explicitly (the REST API works where GraphQL is blocked), since
  tools may pick the upstream parent. Never push to upstream.
- CI checks that PR titles follow Conventional Commits.
- When adapting another person's work, credit the original human author with
  `Co-Authored-By`.

### Syncing With Upstream

Upstream merges into `develop` are their own PR, with no other changes. If a
required check fails on upstream's code (for example a compiler warning), make
the smallest fix and list it in the PR. Paths below are from the repository
root.

- **Keep the fork's version:** `AGENTS.md`, `SCOPE.md`,
  `.github/PULL_REQUEST_TEMPLATE.md`, `.github/ISSUE_TEMPLATE/`,
  `.agents/rules/git-workflow.md`, `.agents/rules/testing-debugging.md`,
  `.clang-tidy`, `bin/clang-tidy-check`, `ruff.toml`, `eslint.config.mjs`,
  `package.json`, and `package-lock.json`. Port new technical facts from
  upstream's changes, not policy.
- **Keep deleted:** `.agents/skills/`, `.agents/README.md`,
  `.agents/rules/environment.md`, and the sections the fork removed from the
  other rules files. If upstream changes one, port any new technical fact.
- **Keep the fork's edits, and take upstream's other changes:**
  - `.agents/rules/hardware-resources.md`: memory facts, "Resource target", x4c
    size comparison; `.agents/rules/architecture-hal.md`: framebuffer line;
    `.agents/rules/ui-activities.md`
  - `.github/workflows/ci.yml`: x4c-only build matrix, `all-boards` label,
    concurrency, x4c cppcheck, and the `clang-tidy` (with its `fetch-depth: 0`),
    `ruff`, `eslint`, `sanitizers`, and `simulator-smoke` jobs with their entries
    under the Test Status job's `needs:`
  - `.github/scripts/pr-firmware-comment.js`, `firmware-size-comparison.js`, and
    their tests in `test/firmware_comment.test.js`: built-board list, cancelled
    and superseded runs, missing-baseline wording
  - `README.md`, `docs/contributing/`, `ROADMAP.md`, and `GOVERNANCE.md`: x4c
    commands and target, CI coverage, scope and upstream links
- **Fork releases:** keep `.github/workflows/fork-release.yml`, the fork's
  release URL in `src/network/OtaUpdater.cpp`, and the fork build numbers in
  `src/network/OtaVersion.h`. Taking upstream's URL would make the reader
  replace the fork with upstream's firmware.
- **Other files in `.agents/`:** take upstream's version, but drop its policy
  (human approval for commits, no agent PRs, interactive apps out of scope).
- **Merge method:** merge a sync PR with a merge commit, never a squash, so
  git records the upstream parent. Without it, the same conflicts return at the
  next sync and `bin/clang-tidy-check` treats upstream's new code as the fork's.
- **Before merging a sync:** check that the owner's agents opened the PR from
  this repository, and that it merges only upstream's `develop` and the fixes
  listed in the PR. The head contains the current `develop`, and CI is
  green with the `all-boards` label, with a passing build job for every board in
  the head's `all-boards` list. The PR's firmware comment leaves out boards that
  the sync adds. The review also covers the changes behind each submodule,
  platform, or library pin that moved. Afterwards, tell the owner what to watch
  for when flashing.
- **What needs the owner's decision in a sync:**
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

If you edit another file for fork policy, add it to this list.
