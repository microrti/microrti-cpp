# Releasing MicroRTI for C++

A version is a release of GitHub with one archive per platform and their SHA-256. There is no package manager:
a project takes an archive with `find_package(MicroRTI)`, or the sources with `FetchContent`. Pushing the tag is the
decision: the release workflow builds everything, tries it, and publishes it if all of it works.

| Archive `microrti-cpp-X.Y.Z-...` | File names end with | Needs |
| --- | --- | --- |
| `linux-x86_64.tar.gz`, `linux-aarch64.tar.gz` | `gcc8.so` | glibc 2.28 or newer, GCC 8 or newer (or Clang with its C++ library) |
| `linux-musl-x86_64.tar.gz`, `linux-musl-aarch64.tar.gz` | `gcc<N>.so` | musl 1.2 or newer, the GCC `N` of the image that built it or newer |
| `macos-aarch64.tar.gz`, `macos-x86_64.tar.gz` | `clang17.dylib` | macOS 11 (ARM64) or 10.13 (x86-64), Xcode 16.4 or newer |
| `windows-x86_64.zip`, `windows-aarch64.zip` | `vc143.dll`, `vc143d.dll` for Debug | Windows 10 or newer, Visual Studio 2022 or newer |

An archive holds:

* `include/RTI/` (the headers of the standard) and `include/MicroRTI/`;
* `lib/` (and `bin/` on Windows): the RTI library, the logical time library, the authorization library (12.12.1.1);
  on Windows also `microrti_core.dll`, which the RTI library loads;
* `lib/cmake/MicroRTI/`: the package of `find_package(MicroRTI)`;
* `core/`: the core written in Rust, alone, with its C interface. With it the C++ sources of the same version are
  compiled again by another compiler, without Rust (`core/README.txt`);
* `share/doc/microrti-cpp/`: the licences, those of the crates of the core included, the README, the changelog.

## File names

The standard leaves the names of the three libraries to SISO-REF-080-2023, clause 5:
`lib<rti|fedtime|authorizer>1516_<year><compiler marker>[_32][d]`, then `.so`, `.dylib` or `.dll`. A federate finds
its libraries by these names: with the same names, it changes its RTI without being compiled or linked again. A marker
names the oldest compiler a library serves, which is why the archives are built with an old one.
`cmake/MicroRTINaming.cmake` says what was decided where that document is silent or does not match the standard.

To give the libraries the names of another build, for a federate that is already linked to them, the options of CMake
are `MICRORTI_COMPILER_MARKER` (`-DMICRORTI_COMPILER_MARKER=gcc7`) and, for a whole name, `MICRORTI_RTI_NAME`,
`MICRORTI_FEDTIME_NAME` and `MICRORTI_AUTHORIZER_NAME`.

On Linux `LD_LIBRARY_PATH` (on macOS `DYLD_LIBRARY_PATH`) names the libraries to use in the place of those a federate
was linked to, unless its run path goes first: with the linker of AlmaLinux 8, for one, link the federate with
`-Wl,--enable-new-dtags`. On Windows the libraries next to the program are the ones it uses.

On macOS a program also remembers in which library it found each symbol. The RTI library re-exports there the two
functions of the other libraries, for the programs that found them in the RTI library of another RTI. A program that
calls `LogicalTimeFactoryFactory` or `AuthorizerFactoryFactory` itself should name `fedtime` and `authorizer` before
`rti` when it is linked: it then starts with every RTI.

## Each version

A version is built on crates of MicroRTI that are on crates.io: those `native/Cargo.toml` names must be published
first, and `Cargo.lock` takes them from there, never from a path. The network tests of the CI run against the server
of the MicroRTI release that `MICRORTI_REF` names in `.github/workflows/ci.yml`, with the SHA-256 of its archives (from
the `sha256.sum` of that release): move them to the release of the crates.

1. **Version.** `project(microrti-cpp VERSION X.Y.Z ...)` in `CMakeLists.txt`; `version = "X.Y.Z"` in
   `native/Cargo.toml`, then `cargo build` once in `native/` without `--locked` to update `Cargo.lock`. The version
   `find_package(MicroRTI X.Y REQUIRED)` asks for in `tests/package/federate/CMakeLists.txt`, and those of the README.
2. **Changelog.** The section `## [Unreleased]` becomes `## [X.Y.Z] - YYYY-MM-DD`: it is the text of the release.
3. **Trial.** Push the commit on a branch: the CI must be green, and so must the release workflow. It runs when the
   build files, `native/` or `tests/package/` change; otherwise start it by hand from the *Actions* tab. A trial
   publishes nothing; its archives can be downloaded from the run for 14 days.
4. **Tag.** On `main`, `git tag -a vX.Y.Z -m "MicroRTI for C++ X.Y.Z"` and push the tag.
5. **Workflow.** It checks that the tag, `CMakeLists.txt` and the crate have the same version and that the changelog
   has its section, builds and tries the eight archives, and publishes them with `<archive>.sha256` and `sha256.sum`.
   If any of it fails, nothing is published: fix, delete the tag, and tag again.
6. **After.** `CMakeLists.txt` and `native/Cargo.toml` go to the next version, the changelog gets a new
   `## [Unreleased]`, and `native/include/microrti_core.h` of the tag is copied to `tests/native/released/`: the tests
   compare the C interface with that of the last release. The release workflow fails for the next version without that
   copy (`.github/check-released-header.sh`).

No secret is needed: the last job writes the release with the token GitHub gives it, and it is the only job that may
write.

## What the workflow proves before anything is published

* Each archive is built on its own platform, those of Linux in the images of the Python wheels (`manylinux_2_28`,
  `musllinux_1_2`), which fixes the oldest glibc and musl; the C++ layer for glibc is compiled by GCC 8.
* The test suite runs on the libraries of the archive where they are built (Release, and Debug too on Windows). The
  network tests are skipped there: they need the server of MicroRTI, and the CI runs them. A test skipped without
  being in the written list of `.github/build-archive.sh` is a failure (`.github/run-tests.sh`); in the CI that list is
  empty.
* The three libraries export what the public headers declare, all of it and nothing else
  (`tests/package/check_exports.py`, which has Clang read the headers).
* The archive is unpacked, in a directory whose name has a space, where there is no Rust: AlmaLinux 8 (glibc 2.28,
  GCC 8), Ubuntu 24.04, Alpine Linux, macOS and Windows, on x86-64 and ARM64. A federate is built there with
  `find_package`, runs a federation on the RTI inside the process, then runs with the logical time library of a
  federation in the place of ours, linked to it and, without being linked again, in its place on the disk.
* The C++ sources are compiled there again on the core of the archive, and their tests pass.
