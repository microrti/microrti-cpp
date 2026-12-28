// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The place of one part in a constructed element: a copy of its own, or an element of the caller, which the
// constructed element reads and writes and never deletes. A copy of a place has a copy of its own.
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "encoding/datatype.h"
#include "encoding/wire.h"

namespace microrti
{
   namespace internal
   {
      class Slot
      {
      public:
         explicit Slot(DataElement const& value) : Slot(value, describe(value)) {}

         explicit Slot(DataElement* lent) : _own(), _at(nullptr), _lent(nullptr), _description(COMPLETE)
         {
            refer(lent);
         }

         Slot(Slot const& rhs) : Slot(rhs.element(), rhs.description()) {}
         Slot(Slot&& rhs) noexcept = default;
         Slot& operator=(Slot const&) = delete;
         Slot& operator=(Slot&& rhs) noexcept = default;

         DataElement& element() const
         {
            return *_at;
         }

         bool owned() const
         {
            return _own != nullptr;
         }

         // What the element says of its datatype. The caller may give its own element variants at any time.
         Description description() const
         {
            return _lent != nullptr ? _lent->description() : _description;
         }

         // Replaces the copy by a copy of `value`, or writes `value` into the element of the caller, as the
         // headers of the arrays say; those of the records do not say it, and it is the same there.
         // DataElement has no assignment, so `value` goes through its octets.
         void set(DataElement const& value)
         {
            if (_own) {
               // The new copy is made before the present one goes: `value` may be that one, or a part of it.
               *this = Slot(value);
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
               _lent = constructedOf(*lent);
               _description = COMPLETE;
            }
         }

      private:
         Slot(DataElement const& value, Description description)
            : _own(copyOf(value)), _at(_own.get()), _lent(nullptr), _description(description)
         {
         }

         std::unique_ptr<DataElement> _own;
         DataElement* _at;
         // The implementation of a constructed element of the caller, asked each time; null for any other.
         Constructed const* _lent;
         // For all the others: a copy does not change.
         Description _description;
      };

      typedef std::vector<Slot> Slots;

      // The element of a slot, to be put at its octet boundary: refuses if that is not known.
      inline DataElement& placeable(Slot const& slot, wchar_t const* what)
      {
         if (slot.description() == LAYOUT_UNKNOWN) {
            refuseUnknownLayout(what);
         }
         return slot.element();
      }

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
