# Changelog

All notable changes to this project are documented in this file. The format is based on
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and the project follows
[Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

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
