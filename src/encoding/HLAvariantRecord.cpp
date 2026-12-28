// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// HLAvariantRecord (IEEE 1516.2-2025, 4.14.10.2): the discriminant, padding to the largest octet boundary of
// all the alternatives, then the alternative the discriminant selects, and nothing after it. The sender and
// the receiver must therefore have the same alternatives. Without one for the discriminant, which
// setDiscriminant must have declared (variants.h), the record is the discriminant alone, without padding.

#include <RTI/encoding/HLAvariantRecord.h>

#include <algorithm>

#include <RTI/VariableLengthData.h>

#include "encoding/variants.h"
#include "encoding/wire.h"

using namespace microrti::internal;

namespace rti1516_2025
{
   class HLAvariantRecordImplementation : public Constructed
   {
   public:
      explicit HLAvariantRecordImplementation(DataElement const& prototype) : variants(prototype) {}

      Description description() const override
      {
         return variants.empty() ? LAYOUT_UNKNOWN : variants.description();
      }

      void dropValues() override
      {
         variants.dropValues();
      }

      Variants variants;
   };

   HLAvariantRecord::HLAvariantRecord(DataElement const& discriminantPrototype)
      : _impl(new HLAvariantRecordImplementation(discriminantPrototype))
   {
   }

   HLAvariantRecord::HLAvariantRecord(HLAvariantRecord const& rhs)
      : DataElement(rhs), _impl(new HLAvariantRecordImplementation(*rhs._impl))
   {
   }

   HLAvariantRecord::~HLAvariantRecord()
   {
      delete _impl;
   }

   std::unique_ptr<DataElement> HLAvariantRecord::clone() const
   {
      return std::unique_ptr<DataElement>(new HLAvariantRecord(*this));
   }

   VariableLengthData HLAvariantRecord::encode() const
   {
      return encoded(*this);
   }

   void HLAvariantRecord::encode(VariableLengthData& inData) const
   {
      encodeTo(*this, inData);
   }

   void HLAvariantRecord::encodeInto(std::vector<Octet>& buffer) const
   {
      Variants const& variants = _impl->variants;
      DataElement const* const alternative = variants.selected();
      Appending appending(buffer);
      appendPart(variants.discriminant(), buffer, appending.start());
      if (alternative != nullptr) {
         pad(buffer, appending.start(), variants.knownBoundary());
         appendPart(*alternative, buffer, appending.start());
      }
      appending.keep();
   }

   HLAvariantRecord& HLAvariantRecord::decode(VariableLengthData const& inData)
   {
      decodeAll(*this, inData);
      return *this;
   }

   size_t HLAvariantRecord::decodeFrom(std::vector<Octet> const& buffer, size_t index)
   {
      Decoding const decoding;
      need(buffer.size(), index, 0);
      Variants& variants = _impl->variants;
      Octets key;
      size_t at = variants.readDiscriminant(buffer, index, key);
      if (!variants.knows(key)) {
         refuse(L"a discriminant of an HLAvariantRecord that has no variant, and was not declared without one by "
                L"setDiscriminant");
      }
      DataElement* const alternative = variants.find(key);
      if (alternative != nullptr) {
         at = skip(buffer, index, at, variants.knownBoundary());
         at = readPart(*alternative, buffer, index, at);
      }
      variants.selectKey(key);
      return at;
   }

   size_t HLAvariantRecord::getEncodedLength() const
   {
      Variants const& variants = _impl->variants;
      DataElement const* const alternative = variants.selected();
      size_t const at = endOfPart(variants.discriminant(), 0);
      return alternative == nullptr ? at : endOfPart(*alternative, at + paddingAt(at, variants.knownBoundary()));
   }

   unsigned int HLAvariantRecord::getOctetBoundary() const
   {
      return std::max(_impl->variants.discriminant().getOctetBoundary(), _impl->variants.boundary());
   }

   bool HLAvariantRecord::isSameTypeAs(DataElement const& inData) const
   {
      HLAvariantRecord const* const other = dynamic_cast<HLAvariantRecord const*>(&inData);
      return other != nullptr && _impl->variants.sameTypes(other->_impl->variants);
   }

   bool HLAvariantRecord::isSameTypeAs(DataElement const& discriminant, DataElement const& inData) const
   {
      return _impl->variants.hasVariantType(discriminant, inData);
   }

   bool HLAvariantRecord::hasMatchingDiscriminantTypeAs(DataElement const& dataElement) const
   {
      return _impl->variants.hasDiscriminantType(dataElement);
   }

   HLAvariantRecord& HLAvariantRecord::addVariant(
      DataElement const& discriminant, DataElement const& valuePrototype)
   {
      _impl->variants.add(discriminant, valuePrototype);
      return *this;
   }

   HLAvariantRecord& HLAvariantRecord::addVariantPointer(DataElement const& discriminant, DataElement* valuePtr)
   {
      _impl->variants.addPointer(discriminant, valuePtr);
      return *this;
   }

   HLAvariantRecord& HLAvariantRecord::setDiscriminant(DataElement const& discriminant)
   {
      _impl->variants.select(discriminant);
      return *this;
   }

   HLAvariantRecord& HLAvariantRecord::setVariant(DataElement const& discriminant, DataElement const& value)
   {
      _impl->variants.set(discriminant, value);
      return *this;
   }

   HLAvariantRecord& HLAvariantRecord::setVariantPointer(DataElement const& discriminant, DataElement* valuePtr)
   {
      _impl->variants.setPointer(discriminant, valuePtr);
      return *this;
   }

   DataElement const& HLAvariantRecord::getDiscriminant() const
   {
      return _impl->variants.discriminant();
   }

   DataElement const& HLAvariantRecord::getVariant() const
   {
      return _impl->variants.variant();
   }
}

microrti::internal::Constructed* microrti::internal::implementationOf(rti1516_2025::HLAvariantRecord const& element)
{
   return Access<rti1516_2025::HLAvariantRecord>::implementation(element);
}
