// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// Data types made at random, up to three levels deep, against an encoder written for this test from 4.14 of
// IEEE Std 1516.2-2025 alone; then the octets of their values with mistakes in them, which an element decodes or
// refuses. Each run tries the same ones.

#include <doctest.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <memory>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include <RTI/encoding/BasicDataElements.h>
#include <RTI/encoding/EncodingExceptions.h>
#include <RTI/encoding/HLAextendableVariantRecord.h>
#include <RTI/encoding/HLAfixedArray.h>
#include <RTI/encoding/HLAfixedRecord.h>
#include <RTI/encoding/HLAopaqueData.h>
#include <RTI/encoding/HLAvariableArray.h>
#include <RTI/encoding/HLAvariantRecord.h>

using namespace rti1516_2025;

namespace
{
   using Octets = std::vector<Octet>;

   enum class Kind
   {
      byte,
      integer16LE,
      integer32BE,
      integer64BE,
      float64LE,
      asciiString,
      unicodeString,
      opaqueData,
      // The kinds from here on have parts.
      fixedRecord,
      fixedArray,
      variableArray,
      variantRecord,
      extendableVariantRecord
   };
   constexpr unsigned simpleKinds = static_cast<unsigned>(Kind::fixedRecord);
   constexpr unsigned kinds = static_cast<unsigned>(Kind::extendableVariantRecord) + 1;

   struct Type
   {
      Kind kind = Kind::byte;
      // The fields of a record, the variants, or the one type of the elements of an array.
      std::vector<Type> parts;
      // Of a fixed array.
      unsigned length = 0;
   };

   struct Value
   {
      Octets octets;
      std::unique_ptr<DataElement> element;
   };

   // ---- The reference ----

   unsigned boundaryOf(Type const& type);

   unsigned largestBoundary(std::vector<Type> const& parts, unsigned least)
   {
      for (Type const& part : parts) {
         least = std::max(least, boundaryOf(part));
      }
      return least;
   }

   unsigned boundaryOf(Type const& type)
   {
      switch (type.kind) {
      case Kind::byte:
         return 1;
      case Kind::integer16LE:
         return 2;
      case Kind::integer32BE:
      case Kind::asciiString:
      case Kind::unicodeString:
      case Kind::opaqueData:
         return 4;
      case Kind::integer64BE:
      case Kind::float64LE:
      case Kind::extendableVariantRecord:
         return 8;
      case Kind::variableArray:
         return largestBoundary(type.parts, 4);
      case Kind::fixedRecord:
      case Kind::fixedArray:
      case Kind::variantRecord:
         break;
      }
      return largestBoundary(type.parts, 1);
   }

   void align(Octets& octets, unsigned boundary)
   {
      while (octets.size() % boundary != 0) {
         octets.push_back(0);
      }
   }

   void append(Octets& octets, Octets const& others)
   {
      octets.insert(octets.end(), others.begin(), others.end());
   }

   void bigEndian(Octets& octets, std::uint64_t value, unsigned size)
   {
      while (size-- != 0) {
         octets.push_back(static_cast<Octet>(value >> (8 * size)));
      }
   }

   void littleEndian(Octets& octets, std::uint64_t value, unsigned size)
   {
      for (unsigned i = 0; i < size; ++i) {
         octets.push_back(static_cast<Octet>(value >> (8 * i)));
      }
   }

   // ---- Types and values at random ----

   class Maker
   {
   public:
      explicit Maker(std::uint64_t seed) : _random(seed)
      {
      }

      // A number below `limit`.
      unsigned pick(unsigned limit)
      {
         return static_cast<unsigned>(_random() % limit);
      }

      Type type(int depth)
      {
         Type made;
         made.kind = static_cast<Kind>(pick(depth > 0 ? kinds : simpleKinds));
         unsigned parts = 0;
         switch (made.kind) {
         case Kind::fixedRecord:
            parts = pick(4);
            break;
         case Kind::fixedArray:
            made.length = pick(4);
            parts = 1;
            break;
         case Kind::variableArray:
            parts = 1;
            break;
         case Kind::variantRecord:
         case Kind::extendableVariantRecord:
            parts = 1 + pick(3);
            break;
         default:
            break;
         }
         for (unsigned i = 0; i < parts; ++i) {
            made.parts.push_back(type(depth - 1));
         }
         return made;
      }

