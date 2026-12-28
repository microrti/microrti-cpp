// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The ten classes of handles of RTI/Handle.h. On the Federate Protocol a handle is its octets (12.13.3.3 c);
// the library never looks inside them, so it works with the handles of any HLA 4 RTI.
#pragma once

#include <atomic>
#include <cstddef>
#include <string>

#include <RTI/Handle.h>
#include <RTI/Typedefs.h>

#include "core/wire.h"

#define MICRORTI_HANDLES(X) \
   X(FederateHandle) \
   X(ObjectClassHandle) \
   X(InteractionClassHandle) \
   X(ObjectInstanceHandle) \
   X(AttributeHandle) \
   X(ParameterHandle) \
   X(DimensionHandle) \
   X(MessageRetractionHandle) \
   X(RegionHandle) \
   X(TransportationTypeHandle) \
   /* end */

namespace microrti
{
   namespace internal
   {
      // The octets of a valid handle, shared by all its copies and never modified. An invalid handle has none.
      class HandleData
      {
      public:
         explicit HandleData(Octets octets)
            : _octets(reinterpret_cast<char const*>(octets.data), octets.size), _owners(1)
         {
         }

         HandleData(HandleData const&) = delete;
         HandleData& operator=(HandleData const&) = delete;

         Octets octets() const
         {
            return Octets(_octets);
         }

         void retain()
         {
            _owners.fetch_add(1, std::memory_order_relaxed);
         }

         // True when the last owner let go: the caller deletes the object.
         bool release()
         {
            return _owners.fetch_sub(1, std::memory_order_acq_rel) == 1;
         }

      private:
         std::string const _octets;
         std::atomic<long> _owners;
      };

      // The handle of type H with these octets; none at all make the invalid handle.
      template <class H>
      H makeHandle(Octets octets);
   }
}

namespace rti1516_2025
{
#define MICRORTI_DECLARE_HANDLE(Kind)                                               \
   class Kind##Implementation : public microrti::internal::HandleData               \
   {                                                                                \
   public:                                                                          \
      using HandleData::HandleData;                                                 \
   };                                                                               \
                                                                                    \
   class Kind##Friend                                                               \
   {                                                                                \
   public:                                                                          \
      static Kind make(microrti::internal::Octets octets)                           \
      {                                                                             \
         return Kind(octets.size == 0 ? nullptr : new Kind##Implementation(octets)); \
      }                                                                             \
                                                                                    \
      static microrti::internal::Octets octets(Kind const& handle)                  \
      {                                                                             \
         return handle._impl == nullptr ? microrti::internal::Octets() : handle._impl->octets(); \
      }                                                                             \
   };
   MICRORTI_HANDLES(MICRORTI_DECLARE_HANDLE)
#undef MICRORTI_DECLARE_HANDLE
}

namespace microrti
{
   namespace internal
   {
#define MICRORTI_HANDLE_ACCESS(Kind)                                 \
   template <>                                                       \
   inline rti1516_2025::Kind makeHandle(Octets octets)               \
   {                                                                 \
      return rti1516_2025::Kind##Friend::make(octets);               \
   }                                                                 \
                                                                     \
   /* The octets of a handle; none for the invalid one. */           \
   inline Octets octetsOf(rti1516_2025::Kind const& handle)          \
   {                                                                 \
      return rti1516_2025::Kind##Friend::octets(handle);             \
   }
      MICRORTI_HANDLES(MICRORTI_HANDLE_ACCESS)
#undef MICRORTI_HANDLE_ACCESS
   }
}
