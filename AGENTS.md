# Engineering instructions for DriverSFRecomp

## Scope and authority

Read prompt.md for the full product specification and CLAUDE.md for continuous execution. Follow TODO.md, ROADMAP.md and the current implementation evidence. These instructions apply to the repository and its subdirectories unless more specific compatible instructions exist. Preserve user changes and existing work; never reset, clean or overwrite unrelated files.

## Repository map

- src/ — native runtime and compatibility code. Keep title-specific hooks fingerprinted, with explicit ABI and lifecycle validation.
- launcher/ — Windows desktop launcher, shared configuration and runtime/process integration. Current baseline is .NET 10 WinForms; architecture may be rebuilt after evaluating alternatives.
- scripts/ — code generation, native builds, runtime smoke tests, launcher validation, inventory and source packaging.
- docs/ — engineering evidence, design, compatibility, testing and work-state notes.
- DriverSFRecomp_manifest.toml, CMakeLists.txt, CMakePresets.json — title identity, build configuration and native targets.
- assets/, generated/, .sdk/, profile/, config/, logs/, out/ — local inputs, build products, private state and evidence; preserve and exclude from source distributions as appropriate. Inspect .gitignore and package allowlists.
- TODO.md and ROADMAP.md — living acceptance backlog. prompt.md, CLAUDE.md, AGENTS.md — durable handover requirements.

## Engineering standards

Keep platform-independent host interfaces separate from title/edition-specific code. Use typed settings, explicit capability gating, robust error handling, bounded diagnostics and safe defaults. Make shared config writes atomic and preserve unknown keys. Guard thread/lifetime ownership, bounds, integer conversions, endianness, ABI, memory safety and input validation. Avoid unverified offsets, unchecked pointers and unnecessary hooks. Maintain original solo behavior, save integrity, and real native game Options. Test on exact supported fingerprints before extending support.

Use real rendering, real physical input, actual original game modes and independently running participants for verification. Implement server authority, packet validation, authentication, rate limits, versioning, privacy and recovery for networking. No placeholder features masquerading as supported. Preserve user data; use separate test profiles, isolated ports, and coordinated build directories. Don't run public services or incur charges without authorization.

## Tests and tracking

1. Inspect current source, relevant docs and failure evidence; reproduce where possible.
2. Add or update a stable TODO ID with dependencies and observable acceptance criteria.
3. Implement a coherent change with appropriate unit/integration/regression tests.
4. Build and exercise the actual affected runtime, UI or network topology. Test failure paths, restart and persistence. Run Debug/Release and both rendering APIs where applicable.
5. Record test ID, date, revision/content hash, edition/fingerprint, build, environment/GPU/driver, selected/effective settings, profile/topology, expected and observed results, status and artifact path. Use PASS, FAIL, BLOCKED or NOT RUN. A smoke test does not validate an entire campaign; loopback does not validate LAN/online across machines; requested graphics settings do not establish actual output.
6. Mark TODO complete only after relevant acceptance evidence passes, update roadmap status and docs/WORK-STATE.md, then continue the next task. Keep unverified vendor, edition or hardware combinations open. Reopen failed regressions.

Use scripts/native.cmd for Check, Codegen and Build; dotnet build for launcher; existing launcher --self-test, smoke-test.ps1 and test-launcher-runtime.ps1 for isolated validation; inventory-compatibility.py and inspect-native-options.py for analysis. Inspect current arguments and expand tests for new functionality. Use source package and validator scripts to verify clean archives and rebuilds. See prompt.md for detailed commands and test scope.

## Source, releases and safety

Keep original dumps read-only. No unauthorized copies, DRM/authentication bypass, copyrighted title files/scripts/generated title code, personal profiles or secrets in distributable archives. Independently implement compatibility and document third-party license/SDK obligations. Update source packaging allowlists and validators together when adding files. Test clean installs, source rebuilds, portable distribution, and document dependencies and supported hardware. Never claim signing, deployment or release readiness without evidence.

## Collaboration

Give agents bounded independent tasks, avoid competing writes or builds, and integrate with review and regression checks. Keep changes focused, use descriptive names, and document important architectural decisions. Maintain a durable work-state record so subsequent agents can resume without duplicating completed work. Continue independent work when external prerequisites are missing. Do not mark a blocked item done or end a work session at an arbitrary milestone while actionable scope remains.

