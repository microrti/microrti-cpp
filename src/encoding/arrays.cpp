// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// HLAfixedArray and HLAvariableArray (IEEE 1516.2-2025, 4.14.10.4 and 4.14.10.5): elements of one datatype,
// each at its octet boundary, nothing after the last one; the variable array has their number in front.
//
// The prototype tells the octet boundary of the datatype, so an array without elements has one too. Such a
// variable array is its count alone: the clause pads the count for the first element, and there is none.

#include <RTI/encoding/HLAfixedArray.h>
#include <RTI/encoding/HLAvariableArray.h>

#include <algorithm>

#include <RTI/VariableLengthData.h>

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
            explicit Elements(DataElement const& prototype) : _prototype(prototype) {}

            DataElement const& prototype() const
            {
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

            void reserve(std::size_t size)
            {
               _slots.reserve(size);
            }

            void add(DataElement const& value)
            {
               match(value);
               _slots.push_back(Slot(value));
            }

            void addPointer(DataElement* lent)
            {
               Slot slot(lent);
               match(*lent);
               _slots.push_back(std::move(slot));
            }

            void set(std::size_t index, DataElement const& value)
            {
               Slot& slot = _slots[checkedIndex(_slots, index)];
               match(value);
               slot.set(value);
            }

            void setPointer(std::size_t index, DataElement* lent)
            {
               Slot& slot = _slots[checkedIndex(_slots, index)];
               if (lent != nullptr) {
                  match(*lent);
               }
               slot.refer(lent);
            }

            void append(Octets& buffer, std::size_t start) const
            {
               for (Slot const& slot : _slots) {
                  appendPart(slot.element(), buffer, start);
               }
            }

            std::size_t end(std::size_t offset) const
            {
               for (Slot const& slot : _slots) {
                  offset = endOfPart(slot.element(), offset);
               }
               return offset;
            }

            // Decodes `count` elements into the present ones, which are made one at a time where they are
            // missing: what a count makes this create is bounded by the octets that are there, and by the
            // elements without octets a value may have.
            std::size_t read(Octets const& buffer, std::size_t start, std::size_t at, std::size_t count)
            {
               for (std::size_t i = 0; i < count; ++i) {
                  if (i == _slots.size()) {
                     _slots.push_back(Slot(prototype()));
                  }
                  std::size_t const end = readPart(_slots[i].element(), buffer, start, at);
                  Decoding::countElement(end - at);
                  at = end;
               }
               while (_slots.size() > count) {
                  _slots.pop_back();
               }
               return at;
            }

         private:
            void match(DataElement const& value) const
            {
               if (!prototype().isSameTypeAs(value)) {
                  refuse(L"the element does not have the datatype of the elements of the array");
               }
            }

            Slot _prototype;
            Slots _slots;
         };
      }
   }
}

namespace rti1516_2025
{
   class HLAfixedArrayImplementation
   {
   public:
      explicit HLAfixedArrayImplementation(DataElement const& prototype) : elements(prototype) {}

      Elements elements;
   };

   class HLAvariableArrayImplementation
   {
   public:
      explicit HLAvariableArrayImplementation(DataElement const& prototype) : elements(prototype) {}

      Elements elements;
   };

   // ---- HLAfixedArray

   // The header lets an element be made when it is first asked for. They are all made here: nobody can tell,
   // and a const array can be read by several threads.
   HLAfixedArray::HLAfixedArray(DataElement const& protoType, size_t length) : _impl(nullptr)
   {
      std::unique_ptr<HLAfixedArrayImplementation> impl(new HLAfixedArrayImplementation(protoType));
      impl->elements.reserve(length);
      for (size_t i = 0; i < length; ++i) {
         impl->elements.add(impl->elements.prototype());
      }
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
