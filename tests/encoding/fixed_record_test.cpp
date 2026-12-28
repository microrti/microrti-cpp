// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// HLAfixedRecord (IEEE 1516.2-2025, 4.14.10.1).

#include <memory>

#include "checks.h"

using namespace encoding_tests;

TEST_CASE("the example of 4.14.10.1, in both orders")
{
   HLAfixedRecord blank = record(octet(1), HLAboolean(false), float64(2));
   checkEncoding(record(octet(0xAA), HLAboolean(true), float64(1)), blank, 8,
                 "aa 00 00 00 00 00 00 01 3f f0 00 00 00 00 00 00");
   HLAfixedRecord reversed = record(float64(2), HLAboolean(false), octet(1));
   checkEncoding(record(float64(1), HLAboolean(true), octet(0xAA)), reversed, 8,
                 "3f f0 00 00 00 00 00 00 00 00 00 01 aa");
}

TEST_CASE("a record pads to the boundary of the next field and not after the last")
{
   HLAfixedRecord blank = record(octet(0), int16(0), octet(0), int64(0));
   checkEncoding(record(octet(1), int16(0x0203), octet(4), int64(5)), blank, 8,
                 "01 00 02 03 04 00 00 00 00 00 00 00 00 00 00 05");
   HLAfixedRecord short_ = record(int32(0), octet(0));
   checkEncoding(record(int32(5), octet(0xAA)), short_, 4, "00 00 00 05 aa");
}

TEST_CASE("a record without fields has no octets")
{
   HLAfixedRecord blank;
   checkEncoding(HLAfixedRecord(), blank, 1, "");
   CHECK(blank.size() == 0);
   HLAfixedRecord around = record(octet(0), HLAfixedRecord(), octet(0));
   checkEncoding(record(octet(1), HLAfixedRecord(), octet(2)), around, 1, "01 02");
}

TEST_CASE("records and arrays inside a record")
{
   HLAfixedRecord blank =
      record(octet(0), record(int16(0), float64(0)), variableArray(int16(0), int16(9), int16(9), int16(9)));
   checkEncoding(record(octet(1), record(int16(0x0203), float64(1)), variableArray(int16(0), int16(1), int16(2))),
                 blank, 8,
                 "01 00 00 00 00 00 00 00 02 03 00 00 00 00 00 00 3f f0 00 00 00 00 00 00 "
                 "00 00 00 02 00 01 00 02");
   // A part without octets pads to its boundary all the same.
   HLAfixedRecord empties = record(octet(0), HLAfixedArray(float64(0), 0), octet(0));
   checkEncoding(record(octet(7), HLAfixedArray(float64(0), 0), octet(8)), empties, 8,
                 "07 00 00 00 00 00 00 00 08");
   HLAfixedRecord counts = record(octet(0), HLAvariableArray(float64(0)));
   checkEncoding(record(octet(7), HLAvariableArray(float64(0))), counts, 8,
                 "07 00 00 00 00 00 00 00 00 00 00 00");
}

TEST_CASE("the padding received is ignored, and zeros are sent")
{
   HLAfixedRecord element = record(octet(0), int32(0));
   element.decode(data("01 ff ee dd 00 00 00 05"));
   CHECK(hex(element.encode()) == "01 00 00 00 00 00 00 05");
}

TEST_CASE("the fields of a record")
{
   HLAfixedRecord element;
   HLAinteger32BE value(5);
   CHECK(&element.appendElement(octet(1)) == &element);
   element.appendElement(value);
   value.set(6);
   CHECK(element.size() == 2);
   CHECK(as<HLAinteger32BE>(element.get(1)).get() == 5);
   CHECK(as<HLAoctet>(element[0]).get() == 1);
   CHECK(&element.set(1, value) == &element);
   CHECK(as<HLAinteger32BE>(element[1]).get() == 6);
   CHECK_THROWS_AS(element.get(2), EncoderException);
   CHECK_THROWS_AS(element[2], EncoderException);
   CHECK_THROWS_AS(element.set(2, value), EncoderException);
   CHECK_THROWS_AS(element.set(0, value), EncoderException);
   CHECK(hex(element.encode()) == "01 00 00 00 00 00 00 06");
}

