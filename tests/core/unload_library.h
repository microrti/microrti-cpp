// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// What unload_program finds in the DLL of a federate it loads. Each returns false when it went wrong, and says why.
#pragma once

#include <atomic>

// The program finds them by their names, and is not linked to the DLL.
#ifdef UNLOAD_LIBRARY
#define UNLOAD_LIBRARY_API __declspec(dllexport)
#else
#define UNLOAD_LIBRARY_API
#endif

// Creates a federation execution, joins it and keeps the ambassador. The address "own": an RTI the DLL keeps too.
extern "C" UNLOAD_LIBRARY_API bool unloadKeep(char const* address, char const* model, char const* federation);
// Ends the connection of the ambassador, which is kept.
extern "C" UNLOAD_LIBRARY_API bool unloadClose();
// Whether the ambassador still has its services and its callbacks.
extern "C" UNLOAD_LIBRARY_API bool unloadServed();
// Returns with a callback in progress, which takes that long and is counted at its end; the immediate model.
extern "C" UNLOAD_LIBRARY_API bool unloadBusy(int milliseconds, std::atomic<int>* over);
// Whether the federate of unloadKeep has left its federation execution, which is destroyed. Waits far less than the
// ten minutes the server keeps the session of a federate that vanished.
extern "C" UNLOAD_LIBRARY_API bool unloadLeft(char const* address, char const* federation);
