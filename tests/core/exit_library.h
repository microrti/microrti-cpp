// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The library of a federate that keeps its RTI ambassador in a static object, for exit_library_program.
#pragma once

#if !defined(_WIN32)
#define EXIT_LIBRARY_API __attribute__((visibility("default")))
#elif defined(EXIT_LIBRARY)
#define EXIT_LIBRARY_API __declspec(dllexport)
#else
#define EXIT_LIBRARY_API __declspec(dllimport)
#endif

// What main returns, or gives to `exit`.
constexpr int EXIT_LIBRARY_STATUS = 7;

// Joins a federation execution and keeps the ambassador. Its destructor does what the scenario says and writes to the
// file `report` how it went: "right", or what is wrong. Returns false when it cannot join.
extern "C" EXIT_LIBRARY_API bool exitLibraryKeep(char const* scenario, char const* address, char const* model,
                                                 char const* report);
