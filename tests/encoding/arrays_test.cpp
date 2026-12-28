// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// HLAfixedArray and HLAvariableArray (IEEE 1516.2-2025, 4.14.10.4 and 4.14.10.5), and their templates.

#include <limits>
#include <memory>

#include "checks.h"

using namespace encoding_tests;

namespace
{
   // The record of the examples of 4.14.10.4 and 4.14.10.5: five octets, octet boundary 4.
   HLAfixedRecord pair(int number, int letter)
   {
      return record(int32(number), octet(letter));
   }

   int number(DataElement const& element)
   {
      return as<HLAinteger32BE>(element).get();
   }

   // A class of the federate that is a record, and does not say how it is cloned.
   class Position : public HLAfixedRecord
   {
   public:
      Position(int x, int y)
      {
         appendElement(int32(x));
         appendElement(int32(y));
      }
   };
}

TEST_CASE("a fixed array pads between its elements and not after the last")
{
   HLAfixedArray blank(int16(9), 3);
   checkEncoding(fixedArray(int16(0), int16(1), int16(2), int16(3)), blank, 2, "00 01 00 02 00 03");
   HLAfixedArray blankPairs(pair(9, 9), 2);
   checkEncoding(fixedArray(pair(0, 0), pair(5, 0xAA), pair(6, 0xBB)), blankPairs, 4,
                 "00 00 00 05 aa 00 00 00 00 00 00 06 bb");
}

TEST_CASE("an array without elements has the octet boundary of its datatype")
{
   HLAfixedArray octetsBlank(octet(1), 0);
   checkEncoding(HLAfixedArray(octet(0), 0), octetsBlank, 1, "");
   HLAfixedArray floatsBlank(float64(1), 0);
   checkEncoding(HLAfixedArray(float64(0), 0), floatsBlank, 8, "");
   HLAvariableArray variableOctets = variableArray(octet(0), octet(1));
   checkEncoding(HLAvariableArray(octet(0)), variableOctets, 4, "00 00 00 00");
   HLAvariableArray variableFloats = variableArray(float64(0), float64(1));
   checkEncoding(HLAvariableArray(float64(0)), variableFloats, 8, "00 00 00 00");
}

TEST_CASE("an element of a fixed array that was not set is the prototype")
{
   HLAfixedArray const array(int32(7), 2);
   CHECK(array.size() == 2);
   CHECK(number(array.get(0)) == 7);
   CHECK(number(array[1]) == 7);
   CHECK(hex(array.encode()) == "00 00 00 07 00 00 00 07");
   CHECK_THROWS_AS(array.get(2), EncoderException);
   CHECK_THROWS_AS(array[2], EncoderException);
   CHECK_THROWS_AS(HLAfixedArray(int32(7), 0).get(0), EncoderException);
}

TEST_CASE("a prototype is copied")
{
   Integer32 outside = 1;
   HLAinteger32BE prototype(&outside);
   HLAfixedArray const fixed(prototype, 1);
   HLAvariableArray variable(prototype);
   outside = 2;
   variable.decode(data("00 00 00 01 00 00 00 05"));
   CHECK(number(fixed.get(0)) == 1);
   CHECK(outside == 2);
}

TEST_CASE("the elements of a fixed array are set by copy")
{
   HLAfixedArray array(int32(0), 2);
   HLAinteger32BE value(5);
   CHECK(&array.set(1, value) == &array);
   value.set(6);
   CHECK(number(array.get(1)) == 5);
   array.set(0, array.get(1));
   array.set(1, array.get(1));
   CHECK(hex(array.encode()) == "00 00 00 05 00 00 00 05");
   CHECK_THROWS_AS(array.set(2, value), EncoderException);
   CHECK_THROWS_AS(array.set(0, int64(1)), EncoderException);
   CHECK_THROWS_AS(array.set(0, Triplet(1)), EncoderException);
   CHECK(hex(array.encode()) == "00 00 00 05 00 00 00 05");
}

