// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// Octets that come from the network may be anything. Whatever they are, decoding takes them or refuses them
// with an EncoderException, reads nothing beyond them (seen by a sanitizer), and a count read in them does not
// make it allocate more than they justify.

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <new>

#include <RTI/encoding/HLAextendableVariantRecord.h>
#include <RTI/encoding/HLAlogicalTime.h>
#include <RTI/encoding/HLAlogicalTimeInterval.h>
#include <RTI/encoding/HLAopaqueData.h>
#include <RTI/encoding/HLAvariantRecord.h>

#include "checks.h"

using namespace encoding_tests;

namespace
{
   // Every allocation of the program, in octets.
   std::atomic<std::size_t> allocated(0);
}

void* operator new(std::size_t size)
{
   allocated += size;
   void* const memory = std::malloc(size == 0 ? 1 : size);
   if (memory == nullptr) {
      throw std::bad_alloc();
   }
   return memory;
}

void* operator new[](std::size_t size)
{
   return operator new(size);
}

void operator delete(void* memory) noexcept
{
   std::free(memory);
}

void operator delete(void* memory, std::size_t) noexcept
{
   std::free(memory);
}

void operator delete[](void* memory) noexcept
{
   std::free(memory);
}

void operator delete[](void* memory, std::size_t) noexcept
{
   std::free(memory);
}

namespace
{
   // xorshift64: the same numbers on every run.
   class Random
   {
   public:
      explicit Random(std::uint64_t seed) : _state(seed) {}

      std::size_t below(std::size_t bound)
      {
         _state ^= _state << 13;
         _state ^= _state >> 7;
         _state ^= _state << 17;
         return static_cast<std::size_t>(_state % bound);
      }

      Octet octet(std::size_t bound)
      {
         return static_cast<Octet>(below(bound));
      }

   private:
      std::uint64_t _state;
   };

   HLAvariantRecord variant()
   {
      HLAvariantRecord made{octet(1)};
      made.addVariant(octet(0), variableArray(HLAunicodeString()));
      made.addVariant(octet(2), float64(0));
      made.setDiscriminant(octet(3));
      made.addVariant(octet(1), int16(0));
      return made;
   }

   HLAextendableVariantRecord extendable()
   {
      HLAextendableVariantRecord made{int32(1)};
      made.addVariant(int32(0), variableArray(variableArray(octet(0))));
      made.addVariant(int32(2), variant());
      made.addVariant(int32(1), HLAboolean());
      return made;
   }

   typedef HLAvariantRecordT<HLAoctet> Choice;

   // An array that took its prototype from its first element.
   HLAvariableArrayT<Choice> described(DataElement const& value)
   {
      Choice first;
      first.addVariant(octet(1), value).addVariant(octet(2), octet(0));
      HLAvariableArrayT<Choice> made;
      made.addElement(first);
      return made;
   }

   // A datatype of every kind.
   std::map<std::string, Element> datatypes()
   {
      std::map<std::string, Element> all;
      all["HLAinteger32BE"] = int32(0).clone();
      all["HLAoctetPairLE"] = HLAoctetPairLE().clone();
      all["HLAfloat64LE"] = HLAfloat64LE().clone();
      all["HLAboolean"] = HLAboolean().clone();
      all["HLAunicodeChar"] = HLAunicodeChar().clone();
      all["HLAASCIIstring"] = HLAASCIIstring().clone();
      all["HLAunicodeString"] = HLAunicodeString().clone();
      all["HLAopaqueData"] = HLAopaqueData().clone();
      all["HLAlogicalTime"] = HLAlogicalTime(nullptr).clone();
      all["array of octets"] = variableArray(octet(0)).clone();
      all["array of HLAinteger64BE"] = variableArray(int64(0)).clone();
      all["array of strings"] = variableArray(HLAunicodeString()).clone();
      all["array of arrays of arrays"] = variableArray(variableArray(variableArray(octet(0)))).clone();
      all["array of records without fields"] = variableArray(HLAfixedRecord()).clone();
      all["fixed array of records"] = HLAfixedArray(record(int32(0), octet(0)), 3).clone();
      all["record"] = record(octet(0), HLAboolean(), float64(0), HLAunicodeString(),
                             variableArray(record(octet(0), variant()))).clone();
      all["variant record"] = variant().clone();
      all["array of variant records"] = variableArray(variant()).clone();
      all["extendable record"] = extendable().clone();
      all["array of extendable records"] = variableArray(extendable()).clone();
      all["array of elements of the federate"] = variableArray(Triplet(0)).clone();
      all["array described by its first element"] = described(HLAunicodeString()).clone();
      return all;
   }
}

