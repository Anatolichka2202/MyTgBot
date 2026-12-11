# OKO-F03 — Verification

2026-12-11. Base: f5c6a9f602d6d98d4087c3bc282e1d36bfccc982 (F01 audit in PR #3).
Local environment: Linux, GCC 14.2.0, CMake 3.31.6, Python 3.13.5,
setuptools 82.0.1, libpq 17.11. Repository cloning was blocked by DNS.
New files built from a local working copy; legacy source files and CMake
configuration restored from the audited Git blobs.

| Check | Result |
|---|---|
| Root build, default options | PASS; CTest 1/1 |
| Independent core build | PASS; CTest 1/1 |
| Root with libpq and legacy core | PASS; CTest 3/3 |
| libpq runtime version/thread safety | 170011 / true |
| Existing JSON storage test executable from F01 | PASS; not a new full legacy build |
| Python offline wheel build, clean venv install, unittest | PASS; 1/1; CLI version 0.1.0 |
| Drogon optional probe | BLOCKED locally: package not installed; no download due DNS |
| Live PostgreSQL, HTTP, Telegram | Not tested; not implemented in F03 |

Commands: see FOUNDATION.md; local Python wheel built with
`--no-deps --no-build-isolation` and installed with `--no-index --no-deps`.
Root regression check used `-DOKO_CHECK_LIBPQ=ON -DOKO_BUILD_LEGACY=ON -DBUILD_SERVER=OFF`.
A new foundation CI workflow complements the unchanged legacy workflow.
CI conclusions must be checked on the actual commit/PR; this file records
local checks only.

Acceptance: root and independent component builds reproduced, ADR contains
choices/alternatives/license review, existing legacy tests preserved.
O-09 partially resolved for M0: HTTP dependency compile/link verification
remains open for F07; full production dependency locks and transitive license
inventory for F10. F04 and F05 can proceed without Drogon.