TEST_CASE("a field of the caller is read and written, and not deleted")
{
   std::unique_ptr<HLAinteger32BE> lent(new HLAinteger32BE(1));
   {
      HLAfixedRecord element = record(octet(1));
      CHECK(&element.appendElementPointer(lent.get()) == &element);
      CHECK(&element.get(1) == lent.get());
      lent->set(2);
      CHECK(hex(element.encode()) == "01 00 00 00 00 00 00 02");
      element.set(1, int32(3));
      CHECK(lent->get() == 3);
      element.decode(data("05 00 00 00 00 00 00 04"));
      CHECK(lent->get() == 4);

      HLAfixedRecord const copy(element);
      Element const clone = element.clone();
      lent->set(9);
      CHECK(hex(copy.encode()) == "05 00 00 00 00 00 00 04");
      CHECK(hex(clone->encode()) == "05 00 00 00 00 00 00 04");

      HLAoctet letter(Octet(7));
      CHECK(&element.setElementPointer(0, &letter) == &element);
      element.set(0, octet(8));
      CHECK(letter.get() == 8);
      CHECK_THROWS_AS(element.setElementPointer(0, lent.get()), EncoderException);
      CHECK_THROWS_AS(element.setElementPointer(2, lent.get()), EncoderException);
      CHECK_THROWS_AS(element.setElementPointer(1, nullptr), EncoderException);
      CHECK_THROWS_AS(element.appendElementPointer(nullptr), EncoderException);
      CHECK(element.size() == 2);
      CHECK(&element.get(1) == lent.get());
   }
   CHECK(lent->get() == 9);
}

TEST_CASE("the type of a record is that of its fields")
{
   HLAfixedRecord const element = record(octet(1), int32(2));
   CHECK(element.isSameTypeAs(record(octet(3), int32(4))));
   CHECK_FALSE(element.isSameTypeAs(record(octet(3))));
   CHECK_FALSE(element.isSameTypeAs(record(octet(3), int32(4), octet(5))));
   CHECK_FALSE(element.isSameTypeAs(record(int32(4), octet(3))));
   CHECK_FALSE(element.isSameTypeAs(record(int32(4), int32(4))));
   CHECK_FALSE(element.isSameTypeAs(record(octet(3), octet(4))));
   CHECK_FALSE(element.isSameTypeAs(octet(1)));
   CHECK(element.hasElementSameTypeAs(1, int32(9)));
   CHECK_FALSE(element.hasElementSameTypeAs(0, int32(9)));
   CHECK_FALSE(element.hasElementSameTypeAs(2, int32(9)));
}

TEST_CASE("a record that cannot be encoded leaves the buffer as it was")
{
   HLAfixedRecord const element = record(octet(1), int32(2), HLAASCIIstring(std::string("\x80")));
   Octets buffer = octets("09");
   CHECK_THROWS_AS(element.encodeInto(buffer), EncoderException);
   CHECK(hex(buffer) == "09");
   VariableLengthData kept = data("09");
   CHECK_THROWS_AS(element.encode(kept), EncoderException);
   CHECK(hex(kept) == "09");
}

TEST_CASE("an element of the federate in a record")
{
   HLAfixedRecord blank = record(octet(0), Triplet(0), Triplet(0));
   checkEncoding(record(octet(1), Triplet(0x020304), Triplet(5)), blank, 4, "01 00 00 00 02 03 04 00 00 00 05");
   // One that says it needs no alignment gets none.
   HLAfixedRecord loose = record(octet(0), Triplet(0, Triplet::NONE, 0));
   checkEncoding(record(octet(1), Triplet(0x020304, Triplet::NONE, 0)), loose, 1, "01 02 03 04");
}

TEST_CASE("a record appended to itself is copied first")
{
   HLAfixedRecord element = record(octet(1));
   element.appendElement(element);
   CHECK(hex(element.encode()) == "01 01");
}

TEST_CASE("a record of the caller is placed by the fields it was given since")
{
   HLAfixedRecord inner = record(octet(1));
   HLAfixedRecord around = record(octet(0));
   around.appendElementPointer(&inner);
   CHECK(hex(around.encode()) == "00 01");
   inner.appendElement(int32(2));
   inner.appendElement(octet(3));
   CHECK(hex(around.encode()) == "00 00 00 00 01 00 00 00 00 00 00 02 03");
   CHECK(around.getOctetBoundary() == 4);
   CHECK(around.getEncodedLength() == 13);
}
