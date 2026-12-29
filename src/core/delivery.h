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

      // The method of the federate ambassador for one alternative (generated); empty for a number that is none.
      wchar_t const* nameOfCallback(int alternative);

      // The logical time implementation of the callback the calling thread is delivering for this ambassador;
      // empty without one.
      std::wstring timeNameOfCallback(std::int64_t ambassador);

      // What Connect gives the core: the context of microrti_deliver_callback, which the core releases with
      // microrti_release_delivery.
      void* newDelivery(std::int64_t ambassador, rti1516_2025::FederateAmbassador& federate);
      extern "C" void microrti_deliver_callback(void* context, mrti_bytes const* request, std::size_t pieces,
                                                mrti_bytes timeName, mrti_buffer* failure);
      extern "C" void microrti_release_delivery(void* context);
   }
}
