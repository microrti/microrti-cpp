// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// HLAfixedRecord (IEEE 1516.2-2025, 4.14.10.1): the fields in order, each at its octet boundary, nothing
// after the last one. A record without fields has no octets, and the octet boundary 1.
//
// A field whose octet boundary is not known (datatype.h) is refused, both ways: the record cannot place it.

#include <RTI/encoding/HLAfixedRecord.h>

#include <algorithm>

#include <RTI/VariableLengthData.h>

#include "encoding/datatype.h"
#include "encoding/slot.h"
#include "encoding/wire.h"

using namespace microrti::internal;

namespace rti1516_2025
{
   namespace
   {
      DataElement& placeableField(Slot const& field)
      {
         return placeable(field, L"a field of the HLAfixedRecord");
      }
   }

   class HLAfixedRecordImplementation : public Constructed
   {
   public:
      Description description() const override
      {
         Description least = COMPLETE;
         for (Slot const& field : fields) {
            least = std::min(least, field.description());
         }
         return least;
      }

      void dropValues() override
      {
         for (Slot const& field : fields) {
            dropValue(field.element());
         }
      }

      // The slot a value may be put into: refuses another datatype than the one it has.
      Slot& slotFor(size_t index, DataElement const& value)
      {
         Slot& slot = fields[checkedIndex(fields, index)];
         if (!slot.element().isSameTypeAs(value)) {
            refuse(L"the element does not have the datatype of the field at index " + std::to_wstring(index));
         }
         return slot;
      }

      Slots fields;
   };

   HLAfixedRecord::HLAfixedRecord() : _impl(new HLAfixedRecordImplementation()) {}

   HLAfixedRecord::HLAfixedRecord(HLAfixedRecord const& rhs)
      : DataElement(rhs), _impl(new HLAfixedRecordImplementation(*rhs._impl))
   {
   }

   HLAfixedRecord::~HLAfixedRecord()
   {
      delete _impl;
   }

   std::unique_ptr<DataElement> HLAfixedRecord::clone() const
   {
      return std::unique_ptr<DataElement>(new HLAfixedRecord(*this));
   }

   VariableLengthData HLAfixedRecord::encode() const
   {
      return encoded(*this);
   }

   void HLAfixedRecord::encode(VariableLengthData& inData) const
   {
      encodeTo(*this, inData);
   }

   void HLAfixedRecord::encodeInto(std::vector<Octet>& buffer) const
   {
      Appending appending(buffer);
      for (Slot const& field : _impl->fields) {
         appendPart(placeableField(field), buffer, appending.start());
      }
      appending.keep();
   }

   HLAfixedRecord& HLAfixedRecord::decode(VariableLengthData const& inData)
   {
      decodeAll(*this, inData);
      return *this;
   }

   size_t HLAfixedRecord::decodeFrom(std::vector<Octet> const& buffer, size_t index)
   {
      Decoding const decoding;
      need(buffer.size(), index, 0);
      size_t at = index;
      for (Slot const& field : _impl->fields) {
         at = readPart(placeableField(field), buffer, index, at);
      }
      return at;
   }

   size_t HLAfixedRecord::getEncodedLength() const
   {
      size_t at = 0;
      for (Slot const& field : _impl->fields) {
         at = endOfPart(placeableField(field), at);
      }
      return at;
   }

   unsigned int HLAfixedRecord::getOctetBoundary() const
   {
      unsigned int boundary = 1;
      for (Slot const& field : _impl->fields) {
         boundary = std::max(boundary, field.element().getOctetBoundary());
      }
      return boundary;
   }

   bool HLAfixedRecord::isSameTypeAs(DataElement const& inData) const
   {
      HLAfixedRecord const* const other = dynamic_cast<HLAfixedRecord const*>(&inData);
      if (other == nullptr || size() != other->size()) {
         return false;
      }
      for (size_t i = 0; i < size(); ++i) {
         if (!hasElementSameTypeAs(i, other->_impl->fields[i].element())) {
            return false;
         }
      }
      return true;
   }

   bool HLAfixedRecord::hasElementSameTypeAs(size_t index, DataElement const& inData) const
   {
      return index < size() && _impl->fields[index].element().isSameTypeAs(inData);
   }

   size_t HLAfixedRecord::size() const
   {
      return _impl->fields.size();
   }

   HLAfixedRecord& HLAfixedRecord::appendElement(DataElement const& dataElement)
   {
      _impl->fields.push_back(Slot(dataElement));
      return *this;
   }

   HLAfixedRecord& HLAfixedRecord::appendElementPointer(DataElement* dataElement)
   {
      _impl->fields.push_back(Slot(dataElement));
      return *this;
   }

   HLAfixedRecord& HLAfixedRecord::set(size_t index, DataElement const& dataElement)
   {
      _impl->slotFor(index, dataElement).set(dataElement);
      return *this;
   }

   HLAfixedRecord& HLAfixedRecord::setElementPointer(size_t index, DataElement* dataElement)
   {
      if (dataElement == nullptr) {
         refuse(L"a null pointer to an element");
      }
      _impl->slotFor(index, *dataElement).refer(dataElement);
      return *this;
   }

   DataElement const& HLAfixedRecord::get(size_t index) const
   {
      return _impl->fields[checkedIndex(_impl->fields, index)].element();
   }

   DataElement const& HLAfixedRecord::operator[](size_t index) const
   {
      return get(index);
   }
}

microrti::internal::Constructed* microrti::internal::implementationOf(rti1516_2025::HLAfixedRecord const& element)
{
   return Access<rti1516_2025::HLAfixedRecord>::implementation(element);
}
