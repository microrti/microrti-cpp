// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// What the tests of the encoding helpers share: octets as text, short names for elements, and the check of an
// exact encoding by every method of DataElement.
#pragma once

#include <doctest.h>

#include <memory>
#include <string>
#include <vector>

#include <RTI/VariableLengthData.h>
#include <RTI/encoding/BasicDataElements.h>
#include <RTI/encoding/EncodingExceptions.h>
#include <RTI/encoding/HLAfixedArray.h>
#include <RTI/encoding/HLAfixedRecord.h>
#include <RTI/encoding/HLAvariableArray.h>

namespace encoding_tests
{
   using namespace rti1516_2025;

   typedef std::vector<Octet> Octets;
   typedef std::unique_ptr<DataElement> Element;

   // "0a ff", and the octets it says.
   std::string hex(Octets const& octets);
   std::string hex(VariableLengthData const& data);
   Octets octets(std::string const& hex);
   VariableLengthData data(std::string const& hex);

   // `count` octets that are all `value`.
   Octets filled(std::size_t count, int value);

   // Checks the encoding of `element` by every method of DataElement: `expected` alone, and in a buffer that
   // holds something else before and after it. `blank` has the same datatype and another value: `expected` is
   // decoded into it and into a copy of it. Every proper prefix must be refused, but for those of `accepted`.
   void checkEncoding(DataElement const& element, DataElement& blank, unsigned int boundary,
                      std::string const& expected, std::vector<std::size_t> const& accepted = {});

   // Decodes; true if the octets were taken, false if they were refused by an EncoderException.
   bool decodes(DataElement& element, Octets const& octets);

   inline HLAoctet octet(int value) { return HLAoctet(static_cast<Octet>(value)); }
   inline HLAinteger16BE int16(int value) { return HLAinteger16BE(static_cast<Integer16>(value)); }
   inline HLAinteger32BE int32(Integer32 value) { return HLAinteger32BE(value); }
   inline HLAinteger64BE int64(Integer64 value) { return HLAinteger64BE(value); }
   inline HLAfloat64BE float64(double value) { return HLAfloat64BE(value); }

   template <class... Fields> HLAfixedRecord record(Fields const&... fields)
   {
      HLAfixedRecord made;
      int const each[] = {0, (made.appendElement(fields), 0)...};
      static_cast<void>(each);
      return made;
   }

   template <class... Elements>
   HLAvariableArray variableArray(DataElement const& prototype, Elements const&... elements)
   {
      HLAvariableArray made(prototype);
      int const each[] = {0, (made.addElement(elements), 0)...};
      static_cast<void>(each);
      return made;
   }

   template <class... Elements> HLAfixedArray fixedArray(DataElement const& prototype, Elements const&... elements)
   {
      HLAfixedArray made(prototype, sizeof...(elements));
      std::size_t index = 0;
      int const each[] = {0, (made.set(index++, elements), 0)...};
      static_cast<void>(each);
      static_cast<void>(index);
      return made;
   }

   // The value of a part of a constructed element.
   template <class E> E const& as(DataElement const& element)
   {
      return dynamic_cast<E const&>(element);
   }

   // An element of the federate: a number of 24 bits, whose octet boundary is 4 by the formula of 4.14.10. It
   // can also misbehave.
   class Triplet : public DataElement
   {
   public:
      enum Fault { NONE, ENDS_BEFORE, ENDS_AFTER, REMOVES_OCTETS, NULL_CLONE };

      explicit Triplet(int value, Fault fault = NONE, unsigned int boundary = 4);
      Element clone() const override;
      VariableLengthData encode() const override;
      void encode(VariableLengthData& inData) const override;
      void encodeInto(Octets& buffer) const override;
      Triplet& decode(VariableLengthData const& inData) override;
      size_t decodeFrom(Octets const& buffer, size_t index) override;
      size_t getEncodedLength() const override;
      unsigned int getOctetBoundary() const override;

      int value;
      Fault fault;
      unsigned int boundary;
   };
}
