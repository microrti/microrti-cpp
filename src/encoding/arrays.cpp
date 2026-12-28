// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// HLAfixedArray and HLAvariableArray (IEEE 1516.2-2025, 4.14.10.4 and 4.14.10.5): elements of one datatype,
// each at its octet boundary, nothing after the last one; the variable array has their number in front.
//
// The prototype tells the octet boundary of the datatype, so an array without elements has one too. Such a
// variable array is its count alone: the clause pads the count for the first element, and there is none.
//
// A prototype may say less of the datatype than the elements (datatype.h). The array then takes the first
// element that says more as its prototype, without the value. It does not when the prototype says all: an
// element with another octet boundary, which has other variants, is refused, also when it is of the caller and
// got them after it was added. As long as nothing tells the octet boundary, the array encodes only without
// elements, decodes nothing, and is refused as a part of another element.

#include <RTI/encoding/HLAfixedArray.h>
#include <RTI/encoding/HLAvariableArray.h>

#include <algorithm>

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
            explicit Elements(DataElement const& prototype) : _prototype(prototype), _slots() {}

            // The prototype, or an element that says more.
            DataElement const& prototype() const
            {
               return best().element();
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

            void add(DataElement const& value)
            {
               match(value, _slots.size());
               _slots.push_back(Slot(value));
            }

            void addPointer(DataElement* lent)
            {
               Slot slot(lent);
               match(*lent, _slots.size());
               _slots.push_back(std::move(slot));
            }

            void set(std::size_t index, DataElement const& value)
            {
               Slot& slot = _slots[checkedIndex(_slots, index)];
               match(value, index);
               slot.set(value);
            }

            void setPointer(std::size_t index, DataElement* lent)
            {
               Slot& slot = _slots[checkedIndex(_slots, index)];
               if (lent != nullptr) {
                  match(*lent, index);
               }
               slot.refer(lent);
            }

            void append(Octets& buffer, std::size_t start) const
            {
               if (!_slots.empty()) {
                  unsigned int const boundary = knownBoundary();
                  for (std::size_t i = 0; i < _slots.size(); ++i) {
                     appendPart(placed(i, boundary), boundary, buffer, start);
                  }
               }
            }

            std::size_t end(std::size_t offset) const
            {
               if (!_slots.empty()) {
                  unsigned int const boundary = knownBoundary();
                  for (std::size_t i = 0; i < _slots.size(); ++i) {
                     offset = endOfPart(placed(i, boundary), boundary, offset);
                  }
               }
               return offset;
            }

            // Decodes `count` elements into the present ones, which are made one at a time where they are
            // missing: what a count makes this create is bounded by the octets that are there, and by the
            // elements without octets a value may have.
            std::size_t read(Octets const& buffer, std::size_t start, std::size_t at, std::size_t count)
            {
               settle();
               unsigned int const boundary = knownBoundary();
               for (std::size_t i = 0; i < count; ++i) {
                  if (i == _slots.size()) {
                     _slots.push_back(_prototype);
                  } else if (_slots[i].owned() && _slots[i].description() < _prototype.description()) {
                     // Such as the T() of a fixed array nothing was set in: it could not take the value.
                     _slots[i] = Slot(_prototype);
                  }
                  std::size_t const end = readPart(placed(i, boundary), boundary, buffer, start, at);
                  Decoding::countElement(end - at);
                  at = end;
               }
               while (_slots.size() > count) {
                  _slots.pop_back();
               }
               return at;
            }

            // What the array says of its datatype: nothing if elements of the caller contradict it.
            Description description() const
            {
               Slot const& type = best();
               if (type.description() != LAYOUT_UNKNOWN) {
                  unsigned int const boundary = type.element().getOctetBoundary();
                  for (Slot const& slot : _slots) {
                     if (!slot.owned() && contradicts(slot, boundary)) {
                        return LAYOUT_UNKNOWN;
                     }
                  }
               }
               return type.description();
            }

            // Makes the prototype say all that is known. Only an element of the caller can say more: it was
            // given variants after it was given to the array.
            void settle()
            {
               Slot const& type = best();
               if (&type != &_prototype) {
                  adopt(type);
               }
            }

         private:
            Slot const& best() const
            {
               Slot const* most = &_prototype;
               for (std::size_t i = 0; i < _slots.size() && most->description() != COMPLETE; ++i) {
                  if (_slots[i].description() > most->description()) {
                     most = &_slots[i];
                  }
               }
               return *most;
            }

            void adopt(Slot copy)
            {
               dropValue(copy.element());
               _prototype = std::move(copy);
            }

            void match(DataElement const& value, std::size_t index)
            {
               if (!_prototype.element().isSameTypeAs(value)) {
                  refuse(L"the element does not have the datatype of the elements of the array");
               }
               if (_prototype.description() != LAYOUT_UNKNOWN) {
                  unsigned int const boundary = _prototype.element().getOctetBoundary();
                  if (value.getOctetBoundary() != boundary && describe(value) != LAYOUT_UNKNOWN) {
                     refuseBoundary(index, value, boundary);
                  }
               }
               if (_prototype.description() != COMPLETE && describe(value) > _prototype.description()) {
                  adopt(Slot(value));
               }
            }

            unsigned int knownBoundary() const
            {
               return placeable(best(), L"the elements of the array").getOctetBoundary();
            }

            static bool contradicts(Slot const& slot, unsigned int boundary)
            {
               return slot.element().getOctetBoundary() != boundary && slot.description() != LAYOUT_UNKNOWN;
            }

            // An element, to be put at the octet boundary of the array. One whose own is not known is put there
            // too: an array without elements needs no more, and anything else refuses to be encoded.
            DataElement& placed(std::size_t index, unsigned int boundary) const
            {
               Slot const& slot = _slots[index];
               if (contradicts(slot, boundary)) {
                  refuseBoundary(index, slot.element(), boundary);
               }
               return slot.element();
            }

            [[noreturn]] static void refuseBoundary(std::size_t index, DataElement const& value,
                                                    unsigned int boundary)
            {
               refuse(L"the element at index " + std::to_wstring(index) + L" has the octet boundary "
                  + std::to_wstring(value.getOctetBoundary()) + L" and the elements of the array have "
                  + std::to_wstring(boundary) + L": make the array from an element that has every variant of the "
                  L"datatype, with HLAvariableArray(prototype) or HLAfixedArray(prototype, length), and give each "
                  L"element all of them");
            }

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
      explicit HLAfixedArrayImplementation(DataElement const& prototype) : elements(prototype) {}

      Description description() const override
      {
         return elements.description();
      }

      void dropValues() override
      {
         elements.settle();
         elements.fill(elements.size());
      }

      Elements elements;
   };

   class HLAvariableArrayImplementation : public Constructed
   {
   public:
      explicit HLAvariableArrayImplementation(DataElement const& prototype) : elements(prototype) {}

      Description description() const override
      {
         return elements.description();
      }

      void dropValues() override
      {
         elements.settle();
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
      _impl->elements.append(buffer, appending.start());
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
      return _impl->elements.read(buffer, index, index, _impl->elements.size());
   }

   size_t HLAfixedArray::getEncodedLength() const
   {
      return _impl->elements.end(0);
   }

   unsigned int HLAfixedArray::getOctetBoundary() const
   {
      return _impl->elements.prototype().getOctetBoundary();
   }

   bool HLAfixedArray::isSameTypeAs(DataElement const& inData) const
   {
      HLAfixedArray const* const other = dynamic_cast<HLAfixedArray const*>(&inData);
      return other != nullptr && size() == other->size()
         && hasPrototypeSameTypeAs(other->_impl->elements.prototype());
   }

   bool HLAfixedArray::hasPrototypeSameTypeAs(DataElement const& dataElement) const
   {
      return _impl->elements.prototype().isSameTypeAs(dataElement);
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
      _impl->elements.append(buffer, appending.start());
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
      return _impl->elements.read(buffer, index, index + COUNT_SIZE, count);
   }

   size_t HLAvariableArray::getEncodedLength() const
   {
      return _impl->elements.end(COUNT_SIZE);
   }

   unsigned int HLAvariableArray::getOctetBoundary() const
   {
      return std::max(COUNT_SIZE, _impl->elements.prototype().getOctetBoundary());
   }

   size_t HLAvariableArray::size() const
   {
      return _impl->elements.size();
   }

   bool HLAvariableArray::isSameTypeAs(DataElement const& inData) const
   {
      HLAvariableArray const* const other = dynamic_cast<HLAvariableArray const*>(&inData);
      return other != nullptr && hasPrototypeSameTypeAs(other->_impl->elements.prototype());
   }

   bool HLAvariableArray::hasPrototypeSameTypeAs(DataElement const& dataElement) const
   {
      return _impl->elements.prototype().isSameTypeAs(dataElement);
   }

   HLAvariableArray& HLAvariableArray::addElement(DataElement const& dataElement)
   {
      _impl->elements.add(dataElement);
      return *this;
   }

   HLAvariableArray& HLAvariableArray::addElementPointer(DataElement* dataElement)
   {
      _impl->elements.addPointer(dataElement);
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
