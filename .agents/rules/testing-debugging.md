## Testing and Debugging

### Builds and local overrides

`pio run` alone builds `default` (the C3), so pass `-e <environment>`. Use the
installed tools and existing build caches; do not upgrade or re-pin tools
unless something is missing or incompatible.
[Getting started](../../docs/contributing/getting-started.md) covers first-time
setup.

Personal ports and debug options go in the ignored `platformio.local.ini`, never
in `platformio.ini`. A `build_flags` value there replaces the environment's whole
list, so keep `${base.build_flags}` and that environment's own flags.
`git clean -fdX` deletes this file and the build caches.

If an interrupted custom-core build leaves a duplicate `app_main`, use the
cleanup described beside `[firmware_tuned]` in `platformio.ini`.

### Device checks and measurements

The PR's device test plan covers the changed behavior, button remapping, and any
caches affected. Changes to input, display, or layout cover all four
orientations. For layout changes, have the owner back up progress first, and
include TXT/Markdown books and resuming a partial build.

Measure on `x4c`, and on each other release board that compiles the change, or
give a labeled estimate. An `x4c` reading does not show that a change fits the
C3 or OnePage. The target is more than 50 KB of free internal heap and no leaks
across repeated use. Measure internal RAM, PSRAM, and largest blocks separately
with `HalMemory`; free bytes alone do not prove that an allocation fits.
`scripts/firmware_size_history.py --env x4c` compares build sizes.

Use `python3 scripts/debugging_monitor.py` for serial logs, and `LOG_LEVEL=2`
for debug output. Call `logSerial.flush()` when a crash may lose buffered
output.

### CI boards

CI builds only `x4c` (X4 Classic) by default. To build every board, add the
`all-boards` label to the PR; it stays in effect for later pushes. Do this for
changes to shared board code, the HAL, the SDK pin, or `platformio.ini`; for
code that x4c does not compile (other `FREEINK_DEVICE_*` blocks, or
capabilities x4c lacks such as `FREEINK_CAP_TOUCH`); for features gated out of
some boards or shared code that grows static RAM; and for work meant for
upstream. The required Test Status check shows the latest run to finish, so
before merging, wait for the labeled run's Test Status and check that the PR's
firmware comment lists every board. cppcheck covers only `x4c` either way.
Releases still build every board.

Release and RC asset names must match what OTA discovery expects.
