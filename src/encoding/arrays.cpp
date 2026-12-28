// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// HLAfixedArray and HLAvariableArray (IEEE 1516.2-2025, 4.14.10.4 and 4.14.10.5): elements of one datatype,
// each at its octet boundary, nothing after the last one; the variable array has their number in front.
//
// The octet boundary of the datatype is told by the prototype and by all the elements together (layout.h): each may
// leave variants out. The prototype learns those of the elements the array is given, and keeps them when the element
// goes: an array without elements has an octet boundary too, and an element decoded later takes any value the others
// can. An element that contradicts the others is refused, when it is given or, if it is of the caller and changed
// since then, when the array is encoded or decoded.
//
// A variable array without elements is its count alone: the clause pads the count for the first element, and there is
// none. As long as nothing tells the octet boundary, elements have no place, but for the one of a fixed array of
// one, which begins where the array does.

#include <RTI/encoding/HLAfixedArray.h>
#include <RTI/encoding/HLAvariableArray.h>

#include <algorithm>
#include <utility>

#include <RTI/VariableLengthData.h>

#include "encoding/datatype.h"
#include "encoding/slot.h"
#include "encoding/wire.h"

using namespace microrti::internal;

namespace microrti
{
   namespace internal
   {
      namespace
      {
         class Elements
         {
         public:
            // `own` is the octet boundary of the array without its elements.
            Elements(DataElement const& prototype, unsigned int own) : _own(own), _prototype(prototype), _slots() {}

            // The prototype, or an element of the caller that was given variants since the array got it.
            DataElement const& type() const
            {
               LayoutPtr const known = _prototype.layout();
               for (Slot const& slot : _slots) {
                  if (!slot.owned() && united(known, slot.layout()) != known) {
                     return slot.element();
                  }
               }
               return _prototype.element();
            }

            std::size_t size() const
            {
               return _slots.size();
            }

            DataElement const& at(std::size_t index) const
            {
               return _slots[checkedIndex(_slots, index)].element();
            }

            // Puts copies of the prototype in the place of all the elements.
            void fill(std::size_t size)
            {
               _slots.clear();
               _slots.reserve(size);
               while (_slots.size() < size) {
                  _slots.push_back(_prototype);
               }
            }

            void add(Slot slot)
            {
               match(slot, _slots.size());
               slot.share(_prototype.layout());
               _slots.push_back(std::move(slot));
            }

            void set(std::size_t index, DataElement const& value)
            {
               Slot& slot = _slots[checkedIndex(_slots, index)];
               if (&slot.element() != &value) {
                  Slot copy(value);
                  match(copy, index);
                  if (slot.owned()) {
                     learn(slot);
                     copy.share(_prototype.layout());
                     slot = std::move(copy);
                  } else {
                     slot.write(copy);
                  }
               }
            }

            void setPointer(std::size_t index, DataElement* lent)
            {
               Slot& slot = _slots[checkedIndex(_slots, index)];
               match(Slot(lent), index);
               // The one that goes may have been given variants since the array got it.
               learn(slot);
               slot.refer(lent, LayoutPtr());
            }

            // What the prototype and the elements say together.
            LayoutPtr layout() const
            {
               return Layout::parts(_own, {ofElements()});
            }

            void append(Octets& buffer, std::size_t start, LayoutPtr const& layout) const
            {
               LayoutPtr const element = placed(layout, _slots.size());
               for (Slot const& slot : _slots) {
                  appendPart(slot, element, buffer, start);
               }
            }

            std::size_t end(std::size_t offset, LayoutPtr const& layout) const
            {
               LayoutPtr const element = placed(layout, _slots.size());
               for (Slot const& slot : _slots) {
                  offset = endOfPart(slot, element, offset);
               }
               return offset;
            }

            // Decodes `count` elements into the present ones, which are made one at a time where they are
            // missing: what a count makes this create is bounded by the octets that are there, and by the
            // elements without octets a value may have.
            std::size_t read(Octets const& buffer, std::size_t start, std::size_t at, std::size_t count,
                             LayoutPtr const& layout)
            {
               LayoutPtr const element = placed(layout, count);
               learnAll();
               LayoutPtr const known = _prototype.layout();
               for (std::size_t i = 0; i < count; ++i) {
                  if (i == _slots.size()) {
                     _slots.push_back(_prototype);
                  } else if (_slots[i].owned() && !_slots[i].says(known)
                             && united(_slots[i].layout(), known) != _slots[i].layout()) {
                     // Such as the T() of a fixed array nothing was set in: it could not take the value.
                     _slots[i] = Slot(_prototype);
                  }
                  std::size_t const end = readPart(_slots[i], element, buffer, start, at);
                  Decoding::countElement(end - at);
                  at = end;
               }
               while (_slots.size() > count) {
                  _slots.pop_back();
               }
               return at;
            }

            // Takes the variants of the prototype and of the elements of another array, without the values.
            void learn(Elements const& other)
            {
               learn(other._prototype);
               for (Slot const& slot : other._slots) {
                  learn(slot);
               }
            }

