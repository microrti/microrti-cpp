# Changelog

All notable changes to this project are documented in this file. The format is based on
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and the project follows
[Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

## [0.2.0] - 2026-12-31

### Changed

- Updates, interactions, their callbacks and the advance of time no longer go through a serialized message between the
  library and its core. With the RTI inside the process a message sent and received costs a fifth fewer instructions,
  and two fifths fewer with 100 parameters; over the network the octets are the same as before.
- With the RTI inside the process, measured against 0.1.0 in two series: round trips of up to 1 KiB take 9 to 17 % less
  time, those of 10 and 100 attributes 18 to 27 % less, a time step 3 to 8 % less; up to 64 KiB, 11 to 37 % more
  interactions are delivered per second, and 22 to 42 % more updates. Round trips of 64 KiB take 9 % less at best, and
  those of 1 MB as long as before. The 0.1.0 that was measured is built on the Rust crates 0.8.3 and this version on
  0.8.4, so a part of the gain may come from there. The figures are in the README, under "Speed", and in
  `docs/SPEED.md`.
- On Windows, where a process has one core for all its DLLs, `microrti::EmbeddedRti` and `rtiVersion()` refuse the
  core of another version with `RTIinternalError`, as `RTIambassadorFactory` did. The README tells under "Limits" what
  becomes of two versions in one process.
- On Linux and macOS, the program and each shared object that are linked to the static libraries now always have a core
  of their own, also when they are of one version: `embedded:`, and the schemes of `EmbeddedRti::registerScheme`, lead
  to another RTI in each. On Linux, shared objects that were linked to the program, or loaded with `RTLD_GLOBAL`, shared
  the core of the first one; on macOS, a program could share that of a shared object it was linked to. Take the shared
  libraries for federates of several of them that meet in the RTI inside the process.

### Fixed

- On Linux and macOS, a shared object linked to the installed static libraries showed the functions of its core. On
  Linux, two such plug-ins of different versions, loaded with `RTLD_GLOBAL`, both used the core of the first; on macOS,
  a program could use that of a shared object of another version it was linked to. The CMake target `MicroRTI::rti` now
  hides them: a shared object linked to this version works next to one of any version.
- On macOS, a project that asks for a CMake older than 3.17 and builds the static libraries from the sources, with
  `FetchContent` for one, was not linked: the functions of the core were missing.

## [0.1.1] - 2026-12-30

### Changed

- On top of the Rust crates 0.8.4 of MicroRTI (they were 0.8.3). A federate needs no change.

### Fixed

- On Windows, a program that unloaded the library, or a DLL that holds it, ended with an access violation: `exit`
  called a function of the library that was gone. It did so even when nothing had been left open, and when the library
  had not been used at all. Where the RTI at the address `embedded:` had been used, the crash came sooner, a moment
  after `FreeLibrary`. The core now stays loaded until the end of the process, and so does the RTI library when it is
  a DLL; a DLL of the federate that holds the static libraries is unloaded as before.
- On Windows, `FreeLibrary` never returned when the DLL kept an RTI ambassador connected in the immediate model, or a
  `microrti::EmbeddedRti`, in a static object. It returns, the RTI is told at once that the federate leaves, and a
  callback in progress is waited for. The README tells under "Limits" what is still not covered.
- On Windows, to unload a DLL that holds the static libraries and a C runtime library of its own (`/MT`) ended the
  connections of all the other DLLs and of the program to RTIs of the network, and no RTI ambassador could connect to
  one any more.
- On Windows, a program that holds the static libraries and loads a DLL that holds them too could not resign in the
  destructor of a static object any more: the connections of the process ended before that.
- On Windows, a thread with a connected RTI ambassador in a `thread_local` object could wait for ever at its end: when
  the thread had never called the library before, and, for an object in a DLL of the program, when the core was built
  with a Rust older than 1.98. The archives are built with a newer one.
- On Windows, `LoadLibrary` never returned when the constructor of a static object of the DLL connected to an RTI of
  the network: Connect fails with `RTIinternalError` there. So it does when such a constructor ends a connection in
  the immediate model and connects again, which waited for ever as well.
- On Windows, `microrti::closeConnection` or Disconnect in the destructor of a static object of a DLL waited for ever
  when another thread was ending the connection of the same ambassador.

## [0.1.0] - 2026-12-29

First release: the C++ interface of HLA 4 (IEEE Std 1516.1-2025), on top of the Rust crates 0.8.3 of MicroRTI.

### Added

- Every service of the standard interface, in C++14, under the standard headers and the library names of SISO-REF-080:
  the RTI library, `fedtime` with `HLAinteger64Time` and `HLAfloat64Time`, and `authorizer` with `HLAauthorizer`.
- Connections to an RTI by the Federate Protocol, over `tcp`, `tls`, `ws` and `wss`, and an RTI inside the process at the
  address `embedded:`, with no server to start.
- The callback models `HLA_IMMEDIATE` and `HLA_EVOKED`, and the data elements of the encoding helpers.
- `microrti::EmbeddedRti`, an RTI of the program's own; `microrti::closeConnection`; and
  `microrti::setCallbackFailureHandler`, told of what a callback throws.
- Archives for Linux (glibc and musl), macOS and Windows, on x86-64 and ARM64, with a CMake package. They need no Rust.

### Known limits

- The README lists them under "Limits", among them what Windows does not allow at the end of a thread, of a DLL and of
  the process.
- With the RTI inside the process, large values and objects with many attributes are slower than in Rust: the README
  gives the figures under "Speed". Over the network the two are alike.