TEST_CASE("an element of the caller in a fixed array is read and written, and not deleted")
{
   std::unique_ptr<HLAinteger32BE> lent(new HLAinteger32BE(1));
   {
      HLAfixedArray array(int32(0), 2);
      CHECK(&array.setElementPointer(0, lent.get()) == &array);
      CHECK(&array.get(0) == lent.get());
      lent->set(2);
      CHECK(hex(array.encode()) == "00 00 00 02 00 00 00 00");
      array.set(0, int32(3));
      CHECK(lent->get() == 3);
      CHECK(&array.get(0) == lent.get());
      array.set(0, *lent);
      CHECK(lent->get() == 3);
      array.decode(data("00 00 00 04 00 00 00 05"));
      CHECK(lent->get() == 4);

      // A copy of the array has elements of its own.
      HLAfixedArray copy(array);
      Element const clone = array.clone();
      copy.set(0, int32(9));
      CHECK(lent->get() == 4);
      lent->set(6);
      CHECK(hex(clone->encode()) == "00 00 00 04 00 00 00 05");

      // Another pointer lets go of the first.
      HLAinteger32BE other(7);
      array.setElementPointer(0, &other);
      array.set(0, int32(8));
      CHECK(other.get() == 8);
      CHECK(lent->get() == 6);
      array.setElementPointer(0, lent.get());

      CHECK_THROWS_AS(array.setElementPointer(0, nullptr), EncoderException);
      CHECK_THROWS_AS(array.setElementPointer(2, lent.get()), EncoderException);
      HLAinteger64BE wrong(1);
      CHECK_THROWS_AS(array.setElementPointer(0, &wrong), EncoderException);
      CHECK(&array.get(0) == lent.get());
   }
   CHECK(lent->get() == 6);
}

TEST_CASE("an element given back to the array that holds it")
{
   HLAfixedArray array(int32(5), 1);
   array.setElementPointer(0, const_cast<DataElement*>(&array.get(0)));
   CHECK(number(array.get(0)) == 5);
}

TEST_CASE("the memory of the caller behind an element of the caller")
{
   Integer32 outside = 1;
   HLAinteger32BE lent(&outside);
   HLAvariableArray array(int32(0));
   array.addElementPointer(&lent);
   array.set(0, int32(2));
   CHECK(outside == 2);
   array.decode(data("00 00 00 01 00 00 00 03"));
   CHECK(outside == 3);
   outside = 4;
   CHECK(hex(array.encode()) == "00 00 00 01 00 00 00 04");
}

TEST_CASE("a value that cannot be encoded is not written into an element of the caller")
{
   HLAASCIIstring lent(std::string("kept"));
   HLAvariableArray array{HLAASCIIstring()};
   array.addElementPointer(&lent);
   CHECK_THROWS_AS(array.set(0, HLAASCIIstring(std::string("\x80"))), EncoderException);
   CHECK(lent.get() == "kept");
}

TEST_CASE("a variable array is a count and its elements")
{
   HLAvariableArray blank64 = variableArray(int64(0), int64(9), int64(9), int64(9));
   checkEncoding(variableArray(int64(0), int64(1), int64(2)), blank64, 8,
                 "00 00 00 02 00 00 00 00 00 00 00 00 00 00 00 01 00 00 00 00 00 00 00 02");
   CHECK(blank64.size() == 2);
   HLAvariableArray blankOctets(octet(0));
   checkEncoding(variableArray(octet(0), octet(1), octet(2), octet(3)), blankOctets, 4, "00 00 00 03 01 02 03");
   HLAvariableArray blankPairs = variableArray(pair(0, 0), pair(9, 9));
   checkEncoding(variableArray(pair(0, 0), pair(5, 0xAA), pair(6, 0xBB)), blankPairs, 4,
                 "00 00 00 02 00 00 00 05 aa 00 00 00 00 00 00 06 bb");
}

