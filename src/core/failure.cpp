// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include "core/failure.h"

#include <exception>

#include <RTI/Exception.h>

#include "foundation/text.h"

namespace microrti
{
   namespace internal
   {
      namespace
      {
         typedef void (*Thrower)(std::wstring const& details);

         template <class E>
         [[noreturn]] void throwAs(std::wstring const& details)
         {
            throw E(details);
         }

         struct Entry
         {
            char const* name;
            Thrower thrower;
         };

         // In the order of ExceptionId.
         Entry const EXCEPTIONS[] = {
#define MICRORTI_EXCEPTION_ENTRY(Name) {#Name, &throwAs<rti1516_2025::Name>},
            MICRORTI_EXCEPTIONS(MICRORTI_EXCEPTION_ENTRY)
#undef MICRORTI_EXCEPTION_ENTRY
         };
      }

      Failure Failure::of(CoreBuffer const& buffer)
      {
         Octets const octets = buffer.octets();
         char const* const text = reinterpret_cast<char const*>(octets.data);
         std::size_t end = 0;
         while (end < octets.size && text[end] != '\n') {
            ++end;
         }
         Failure failure;
         failure.name.assign(end == 0 ? "RTIinternalError" : text, end == 0 ? 16 : end);
         if (end < octets.size) {
            failure.details = fromUtf8(text + end + 1, octets.size - end - 1);
         }
         return failure;
      }

      void raise(ExceptionId id, std::wstring const& details)
      {
         EXCEPTIONS[static_cast<std::size_t>(id)].thrower(details);
         std::terminate();
      }

      void raise(Failure const& failure, RaisedList raised)
      {
         for (ExceptionId const id : raised) {
            if (failure.name == EXCEPTIONS[static_cast<std::size_t>(id)].name) {
               raise(id, failure.details);
            }
         }
         if (failure.name == "RTIinternalError") {
            throw rti1516_2025::RTIinternalError(failure.details);
         }
         std::wstring const name = fromUtf8(failure.name);
         throw rti1516_2025::RTIinternalError(failure.details.empty() ? name : name + L": " + failure.details);
      }

      void raiseMalformed(WireError const& error)
      {
         throw rti1516_2025::RTIinternalError(L"malformed message from the RTI: " + fromUtf8(error.what()));
      }

      void check(std::int32_t outcome, CoreBuffer const& failure, RaisedList raised)
      {
         if (outcome != MRTI_OK) {
            raise(Failure::of(failure), raised);
         }
      }

      void check(std::int32_t outcome, CoreBuffer const& failure)
      {
         static ExceptionId const raised[] = {ExceptionId::RTIinternalError};
         check(outcome, failure, raised);
      }

      void checkVersion()
      {
         // On Windows the core is a library of its own, and a process has one, for all the DLLs that need it.
         std::uint32_t const version = mrti_abi_version();
         if (version != MRTI_ABI_VERSION) {
            throw rti1516_2025::RTIinternalError(L"the core of the library is of another version: interface " +
                                                 std::to_wstring(version) + L" instead of " +
                                                 std::to_wstring(MRTI_ABI_VERSION));
         }
      }
   }
}
