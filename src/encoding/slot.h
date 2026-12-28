// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The place of one part in a constructed element: a copy of its own, or an element of the caller, which the
// constructed element reads and writes and never deletes. A copy of a place has a copy of its own.
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "encoding/wire.h"

namespace microrti
{
   namespace internal
   {
      class Slot
      {
      public:
         explicit Slot(DataElement const& value) : _own(copyOf(value)), _at(_own.get()) {}

         explicit Slot(DataElement* lent) : _own(), _at(nullptr)
         {
            refer(lent);
         }

         Slot(Slot const& rhs) : Slot(rhs.element()) {}
         Slot(Slot&& rhs) noexcept : _own(std::move(rhs._own)), _at(rhs._at) {}
         Slot& operator=(Slot const&) = delete;

         DataElement& element() const
         {
            return *_at;
         }

         // Replaces the copy by a copy of `value`, or writes `value` into the element of the caller, as the
         // headers of the arrays say; those of the records do not say it, and it is the same there.
         // DataElement has no assignment, so `value` goes through its octets.
         void set(DataElement const& value)
         {
            if (_own) {
               std::unique_ptr<DataElement> copy = copyOf(value);
               _own.swap(copy);
               _at = _own.get();
            } else if (_at != &value) {
               Octets octets;
               value.encodeInto(octets);
               _at->decodeFrom(octets, 0);
            }
         }

         void refer(DataElement* lent)
         {
            if (lent == nullptr) {
               refuse(L"a null pointer to an element");
            }
            // Given back the copy it holds, by an address `get` gave: it keeps it.
            if (lent != _own.get()) {
               _own.reset();
               _at = lent;
            }
         }

      private:
         std::unique_ptr<DataElement> _own;
         DataElement* _at;
      };

      typedef std::vector<Slot> Slots;

      // `index`, which must be the index of a slot.
      inline std::size_t checkedIndex(Slots const& slots, std::size_t index)
      {
         if (index >= slots.size()) {
            refuse(L"no element at index " + std::to_wstring(index) + L" of " + std::to_wstring(slots.size()));
         }
         return index;
      }
   }
}
