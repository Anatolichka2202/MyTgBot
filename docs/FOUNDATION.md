# OKO foundation (F03)

The new build is independent of the existing `TelegramBot/` tree. It is not a
working bot or server yet. See [ADR-0001](adr/0001-foundation.md).

## Native builds

Requirements: CMake >=3.25, a C++20 compiler and threads support. Linux baseline:
GCC >=13; other toolchains are not claimed supported until tested.

```sh
bash deploy/verify-foundation.sh
cmake -S core -B build-core-new -DCMAKE_BUILD_TYPE=Release
cmake --build build-core-new
ctest --test-dir build-core-new --output-on-failure --timeout 30
# Optional libpq >=16 headers and library (Ubuntu: libpq-dev):
bash deploy/verify-foundation.sh build-pg -DOKO_CHECK_LIBPQ=ON
# Optional installed Drogon >=1.9.13 CMake package:
bash deploy/verify-foundation.sh build-http -DOKO_CHECK_DROGON=ON
# Existing regression tests without the network dependencies:
bash deploy/verify-foundation.sh build-legacy-core -DOKO_BUILD_LEGACY=ON -DBUILD_SERVER=OFF
```

Full legacy build remains `cmake -S TelegramBot -B build-legacy` (requires Boost.JSON
and libcurl); run CTest there. Never run two pollers on the same Telegram token.
No default configure downloads packages. The probes do not connect to a DB or
start a listening server. The libpq probe checks the runtime client version and
thread safety, not transaction behavior. F07 verifies the actual HTTP loop.

## Python packaging

Python >=3.12. From repository root (fresh virtual environment):

```sh
python3 -m venv .venv
. .venv/bin/activate
python -m pip install .
python -m oko_adapters --version
python -m unittest discover -s integrations/python/tests -v
```

The build backend is pinned in `pyproject.toml`; its initial installation needs
package index access or a prepared wheelhouse. No Python runtime dependency is
installed yet. For an offline build with the exact build tools preinstalled,
use `python -m pip wheel --no-deps --no-build-isolation . -w build-wheels`.

## Boundaries

- `core/`: application library; F04 adds the bounded runtime here.
- `integrations/python/`: independent transport package; F09 adds Telegram.
- `contracts/`: boundary policy and future F07 versioned schemas.
- `deploy/`: verification script; F10 adds deployment configuration.
- `TelegramBot/`: unchanged legacy, still independently buildable.

Do not create empty UI, ML or native subsystems. Do not use real credentials or
working schedules in tests. Production is not deployed by this task.
