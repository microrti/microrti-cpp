// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// What free_library_program and the DLL it unloads share.
#pragma once

#include <atomic>

// In the memory of the program: the DLL is gone when it is read.
struct Events
{
   // How many callbacks have begun, and have done all they have to do for the federate.
   std::atomic<int> begun{0};
   std::atomic<int> done{0};
   // How many times the core released the context, and how many callbacks were done then.
   std::atomic<int> released{0};
   std::atomic<int> doneAtRelease{0};
};

using Keep = bool (*)(Events* events);
