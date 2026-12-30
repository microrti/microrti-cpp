// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// `exit` destroys the static objects of the program, never the local ones: an RTI ambassador in a local
// variable keeps its connection, and the RTI keeps its federate joined for minutes, for it to come back
// (12.13). The library therefore closes what is still open, at the last moment: an RTI ambassador in a static
// object must first be destroyed as its federate wants, with its own Resign and its own Disconnect.
//
// That moment is the end of the list of functions `exit` calls, which are called last registered first.
//
// * Linux and other ELF systems: a function of the section .fini_array runs after the whole list, in a shared
//   library as in a static one. The GNU C library destroys the objects of a shared library loaded with the program
//   later still, from a function of that same section of the library: when this library is linked into that one, the
//   priority puts closeConnections after it.
// * macOS: such a function is itself an entry of that list, registered when the library is initialized: before
//   the program, for a shared library. The objects of a static library are initialized after those of the
//   program that are linked before it: a namespace-scope object of these is destroyed after this, unless its
//   constructor made an RTI ambassador.
// * Windows: `atexit` in a DLL has a list of its own, run once ExitProcess has ended all the other threads,
//   which is too late to tell the RTI anything. _crt_atexit registers in the list of the process, which the C
//   runtime shared with the program (/MD) holds. In a static library, init_seg(lib) puts this before the
//   objects of the program. The function is one of the core, a DLL of its own that stays loaded: this library may
//   be part of a DLL that FreeLibrary unloads long before the process ends. Several DLLs may each have a copy of
//   this library: the first one registers for all that share its C runtime. Registered again by a DLL loaded later,
//   the function would run before the static objects of the program are destroyed.

#include "core/process_end.h"

#include <microrti_core.h>

#include <cstdlib>

#ifdef _WIN32
#include <corecrt_startup.h>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#ifdef _MSC_VER
#pragma warning(disable : 4073) // The objects of this file are initialized with those of libraries: on purpose.
#pragma init_seg(lib)
#endif

namespace
{
   // How long the end of the process may take when an RTI does not answer, in seconds.
   constexpr double LIMIT = 2.0;

#if defined(_WIN32)
   // The program or the DLL that holds this code.
   HMODULE moduleOfThis(DWORD flag)
   {
      static char const here = 0;
      HMODULE module = nullptr;
      static_cast<void>(GetModuleHandleExW(flag | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                                           reinterpret_cast<LPCWSTR>(&here), &module));
      return module;
   }

   // Keeps the DLL of the RTI library loaded until the end of the process, as `-z nodelete` does elsewhere. A
   // static library is part of the program or of a DLL of the federate, which goes when the federate wants. Nothing
   // here depends on it: what the core calls in the library is given back with each RTI ambassador.
   void stayLoaded()
   {
#ifndef STATIC_RTI
      static_cast<void>(moduleOfThis(GET_MODULE_HANDLE_EX_FLAG_PIN));
#endif
   }

   // Whether `exit` runs the list of the C runtime library this is linked to. A DLL with a runtime of its own (/MT)
   // has a list of its own too, which FreeLibrary runs: it would end the connections of all the others.
   bool runtimeIsShared()
   {
#ifdef _DLL
      return true;
#else
      return moduleOfThis(GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT) == GetModuleHandleW(nullptr);
#endif
   }

   bool registerInProcess()
   {
      stayLoaded();
      return mrti_stay(LIMIT, runtimeIsShared() ? &_crt_atexit : nullptr) == 0;
   }
#elif defined(__APPLE__)
   void closeConnections()
   {
      mrti_end_connections(LIMIT);
   }
#else
   // 101 is the first priority left to programs, whose function is called last.
   __attribute__((destructor(101))) void closeConnections()
   {
      mrti_end_connections(LIMIT);
   }
#endif

   // Whether closeConnections will be called. When it cannot be registered, the process ends as it would
   // without it.
   bool registered()
   {
#if defined(_WIN32)
      static bool const done = registerInProcess();
#elif defined(__APPLE__)
      static bool const done = std::atexit(&closeConnections) == 0;
#else
      static bool const done = true;
#endif
      return done;
   }

   // When the library is initialized, or earlier when a static object of the program makes an RTI ambassador.
   bool const EARLY = registered();
}

namespace microrti
{
   namespace internal
   {
      void closeConnectionsAtExit()
      {
         static_cast<void>(registered());
      }

#ifdef _WIN32
      bool threadsAreGone()
      {
         // The core sees it, and refuses everything from then on. Before that this function cannot fail: it needs no
         // state, and writes nothing where a pointer is null (the test "the versions" of tests/native).
         return mrti_core_version(nullptr, nullptr) != MRTI_OK;
      }
#endif
   }
}