      Value value(Type const& type)
      {
         switch (type.kind) {
         case Kind::byte:
         case Kind::integer16LE:
         case Kind::integer32BE:
         case Kind::integer64BE:
         case Kind::float64LE:
            return number(type.kind);
         case Kind::asciiString:
         case Kind::unicodeString:
         case Kind::opaqueData:
            return text(type.kind);
         case Kind::fixedRecord:
         case Kind::fixedArray:
         case Kind::variableArray:
            return sequence(type);
         case Kind::variantRecord:
         case Kind::extendableVariantRecord:
            break;
         }
         return variant(type);
      }

      // The octets of a value with mistakes in them, or others altogether.
      Octets hostile(Octets octets)
      {
         unsigned const size = static_cast<unsigned>(octets.size());
         switch (pick(4)) {
         case 0:
            octets.resize(pick(size + 1));
            break;
         case 1:
            for (int i = 0; i < 3 && size != 0; ++i) {
               octets[pick(size)] = octet();
            }
            break;
         case 2:
            // The first octet of a count, as often as not: a very large one, or a negative one.
            if (size != 0) {
               octets[pick(size)] = static_cast<Octet>(pick(2) != 0 ? 0x7F : 0xFF);
            }
            break;
         default:
            octets.resize(pick(64));
            for (Octet& one : octets) {
               one = pick(3) != 0 ? static_cast<Octet>(pick(4)) : octet();
            }
         }
         // For a sanitizer to see a read past the end.
         octets.shrink_to_fit();
         return octets;
      }

   private:
      Octet octet()
      {
         return static_cast<Octet>(_random());
      }

      Value number(Kind kind)
      {
         Value made;
         std::uint64_t const bits = _random();
         switch (kind) {
         case Kind::integer16LE:
            littleEndian(made.octets, bits, 2);
            made.element.reset(new HLAinteger16LE(static_cast<Integer16>(bits)));
            break;
         case Kind::integer32BE:
            bigEndian(made.octets, bits & 0xFFFFFFFFu, 4);
            made.element.reset(new HLAinteger32BE(static_cast<Integer32>(bits)));
            break;
         case Kind::integer64BE:
            bigEndian(made.octets, bits, 8);
            made.element.reset(new HLAinteger64BE(static_cast<Integer64>(bits)));
            break;
         case Kind::float64LE: {
            double const real = static_cast<double>(bits) / 3;
            std::uint64_t representation = 0;
            std::memcpy(&representation, &real, sizeof real);
            littleEndian(made.octets, representation, 8);
            made.element.reset(new HLAfloat64LE(real));
            break;
         }
         default:
            made.octets.push_back(static_cast<Octet>(bits));
            made.element.reset(new HLAbyte(static_cast<Octet>(bits)));
         }
         return made;
      }

      Value text(Kind kind)
      {
         Value made;
         if (kind == Kind::unicodeString) {
            Octets units;
            std::wstring const characters = unicode(units);
            bigEndian(made.octets, units.size() / 2, 4);
            append(made.octets, units);
            made.element.reset(new HLAunicodeString(characters));
            return made;
         }
         Octets content(pick(7));
         for (Octet& one : content) {
            one = kind == Kind::asciiString ? static_cast<Octet>(pick(128)) : octet();
         }
         bigEndian(made.octets, content.size(), 4);
         append(made.octets, content);
         if (kind == Kind::asciiString) {
            made.element.reset(new HLAASCIIstring(std::string(content.begin(), content.end())));
         } else {
            made.element.reset(new HLAopaqueData(content.data(), content.size()));
         }
         return made;
      }

      // A string, and its UTF-16 code units, big endian.
      std::wstring unicode(Octets& units)
      {
         std::wstring made;
         for (unsigned left = pick(5); left != 0; --left) {
            if (pick(3) != 0) {
               unsigned const character = pick(0xD800);
               bigEndian(units, character, 2);
               made.push_back(static_cast<wchar_t>(character));
               continue;
            }
            std::uint32_t const above = pick(0x100000);
            std::uint32_t const high = 0xD800 + (above >> 10);
            std::uint32_t const low = 0xDC00 + (above & 0x3FF);
            bigEndian(units, high, 2);
            bigEndian(units, low, 2);
            if (sizeof(wchar_t) == 2) {
               // Windows: the string holds the pair.
               made.push_back(static_cast<wchar_t>(high));
               made.push_back(static_cast<wchar_t>(low));
            } else {
               made.push_back(static_cast<wchar_t>(0x10000 + above));
            }
         }
         return made;
      }

