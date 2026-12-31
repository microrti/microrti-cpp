# Guidance for coding agents

This repository is developed with the help of AI coding agents, under human direction and review. This
file tells an agent what it needs before changing anything. Human contributors: the same rules apply.

## What this is

MicroRTI for C++: the standard C++ API of HLA 4 (IEEE Std 1516.1-2025, headers `RTI/...`, namespace
`rti1516_2025`) implemented on the Rust crate `microrti-client` of
[MicroRTI](https://github.com/microrti/microrti), behind a small C interface. The Rust client does the work
and keeps the state of the connection; the C++ code encodes and decodes the Federate Protocol messages and
carries callbacks into the federate ambassador.

| Path | Role |
| --- | --- |
| `include/RTI/`, `proto/` | the C++ API and the Federate Protocol messages, IEEE material: **never edited** |
| `include/MicroRTI/` | the public additions of this library |
| `native/` | the core: the Rust crate `microrti-cpp`, and `native/include/microrti_core.h`, its C interface |
| `src/foundation/` | exceptions, octets, plain types, text conversion |
| `src/core/` | handles, wire format, RTI ambassador, callbacks, embedded RTI |
| `src/time/`, `src/encoding/` | the logical times and authorization, the encoding helpers |
| `src/fedtime/`, `src/libauth/`, `src/standins/` | the logical time and authorization libraries, and what the RTI library is linked against in their place (`src/CMakeLists.txt`) |
| `tools/gen_cpp.py`, `tools/hla4_clauses.json` | the generator of the mechanical parts of `src/core/` |
| `tests/` | one executable per directory, with doctest (`tests/third_party/`) |

## Commands

```sh
cmake -S . -B build -DMICRORTI_WERROR=ON && cmake --build build -j
ctest --test-dir build --output-on-failure -j 4
build/tests/foundation/test_foundation --test-case='*UTF-8*'      # some cases while iterating
(cd native && cargo fmt --check && cargo clippy --all-targets --locked -- -D warnings)
```

All of them must pass before a change is proposed. Report the real totals; never state that a test passes
without having run it.

## Rules that are easy to break

* **C++14, no dependency.** The API is C++14 (12.12) and so is this library; it needs the C++ library alone.
* **The boundary is C and octets.** Only `native/include/microrti_core.h` crosses; a change to it raises
  `MRTI_ABI_VERSION`. An ambassador is a number, never an address. No C++ exception enters the core, no
  panic leaves it.
* **A signature that changes takes a new name.** So does a function or a parameter whose meaning changes. A process of
  Windows has one `microrti_core.dll`, which may be older or newer than a library that uses it. A function that was in a
  release stays in the core with its signature: it does what it did, or fails with `RTIinternalError`. The structures
  and the constants of a release do not change either. `tests/native/released/` holds the header of the last release,
  and `tests/native/interface_test.cpp` compares; a change of meaning no test sees.
* **What a federate can call without an object of the library calls `checkVersion()` first**, and is in the list of
  `tests/core/version_test.cpp`.
* **`unsafe` stays in `native/src/ffi.rs`.** No `unwrap`, `expect` or `panic!` on anything that comes from
  C++ or from the network.
* **The Rust client keeps the state.** Connect, Disconnect, Join, Resign, Evoke Callback, Evoke Multiple
  Callbacks, Enable and Disable Callbacks have functions of their own in the C interface; do not rebuild
  their state machine in C++. Every other service is a `CallRequest` given to `mrti_call`; those a federate
  uses most go to `mrti_send` without a message, as their callbacks come to `mrti_receive`. Both ways do the
  same, which `tests/core/paths_test.cpp` compares: a service or a callback that gets the short way goes into
  its lists.
* **Every service raises exactly the exceptions its declaration documents.** Another one the RTI answers
  becomes `RTIinternalError` naming it.
* **Dynamic link compatibility (12.12.1).** A federate built against the standard headers changes its RTI
  without being recompiled: nothing in `include/RTI/` changes, and the three libraries export every symbol
  those headers declare.
* **Portable.** GCC, Clang and MSVC; Linux, macOS and Windows; x86-64 and ARM64. `wchar_t` has 16 bits on
  Windows, `long` has 32 there.
* **Generated files are not edited by hand.** Change the generator, run it, commit the result.
* **The standard's prose is licensed.** Cite clause numbers ("see 8.8"); never paste text of the standard
  into code, comments, docs or tests. When the standard is silent or contradicts itself, say so where the
  choice is made.
* **Third-party material stays out.** Do not add files from another RTI product or another HLA client, and
  do not describe the internal behaviour of one.
* **Tests prove behaviour.** Drive real behaviour through the public API; each service gets its normal case
  and the exceptions it can raise. A test must fail when the code is wrong: prefer a positive witness to a
  bare "nothing happened". Never weaken or delete a test to get a green run. No fixed ports, no sleeps a
  loaded machine can stretch past a deadline.
* **The dependency on MicroRTI is a crates.io version** in `native/Cargo.toml`; never commit a path
  dependency.