TEST_CASE("arbitrary octets are decoded or refused, and what is decoded encodes back")
{
   Random random(0x9E3779B97F4A7C15u);
   for (auto const& datatype : datatypes()) {
      CAPTURE(datatype.first);
      int taken = 0;
      Octets valid;
      for (int round = 0; round < 1000; ++round) {
         Octets input;
         if (round % 3 == 2 && !valid.empty()) {
            // A valid encoding, damaged or cut.
            input = valid;
            input[random.below(input.size())] = random.octet(256);
            input.resize(random.below(4) == 0 ? random.below(input.size() + 1) : input.size());
         } else {
            // Small numbers make counts and discriminants that mean something.
            std::size_t const bound = round % 3 == 0 ? 256 : 3;
            for (std::size_t length = random.below(48); length > 0; --length) {
               input.push_back(random.octet(4) == 0 ? random.octet(bound) : Octet(0));
            }
         }
         Element const element = datatype.second->clone();
         if (!decodes(*element, input)) {
            continue;
         }
         ++taken;
         Octets encoding;
         element->encodeInto(encoding);
         REQUIRE(element->getEncodedLength() == encoding.size());
         Element const again = datatype.second->clone();
         REQUIRE(decodes(*again, encoding));
         REQUIRE(hex(again->encode()) == hex(encoding));
         valid = encoding;
      }
      CHECK(taken > 0);
   }
}

TEST_CASE("a refused element can still be used")
{
   Octets const input = octets("00 00 00 01 00 00 00 01 00 00");
   for (auto const& datatype : datatypes()) {
      CAPTURE(datatype.first);
      Element const element = datatype.second->clone();
      for (std::size_t length = 0; length <= input.size(); ++length) {
         decodes(*element, Octets(input.begin(), input.begin() + static_cast<std::ptrdiff_t>(length)));
         Octets const before = octets(hex(element->encode()));
         CHECK(element->getEncodedLength() == before.size());
         CHECK(decodes(*element, before));
         CHECK(hex(element->encode()) == hex(before));
      }
   }
}

TEST_CASE("a count that cannot be honest does not make the decoder allocate")
{
   std::map<std::string, Element> all = datatypes();
   for (char const* name : {"HLAASCIIstring", "HLAunicodeString", "HLAopaqueData", "HLAlogicalTime",
                            "array of octets", "array of HLAinteger64BE", "array of strings",
                            "array of arrays of arrays", "array of variant records",
                            "array of extendable records", "array of elements of the federate"}) {
      CAPTURE(name);
      DataElement& element = *all.at(name);
      for (char const* count : {"7f ff ff ff", "ff ff ff ff", "00 ff ff ff", "00 01 10 00"}) {
         CAPTURE(count);
         Octets input = octets(count);
         input.resize(16);
         std::size_t const before = allocated;
         bool const taken = decodes(element, input);
         std::size_t const after = allocated;
         CHECK_FALSE(taken);
         CHECK(after - before < 65536);
      }
   }
}

TEST_CASE("how large the first element of an array was does not count for what it decodes")
{
   std::size_t const size = 100000;
   HLAopaqueData const opaque(filled(size, 1).data(), size);
   HLAlogicalTime time(nullptr);
   time.decode(opaque.encode());
   HLAlogicalTimeInterval interval(nullptr);
   interval.decode(opaque.encode());
   HLAvariableArray numbers(octet(0));
   numbers.decode(opaque.encode());
   HLAunicodeString const text(std::wstring(size, L'a'));
   HLAextendableVariantRecord known{octet(0)};
   known.addVariant(octet(1), text);
   HLAextendableVariantRecord unknown(known);
   Octets passedOn = octets("07 00 00 00 00 01 86 a0");
   passedOn.resize(passedOn.size() + size);
   unknown.decodeFrom(passedOn, 0);
   std::map<std::string, Element> values;
   values["HLAopaqueData"] = opaque.clone();
   values["HLAlogicalTime"] = time.clone();
   values["HLAlogicalTimeInterval"] = interval.clone();
   values["HLAASCIIstring"] = HLAASCIIstring(std::string(size, 'a')).clone();
   values["HLAunicodeString"] = text.clone();
   values["variable array"] = numbers.clone();
   values["fixed array"] = fixedArray(HLAunicodeString(), text).clone();
   values["fixed record"] = record(octet(0), text).clone();
   values["variant record"] = Choice().addVariant(octet(1), text).clone();
   values["extendable record"] = known.clone();
   values["octets passed on"] = unknown.clone();

   for (auto const& value : values) {
      CAPTURE(value.first);
      HLAvariableArrayT<Choice> array = described(*value.second);
      // 100 times the other variant.
      std::size_t const boundary = array.getOctetBoundary();
      Octets input = octets("00 00 00 64");
      for (int i = 0; i < 100; ++i) {
         input.resize((input.size() + boundary - 1) / boundary * boundary);
         input.push_back(2);
         input.resize(input.size() + boundary - 1);
         input.push_back(5);
      }
      std::size_t const before = allocated;
      array.decodeFrom(input, 0);
      std::size_t const after = allocated;
      CHECK(array.size() == 100);
      CHECK(as<HLAoctet>(array.get(99).getVariant()).get() == 5);
      CHECK(after - before < 10 * size);
   }
}

TEST_CASE("what a decoder allocates is in proportion to the octets")
{
   std::size_t const size = 65536;
   for (auto const& datatype : datatypes()) {
      CAPTURE(datatype.first);
      for (int filler : {0, 1, 2, 0xFF}) {
         CAPTURE(filler);
         Octets input = filled(size, filler);
         // The largest count these octets can hold.
         input[0] = input[1] = 0;
         input[2] = static_cast<Octet>(0xFF);
         input[3] = 0;
         Element const element = datatype.second->clone();
         std::size_t const before = allocated;
         decodes(*element, input);
         std::size_t const after = allocated;
         CHECK(after - before < 2048 * size);
      }
   }
}
