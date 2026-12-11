# ADR-0001 — Foundation stack and repository boundaries

Status: selected for M0; dependency probes and release locking have separate gates.
Date: 2026-12-11. Task: OKO-F03; SPEC §4.3, §14.1; B03, O-09, NFR-08,
ADR-21/22/23/49/50 from the Grill Me decision register.

## Decisions and alternatives

| Area | Choice | Alternative / reason |
|---|---|---|
| Native build | C++20, CMake >=3.25, GCC >=13 baseline, Linux x86-64 | C++17 legacy stays isolated; C++20 gives jthread and stop_token for F04. No new C toolchain until a real C module. |
| HTTP | Drogon >=1.9.13 (MIT) | Boost.Beast needs more HTTP application plumbing; custom HTTP/TLS is out of scope. Use framework I/O loop, dispatch application work into bounded Runtime; never wait on blocking DB calls in I/O threads. |
| PostgreSQL | libpq >=16 (PostgreSQL License); server major 16 baseline for F05 | libpqxx adds convenient wrappers but an extra abstraction/dependency. Prefer libpq C API with small C++ RAII wrappers, explicit parameter binding and transaction boundaries. One connection exclusively leased to one worker; check thread safety. |
| Python | Python >=3.12, asyncio, PEP 517 setuptools package; pinned build tools | No interpreter in C++ core; Python process uses internal API. Candidate aiohttp for async HTTP in F09; defer SDK/HTTP dependencies until needed. |
| Dependency acquisition | OS dev packages for local development; find_package imported targets | No network fetch during baseline CMake configure; vcpkg candidate for later Windows build. Pin actual release dependency graph and container digests in F10; version floors are not lockfiles. |
| Repository | Independent core CMake and Python package, contracts and deploy; legacy TelegramBot unchanged | Polyrepo adds coordination overhead; one shared build would couple Python, native and UI releases. |

Use CMake optional probes for libpq and Drogon; the default foundation has no
HTTP/DB runtime dependency. Probe success establishes compile/link/API smoke
compatibility only, not a running HTTP server, DB transaction, or throughput.
F04 owns the Runtime, F05 owns DB schema/roles, F07 owns network contracts, F09
owns Telegram transport, F10 owns Compose and reproducible production release.
No Kafka/Redis/Kubernetes, ORM, custom cryptography, or extra service is added.

## License review

Direct dependency licenses: [Drogon MIT](https://github.com/drogonframework/drogon),
[PostgreSQL License](https://www.postgresql.org/about/licence/),
[setuptools MIT](https://github.com/pypa/setuptools/blob/main/LICENSE),
[aiohttp Apache-2.0 plus MIT notices (candidate)](https://github.com/aio-libs/aiohttp/blob/master/pyproject.toml).
CMake uses BSD-3-Clause; Python uses the PSF license. Compiler/build tools are
not bundled into the application by this change. Preserve upstream copyright and
license notices; before distributing binaries/images, F10 must inventory exact
transitive dependencies (including TLS, compression, and framework dependencies),
review obligations and vulnerabilities, and lock supported patched versions.
The project is public but no project distribution license is selected by this
ADR; ownership/licensing remains O-17. Do not publish proprietary or personal data.

References: [Drogon releases](https://github.com/drogonframework/drogon/releases),
[libpq threading](https://www.postgresql.org/docs/17/libpq-threading.html),
[CMake FindPostgreSQL](https://cmake.org/cmake/help/v3.25/module/FindPostgreSQL.html),
[Python packaging](https://packaging.python.org/en/latest/guides/writing-pyproject-toml/).
