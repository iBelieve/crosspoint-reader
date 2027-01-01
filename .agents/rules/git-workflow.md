## Git Workflow and Repository Awareness

### Repository Detection Protocol

Use the session's branch, remote, and status checks; inspect their roles rather
than assuming remote names. In this fork, `origin` is normally
`iBelieve/crosspoint-reader`. An `upstream` remote, when present, is
`crosspoint-reader/crosspoint-reader`; never push to it.

### Git Operation Rules

- Integration and PR comparisons target `develop`, not `master` or remote HEAD.
- Authorization follows [How agents work here](../../AGENTS.md#how-agents-work-here),
  which lists the decisions the owner keeps. Agents may branch, commit, push
  their own branches, and open PRs.
- PRs (and issues, if enabled) go to `iBelieve/crosspoint-reader` only. Pass the repository
  explicitly (for example `gh pr create -R iBelieve/crosspoint-reader`, or the
  REST API `repos/iBelieve/crosspoint-reader/pulls` where GraphQL is blocked),
  since tools may resolve a fork's base to the upstream parent. Anything opened
  upstream is the owner's decision.
- Never force-push a branch with an open PR unless you created it and no one
  else has pushed to it. Prefer a new commit over amending pushed commits.
- Keep the attribution trailers your environment asks for (for example
  `Co-Authored-By`).
- When adapting another person's work, verify the original human author and
  credit them with `Co-Authored-By`; skip bot authors.

### Branch Naming Convention

Use `<type>/<short-description>`, where type is `feat`, `fix`, `refactor`,
`docs`, `test`, `chore`, or `perf`, matching PR title prefixes. If your
environment assigns a branch name, use that instead.

### Commit Message Format

Use `<type>: <short summary>` (summary at most 50 characters), with an optional
body containing relevant facts and verification. Types match branch prefixes.
CI checks that PR titles follow Conventional Commits; use the types above.

### When to Commit

Commit when a logical step is complete and its checks pass. Do not commit
experiments, failed builds, new warnings, or ignored outputs; inspect status
and `.gitignore` before staging. Exclude unrelated work. One logical change per
commit; a pure refactor preserves behavior and goes in its own commit.

### Pull Requests

- Open the PR against `develop` as a draft while work is in progress. Mark it
  ready only after the
  [verification checks](../../AGENTS.md#verification-is-not-optional) pass and,
  for firmware changes, [firmware-handoff](../skills/firmware-handoff/SKILL.md)
  steps 1-2 are done. Ready means ready for the owner to try, not reviewed.
- Fill in the [PR template](../../.github/PULL_REQUEST_TEMPLATE.md): what
  changed and why, checks run with results, checks that could not run and why,
  memory/flash impact, and the device test plan.
- Watch CI on the PR and fix failures. A PR is ready only when CI is green.
- Wait for the owner to approve the PR before running a code review. Then,
  before merging, run one on the current head, unless one was already run on
  that head. Upstream sync PRs do not wait for approval. See
  [Verification](../../AGENTS.md#verification-is-not-optional) for when to use
  `high` or `xhigh` effort. Fix real findings and rerun affected checks first.
- Do not merge unless the owner asks you to. "Ship it" asks for the review, any
  fixes, and then the merge. The owner normally approves after testing on
  hardware. Upstream sync PRs are the exception; see below.

### Syncing With Upstream

Upstream merges into `develop` are their own PR, with no other changes. ruff
and clang-tidy skip upstream's code, so do not reformat or tidy it. If another
required check fails on upstream's code (for example a compiler warning), make
the smallest fix and list it in the PR. Paths below are from the repository
root.

- **Fork-owned; keep the fork's version:** `SCOPE.md`,
  `.github/PULL_REQUEST_TEMPLATE.md`, `.github/ISSUE_TEMPLATE/`,
  `.agents/rules/git-workflow.md`, `.agents/skills/firmware-handoff/`,
  `.agents/skills/scope-discipline/`, `.clang-tidy`, `bin/clang-tidy-check`,
  `ruff.toml`, `eslint.config.mjs`, `package.json`, and `package-lock.json`. Read upstream's change for technical
  facts worth porting, but do not take its policy.
- **Fork sections in shared files:** in `AGENTS.md`, keep the fork's "This
  fork", "How agents work here", "Verification is not optional", and "Firmware
  handoff" sections, the routing-table row for "New features, apps, ...", and
  the "Start here" wording ("tie it to the requirement", verifying for the
  owner). Upstream's "Human ownership" and "Mandatory firmware handoff"
  sections stay deleted. The same applies to the fork edits in
  `.agents/README.md`, `.agents/rules/testing-debugging.md`,
  `.agents/rules/ui-activities.md`, the AGENTS.md intro paragraph (x4c memory
  target), `.agents/rules/hardware-resources.md` (memory facts, "Resource
  target", x4c size comparison), `.agents/rules/architecture-hal.md`
  (framebuffer line), `.github/workflows/ci.yml` (x4c-only build matrix,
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
  - The head contains the current `develop`, and the `xhigh` review covers that
    head and the changes behind each submodule, platform, or library pin that
    moved.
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