TEST_CASE("the examples of 4.14.10.5 with elements of 24 bits")
{
   HLAvariableArray blank{Triplet(0)};
   checkEncoding(variableArray(Triplet(0), Triplet(0x010203), Triplet(0x040506)), blank, 4,
                 "00 00 00 02 01 02 03 00 04 05 06");
   HLAvariableArray const inner = variableArray(Triplet(0), Triplet(1), Triplet(2));
   HLAvariableArray blankOuter = variableArray(HLAvariableArray(Triplet(0)));
   checkEncoding(variableArray(HLAvariableArray(Triplet(0)), inner, variableArray(Triplet(0), Triplet(3))),
                 blankOuter, 4,
                 "00 00 00 02 00 00 00 02 00 00 01 00 00 00 02 00 00 00 00 01 00 00 03");
}

TEST_CASE("variable arrays of variable arrays")
{
   HLAvariableArray const prototype{octet(0)};
   HLAvariableArray blank = variableArray(prototype, variableArray(octet(0), octet(9), octet(9)));
   HLAvariableArray const one = variableArray(octet(0), octet(1));
   HLAvariableArray const two = variableArray(octet(0), octet(2), octet(3));
   checkEncoding(variableArray(prototype, one, two), blank, 4,
                 "00 00 00 02 00 00 00 01 01 00 00 00 00 00 00 02 02 03");
}

TEST_CASE("a variable array made from a variable array is its copy, unless it is given as a DataElement")
{
   // The two constructors of the header take one argument, and C++ prefers the copy.
   HLAvariableArray const inner = variableArray(octet(0), octet(1));
   HLAvariableArray const copy(inner);
   CHECK(copy.hasPrototypeSameTypeAs(octet(0)));
   CHECK(copy.size() == 1);
   HLAvariableArray const outer(static_cast<DataElement const&>(inner));
   CHECK(outer.hasPrototypeSameTypeAs(inner));
   CHECK(outer.size() == 0);
}

TEST_CASE("the elements of a variable array")
{
   HLAvariableArray array(int32(0));
   HLAinteger32BE value(1);
   CHECK(&array.addElement(value) == &array);
   value.set(2);
   array.addElement(value);
   array.addElement(array.get(0));
   CHECK(array.size() == 3);
   CHECK(number(array.get(0)) == 1);
   CHECK(number(array[1]) == 2);
   CHECK(number(array[2]) == 1);
   CHECK(&array.set(0, int32(7)) == &array);
   CHECK(number(array.get(0)) == 7);
   CHECK_THROWS_AS(array.get(3), EncoderException);
   CHECK_THROWS_AS(array[3], EncoderException);
   CHECK_THROWS_AS(array.set(3, value), EncoderException);
   CHECK_THROWS_AS(array.set(0, octet(1)), EncoderException);
   CHECK_THROWS_AS(array.addElement(octet(1)), EncoderException);
   CHECK_THROWS_AS(array.addElementPointer(nullptr), EncoderException);
   HLAoctet wrong;
   CHECK_THROWS_AS(array.addElementPointer(&wrong), EncoderException);
   CHECK_THROWS_AS(array.setElementPointer(0, &wrong), EncoderException);
   CHECK_THROWS_AS(array.setElementPointer(0, nullptr), EncoderException);
   CHECK_THROWS_AS(array.setElementPointer(3, &value), EncoderException);
   CHECK(hex(array.encode()) == "00 00 00 03 00 00 00 07 00 00 00 02 00 00 00 01");
}

TEST_CASE("elements of the caller in a variable array")
{
   HLAinteger32BE first(1);
   HLAinteger32BE second(2);
   HLAvariableArray array(int32(0));
   CHECK(&array.addElementPointer(&first) == &array);
   array.addElement(int32(5));
   CHECK(&array.setElementPointer(1, &second) == &array);
   first.set(3);
   CHECK(hex(array.encode()) == "00 00 00 02 00 00 00 03 00 00 00 02");
   array.set(1, int32(4));
   CHECK(second.get() == 4);

   // Decoding writes into the elements that are there, and makes the missing ones.
   array.decode(data("00 00 00 03 00 00 00 07 00 00 00 08 00 00 00 09"));
   CHECK(first.get() == 7);
   CHECK(second.get() == 8);
   CHECK(number(array.get(2)) == 9);

   // An element dropped by a shorter value is not deleted and no longer written.
   array.decode(data("00 00 00 01 00 00 00 0a"));
   CHECK(array.size() == 1);
   array.decode(data("00 00 00 02 00 00 00 0b 00 00 00 0c"));
   CHECK(first.get() == 11);
   CHECK(second.get() == 8);
   CHECK(number(array.get(1)) == 12);
}

