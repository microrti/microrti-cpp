// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// HLAextendableVariantRecord (IEEE 1516.2-2025, 4.14.10.3): a variant record that states the length of its
// alternative, so that a receiver skips one it does not know and other FOM modules can add some (4.14.8,
// annex C). From the start of the record, whose octet boundary is always 8:
//
//    the discriminant; padding to a multiple of 4, equation (3); encoded_length, an HLAinteger32BE, the
//    octets of the alternative; padding to a multiple of 8, equation (4); the alternative, nothing after it.
//
// Where the clause leaves room, as the Rust crates and the Java client:
// - The padding before the alternative is written whatever the length: equation (4) computes it from the
//   discriminant and the length alone. When decoding, a length of 0 with fewer octets than that padding
//   after it is a record that ends without it.
// - The octets received for a discriminant without alternative here are kept and passed on when encoding. It
//   need not be declared, as in an HLAvariantRecord: the length says where what follows the record begins.
// - An alternative must take exactly the announced length, and cannot have an octet boundary above 8.

#include <RTI/encoding/HLAextendableVariantRecord.h>

#include <utility>

#include <RTI/VariableLengthData.h>

#include "encoding/variants.h"
#include "encoding/wire.h"

using namespace microrti::internal;

namespace rti1516_2025
{
   namespace
   {
      // Of the record, and the largest one of an alternative.
      unsigned int const BOUNDARY = 8;

      // The layout of an alternative, which must have a place in the record.
      LayoutPtr placed(Variants const& variants, Octets const& key, Layout const& layout)
      {
         LayoutPtr const alternative = variants.placed(key, layout);
         if (alternative->boundary() > BOUNDARY) {
            refuse(L"an alternative of an HLAextendableVariantRecord with an octet boundary of "
               + std::to_wstring(alternative->boundary()) + L", above 8");
         }
         return alternative;
      }
   }

   class HLAextendableVariantRecordImplementation : public Constructed
   {
   public:
      explicit HLAextendableVariantRecordImplementation(DataElement const& prototype)
         : variants(prototype, [](DataElement const&, Layout::Alternatives alternatives) {
              return Layout::extendable(BOUNDARY, std::move(alternatives));
           })
      {
      }

      LayoutPtr layout() const override
      {
         return variants.layout();
      }

      void learn(Constructed const& other) override
      {
         if (auto const* const record = dynamic_cast<HLAextendableVariantRecordImplementation const*>(&other)) {
            variants.learn(record->variants);
         }
      }

      void dropValues() override
      {
         variants.dropValues();
         passedOn.clear();
      }

      Variants variants;

      // What the last decoding received for a discriminant without alternative. Anything given to the record
      // since then forgets it.
      Octets passedOn;
   };

   HLAextendableVariantRecord::HLAextendableVariantRecord(DataElement const& discriminantPrototype)
      : _impl(new HLAextendableVariantRecordImplementation(discriminantPrototype))
   {
   }

   HLAextendableVariantRecord::HLAextendableVariantRecord(HLAextendableVariantRecord const& rhs)
      : DataElement(rhs), _impl(new HLAextendableVariantRecordImplementation(*rhs._impl))
   {
   }

   HLAextendableVariantRecord::~HLAextendableVariantRecord()
   {
      delete _impl;
   }

   std::unique_ptr<DataElement> HLAextendableVariantRecord::clone() const
   {
      return std::unique_ptr<DataElement>(new HLAextendableVariantRecord(*this));
   }

   VariableLengthData HLAextendableVariantRecord::encode() const
   {
      return encoded(*this);
   }

   void HLAextendableVariantRecord::encode(VariableLengthData& inData) const
   {
      encodeTo(*this, inData);
   }

   void HLAextendableVariantRecord::encodeInto(std::vector<Octet>& buffer) const
   {
      Variants const& variants = _impl->variants;
      LayoutPtr const layout = Handed::to(*_impl);
      Octets const key = variants.selected();
      Octets octets;
      if (Slot const* const alternative = variants.find(key)) {
         appendPart(*alternative, placed(variants, key, *layout), octets, 0);
      } else {
         octets = _impl->passedOn;
      }
      Appending appending(buffer);
      appendPart(variants.discriminant(), buffer, appending.start());
      pad(buffer, appending.start(), COUNT_SIZE);
      appendCount(buffer, octets.size());
      pad(buffer, appending.start(), BOUNDARY);
      buffer.insert(buffer.end(), octets.begin(), octets.end());
      appending.keep();
   }

   HLAextendableVariantRecord& HLAextendableVariantRecord::decode(VariableLengthData const& inData)
   {
      decodeAll(*this, inData);
      return *this;
   }

