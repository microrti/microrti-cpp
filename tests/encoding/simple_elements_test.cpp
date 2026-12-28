// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The basic data representations and the simple datatypes (IEEE 1516.2-2025, 4.14.3 to 4.14.5).

#include <cstdint>
#include <cstring>
#include <limits>

#include "checks.h"

using namespace encoding_tests;

namespace
{
   // Every member of a class of BasicDataElements.h, for a value, another one, and the encoding of the first.
   template <class E, class V> void checkSimple(V value, V other, unsigned int size, std::string const& expected)
   {
      CAPTURE(expected);
      E const element(value);
      E blank(other);
      checkEncoding(element, blank, size, expected);
      CHECK((element.get() == value));
      CHECK((blank.get() == value));
      CHECK((static_cast<V>(element) == value));
      CHECK(element.hash() != E(other).hash());

      E changed;
      CHECK((changed.get() == V()));
      CHECK(&changed.set(value) == &changed);
      CHECK((changed.get() == value));
      CHECK(&(changed = other) == &changed);
      CHECK((changed.get() == other));
      CHECK(&(changed = element) == &changed);
      CHECK((changed.get() == value));

      // The memory of the caller: read and written.
      V outside = other;
      E lent(&outside);
      CHECK((lent.get() == other));
      outside = value;
      CHECK((lent.get() == value));
      CHECK(hex(lent.encode()) == expected);
      lent.set(other);
      CHECK((outside == other));
      lent = value;
      CHECK((outside == value));
      lent = E(other);
      CHECK((outside == other));
      lent.decode(data(expected));
      CHECK((outside == value));

      // A copy has memory of its own.
      E copy(lent);
      copy.set(other);
      Element const clone = lent.clone();
      dynamic_cast<E&>(*clone).set(other);
      CHECK((outside == value));
      outside = other;
      CHECK((E(lent).get() == other));

      // From memory of its own to that of the caller, and to another place.
      V elsewhere = value;
      changed.setDataPointer(&outside);
      CHECK((changed.get() == other));
      changed.setDataPointer(&elsewhere);
      changed.set(other);
      CHECK((elsewhere == other));
      CHECK_THROWS_AS(changed.setDataPointer(nullptr), EncoderException);
      changed.set(value);
      CHECK((elsewhere == value));

      // A null pointer to the constructor is memory of its own.
      E own(static_cast<V*>(nullptr));
      CHECK((own.get() == V()));
      own.set(value);
      CHECK((own.get() == value));
   }

   template <class To, class From> To bits(From from)
   {
      static_assert(sizeof(To) == sizeof(From), "the same size");
      To to;
      std::memcpy(&to, &from, sizeof(to));
      return to;
   }
}

TEST_CASE("octets, bytes and octet pairs")
{
   checkSimple<HLAoctet>(Octet('\xAB'), Octet(1), 1, "ab");
   checkSimple<HLAbyte>(Octet(7), Octet('\xFF'), 1, "07");
   checkSimple<HLAoctetPairBE>(OctetPair('\x12', '\x34'), OctetPair(1, 1), 2, "12 34");
   checkSimple<HLAoctetPairLE>(OctetPair('\x12', '\x34'), OctetPair(1, 1), 2, "34 12");
}

