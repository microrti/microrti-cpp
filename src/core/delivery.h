// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// From the callbacks of the core to the methods of the federate ambassador.
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

#include <microrti_core.h>

#include <RTI/FederateAmbassador.h>
#include <RTI/time/LogicalTime.h>
#include <RTI/time/LogicalTimeFactory.h>

#include "core/wire.h"

namespace microrti
{
   namespace internal
   {
      // The logical times of the callbacks of one connection. The core names their implementation with each
      // callback: that of the Join the callback belongs to, also while that Join is returning to the federate,
      // and after a resignation.
      class CallbackTimes
      {
      public:
         // The implementation of the next callback, in UTF-8.
         void use(Octets implementationName);

         // Throws WireError for octets that are no time of the implementation, or without an implementation.
         std::unique_ptr<rti1516_2025::LogicalTime> decode(Octets octets);

         std::string const& implementationName() const
         {
            return _name;
         }

      private:
         std::string _name;
         std::unique_ptr<rti1516_2025::LogicalTimeFactory> _factory;
      };

      // Invokes the method of the federate ambassador for one alternative of CallbackRequest (generated).
      void dispatch(rti1516_2025::FederateAmbassador& receiver, CallbackTimes& times, int alternative, Reader r);

      // The same for a callback with values, which comes without a message (generated).
      void dispatch(rti1516_2025::FederateAmbassador& receiver, CallbackTimes& times, mrti_received const& received);

      // The method of the federate ambassador for one alternative (generated); empty for a number that is none.
      wchar_t const* nameOfCallback(int alternative);

      // The logical time implementation of the callback the calling thread is delivering for this ambassador;
      // empty without one.
      std::wstring timeNameOfCallback(std::int64_t ambassador);

      // What Connect gives the core for the callbacks of a connection: the functions, and a context the core
      // releases.
      mrti_receiver newReceiver(std::int64_t ambassador, rti1516_2025::FederateAmbassador& federate);
   }
}
