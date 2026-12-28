// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// HLAfixedRecord (IEEE 1516.2-2025, 4.14.10.1): the fields in order, each at its octet boundary, nothing
// after the last one. A record without fields has no octets, and the octet boundary 1.
//
// A field whose octet boundary is not known (layout.h) can only be the first, which begins where the record does.

#include <RTI/encoding/HLAfixedRecord.h>

#include <algorithm>
#include <utility>

#include <RTI/VariableLengthData.h>

#include "encoding/datatype.h"
#include "encoding/slot.h"
#include "encoding/wire.h"

using namespace microrti::internal;

namespace rti1516_2025
{
   class HLAfixedRecordImplementation : public Constructed
   {
   public:
      LayoutPtr layout() const override
      {
         // Most records have no variants in them: no list of the fields is made for those.
         unsigned int boundary = 1;
         for (Slot const& field : fields) {
            unsigned int const plain = field.plainBoundary();
            if (plain == 0) {
               return ofFields();
            }
            boundary = std::max(boundary, plain);
         }
         return Layout::value(boundary);
      }

      LayoutPtr ofFields() const
      {
         Layout::Parts parts;
         parts.reserve(fields.size());
         for (Slot const& field : fields) {
            parts.push_back(field.layout());
         }
         return Layout::parts(1, std::move(parts));
      }

      void learn(Constructed const& other) override
      {
         auto const* const record = dynamic_cast<HLAfixedRecordImplementation const*>(&other);
         for (size_t i = 0; record != nullptr && i < std::min(fields.size(), record->fields.size()); ++i) {
            fields[i].learn(record->fields[i]);
         }
      }

      // How to place a field, by the layout of the record.
      LayoutPtr placed(size_t index, LayoutPtr const& layout) const
      {
         LayoutPtr field = layout->part(index);
         if (field == nullptr) {
            field = fields[index].layout();
         }
         if (index > 0 && !field->known()) {
            field->refusePlace(L"a field of the HLAfixedRecord");
         }
         return field;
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
         if (!slot.accepts(value)) {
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
      LayoutPtr const layout = Handed::to(*_impl);
      Appending appending(buffer);
      for (size_t i = 0; i < _impl->fields.size(); ++i) {
         appendPart(_impl->fields[i], _impl->placed(i, layout), buffer, appending.start());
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
      LayoutPtr const layout = Handed::to(*_impl);
      size_t at = index;
      for (size_t i = 0; i < _impl->fields.size(); ++i) {
         at = readPart(_impl->fields[i], _impl->placed(i, layout), buffer, index, at);
      }
      return at;
   }

   size_t HLAfixedRecord::getEncodedLength() const
   {
      LayoutPtr const layout = Handed::to(*_impl);
      size_t at = 0;
      for (size_t i = 0; i < _impl->fields.size(); ++i) {
         at = endOfPart(_impl->fields[i], _impl->placed(i, layout), at);
      }
      return at;
   }

   unsigned int HLAfixedRecord::getOctetBoundary() const
   {
      unsigned int boundary = 1;
      for (Slot const& field : _impl->fields) {
         boundary = std::max(boundary, field.layout()->boundary());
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
      Slot& slot = _impl->slotFor(index, *dataElement);
      slot.refer(dataElement, slot.layout());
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
