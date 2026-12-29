// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include "core/callback_failure.h"

#include <cstdio>
#include <memory>
#include <mutex>
#include <string>

#include "core/process_end.h"
#include "foundation/text.h"

namespace microrti
{
   namespace
   {
      struct Handler
      {
         std::mutex mutex;
         // Shared with the threads that call it: another one may be given meanwhile, by the function itself too.
         std::shared_ptr<CallbackFailureHandler const> function;
      };

      // Never destroyed: a static RTI ambassador of the federate may outlive any object of this file.
      Handler& handler()
      {
         static Handler& handler = *new Handler();
         return handler;
      }

      void writeLine(CallbackFailure const& failure)
      {
         std::string line = "MicroRTI: the callback " + internal::toUtf8(failure.callback) + " failed: ";
         line += failure.exception.empty() ? "it threw something that is no exception class"
                                           : internal::toUtf8(failure.exception) + ": " +
                                                internal::toUtf8(failure.text);
         line += '\n';
         // In one piece: several connections may write at once.
         std::fwrite(line.data(), 1, line.size(), stderr);
      }
   }

   void setCallbackFailureHandler(CallbackFailureHandler const& function)
   {
      std::shared_ptr<CallbackFailureHandler const> given;
      if (function) {
         given = std::make_shared<CallbackFailureHandler const>(function);
      }
      Handler& current = handler();
#ifdef _WIN32
      if (internal::threadsAreGone()) {
         return;
      }
#endif
      std::lock_guard<std::mutex> const lock(current.mutex);
      // The function replaced is destroyed after the lock is released, by `given`.
      current.function.swap(given);
   }

   namespace internal
   {
      void tellCallbackFailure(CallbackFailure const& failure) noexcept
      {
         try {
            std::shared_ptr<CallbackFailureHandler const> function;
            {
               Handler& current = handler();
               std::lock_guard<std::mutex> const lock(current.mutex);
               function = current.function;
            }
            if (function) {
               (*function)(failure);
            } else {
               writeLine(failure);
            }
         } catch (...) {
            // There is nobody left to tell, and the next callbacks are to be delivered.
         }
      }
   }
}
