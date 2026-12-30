// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// `free_library_program <DLL>` unloads a DLL that keeps a connected RTI ambassador in a static object, while a
// callback of it is in progress. FreeLibrary returns once the thread of that callback has left the DLL, not when
// the callback is done: a thread that is still in there crashes when it goes on. The core stays.

#define NOMINMAX
#include <windows.h>

#include <chrono>
#include <cstdio>
#include <thread>

#include "free_library.h"

namespace
{
   int failed(char const* what)
   {
      std::fprintf(stderr, "%s\n", what);
      return 1;
   }
}

int main(int count, char** arguments)
{
   if (count != 2) {
      return 2;
   }
   // A crash is the status of the process, not a dialog.
   SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
   static Events events;
   HMODULE const library = LoadLibraryA(arguments[1]);
   if (library == nullptr) {
      return failed("the DLL cannot be loaded");
   }
   FARPROC const keep = GetProcAddress(library, "keep");
   if (keep == nullptr || !reinterpret_cast<Keep>(reinterpret_cast<void*>(keep))(&events)) {
      return failed("the DLL has no callback in progress");
   }
   while (events.begun == 0) {
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
   }
   if (FreeLibrary(library) == 0) {
      return failed("FreeLibrary fails");
   }
   HMODULE found = nullptr;
   if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                          reinterpret_cast<char const*>(keep), &found) != 0) {
      return failed("the DLL is still there");
   }
   if (GetModuleHandleA("microrti_core.dll") == nullptr) {
      return failed("the core is gone");
   }
   if (events.done != 1 || events.released != 1 || events.doneAtRelease != 1) {
      return failed("the context was not released once, after the callback");
   }
   // Time for what the core still has to do, and for a thread left in the DLL to crash.
   std::this_thread::sleep_for(std::chrono::milliseconds(1000));
   return events.begun == 1 && events.released == 1 ? 0 : failed("the core calls a DLL that is gone");
}
