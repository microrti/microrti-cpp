// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// A DLL that uses the core as a static RTI library in the DLL of a federate does, for free_library_program.

#include <corecrt_startup.h>

#define NOMINMAX
#include <windows.h>

#include "core.h"
#include "free_library.h"

namespace
{
   Events* told = nullptr;

   int registrations = 0;

   int atExit(void (*function)(void))
   {
      ++registrations;
      return _crt_atexit(function);
   }

   // Once for each C runtime library, however many copies of the RTI library ask.
   bool registered()
   {
      return mrti_stay(2.0, &atExit) == 0 && mrti_stay(2.0, &atExit) == 0 && registrations == 1 &&
             mrti_stay(2.0, &_crt_atexit) == 0;
   }

   // As the RTI library: when the DLL is initialized.
   bool const EARLY = registered();

   void deliver(void*, mrti_bytes const*, size_t, mrti_bytes, mrti_buffer*)
   {
      ++told->begun;
      Sleep(100);
      ++told->done;
      // The thread is not back in the core: what it runs next is still code of this DLL.
      Sleep(500);
   }

   void release(void*)
   {
      ++told->released;
      told->doneAtRelease = told->done.load();
   }

   // Destroyed by FreeLibrary.
   struct Kept
   {
      int64_t ambassador = 0;

      ~Kept()
      {
         mrti_ambassador_free(ambassador);
      }
   };
   Kept kept;
}

// Connects an ambassador to the RTI inside the process, with a callback in progress. Returns false when it cannot,
// and when mrti_stay did not register as it should.
extern "C" __declspec(dllexport) bool keep(Events* events)
{
   told = events;
   core::Buffer failure;
   core::Buffer response;
   std::string const configuration = core::field(2, "embedded:");
   std::string const request = core::field(core::listFederationExecutions, std::string());
   return EARLY && mrti_ambassador_new(&kept.ambassador, failure) == MRTI_OK &&
          core::connectWith(kept.ambassador, MRTI_IMMEDIATE, deliver, release, nullptr, core::lend(configuration),
                            core::nothing, response, failure) == MRTI_OK &&
          core::callInOnePiece(kept.ambassador, core::lend(request), response, failure) == MRTI_OK;
}