TEST_CASE("integers in both byte orders")
{
   checkSimple<HLAinteger16BE>(Integer16(0x0102), Integer16(-1), 2, "01 02");
   checkSimple<HLAinteger16LE>(Integer16(0x0102), Integer16(-1), 2, "02 01");
   checkSimple<HLAinteger32BE>(Integer32(0x01020304), Integer32(-1), 4, "01 02 03 04");
   checkSimple<HLAinteger32LE>(Integer32(0x01020304), Integer32(-1), 4, "04 03 02 01");
   checkSimple<HLAinteger64BE>(Integer64(0x0102030405060708), Integer64(-1), 8, "01 02 03 04 05 06 07 08");
   checkSimple<HLAinteger64LE>(Integer64(0x0102030405060708), Integer64(-1), 8, "08 07 06 05 04 03 02 01");
   checkSimple<HLAunsignedInteger16BE>(UnsignedInteger16(0xFFFE), UnsignedInteger16(1), 2, "ff fe");
   checkSimple<HLAunsignedInteger16LE>(UnsignedInteger16(0xFFFE), UnsignedInteger16(1), 2, "fe ff");
   checkSimple<HLAunsignedInteger32BE>(UnsignedInteger32(0xDEADBEEF), UnsignedInteger32(1), 4, "de ad be ef");
   checkSimple<HLAunsignedInteger32LE>(UnsignedInteger32(0xDEADBEEF), UnsignedInteger32(1), 4, "ef be ad de");
   checkSimple<HLAunsignedInteger64BE>(UnsignedInteger64(0xFEDCBA9876543210), UnsignedInteger64(1), 8,
                                       "fe dc ba 98 76 54 32 10");
   checkSimple<HLAunsignedInteger64LE>(UnsignedInteger64(0xFEDCBA9876543210), UnsignedInteger64(1), 8,
                                       "10 32 54 76 98 ba dc fe");
}

TEST_CASE("the ends of the signed integers")
{
   checkSimple<HLAinteger16BE>(std::numeric_limits<Integer16>::min(), Integer16(1), 2, "80 00");
   checkSimple<HLAinteger16LE>(std::numeric_limits<Integer16>::max(), Integer16(1), 2, "ff 7f");
   checkSimple<HLAinteger32BE>(std::numeric_limits<Integer32>::min(), Integer32(1), 4, "80 00 00 00");
   checkSimple<HLAinteger32LE>(std::numeric_limits<Integer32>::max(), Integer32(1), 4, "ff ff ff 7f");
   checkSimple<HLAinteger64BE>(std::numeric_limits<Integer64>::min(), Integer64(1), 8, "80 00 00 00 00 00 00 00");
   checkSimple<HLAinteger64LE>(Integer64(-2), Integer64(1), 8, "fe ff ff ff ff ff ff ff");
}

TEST_CASE("floats keep their bits")
{
   checkSimple<HLAfloat32BE>(-2.5f, 1.0f, 4, "c0 20 00 00");
   checkSimple<HLAfloat32LE>(-2.5f, 1.0f, 4, "00 00 20 c0");
   checkSimple<HLAfloat64BE>(-2.5, 1.0, 8, "c0 04 00 00 00 00 00 00");
   checkSimple<HLAfloat64LE>(-2.5, 1.0, 8, "00 00 00 00 00 00 04 c0");
   checkSimple<HLAfloat64BE>(std::numeric_limits<double>::infinity(), 1.0, 8, "7f f0 00 00 00 00 00 00");
   checkSimple<HLAfloat64BE>(std::numeric_limits<double>::denorm_min(), 1.0, 8, "00 00 00 00 00 00 00 01");
   CHECK(hex(HLAfloat64BE(-0.0).encode()) == "80 00 00 00 00 00 00 00");
   CHECK(hex(HLAfloat32LE(-0.0f).encode()) == "00 00 00 80");

   HLAfloat32BE nan32;
   nan32.decode(data("7f c0 00 2a"));
   CHECK(bits<std::uint32_t>(nan32.get()) == 0x7FC0002Au);
   CHECK(hex(nan32.encode()) == "7f c0 00 2a");
   HLAfloat64LE nan64;
   nan64.decode(data("2a 00 00 00 00 00 f8 ff"));
   CHECK(bits<std::uint64_t>(nan64.get()) == 0xFFF800000000002Au);
   CHECK(hex(nan64.encode()) == "2a 00 00 00 00 00 f8 ff");
}

