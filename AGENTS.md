# CrossPoint Reader agent guide

CrossPoint Reader is open-source e-reader firmware for Xteink and other FreeInk-supported devices. Its mission is a lightweight, high-performance reading experience focused on EPUB rendering. This fork targets the Xteink X4 Classic (`x4c`, ESP32-S3 with PSRAM), and its features may rely on that board's extra memory. The ESP32-C3 X3/X4 (`default`) has roughly 380 KB usable RAM and no PSRAM; it must still build and run the reader core, but an optional feature that needs more memory may be compiled out of it. Every board has one framebuffer sized for its panel. See [hardware-resources.md](.agents/rules/hardware-resources.md#resource-target). Other board profiles have different CPUs, display sizes, input, and memory capabilities; check the selected profile before assuming them.

## Where to look

Read the file for what you are changing. These cover contracts and traps that
are slow to work out from the code:

- [hardware-resources.md](.agents/rules/hardware-resources.md): memory limits, which boards a feature must fit, and keeping flash size down
- [architecture-hal.md](.agents/rules/architecture-hal.md): build flags, SD card locking, file handles, the single framebuffer, USB mode, plugins
- [ui-activities.md](.agents/rules/ui-activities.md): shared UI hosts, orientation, button and touch ownership, activity lifecycle, tasks, fonts
- [coding-standards.md](.agents/rules/coding-standards.md): comments, checked allocation, ESP32 pitfalls
- [generated-files-cache.md](.agents/rules/generated-files-cache.md): generated files, translations, fonts, cache formats and versions
- [testing-debugging.md](.agents/rules/testing-debugging.md): builds, local overrides, device measurements, the `all-boards` label
- [git-workflow.md](.agents/rules/git-workflow.md): PRs and upstream syncs
- [gray16-tuning.md](docs/gray16-tuning.md): gray levels and panel tuning sessions (Metalio E-Ink4-Plus only)

The [FreeInk SDK](freeink-sdk/) supplies board profiles, drivers, and shared UI
components; see its [documentation](freeink-sdk/docs/README.md). Check the HAL
and the SDK at the pinned revision before adding an API or device-specific code.

## This fork

This is a personal fork of upstream CrossPoint Reader
(`crosspoint-reader/crosspoint-reader`) with features for the owner's own use.
[`SCOPE.md`](SCOPE.md) says what belongs here; read it before adding a feature,
setting, or dependency. Upstream's policies on PRs, scope, and agent autonomy do
not apply.

Agents may work end to end: create a branch, implement, run the checks, commit,
push the branch, and open a PR against `develop`.

The owner keeps these decisions:

- Merging to `develop`, and any push to `develop` or `master`, except
  [upstream sync PRs](.agents/rules/git-workflow.md#syncing-with-upstream).
- Opening PRs or issues anywhere except `iBelieve/crosspoint-reader`,
  including upstream.
- Force-pushing or rewriting history on a branch you did not create.
- Tags, releases, and changes to release or OTA workflows' publishing steps.
  A sync PR may add upstream's new release boards.

Decide these yourself, but flag them in the PR:

- Changes to partitions, the bootloader, OTA or recovery code, the HAL, or the
  SDK pin. State the update and rollback risk.
- A design choice that changes what a feature does for the owner, when the
  request can be read more than one way. Pick the likely reading and say which.

Agents cannot test on hardware. Never claim a hardware result. Every firmware
PR lists the device checks the owner should run, with expected results.

Use the simplest design that one person can maintain. Write docs, comments, and
PRs in plain English. Do not reformat or tidy upstream's code: edits that change
no behavior make every upstream sync conflict.

Switches on an `enum class` list every value and have no `default`, so the
compiler flags a missing case.

## Checks

The owner relies on static analysis, linting, and tests to catch what they
cannot review line by line. Run these yourself before marking a PR ready. A
change that cannot affect firmware needs only the checks it can affect.

1. **Format:** `git add` new files, run `./bin/clang-format-fix` (never raw
   `clang-format`), and stage its changes. `-g` covers only unstaged edits.
2. **Host tests:** `cmake -S test -B build/test && cmake --build build/test && ctest --test-dir build/test --output-on-failure -j`,
   plus the Python and Node tests in the CI `unit-tests` job. Also run under
   ASan and UBSan (see `test/README`) when a change touches parsing, buffers, or
   other memory handling.
3. **Static analysis:** `pio check -e x4c --fail-on-defect low --fail-on-defect medium --fail-on-defect high`
   and `./bin/clang-tidy-check` (`pip install clang-tidy==21.1.6`; pass changed
   files while iterating). It reports only on lines that differ from upstream.
   For Python, `ruff check .` and `ruff format --check .` (ruff 0.16.9); add
   each new Python file to `include` in `ruff.toml`. For JavaScript,
   `npm ci && npx eslint .`.
4. **Firmware build:** `pio run -e <env>` for each board the change affects.
5. **Anything else** in `.github/workflows/ci.yml`, which is the list of record.

- New logic gets host tests. Put feature logic in `lib/`, as `lib/LibraryIndex`
  does, and keep the activity a thin UI layer. A bug fix gets a test that fails
  before the fix when the code is host-testable.
- Add no new warnings or findings. Suppress one only with a one-line reason.
- Never skip, disable, weaken, or delete a test or check to get green. If a
  test is wrong, fix it and say why in the commit message.
- If a check cannot run in your environment, say which and why, and read its CI
  result instead. An unrun check is not a pass.

## Reviews and merging

1. Mark the PR ready when CI is green on its head. Ready means ready for the
   owner to try, not reviewed.
2. Do not run code reviews, including review subagents, until the owner
   approves the PR (for example, "ship it"). Upstream sync PRs need no approval;
   review them when they are otherwise ready to merge.
3. Then run one full code review of the head (in Claude Code, the built-in
   `code-review` skill). Use `high` effort by default, and `xhigh` for anything
   that saves or syncs data, touches flashing or recovery, or merges upstream.
   Reviewers only inspect: no edits, builds, or pushes. For firmware, have them
   also check overall design, peak heap and largest block, stack use, task and
   file cleanup, all four orientations, and cache versions.
4. Fix the real bugs, then run one check of just the fixes. Make a small, safe
   fix for anything minor it finds, or note it on the PR, without another
   review. Go further only for a serious bug: one that could lose data, crash
   the reader, or block an update. Never merge with a known serious bug.
5. If the head changes again for another reason, check only the new changes. A
   clean update from `develop` needs only green CI.
6. Ask the owner again before merging if a fix changes what they approved or
   needs a new device test.
7. Merge when CI is green and the owner has asked for it; "ship it" does.
   Squash-merge, except upstream syncs, which need a merge commit.