            // Makes the prototype say all the elements do.
            void learnAll()
            {
               for (Slot const& slot : _slots) {
                  learn(slot);
               }
            }

         private:
            void learn(Slot const& slot)
            {
               _prototype.learn(slot);
            }

            // Refuses an element that is not of the datatype of the others.
            void match(Slot const& slot, std::size_t index)
            {
               if (!_prototype.element().isSameTypeAs(slot.element())) {
                  refuse(L"the element does not have the datatype of the elements of the array");
               }
               if (united(_prototype.layout(), slot.layout()) == nullptr) {
                  Layout::contradiction(index)->refusePlace(L"");
               }
               learn(slot);
            }

            LayoutPtr ofElements() const
            {
               LayoutPtr all = _prototype.layout();
               for (std::size_t i = 0; i < _slots.size(); ++i) {
                  if (!_slots[i].says(all)) {
                     all = united(all, _slots[i].layout());
                     if (all == nullptr) {
                        return Layout::contradiction(i);
                     }
                  }
               }
               return all;
            }

            // How to place `count` elements, by the layout of the array.
            LayoutPtr placed(LayoutPtr const& layout, std::size_t count) const
            {
               LayoutPtr element = layout->part(0);
               if (element == nullptr) {
                  element = _prototype.layout();
               }
               // Without a count in front of it, the first element begins where the array does.
               std::size_t const anywhere = _own == COUNT_SIZE ? 0 : 1;
               if (count > anywhere ? !element->known() : count > 0 && element->isContradiction()) {
                  element->refusePlace(L"the elements of the array");
               }
               return element;
            }

            unsigned int const _own;
            Slot _prototype;
            Slots _slots;
         };
      }
   }
}

namespace rti1516_2025
{
   class HLAfixedArrayImplementation : public Constructed
   {
   public:
      explicit HLAfixedArrayImplementation(DataElement const& prototype) : elements(prototype, 1) {}

      LayoutPtr layout() const override
      {
         return elements.layout();
      }

      void learn(Constructed const& other) override
      {
         if (auto const* const array = dynamic_cast<HLAfixedArrayImplementation const*>(&other)) {
            elements.learn(array->elements);
         }
      }

      void dropValues() override
      {
         elements.learnAll();
         elements.fill(elements.size());
      }

      Elements elements;
   };

   class HLAvariableArrayImplementation : public Constructed
   {
   public:
      explicit HLAvariableArrayImplementation(DataElement const& prototype) : elements(prototype, COUNT_SIZE) {}

      LayoutPtr layout() const override
      {
         return elements.layout();
      }

      void learn(Constructed const& other) override
      {
         if (auto const* const array = dynamic_cast<HLAvariableArrayImplementation const*>(&other)) {
            elements.learn(array->elements);
         }
      }

      void dropValues() override
      {
         elements.learnAll();
         elements.fill(0);
      }

      Elements elements;
   };

   // ---- HLAfixedArray

   // The header lets an element be made when it is first asked for. They are all made here: nobody can tell,
   // and a const array can be read by several threads.
   HLAfixedArray::HLAfixedArray(DataElement const& protoType, size_t length) : _impl(nullptr)
   {
      std::unique_ptr<HLAfixedArrayImplementation> impl(new HLAfixedArrayImplementation(protoType));
      impl->elements.fill(length);
      _impl = impl.release();
   }

   HLAfixedArray::HLAfixedArray(HLAfixedArray const& rhs)
      : DataElement(rhs), _impl(new HLAfixedArrayImplementation(*rhs._impl))
   {
   }

   HLAfixedArray::~HLAfixedArray()
   {
      delete _impl;
   }

   std::unique_ptr<DataElement> HLAfixedArray::clone() const
   {
      return std::unique_ptr<DataElement>(new HLAfixedArray(*this));
   }

   VariableLengthData HLAfixedArray::encode() const
   {
      return encoded(*this);
   }

   void HLAfixedArray::encode(VariableLengthData& inData) const
   {
      encodeTo(*this, inData);
   }

   void HLAfixedArray::encodeInto(std::vector<Octet>& buffer) const
   {
      Appending appending(buffer);
      _impl->elements.append(buffer, appending.start(), Handed::to(*_impl));
      appending.keep();
   }

   HLAfixedArray& HLAfixedArray::decode(VariableLengthData const& inData)
   {
      decodeAll(*this, inData);
      return *this;
   }

   size_t HLAfixedArray::decodeFrom(std::vector<Octet> const& buffer, size_t index)
   {
      Decoding const decoding;
      need(buffer.size(), index, 0);
      return _impl->elements.read(buffer, index, index, _impl->elements.size(), Handed::to(*_impl));
   }

   size_t HLAfixedArray::getEncodedLength() const
   {
      return _impl->elements.end(0, Handed::to(*_impl));
   }

   unsigned int HLAfixedArray::getOctetBoundary() const
   {
      return _impl->elements.layout()->boundary();
   }

