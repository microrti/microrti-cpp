// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// From the failures of the core to the exceptions of the API.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include <microrti_core.h>

#include "core/wire.h"
#include "foundation/exception_names.h"

namespace microrti
{
   namespace internal
   {
      // The exceptions of the API, as numbers for the lists of what a service raises.
      enum class ExceptionId
      {
#define MICRORTI_EXCEPTION_ID(Name) Name,
         MICRORTI_EXCEPTIONS(MICRORTI_EXCEPTION_ID)
#undef MICRORTI_EXCEPTION_ID
      };

      // Octets the core gave; released with this object.
      class CoreBuffer
      {
      public:
         CoreBuffer() = default;
         ~CoreBuffer()
         {
            mrti_buffer_free(&_buffer);
         }
         CoreBuffer(CoreBuffer&& other) noexcept : _buffer(other._buffer)
         {
            other._buffer = mrti_buffer{nullptr, 0, 0};
         }
         CoreBuffer(CoreBuffer const&) = delete;
         CoreBuffer& operator=(CoreBuffer const&) = delete;

         mrti_buffer* out()
         {
            return &_buffer;
         }

         Octets octets() const
         {
            return Octets(_buffer.data, _buffer.length);
         }

      private:
         mrti_buffer _buffer = {nullptr, 0, 0};
      };

      // The exceptions the declaration of a service documents.
      class RaisedList
      {
      public:
         template <std::size_t N>
         RaisedList(ExceptionId const (&ids)[N]) : _first(ids), _count(N)
         {
         }

         ExceptionId const* begin() const
         {
            return _first;
         }
         ExceptionId const* end() const
         {
            return _first + _count;
         }

      private:
         ExceptionId const* _first;
         std::size_t _count;
      };

      // An exception by its name, as the Federate Protocol carries it (12.13.3.3 i).
      struct Failure
      {
         std::string name;
         std::wstring details;

         // What the core left in the last argument of a function that failed.
         static Failure of(CoreBuffer const& buffer);
      };

      // Raises a failure as the class of its name when the list holds it, and as RTIinternalError naming it
      // otherwise: a service raises what its declaration documents, nothing else.
      [[noreturn]] void raise(Failure const& failure, RaisedList raised);

      // Raises the exception itself.
      [[noreturn]] void raise(ExceptionId id, std::wstring const& details);

      // RTIinternalError for a message of the RTI that cannot be read.
      [[noreturn]] void raiseMalformed(WireError const& error);

      // Raises what a function of the core left when it failed.
      void check(std::int32_t outcome, CoreBuffer const& failure, RaisedList raised);

      // Nothing but RTIinternalError.
      void check(std::int32_t outcome, CoreBuffer const& failure);

      // RTIinternalError when the core is that of another version of the library. Whatever a federate can call without
      // an object of this library calls this before anything else of the core.
      void checkVersion();

      inline mrti_bytes lend(Octets octets)
      {
         // The core takes a null address for "not given".
         static std::uint8_t const nothing = 0;
         return mrti_bytes{octets.data == nullptr ? &nothing : octets.data, octets.size};
      }

      inline mrti_bytes lend(std::string const& text)
      {
         return lend(Octets(text));
      }

      inline mrti_bytes notGiven()
      {
         return mrti_bytes{nullptr, 0};
      }
   }
}
