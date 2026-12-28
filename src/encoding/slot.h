// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The place of one part in a constructed element: a copy of its own, or an element of the caller, which the
// constructed element reads and writes and never deletes. A copy of a place has a copy of its own.
#pragma once

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "encoding/datatype.h"
#include "encoding/layout.h"
#include "encoding/wire.h"

namespace microrti
{
   namespace internal
   {
      class Slot
      {
      public:
         explicit Slot(DataElement const& value)
            : _own(copyOf(value)), _at(_own.get()), _constructed(nullptr), _said()
         {
            Described described = describe(*_at);
            _constructed = described.constructed;
            _said = std::move(described.layout);
         }

         explicit Slot(DataElement* lent) : _own(), _at(nullptr), _constructed(nullptr), _said()
         {
            refer(lent, LayoutPtr());
         }

         Slot(Slot const& rhs) : Slot(rhs.element())
         {
            _said = rhs.layout();
         }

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

         // Null if the part is not a constructed element.
         Constructed const* constructed() const
         {
            return _constructed;
         }

         // What is known of the datatype: by the element, and by those that were here before it. A copy does not
         // change, and the caller may give its own element variants at any time.
         LayoutPtr layout() const
         {
            return owned() ? _said : withHint(saidByElement(), _said);
         }

         // True if a copy says this very layout, as all numbers of one size do: they have nothing to put together.
         bool says(LayoutPtr const& layout) const
         {
            return owned() && _said == layout;
         }

         // Keeps the layout of the array instead of that of a copy if both say the same, for says() to see it.
         void share(LayoutPtr const& layout)
         {
            if (owned() && !says(layout) && united(_said, layout) == _said && united(layout, _said) == layout) {
               _said = layout;
            }
         }

         // The octet boundary of a part that has nothing else to say of its datatype, 0 for any other.
         unsigned int plainBoundary() const
         {
            if (owned()) {
               return _said->isValue() ? _said->boundary() : 0;
            }
            return _constructed == nullptr && _said == nullptr ? Layout::value(_at->getOctetBoundary())->boundary() : 0;
         }

         // False if `value` is of another datatype than the element that is here. The isSameTypeAs of the templates
         // compares the class alone.
         bool accepts(DataElement const& value) const
         {
            return element().isSameTypeAs(value) && united(layout(), describe(value).layout) != nullptr;
         }

         // Replaces the copy by a copy of `value`, or writes `value` into the element of the caller, as the
         // headers of the arrays say; those of the records do not say it, and it is the same there. What was known
         // of the datatype stays known, for `value` may leave it out.
         void set(DataElement const& value)
         {
            if (_at != &value) {
               // Made before the present one goes: `value` may be a part of it.
               Slot copy(value);
               if (owned()) {
                  copy._said = withHint(copy._said, _said);
                  *this = std::move(copy);
               } else {
                  write(copy);
               }
            }
         }

         // DataElement has no assignment, so the value goes through its octets. Either element may leave out what the
         // other says: both go by one layout.
         void write(Slot const& value)
         {
            LayoutPtr const both = united(layout(), value.layout());
            if (both == nullptr) {
               refuse(L"the value does not have the datatype of the element of the caller it is written into");
            }
            Octets octets;
            {
               Handed const handed(value._constructed, both);
               value.element().encodeInto(octets);
            }
            Handed const handed(_constructed, both);
            _at->decodeFrom(octets, 0);
         }

         // Puts an element of the caller here, of a datatype of which `said` is known, or nothing if that is null.
         void refer(DataElement* lent, LayoutPtr said)
         {
            if (lent == nullptr) {
               refuse(L"a null pointer to an element");
            }
            // Given back the copy it holds, by an address `get` gave: it keeps it.
            if (lent != _own.get()) {
               _own.reset();
               _at = lent;
               _constructed = describe(*lent).constructed;
               _said = std::move(said);
            }
         }

         // Gives the element the variants that another has, without their values. What contradicts it is left aside.
         // For a prototype: another element would then have a value nobody gave it.
         void learn(Slot const& other)
         {
            if (_constructed == nullptr || other._constructed == nullptr) {
               return;
            }
            LayoutPtr const known = layout();
            if (united(known, other.layout()) != known) {
               _constructed->learn(*other._constructed);
               if (owned()) {
                  // The other place may know more than the element that is there.
                  _said = withHint(withHint(saidByElement(), _said), other.layout());
               }
            }
         }

      private:
         LayoutPtr saidByElement() const
         {
            return _constructed != nullptr ? _constructed->layout() : Layout::value(_at->getOctetBoundary());
         }

         // `hint`, which may be null, is left aside if it contradicts what is said, or itself.
         static LayoutPtr withHint(LayoutPtr const& said, LayoutPtr const& hint)
         {
            LayoutPtr const both = hint == nullptr || hint->contradicts() ? said : united(said, hint);
            return both == nullptr ? said : both;
         }

         std::unique_ptr<DataElement> _own;
         DataElement* _at;
         Constructed* _constructed;
         // What a copy says; what was said here before an element of the caller, null if nothing was.
         LayoutPtr _said;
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

      // The functions of wire.h for the part in a slot, placed by a layout that may say more than the part does.
      inline void appendPart(Slot const& part, LayoutPtr const& layout, Octets& buffer, std::size_t start)
      {
         Handed const handed(part.constructed(), layout);
         appendPart(part.element(), layout->boundary(), buffer, start);
      }

      inline std::size_t readPart(Slot const& part, LayoutPtr const& layout, Octets const& buffer, std::size_t start,
                                  std::size_t at)
      {
         Handed const handed(part.constructed(), layout);
         return readPart(part.element(), layout->boundary(), buffer, start, at);
      }

      inline std::size_t endOfPart(Slot const& part, LayoutPtr const& layout, std::size_t offset)
      {
         Handed const handed(part.constructed(), layout);
         return endOfPart(part.element(), layout->boundary(), offset);
      }
   }
}