   size_t HLAextendableVariantRecord::decodeFrom(std::vector<Octet> const& buffer, size_t index)
   {
      Decoding const decoding;
      need(buffer.size(), index, 0);
      Variants& variants = _impl->variants;
      LayoutPtr const layout = Handed::to(*_impl);
      Octets key;
      size_t at = variants.readDiscriminant(buffer, index, key);
      at = skip(buffer, index, at, COUNT_SIZE);
      size_t const length = readCount(buffer.data(), buffer.size(), at);
      at += COUNT_SIZE;
      if (length != 0 || buffer.size() - at >= paddingAt(at - index, BOUNDARY)) {
         at = skip(buffer, index, at, BOUNDARY);
      }
      need(buffer.size(), at, length);

      // In a buffer of its own, an alternative cannot read past the announced length.
      Octets octets(buffer.data() + at, buffer.data() + at + length);
      if (Slot const* const alternative = variants.find(key)) {
         size_t const used = readPart(*alternative, placed(variants, key, *layout), octets, 0, 0);
         if (used != length) {
            refuse(L"an alternative of an HLAextendableVariantRecord takes " + std::to_wstring(used)
               + L" octet(s) of the " + std::to_wstring(length) + L" announced");
         }
         octets.clear();
      }
      variants.selectKey(key);
      _impl->passedOn.swap(octets);
      return at + length;
   }

   size_t HLAextendableVariantRecord::getEncodedLength() const
   {
      Variants const& variants = _impl->variants;
      LayoutPtr const layout = Handed::to(*_impl);
      Octets const key = variants.selected();
      Slot const* const alternative = variants.find(key);
      size_t at = endOfPart(variants.discriminant(), 0);
      at += paddingAt(at, COUNT_SIZE) + COUNT_SIZE;
      at += paddingAt(at, BOUNDARY);
      return alternative == nullptr ? at + _impl->passedOn.size()
                                    : endOfPart(*alternative, placed(variants, key, *layout), at);
   }

   unsigned int HLAextendableVariantRecord::getOctetBoundary() const
   {
      return BOUNDARY;
   }

   bool HLAextendableVariantRecord::isSameTypeAs(DataElement const& inData) const
   {
      HLAextendableVariantRecord const* const other = dynamic_cast<HLAextendableVariantRecord const*>(&inData);
      return other != nullptr && _impl->variants.sameTypes(other->_impl->variants);
   }

   bool HLAextendableVariantRecord::isSameTypeAs(DataElement const& discriminant, DataElement const& inData) const
   {
      return _impl->variants.hasVariantType(discriminant, inData);
   }

   bool HLAextendableVariantRecord::hasMatchingDiscriminantTypeAs(DataElement const& dataElement) const
   {
      return _impl->variants.hasDiscriminantType(dataElement);
   }

   HLAextendableVariantRecord& HLAextendableVariantRecord::addVariant(
      DataElement const& discriminant, DataElement const& valuePrototype)
   {
      _impl->variants.add(discriminant, valuePrototype);
      _impl->passedOn.clear();
      return *this;
   }

   HLAextendableVariantRecord& HLAextendableVariantRecord::addVariantPointer(
      DataElement const& discriminant, DataElement* valuePtr)
   {
      _impl->variants.addPointer(discriminant, valuePtr);
      _impl->passedOn.clear();
      return *this;
   }

   HLAextendableVariantRecord& HLAextendableVariantRecord::setDiscriminant(DataElement const& discriminant)
   {
      _impl->variants.select(discriminant);
      _impl->passedOn.clear();
      return *this;
   }

   HLAextendableVariantRecord& HLAextendableVariantRecord::setVariant(
      DataElement const& discriminant, DataElement const& value)
   {
      _impl->variants.set(discriminant, value);
      _impl->passedOn.clear();
      return *this;
   }

   HLAextendableVariantRecord& HLAextendableVariantRecord::setVariantPointer(
      DataElement const& discriminant, DataElement* valuePtr)
   {
      _impl->variants.setPointer(discriminant, valuePtr);
      _impl->passedOn.clear();
      return *this;
   }

   DataElement const& HLAextendableVariantRecord::getDiscriminant() const
   {
      return _impl->variants.discriminant();
   }

   DataElement const& HLAextendableVariantRecord::getVariant() const
   {
      return _impl->variants.variant();
   }
}

microrti::internal::Constructed* microrti::internal::implementationOf(
   rti1516_2025::HLAextendableVariantRecord const& element)
{
   return Access<rti1516_2025::HLAextendableVariantRecord>::implementation(element);
}
