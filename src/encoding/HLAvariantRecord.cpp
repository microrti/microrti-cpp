// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// HLAvariantRecord (IEEE 1516.2-2025, 4.14.10.2): the discriminant, padding to the largest octet boundary of
// all the alternatives, then the alternative the discriminant selects, and nothing after it. The sender and
// the receiver must therefore have the same alternatives. Without one for the discriminant, which
// setDiscriminant must have declared (variants.h), the record is the discriminant alone, without padding.
//
// In an array another element may know an alternative this one does not (layout.h). It counts for the padding here,
// and an element that holds its discriminant without it is refused.

#include <RTI/encoding/HLAvariantRecord.h>

#include <algorithm>
#include <utility>

#include <RTI/VariableLengthData.h>

#include "encoding/variants.h"
#include "encoding/wire.h"

using namespace microrti::internal;

namespace rti1516_2025
{
   class HLAvariantRecordImplementation : public Constructed
   {
   public:
      explicit HLAvariantRecordImplementation(DataElement const& prototype)
         : variants(prototype, [](DataElement const& discriminant, Layout::Alternatives alternatives) {
              return Layout::variants(discriminant.getOctetBoundary(), std::move(alternatives));
           })
      {
      }

      LayoutPtr layout() const override
      {
         return variants.layout();
      }

      void learn(Constructed const& other) override
      {
         if (auto const* const record = dynamic_cast<HLAvariantRecordImplementation const*>(&other)) {
            variants.learn(record->variants);
         }
      }

      void dropValues() override
      {
         variants.dropValues();
      }

      // The alternative of a discriminant, null if it has none; refuses if its place is not known.
      Slot const* placeable(Octets const& key, Layout const& layout) const
      {
         Slot const* const alternative = variants.find(key);
         if (alternative == nullptr && layout.alternative(key) != nullptr) {
            refuse(L"the discriminant has no variant in this HLAvariantRecord and has one in another of the same "
                   L"datatype");
         }
         if (alternative != nullptr && !layout.known()) {
            layout.refusePlace(L"a variant of the HLAvariantRecord");
         }
         return alternative;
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
      LayoutPtr const layout = Handed::to(*_impl);
      Octets const key = variants.selected();
      Slot const* const alternative = _impl->placeable(key, *layout);
      Appending appending(buffer);
      appendPart(variants.discriminant(), buffer, appending.start());
      if (alternative != nullptr) {
         pad(buffer, appending.start(), layout->alternativeBoundary());
         appendPart(*alternative, variants.placed(key, *layout), buffer, appending.start());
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
      LayoutPtr const layout = Handed::to(*_impl);
      Octets key;
      size_t at = variants.readDiscriminant(buffer, index, key);
      if (!variants.knows(key)) {
         refuse(L"a discriminant of an HLAvariantRecord that has no variant, and was not declared without one by "
                L"setDiscriminant");
      }
      if (Slot const* const alternative = _impl->placeable(key, *layout)) {
         at = skip(buffer, index, at, layout->alternativeBoundary());
         at = readPart(*alternative, variants.placed(key, *layout), buffer, index, at);
      }
      variants.selectKey(key);
      return at;
   }

   size_t HLAvariantRecord::getEncodedLength() const
   {
      Variants const& variants = _impl->variants;
      LayoutPtr const layout = Handed::to(*_impl);
      Octets const key = variants.selected();
      Slot const* const alternative = _impl->placeable(key, *layout);
      size_t at = endOfPart(variants.discriminant(), 0);
      if (alternative != nullptr) {
         at += paddingAt(at, layout->alternativeBoundary());
         at = endOfPart(*alternative, variants.placed(key, *layout), at);
      }
      return at;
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
