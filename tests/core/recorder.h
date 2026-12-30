// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// A federate ambassador that writes down every callback, and what the library tells of the exceptions of callbacks.
#pragma once

#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include <MicroRTI/Ambassador.h>
#include <RTI/FederateAmbassador.h>

#include "core/samples.h"
#include "foundation/text.h"

namespace tests
{
   struct Called
   {
      std::string message;
      std::map<std::string, std::string> fields;
   };

   class Recorder : public FederateAmbassador
   {
   public:
      std::vector<Called> calls;
      // Runs at the beginning of every callback.
      std::function<void()> during;

      struct Record
      {
         Recorder& recorder;

         Record(Recorder& owner, char const* message) : recorder(owner)
         {
            recorder.calls.push_back(Called{message, {}});
            if (recorder.during) {
               recorder.during();
            }
         }
         template <class T>
         void field(char const* name, T const& value)
         {
            recorder.calls.back().fields[name] = say(value);
         }
      };

#include "core/recorder.inc"
   };

   // What the library tells about the exceptions of callbacks while this object lives.
   class Failures
   {
   public:
      Failures()
      {
         microrti::setCallbackFailureHandler([this](microrti::CallbackFailure const& failure) {
            std::lock_guard<std::mutex> const lock(_mutex);
            std::wstring const line = failure.callback + L"|" + failure.exception + L"|" + failure.text + L"\n";
            _told += microrti::internal::toUtf8(line);
         });
      }
      ~Failures()
      {
         microrti::setCallbackFailureHandler(microrti::CallbackFailureHandler());
      }
      Failures(Failures const&) = delete;
      Failures& operator=(Failures const&) = delete;

      // A line for each: the callback, the exception and its text.
      std::string told()
      {
         std::lock_guard<std::mutex> const lock(_mutex);
         return _told;
      }

   private:
      std::mutex _mutex;
      std::string _told;
   };
}
