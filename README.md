# Prawnstar Blockchain — vNext Foundation

Prawnstar is an independent C++ blockchain prototype. This branch is an isolated
development foundation, **not a public testnet or a production blockchain**.
Use synthetic balances and disposable keys only. Its development wire/address
format is intentionally incompatible with the old prototype.

## Build

Linux/macOS, GCC or Clang with C++20, CMake 3.21+, OpenSSL 3, Python 3, and Boost
headers/system library for the HTTP node. Install the dependencies using your
package manager. The complete application still uses the existing vendored Crow
and JSON headers; dependency modernization is a later task.

```sh
cmake --preset dev
cmake --build --preset dev --parallel 2
ctest --preset dev
```

Core library and regression suite without Crow/Boost:

```sh
cmake --preset core
cmake --build --preset core --parallel 2
ctest --preset core
```

`sanitizers` is an additional core preset for AddressSanitizer and UBSan. The
old teaching examples and GoogleTest fixtures are not included in the new
foundation build; their old fixed addresses, rewards and protocol assumptions
must be migrated before they are treated as regression evidence.

## Local node

The previous sample keys are permanently retired. Never import them or any
real wallet key. Generate a new private development directory from scratch:

```sh
python3 scripts/init_devnet.py --dir .prawnstar-devnet
export PRAWNSTAR_DEVNET_DIR="$PWD/.prawnstar-devnet"
./build/dev/Prawnstar 127.0.0.1 10001 8001
```

A second instance can be started using `127.0.0.1 10002 8002 node` with the same
disposable fixture directory. These shared local fixtures are **not a custody
or validator key-management design**. Do not deploy containers/port forwards or
advertise the prototype on the internet. P2P and API are deliberately restricted
to loopback. Historical chain imports and HTTP wallet signing are disabled
pending the deterministic state transition and signed-transaction interface.
The dashboard is read-only in this iteration.

Validating a signature alone is not financial correctness. Known limitations
remain: prototype consensus, fee mutation, floating-point accounting, lack of
durable state, incomplete block-level validation and synchronization, local
mempool concurrency, dependency risk and no production wallet custody. This
branch must not be used with anything of value.

Use `tests/FoundationTests.cpp` and `tests/smoke_node.py` for local regression
checks; the former runs without Boost or external network activity. The CI
workflow builds and tests the complete node on Linux when the GitHub runner is
available. A clean test run does not imply mainnet readiness.

## Security reporting

Please report security concerns privately to the repository owner. See
[SECURITY.md](SECURITY.md).