   bool HLAfixedArray::isSameTypeAs(DataElement const& inData) const
   {
      HLAfixedArray const* const other = dynamic_cast<HLAfixedArray const*>(&inData);
      return other != nullptr && size() == other->size()
         && hasPrototypeSameTypeAs(other->_impl->elements.type());
   }

   bool HLAfixedArray::hasPrototypeSameTypeAs(DataElement const& dataElement) const
   {
      return _impl->elements.type().isSameTypeAs(dataElement);
   }

   size_t HLAfixedArray::size() const
   {
      return _impl->elements.size();
   }

   HLAfixedArray& HLAfixedArray::set(size_t index, DataElement const& dataElement)
   {
      _impl->elements.set(index, dataElement);
      return *this;
   }

   HLAfixedArray& HLAfixedArray::setElementPointer(size_t index, DataElement* dataElement)
   {
      _impl->elements.setPointer(index, dataElement);
      return *this;
   }

   DataElement const& HLAfixedArray::get(size_t index) const
   {
      return _impl->elements.at(index);
   }

   DataElement const& HLAfixedArray::operator[](size_t index) const
   {
      return _impl->elements.at(index);
   }

   // ---- HLAvariableArray

   // C++ takes the copy constructor, not this one, for an argument that is itself an HLAvariableArray: an array
   // of variable arrays is made from a `DataElement const&`. For the same reason the template of the header
   // cannot make one: HLAvariableArrayT<HLAvariableArrayT<T>> is an array of T here.
   HLAvariableArray::HLAvariableArray(DataElement const& prototype)
      : _impl(new HLAvariableArrayImplementation(prototype))
   {
   }

   HLAvariableArray::HLAvariableArray(HLAvariableArray const& rhs)
      : DataElement(rhs), _impl(new HLAvariableArrayImplementation(*rhs._impl))
   {
   }

   HLAvariableArray::~HLAvariableArray()
   {
      delete _impl;
   }

   std::unique_ptr<DataElement> HLAvariableArray::clone() const
   {
      return std::unique_ptr<DataElement>(new HLAvariableArray(*this));
   }

   VariableLengthData HLAvariableArray::encode() const
   {
      return encoded(*this);
   }

   void HLAvariableArray::encode(VariableLengthData& inData) const
   {
      encodeTo(*this, inData);
   }

   void HLAvariableArray::encodeInto(std::vector<Octet>& buffer) const
   {
      Appending appending(buffer);
      appendCount(buffer, _impl->elements.size());
      _impl->elements.append(buffer, appending.start(), Handed::to(*_impl));
      appending.keep();
   }

   HLAvariableArray& HLAvariableArray::decode(VariableLengthData const& inData)
   {
      decodeAll(*this, inData);
      return *this;
   }

   size_t HLAvariableArray::decodeFrom(std::vector<Octet> const& buffer, size_t index)
   {
      Decoding const decoding;
      size_t const count = readElementCount(buffer, index);
      return _impl->elements.read(buffer, index, index + COUNT_SIZE, count, Handed::to(*_impl));
   }

   size_t HLAvariableArray::getEncodedLength() const
   {
      return _impl->elements.end(COUNT_SIZE, Handed::to(*_impl));
   }

   unsigned int HLAvariableArray::getOctetBoundary() const
   {
      return _impl->elements.layout()->boundary();
   }

   size_t HLAvariableArray::size() const
   {
      return _impl->elements.size();
   }

   bool HLAvariableArray::isSameTypeAs(DataElement const& inData) const
   {
      HLAvariableArray const* const other = dynamic_cast<HLAvariableArray const*>(&inData);
      return other != nullptr && hasPrototypeSameTypeAs(other->_impl->elements.type());
   }

   bool HLAvariableArray::hasPrototypeSameTypeAs(DataElement const& dataElement) const
   {
      return _impl->elements.type().isSameTypeAs(dataElement);
   }

   HLAvariableArray& HLAvariableArray::addElement(DataElement const& dataElement)
   {
      _impl->elements.add(Slot(dataElement));
      return *this;
   }

   HLAvariableArray& HLAvariableArray::addElementPointer(DataElement* dataElement)
   {
      _impl->elements.add(Slot(dataElement));
      return *this;
   }

   HLAvariableArray& HLAvariableArray::set(size_t index, DataElement const& dataElement)
   {
      _impl->elements.set(index, dataElement);
      return *this;
   }

   HLAvariableArray& HLAvariableArray::setElementPointer(size_t index, DataElement* dataElement)
   {
      _impl->elements.setPointer(index, dataElement);
      return *this;
   }

   DataElement const& HLAvariableArray::get(size_t index) const
   {
      return _impl->elements.at(index);
   }

   DataElement const& HLAvariableArray::operator[](size_t index) const
   {
      return _impl->elements.at(index);
   }
}

microrti::internal::Constructed* microrti::internal::implementationOf(rti1516_2025::HLAfixedArray const& element)
{
   return Access<rti1516_2025::HLAfixedArray>::implementation(element);
}

microrti::internal::Constructed* microrti::internal::implementationOf(rti1516_2025::HLAvariableArray const& element)
{
   return Access<rti1516_2025::HLAvariableArray>::implementation(element);
}