TEST_CASE("the types of arrays")
{
   HLAfixedArray const fixed(int32(0), 2);
   CHECK(fixed.isSameTypeAs(HLAfixedArray(int32(5), 2)));
   CHECK_FALSE(fixed.isSameTypeAs(HLAfixedArray(int32(0), 3)));
   CHECK_FALSE(fixed.isSameTypeAs(HLAfixedArray(int64(0), 2)));
   CHECK_FALSE(fixed.isSameTypeAs(variableArray(int32(0), int32(0), int32(0))));
   CHECK(fixed.hasPrototypeSameTypeAs(int32(9)));
   CHECK_FALSE(fixed.hasPrototypeSameTypeAs(octet(9)));
   HLAvariableArray const variable(int32(0));
   CHECK(variable.isSameTypeAs(variableArray(int32(5), int32(1))));
   CHECK_FALSE(variable.isSameTypeAs(HLAvariableArray(int64(0))));
   CHECK_FALSE(variable.isSameTypeAs(fixed));
   CHECK(variable.hasPrototypeSameTypeAs(int32(9)));
   CHECK_FALSE(variable.hasPrototypeSameTypeAs(octet(9)));
}

TEST_CASE("a class of the federate derived from a record is accepted as an element")
{
   HLAvariableArray array(Position(0, 0));
   array.addElement(Position(1, 2));
   Position lent(3, 4);
   array.addElementPointer(&lent);
   CHECK(hex(array.encode()) == "00 00 00 02 00 00 00 01 00 00 00 02 00 00 00 03 00 00 00 04");
}

TEST_CASE("the templates of the arrays")
{
   HLAfixedArrayT<HLAinteger32BE> fixed(2);
   fixed.set(0, int32(1));
   HLAinteger32BE lent(2);
   fixed.setElementPointer(1, &lent);
   CHECK(fixed.get(0).get() == 1);
   CHECK(fixed[1].get() == 2);
   HLAfixedArrayT<HLAinteger32BE> blankFixed(2);
   checkEncoding(fixed, blankFixed, 4, "00 00 00 01 00 00 00 02");
   CHECK_THROWS_AS(fixed.get(2), EncoderException);
   CHECK_THROWS_AS(fixed.setElementPointer(0, nullptr), EncoderException);

   HLAvariableArrayT<HLAunicodeString> variable;
   variable.addElement(HLAunicodeString(std::wstring(L"a")));
   HLAunicodeString text(std::wstring(L"b"));
   variable.addElementPointer(&text);
   variable.set(1, HLAunicodeString(std::wstring(L"bc")));
   CHECK((text.get() == L"bc"));
   CHECK((variable.get(0).get() == L"a"));
   CHECK((variable[1].get() == L"bc"));
   HLAvariableArrayT<HLAunicodeString> blankVariable;
   checkEncoding(variable, blankVariable, 4, "00 00 00 02 00 00 00 01 00 61 00 00 00 00 00 02 00 62 00 63");
   variable.setElementPointer(0, &text);
   CHECK((variable.get(0).get() == L"bc"));
   CHECK_THROWS_AS(variable.addElement(octet(1)), EncoderException);

   // The template of the header compares classes, the array without a template compares datatypes.
   CHECK_FALSE(fixed.isSameTypeAs(HLAfixedArray(int32(0), 2)));
   CHECK(HLAfixedArray(int32(0), 2).isSameTypeAs(fixed));

   // As an element: the copy is of the same class.
   HLAfixedRecord const outer = record(fixed, variable);
   CHECK(as<HLAfixedArrayT<HLAinteger32BE>>(outer.get(0))[1].get() == 2);
}