      Value sequence(Type const& type)
      {
         Value made;
         if (type.kind == Kind::fixedRecord) {
            std::unique_ptr<HLAfixedRecord> record(new HLAfixedRecord);
            for (Type const& part : type.parts) {
               record->appendElement(*next(made.octets, part));
            }
            made.element = std::move(record);
            return made;
         }
         Type const& part = type.parts.front();
         std::unique_ptr<DataElement> const prototype = value(part).element;
         if (type.kind == Kind::fixedArray) {
            std::unique_ptr<HLAfixedArray> array(new HLAfixedArray(*prototype, type.length));
            for (unsigned i = 0; i < type.length; ++i) {
               array->set(i, *next(made.octets, part));
            }
            made.element = std::move(array);
            return made;
         }
         std::unique_ptr<HLAvariableArray> array(new HLAvariableArray(*prototype));
         unsigned const count = pick(4);
         bigEndian(made.octets, count, 4);
         for (unsigned i = 0; i < count; ++i) {
            array->addElement(*next(made.octets, part));
         }
         made.element = std::move(array);
         return made;
      }

      // One more value of a sequence: its octets come after those before it, at its boundary.
      std::unique_ptr<DataElement> next(Octets& octets, Type const& type)
      {
         Value one = value(type);
         align(octets, boundaryOf(type));
         append(octets, one.octets);
         return std::move(one.element);
      }

      template <class Record>
      std::unique_ptr<Record> variants(Type const& type, unsigned chosen, DataElement const& value)
      {
         std::unique_ptr<Record> record(new Record(HLAoctet()));
         for (unsigned i = 0; i < type.parts.size(); ++i) {
            record->addVariant(HLAoctet(static_cast<Octet>(i)), *this->value(type.parts[i]).element);
         }
         record->setVariant(HLAoctet(static_cast<Octet>(chosen)), value);
         return record;
      }

      Value variant(Type const& type)
      {
         Value made;
         unsigned const chosen = pick(static_cast<unsigned>(type.parts.size()));
         Value const one = value(type.parts[chosen]);
         made.octets.push_back(static_cast<Octet>(chosen));
         if (type.kind == Kind::variantRecord) {
            align(made.octets, largestBoundary(type.parts, 1));
            made.element = variants<HLAvariantRecord>(type, chosen, *one.element);
         } else {
            align(made.octets, 4);
            bigEndian(made.octets, one.octets.size(), 4);
            align(made.octets, 8);
            made.element = variants<HLAextendableVariantRecord>(type, chosen, *one.element);
         }
         append(made.octets, one.octets);
         return made;
      }

      std::mt19937_64 _random;
   };

   Octets encoded(DataElement const& element)
   {
      Octets octets;
      element.encodeInto(octets);
      return octets;
   }
}

TEST_CASE("data types made at random are encoded as the standard says, and survive hostile octets")
{
   Maker maker(1);
   long accepted = 0;
   long refused = 0;
   for (int number = 0; number < 1000; ++number) {
      CAPTURE(number);
      Type const type = maker.type(3);
      Value const value = maker.value(type);
      REQUIRE(encoded(*value.element) == value.octets);
      REQUIRE(value.element->getEncodedLength() == value.octets.size());
      REQUIRE(value.element->getOctetBoundary() == boundaryOf(type));

      // After other octets, at an index that is no multiple of anything.
      Octets shifted(3, 'p');
      value.element->encodeInto(shifted);
      REQUIRE(Octets(shifted.begin() + 3, shifted.end()) == value.octets);
      std::unique_ptr<DataElement> const other = maker.value(type).element;
      REQUIRE(other->isSameTypeAs(*value.element));
      REQUIRE(other->decodeFrom(shifted, 3) == shifted.size());
      REQUIRE(encoded(*other) == value.octets);

      for (int i = 0; i < 40; ++i) {
         Octets const hostile = maker.hostile(value.octets);
         size_t const index = maker.pick(static_cast<unsigned>(hostile.size()) + 3);
         size_t end = 0;
         try {
            end = other->decodeFrom(hostile, index);
         } catch (EncoderException const&) {
            ++refused;
            continue;
         }
         ++accepted;
         REQUIRE(end >= index);
         REQUIRE(end <= hostile.size());
         // What it holds now is a value like any other.
         Octets const once = encoded(*other);
         REQUIRE(once.size() == other->getEncodedLength());
         std::unique_ptr<DataElement> const copy = other->clone();
         REQUIRE(copy->decodeFrom(once, 0) == once.size());
         REQUIRE(encoded(*copy) == once);
      }
   }
   // Both happen, or the octets were no test.
   CHECK(accepted != 0);
   CHECK(refused != 0);
}
