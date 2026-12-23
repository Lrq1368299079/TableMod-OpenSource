# TableMod V1.4.0 verification / 验证结果

Confirmed on 2026-12-23. Release x64 (MSVC v143) contains the Chinese/English interface, English calendar and alignment, and offline quick entry. File/product versions 1.4.0, embedded manifest 1.4.0.0, standard-user execution. The portable executable is unsigned.

| Check | Result |
| --- | --- |
| Build (application and UI test) | 0 warnings, 0 errors |
| Model and storage | 257 passed, 0 failed |
| GUI and reminder regression | 237 passed, 0 failed |
| Screenshot alignment and feedback | 228 passed, 0 failed |

Real executable smoke test: visible widget, single-instance handoff, visible manager and clean shutdown with isolated data. Five-second idle sample: 25.96 MB working set, 4.13 MB private memory, 11 threads, no measured CPU-time increase. These figures describe one short Windows 11/96-DPI sample, not general performance guarantees.

Exe SHA-256: `DA59F406D988671398E516A92F6653FBB98AD7ADA88D82B967C28EB8D13B8108`.

Synthetic screenshots are under [screenshots](screenshots/). Quick-entry tests cover the Chinese and English examples, named weekday recurrence, cross-year dates, invalid-time rejection and explicit saving. The test did not exhaust all DPI/multi-monitor/font combinations, actual IME input or real sign-in startup.

The source ZIP follows this repository's own tag. No SignPath signature is claimed. See the [build guide](DEVELOPMENT.md).