TEST_CASE("characters")
{
   checkSimple<HLAASCIIchar>('A', 'B', 1, "41");
   // Not checked, as in the Rust crates: the octet goes through.
   checkSimple<HLAASCIIchar>('\xE9', 'B', 1, "e9");
   checkSimple<HLAunicodeChar>(L'A', L'B', 2, "00 41");
   checkSimple<HLAunicodeChar>(L'\u20AC', L'B', 2, "20 ac");
   checkSimple<HLAunicodeChar>(static_cast<wchar_t>(0xFFFF), L'B', 2, "ff ff");
   // One code unit, even half a surrogate pair: two of these elements may hold the pair.
   HLAunicodeChar half;
   half.decode(data("d8 3d"));
   CHECK(half.get() == static_cast<wchar_t>(0xD83D));
   CHECK(hex(half.encode()) == "d8 3d");
}

TEST_CASE("a character that takes two code units does not fit in HLAunicodeChar")
{
   // Only a wchar_t of 32 bits can hold one.
   if (sizeof(wchar_t) == 4) {
      for (long number : {0x10000L, 0x1F600L, -1L}) {
         HLAunicodeChar const character(static_cast<wchar_t>(number));
         Octets buffer = octets("01");
         CHECK_THROWS_AS(character.encodeInto(buffer), EncoderException);
         CHECK(hex(buffer) == "01");
         CHECK_THROWS_AS(character.encode(), EncoderException);
         CHECK_THROWS_AS(character.getEncodedLength(), EncoderException);
      }
   }
}

TEST_CASE("booleans")
{
   checkSimple<HLAboolean>(true, false, 4, "00 00 00 01");
   checkSimple<HLAboolean>(false, true, 4, "00 00 00 00");
   HLAboolean kept(true);
   for (char const* wrong : {"00 00 00 02", "01 00 00 00", "ff ff ff ff", "00 00 01 00"}) {
      CHECK_THROWS_AS(kept.decode(data(wrong)), EncoderException);
      CHECK(kept.get());
   }
}

TEST_CASE("the type of an element is its class")
{
   CHECK(int32(1).isSameTypeAs(int32(2)));
   CHECK_FALSE(int32(1).isSameTypeAs(HLAinteger32LE(1)));
   CHECK_FALSE(int32(1).isSameTypeAs(HLAunsignedInteger32BE(1u)));
   CHECK_FALSE(octet(1).isSameTypeAs(HLAbyte(Octet(1))));
}

TEST_CASE("the hash is that of the octets")
{
   CHECK(int32(1).hash() == HLAinteger32BE(1).hash());
   CHECK(int32(1).hash() == HLAboolean(true).hash());
   CHECK(int32(1).hash() == HLAinteger32LE(0x01000000).hash());
   CHECK(int32(1).hash() != int32(2).hash());
   CHECK(int32(1).hash() != int64(1).hash());
   Triplet const foreign(1);
   DataElement const& base = foreign;
   CHECK(base.hash() == Triplet(1).hash());
   CHECK(base.hash() != Triplet(2).hash());
}

TEST_CASE("a refused decoding changes nothing and says where the octets end")
{
   HLAinteger32BE number(7);
   try {
      number.decodeFrom(octets("00 00 00 00 01 02"), 4);
      FAIL("decoded four octets out of two");
   } catch (EncoderException const& e) {
      CHECK((e.what() == L"truncated input: 4 octet(s) needed at index 4 of 6"));
      CHECK((e.name() == L"EncoderException"));
   }
   CHECK(number.get() == 7);
   CHECK_THROWS_AS(number.decode(VariableLengthData()), EncoderException);
   CHECK_THROWS_AS(number.decodeFrom(Octets(), std::numeric_limits<size_t>::max()), EncoderException);
   // An index so large that adding the length to it comes back to the start of the octets.
   CHECK_THROWS_AS(number.decodeFrom(filled(8, 0), std::numeric_limits<size_t>::max() - 1), EncoderException);
   CHECK_THROWS_AS(HLAoctet().decodeFrom(Octets(), 0), EncoderException);
   CHECK_THROWS_AS(HLAoctetPairBE().decode(data("01")), EncoderException);
   CHECK(number.get() == 7);
}

TEST_CASE("octets after a value are left alone")
{
   HLAinteger16BE number;
   number.decode(data("00 05 ff ff ff"));
   CHECK(number.get() == 5);
}