TEST_CASE("an array whose element cannot be encoded leaves the buffer as it was")
{
   HLAvariableArray const array = variableArray(HLAASCIIstring(), HLAASCIIstring(std::string("ok")),
                                                HLAASCIIstring(std::string("\x80")));
   Octets buffer = octets("01 02");
   CHECK_THROWS_AS(array.encodeInto(buffer), EncoderException);
   CHECK(hex(buffer) == "01 02");
   CHECK_THROWS_AS(array.getEncodedLength(), EncoderException);
   CHECK_THROWS_AS(array.hash(), EncoderException);
   HLAfixedArray const fixed = fixedArray(HLAASCIIstring(), HLAASCIIstring(std::string("ok")),
                                          HLAASCIIstring(std::string("\x80")));
   CHECK_THROWS_AS(fixed.encodeInto(buffer), EncoderException);
   CHECK(hex(buffer) == "01 02");
}

TEST_CASE("counts of a variable array that cannot be honest are refused")
{
   HLAvariableArray array = variableArray(int16(0), int16(1));
   for (char const* wrong : {"ff ff ff ff", "80 00 00 00 00 01", "7f ff ff ff 00 01", "00 00 00 02 00 01"}) {
      CAPTURE(wrong);
      CHECK_THROWS_AS(array.decode(data(wrong)), EncoderException);
   }
   try {
      array.decode(data("ff ff ff ff"));
   } catch (EncoderException const& e) {
      CHECK((e.what() == L"a negative count at index 0"));
   }
}

TEST_CASE("elements without octets decode on their count, up to 65536 in one value")
{
   HLAvariableArray array{HLAfixedRecord()};
   HLAfixedRecord const empty;
   checkEncoding(variableArray(empty, empty, empty, empty), array, 4, "00 00 00 03");
   CHECK(array.size() == 3);
   array.decode(data("00 01 00 00"));
   CHECK(array.size() == 65536);
   CHECK_THROWS_AS(array.decode(data("00 01 00 01")), EncoderException);
   CHECK_THROWS_AS(array.decode(data("7f ff ff ff")), EncoderException);
   // An octet after the array is no element.
   CHECK_THROWS_AS(array.decode(data("00 01 00 01 00")), EncoderException);
   // Each value has its own.
   array.decode(data("00 01 00 00"));
   CHECK(array.size() == 65536);
}

TEST_CASE("the elements without octets of one value count together")
{
   HLAvariableArray const empties{HLAfixedRecord()};
   HLAfixedRecord both = record(empties, empties);
   CHECK(decodes(both, octets("00 00 80 00 00 00 80 00")));
   CHECK_FALSE(decodes(both, octets("00 00 80 00 00 00 80 01")));
   HLAvariableArray nested = variableArray(empties);
   CHECK(decodes(nested, octets("00 00 00 02 00 00 80 00 00 00 80 00")));
   CHECK_FALSE(decodes(nested, octets("00 00 00 02 00 00 80 01 00 00 80 00")));
   // Those of fixed arrays, too.
   HLAfixedRecord fixed = record(HLAfixedArray(HLAfixedRecord(), 65536), empties);
   CHECK(decodes(fixed, octets("00 00 00 00")));
   CHECK_FALSE(decodes(fixed, octets("00 00 00 01")));
}

TEST_CASE("an element of the federate that misbehaves is refused")
{
   HLAfixedArray before(Triplet(0, Triplet::ENDS_BEFORE), 2);
   CHECK_THROWS_AS(before.decode(data("01 02 03 00 04 05 06")), EncoderException);
   HLAfixedRecord inside = record(int32(0), Triplet(0, Triplet::ENDS_BEFORE));
   CHECK_THROWS_AS(inside.decode(data("00 00 00 01 01 02 03")), EncoderException);
   HLAfixedArray after(Triplet(0, Triplet::ENDS_AFTER), 1);
   CHECK_THROWS_AS(after.decode(data("01 02 03")), EncoderException);
   HLAfixedArray const removes(Triplet(0, Triplet::REMOVES_OCTETS), 2);
   HLAfixedRecord const outer = record(int32(1), removes);
   CHECK_THROWS_AS(outer.encode(), EncoderException);
   CHECK_THROWS_AS(HLAvariableArray(Triplet(0, Triplet::NULL_CLONE)), EncoderException);
}
