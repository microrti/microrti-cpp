// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// HLAvariantRecord and HLAextendableVariantRecord (IEEE 1516.2-2025, 4.14.10.2 and 4.14.10.3). What the two
// classes share is tested on both.

#include <memory>

#include <RTI/encoding/HLAextendableVariantRecord.h>
#include <RTI/encoding/HLAvariantRecord.h>

#include "checks.h"

using namespace encoding_tests;

namespace
{
   // The alternatives of the example of 4.14.10.2.
   HLAvariantRecord example(int discriminant)
   {
      HLAvariantRecord made{octet(0)};
      made.addVariant(octet(1), int32(0x01020304));
      made.addVariant(octet(2), record(octet(0xAA), octet(0xBB)));
      made.setDiscriminant(octet(discriminant));
      return made;
   }

   // Those of the example of 4.14.10.3.
   HLAextendableVariantRecord extendable(int discriminant)
   {
      HLAextendableVariantRecord made{octet(0)};
      made.addVariant(octet(1), HLAfloat32LE(1.0f));
      made.addVariant(octet(2), record(octet(0xAA), octet(0xBB)));
      made.setDiscriminant(octet(discriminant));
      return made;
   }

   int selected(DataElement const& discriminant)
   {
      return as<HLAoctet>(discriminant).get();
   }
}

TEST_CASE("the example of 4.14.10.2")
{
   HLAvariantRecord blank = example(2);
   checkEncoding(example(1), blank, 4, "01 00 00 00 01 02 03 04");
   blank.setDiscriminant(octet(1));
   checkEncoding(example(2), blank, 4, "02 00 00 00 aa bb");
   CHECK(selected(blank.getDiscriminant()) == 2);
   CHECK(hex(blank.getVariant().encode()) == "aa bb");
}

TEST_CASE("a variant record pads to the largest boundary of all the alternatives")
{
   HLAvariantRecord element{octet(0)};
   element.addVariant(octet(2), float64(1));
   element.addVariant(octet(1), int16(0x0102));
   HLAvariantRecord blank(element);
   blank.setDiscriminant(octet(2));
   checkEncoding(element, blank, 8, "01 00 00 00 00 00 00 00 01 02");
   HLAfixedRecord around = record(blank, octet(0));
   checkEncoding(record(element, octet(9)), around, 8, "01 00 00 00 00 00 00 00 01 02 09");
   // The discriminant may have the largest one.
   HLAvariantRecord wide{int64(0)};
   wide.addVariant(int64(0), octet(5));
   HLAvariantRecord wideBlank(wide);
   checkEncoding(wide, wideBlank, 8, "00 00 00 00 00 00 00 00 05");
}

TEST_CASE("a variant record that was encoded is placed by what it was given since")
{
   HLAvariantRecord element{octet(0)};
   element.addVariant(octet(1), octet(9));
   CHECK(hex(element.encode()) == "01 09");
   element.addVariant(octet(2), int32(7));
   element.setDiscriminant(octet(1));
   CHECK(hex(element.encode()) == "01 00 00 00 09");
   element.addVariant(octet(3), HLAvariantRecord(example(1)));
   CHECK(hex(element.encode()) == "03 00 00 00 01 00 00 00 01 02 03 04");

   // In the place of a copy, an element of the caller, which may be given variants at any time.
   HLAvariantRecord inner = example(1);
   element.setVariantPointer(octet(3), &inner);
   HLAvariantRecord const before(element);
   CHECK(hex(element.encode()) == "03 00 00 00 01 00 00 00 01 02 03 04");
   inner.addVariant(octet(4), int64(5));
   inner.setDiscriminant(octet(1));
   CHECK(hex(element.encode()) == "03 00 00 00 00 00 00 00 01 00 00 00 00 00 00 00 01 02 03 04");
   HLAvariantRecord const after(element);
   element.setDiscriminant(octet(1));
   CHECK(hex(element.encode()) == "01 00 00 00 00 00 00 00 09");
   CHECK(element.getOctetBoundary() == 8);
   // A copy has a copy of it, as it was.
   CHECK(hex(before.encode()) == "03 00 00 00 01 00 00 00 01 02 03 04");
   CHECK(hex(after.encode()) == "03 00 00 00 00 00 00 00 01 00 00 00 00 00 00 00 01 02 03 04");
}

TEST_CASE("a discriminant declared without alternative is the variant record")
{
   HLAvariantRecord blank = example(3);
   blank.setDiscriminant(octet(1));
   checkEncoding(example(3), blank, 4, "03");
   CHECK(selected(blank.getDiscriminant()) == 3);
   CHECK_THROWS_AS(blank.getVariant(), EncoderException);
   HLAfixedRecord around = record(blank, octet(0));
   checkEncoding(record(example(3), octet(9)), around, 4, "03 09");
   // The alternatives are still there.
   blank.decode(data("01 00 00 00 00 00 00 07"));
   CHECK(as<HLAinteger32BE>(blank.getVariant()).get() == 7);
}

TEST_CASE("a variant record refuses a discriminant it does not know, and the fields after it are not misread")
{
   // The sender has an alternative for 4 that the receiver has not.
   HLAvariantRecord sender = example(1);
   sender.addVariant(octet(4), record(octet(0x11), octet(0x22)));
   sender.setDiscriminant(octet(4));
   std::string const sent = hex(record(sender, octet(9)).encode());

   HLAfixedRecord receiver = record(example(1), octet(5));
   std::string const before = hex(receiver.encode());
   CHECK_THROWS_AS(receiver.decode(data(sent)), EncoderException);
   // The variant record is as it was, and the field after it was not read from the octets of the alternative.
   CHECK(hex(receiver.encode()) == before);
   CHECK(as<HLAoctet>(receiver.get(1)).get() == 5);

   HLAvariantRecord informed = example(1);
   informed.addVariant(octet(4), record(octet(0), octet(0)));
   HLAfixedRecord good = record(informed, octet(5));
   good.decode(data(sent));
   CHECK(hex(good.encode()) == sent);
   CHECK(as<HLAoctet>(good.get(1)).get() == 9);

   // Refusing it twice does not declare it.
   HLAvariantRecord alone = example(1);
   std::string const kept = hex(alone.encode());
   CHECK_THROWS_AS(alone.decode(data("03")), EncoderException);
   CHECK_THROWS_AS(alone.decode(data("03")), EncoderException);
   CHECK(hex(alone.encode()) == kept);
   HLAvariantRecord fresh{octet(1)};
   CHECK_THROWS_AS(fresh.decode(data("01")), EncoderException);
   CHECK_THROWS_AS(fresh.encode(), EncoderException);
}

TEST_CASE("a declaration goes with the copies of a variant record")
{
   HLAvariantRecord declared = example(3);
   declared.setDiscriminant(octet(1));
   HLAvariantRecord copy(declared);
   copy.decode(data("03"));
   CHECK(selected(copy.getDiscriminant()) == 3);
   Element const clone = declared.clone();
   clone->decode(data("03"));
   CHECK(hex(clone->encode()) == "03");
   // The elements an array makes are copies of its prototype.
   HLAvariableArray array(declared);
   array.decode(data("00 00 00 02 03 00 00 00 03"));
   CHECK(array.size() == 2);
   HLAvariableArray without(example(1));
   CHECK_THROWS_AS(without.decode(data("00 00 00 02 03 00 00 00 03")), EncoderException);
   // What a copy declares is its own.
   copy.setDiscriminant(octet(6));
   CHECK_THROWS_AS(declared.decode(data("06")), EncoderException);
}

TEST_CASE("a declared discriminant can be given a variant later")
{
   HLAvariantRecord element = example(3);
   HLAinteger32BE lent(5);
   CHECK_THROWS_AS(element.setVariant(octet(3), int32(5)), EncoderException);
   CHECK_THROWS_AS(element.setVariantPointer(octet(3), &lent), EncoderException);
   element.addVariant(octet(3), int32(5));
   element.setDiscriminant(octet(3));
   CHECK(hex(element.encode()) == "03 00 00 00 00 00 00 05");
   element.decode(data("03 00 00 00 00 00 00 06"));
   CHECK(as<HLAinteger32BE>(element.getVariant()).get() == 6);
   // It is no longer an enumerator without alternative.
   CHECK_THROWS_AS(element.decode(data("03")), EncoderException);
   CHECK_THROWS_AS(element.addVariant(octet(3), int32(5)), EncoderException);
   element.setDiscriminant(octet(4)).addVariantPointer(octet(4), &lent);
   element.setDiscriminant(octet(4));
   CHECK(&element.getVariant() == &lent);
}

TEST_CASE("a declaration does not make another datatype")
{
   // It changes no layout, and setDiscriminant, which declares, also selects.
   CHECK(example(1).isSameTypeAs(example(3)));
   CHECK(example(3).isSameTypeAs(example(1)));
   HLAvariableArray array(example(1));
   array.addElement(example(3));
   CHECK(hex(array.encode()) == "00 00 00 01 03");
   // An element of the caller is written by decoding: it must know the discriminant.
   HLAvariantRecord lent = example(1);
   array.setElementPointer(0, &lent);
   CHECK_THROWS_AS(array.set(0, example(3)), EncoderException);
   CHECK(selected(lent.getDiscriminant()) == 1);
}

TEST_CASE("a refused alternative leaves the record its discriminant")
{
   HLAvariantRecord plain = example(2);
   CHECK_THROWS_AS(plain.decode(data("01 00 00 00 01 02")), EncoderException);
   CHECK(selected(plain.getDiscriminant()) == 2);
   HLAextendableVariantRecord element = extendable(2);
   CHECK_THROWS_AS(element.decode(data("01 00 00 00 00 00 00 05 00 00 80 3f 00")), EncoderException);
   CHECK(selected(element.getDiscriminant()) == 2);
   // The octets it passes on, too.
   element.decode(data("07 00 00 00 00 00 00 01 05"));
   CHECK_THROWS_AS(element.decode(data("08 00 00 00 00 00 00 02 01")), EncoderException);
   CHECK(hex(element.encode()) == "07 00 00 00 00 00 00 01 05");
}

TEST_CASE("the example of 4.14.10.3")
{
   HLAextendableVariantRecord blank = extendable(2);
   checkEncoding(extendable(1), blank, 8, "01 00 00 00 00 00 00 04 00 00 80 3f");
   blank.setDiscriminant(octet(1));
   checkEncoding(extendable(2), blank, 8, "02 00 00 00 00 00 00 02 aa bb");
   CHECK(selected(blank.getDiscriminant()) == 2);
   CHECK(hex(blank.getVariant().encode()) == "aa bb");
}

TEST_CASE("an extendable record pads after its length, whatever the length is")
{
   HLAextendableVariantRecord element{int64(0)};
   element.addVariant(int64(1), int16(7));
   HLAextendableVariantRecord blank(element);
   blank.setDiscriminant(int64(9));
   checkEncoding(element, blank, 8, "00 00 00 00 00 00 00 01 00 00 00 02 00 00 00 00 00 07");
   element.setDiscriminant(int64(2));
   // Without the padding, at the end of the octets, it is taken too: 12, 13, 14 and 15 octets.
   checkEncoding(element, blank, 8, "00 00 00 00 00 00 00 02 00 00 00 00 00 00 00 00", {12, 13, 14, 15});
   CHECK(blank.decodeFrom(octets("00 00 00 00 00 00 00 02 00 00 00 00 09"), 0) == 12);
   CHECK(blank.decodeFrom(octets("00 00 00 00 00 00 00 02 00 00 00 00 09 09 09 09"), 0) == 16);
}

TEST_CASE("the octets of an alternative that is not known are skipped, kept and passed on")
{
   std::string const received = "07 00 00 00 00 00 00 03 01 02 03";
   HLAfixedRecord around = record(extendable(1), octet(0));
   around.decode(data(received + " 09"));
   CHECK(as<HLAoctet>(around.get(1)).get() == 9);
   HLAextendableVariantRecord element = extendable(1);
   element.decode(data(received));
   CHECK(selected(element.getDiscriminant()) == 7);
   CHECK_THROWS_AS(element.getVariant(), EncoderException);
   HLAextendableVariantRecord blank = extendable(1);
   checkEncoding(element, blank, 8, received);
}

TEST_CASE("nothing is passed on once the record is given something else")
{
   std::string const received = "07 00 00 00 00 00 00 03 01 02 03";
   std::string const empty = "07 00 00 00 00 00 00 00";
   HLAoctet lent;
   HLAfloat32LE number;
   for (int change = 0; change < 6; ++change) {
      CAPTURE(change);
      HLAextendableVariantRecord element = extendable(1);
      element.decode(data(received));
      switch (change) {
      case 0: element.setDiscriminant(octet(1)); break;
      case 1: element.addVariant(octet(4), octet(1)); break;
      case 2: element.addVariantPointer(octet(4), &lent); break;
      case 3: element.setVariant(octet(1), HLAfloat32LE(2.0f)); break;
      case 4: element.setVariantPointer(octet(1), &number); break;
      default: element.decode(data("06 00 00 00 00 00 00 00")); break;
      }
      element.setDiscriminant(octet(7));
      CHECK(hex(element.encode()) == empty);
   }
}

TEST_CASE("an extendable record that is malformed is refused")
{
   HLAextendableVariantRecord element = extendable(1);
   for (char const* wrong : {
           "01 00 00 00 ff ff ff ff 00 00 80 3f",     // a negative length
           "01 00 00 00 7f ff ff ff 00 00 80 3f",     // longer than the octets
           "01 00 00 00 00 00 00 05 00 00 80 3f 00",  // longer than the alternative
           "01 00 00 00 00 00 00 03 00 00 80 3f",     // shorter, with octets of something else after it
           "01 00 00 00 00 00 00 00",                 // no alternative where there is one
           "07 00 00 00 00 00 00 04 00 00 80",        // cut in an alternative that is not known
           "07 00 00 00 00 00 00",
           "07"}) {
      CAPTURE(wrong);
      CHECK_THROWS_AS(element.decode(data(wrong)), EncoderException);
   }
}

TEST_CASE("an alternative with a boundary above 8 cannot be extendable")
{
   HLAextendableVariantRecord element{octet(0)};
   element.addVariant(octet(1), Triplet(1, Triplet::NONE, 16));
   Octets buffer = octets("09");
   CHECK_THROWS_AS(element.encodeInto(buffer), EncoderException);
   CHECK(hex(buffer) == "09");
   CHECK_THROWS_AS(element.getEncodedLength(), EncoderException);
   CHECK_THROWS_AS(element.decode(data("01 00 00 00 00 00 00 03 00 00 01")), EncoderException);
   HLAextendableVariantRecord good{octet(0)};
   good.addVariant(octet(1), Triplet(1, Triplet::NONE, 8));
   HLAextendableVariantRecord blank(good);
   checkEncoding(good, blank, 8, "01 00 00 00 00 00 00 03 00 00 01");
}

TEST_CASE("an element of the federate that misbehaves in an extendable record is refused")
{
   HLAextendableVariantRecord element{octet(0)};
   element.addVariant(octet(1), Triplet(1, Triplet::ENDS_AFTER));
   CHECK_THROWS_AS(element.decode(data("01 00 00 00 00 00 00 03 00 00 01")), EncoderException);
   HLAvariantRecord plain{octet(0)};
   plain.addVariant(octet(1), Triplet(1, Triplet::ENDS_AFTER));
   CHECK_THROWS_AS(plain.decode(data("01 00 00 00 00 00 01")), EncoderException);
}

TEST_CASE("variant records inside variant records")
{
   HLAextendableVariantRecord outer{octet(9)};
   outer.addVariant(octet(9), example(1));
   HLAextendableVariantRecord blank(outer);
   blank.setVariant(octet(9), example(3));
   checkEncoding(outer, blank, 8, "09 00 00 00 00 00 00 08 01 00 00 00 01 02 03 04");
   HLAvariantRecord plain{int16(7)};
   plain.addVariant(int16(7), extendable(2));
   HLAvariantRecord plainBlank(plain);
   plainBlank.setVariant(int16(7), extendable(1));
   checkEncoding(plain, plainBlank, 8, "00 07 00 00 00 00 00 00 02 00 00 00 00 00 00 02 aa bb");
}

TEST_CASE_TEMPLATE("a record without a discriminant cannot be encoded", Record, HLAvariantRecord,
                   HLAextendableVariantRecord)
{
   Record element{octet(5)};
   CHECK(selected(element.getDiscriminant()) == 5);
   Octets buffer = octets("01");
   CHECK_THROWS_AS(element.encodeInto(buffer), EncoderException);
   CHECK(hex(buffer) == "01");
   CHECK_THROWS_AS(element.getEncodedLength(), EncoderException);
   CHECK_THROWS_AS(element.getVariant(), EncoderException);
   CHECK_THROWS_AS(Record(element).encode(), EncoderException);
   element.setDiscriminant(octet(5));
   CHECK(element.getEncodedLength() == element.encode().size());

   // Decoding gives one.
   Record received{octet(0)};
   received.addVariant(octet(1), octet(2));
   Record blank{octet(0)};
   blank.addVariant(octet(1), octet(0));
   blank.decode(received.encode());
   CHECK(hex(blank.encode()) == hex(received.encode()));
}

TEST_CASE_TEMPLATE("each way to name a discriminant selects it", Record, HLAvariantRecord,
                   HLAextendableVariantRecord)
{
   Record element{octet(0)};
   HLAinteger32BE first(1);
   HLAinteger32BE second(2);
   DataElement const& discriminant = element.getDiscriminant();
   CHECK(&element.addVariant(octet(1), octet(9)) == &element);
   CHECK(selected(discriminant) == 1);
   CHECK(&element.addVariantPointer(octet(2), &first) == &element);
   CHECK(selected(discriminant) == 2);
   CHECK(&element.getVariant() == &first);
   CHECK(&element.setVariant(octet(1), octet(8)) == &element);
   CHECK(selected(discriminant) == 1);
   CHECK(as<HLAoctet>(element.getVariant()).get() == 8);
   CHECK(&element.setVariantPointer(octet(2), &second) == &element);
   CHECK(selected(discriminant) == 2);
   CHECK(&element.getVariant() == &second);
   CHECK(&element.setDiscriminant(octet(1)) == &element);
   CHECK(selected(discriminant) == 1);
   // The reference is to the discriminant of the record, not to a passing one.
   CHECK(&element.getDiscriminant() == &discriminant);
}

TEST_CASE_TEMPLATE("what is given to a variant record is checked", Record, HLAvariantRecord,
                   HLAextendableVariantRecord)
{
   Record element{octet(0)};
   element.addVariant(octet(1), int32(1));
   HLAinteger32BE number(1);
   HLAinteger64BE wrong(1);
   // Another datatype of discriminant.
   CHECK_THROWS_AS(element.addVariant(int32(2), number), EncoderException);
   CHECK_THROWS_AS(element.addVariantPointer(int32(2), &number), EncoderException);
   CHECK_THROWS_AS(element.setVariant(int32(1), number), EncoderException);
   CHECK_THROWS_AS(element.setVariantPointer(int32(1), &number), EncoderException);
   CHECK_THROWS_AS(element.setDiscriminant(int32(1)), EncoderException);
   // A discriminant that is there, or is not.
   CHECK_THROWS_AS(element.addVariant(octet(1), number), EncoderException);
   CHECK_THROWS_AS(element.addVariantPointer(octet(1), &number), EncoderException);
   CHECK_THROWS_AS(element.setVariant(octet(2), number), EncoderException);
   CHECK_THROWS_AS(element.setVariantPointer(octet(2), &number), EncoderException);
   // Another datatype of value, or none.
   CHECK_THROWS_AS(element.setVariant(octet(1), wrong), EncoderException);
   CHECK_THROWS_AS(element.setVariantPointer(octet(1), &wrong), EncoderException);
   CHECK_THROWS_AS(element.addVariantPointer(octet(2), nullptr), EncoderException);
   CHECK_THROWS_AS(element.setVariantPointer(octet(1), nullptr), EncoderException);
   CHECK(selected(element.getDiscriminant()) == 1);
   CHECK(hex(element.getVariant().encode()) == "00 00 00 01");
   element.setDiscriminant(octet(2));
   CHECK_THROWS_AS(element.getVariant(), EncoderException);
}

TEST_CASE_TEMPLATE("a variant of the caller is read and written, and not deleted", Record, HLAvariantRecord,
                   HLAextendableVariantRecord)
{
   std::unique_ptr<HLAinteger32BE> lent(new HLAinteger32BE(1));
   std::string encoding;
   {
      Record element{octet(0)};
      element.addVariantPointer(octet(1), lent.get());
      lent->set(2);
      CHECK(hex(element.getVariant().encode()) == "00 00 00 02");
      encoding = hex(element.encode());
      element.setVariant(octet(1), int32(3));
      CHECK(lent->get() == 3);
      // Qualified: the C++ library has a std::data for a string that is not const.
      element.decode(encoding_tests::data(encoding));
      CHECK(lent->get() == 2);

      Record const copy(element);
      Element const clone = element.clone();
      lent->set(9);
      CHECK(hex(copy.encode()) == encoding);
      CHECK(hex(clone->encode()) == encoding);

      HLAinteger32BE other(5);
      element.setVariantPointer(octet(1), &other);
      element.setVariant(octet(1), int32(6));
      CHECK(other.get() == 6);
   }
   CHECK(lent->get() == 9);
}

TEST_CASE_TEMPLATE("what is given to a variant record is copied", Record, HLAvariantRecord,
                   HLAextendableVariantRecord)
{
   HLAoctet discriminant(Octet(1));
   HLAinteger32BE value(1);
   Record element{discriminant};
   element.addVariant(discriminant, value);
   discriminant.set(2);
   value.set(2);
   CHECK(selected(element.getDiscriminant()) == 1);
   CHECK(as<HLAinteger32BE>(element.getVariant()).get() == 1);
   // The same discriminant element serves for the next variant.
   element.addVariant(discriminant, octet(7));
   element.setDiscriminant(octet(1));
   CHECK(as<HLAinteger32BE>(element.getVariant()).get() == 1);
   // Given what the record holds itself.
   element.setVariant(element.getDiscriminant(), element.getVariant());
   CHECK(as<HLAinteger32BE>(element.getVariant()).get() == 1);
}

TEST_CASE_TEMPLATE("the types of variant records", Record, HLAvariantRecord, HLAextendableVariantRecord)
{
   Record element{octet(0)};
   element.addVariant(octet(1), int32(1));
   element.addVariant(octet(2), int16(1));
   Record same{octet(9)};
   same.addVariant(octet(2), int16(5));
   CHECK_FALSE(element.isSameTypeAs(same));
   same.addVariant(octet(1), int32(5));
   CHECK(element.isSameTypeAs(same));
   Record otherValue{octet(0)};
   otherValue.addVariant(octet(1), int32(1));
   otherValue.addVariant(octet(2), octet(1));
   CHECK_FALSE(element.isSameTypeAs(otherValue));
   Record otherDiscriminants{octet(0)};
   otherDiscriminants.addVariant(octet(1), int32(1));
   otherDiscriminants.addVariant(octet(3), int16(1));
   CHECK_FALSE(element.isSameTypeAs(otherDiscriminants));
   CHECK_FALSE(Record{octet(0)}.isSameTypeAs(Record{int32(0)}));
   CHECK_FALSE(element.isSameTypeAs(octet(1)));

   CHECK(element.isSameTypeAs(octet(1), int32(7)));
   CHECK_FALSE(element.isSameTypeAs(octet(1), int16(7)));
   CHECK_FALSE(element.isSameTypeAs(octet(3), int32(7)));
   CHECK_FALSE(element.isSameTypeAs(int32(1), int32(7)));
   CHECK(element.hasMatchingDiscriminantTypeAs(octet(9)));
   CHECK_FALSE(element.hasMatchingDiscriminantTypeAs(int32(9)));
}

TEST_CASE("the two variant records are different types")
{
   CHECK_FALSE(HLAvariantRecord{octet(0)}.isSameTypeAs(HLAextendableVariantRecord{octet(0)}));
   CHECK_FALSE(HLAextendableVariantRecord{octet(0)}.isSameTypeAs(HLAvariantRecord{octet(0)}));
}

TEST_CASE("the templates of the variant records")
{
   HLAvariantRecordT<HLAoctet> plain;
   HLAinteger32BE lent(5);
   plain.addVariant(octet(1), int16(1)).addVariantPointer(octet(2), &lent);
   CHECK(plain.getDiscriminant().get() == 2);
   CHECK(plain.setDiscriminant(octet(1)).getDiscriminant().get() == 1);
   plain.setVariant(octet(2), int32(6));
   CHECK(lent.get() == 6);
   HLAinteger32BE other(7);
   plain.setVariantPointer(octet(2), &other);
   CHECK(plain.isSameTypeAs(octet(2), int32(0)));
   HLAvariantRecordT<HLAoctet> plainBlank(plain);
   plainBlank.setDiscriminant(octet(1));
   checkEncoding(plain, plainBlank, 4, "02 00 00 00 00 00 00 07");
   CHECK(plainBlank.getDiscriminant().get() == 2);

   HLAextendableVariantRecordT<HLAboolean> extendable;
   extendable.addVariant(HLAboolean(true), int16(1)).addVariantPointer(HLAboolean(false), &lent);
   extendable.setVariant(HLAboolean(true), int16(2));
   HLAextendableVariantRecordT<HLAboolean> extendableBlank(extendable);
   extendableBlank.setDiscriminant(HLAboolean(false));
   checkEncoding(extendable, extendableBlank, 8, "00 00 00 01 00 00 00 02 00 02");
   CHECK(extendableBlank.getDiscriminant().get());
   // A discriminant that has no such value.
   CHECK_THROWS_AS(extendable.decode(data("00 00 00 02 00 00 00 00")), EncoderException);
   CHECK_THROWS_AS(extendable.setVariantPointer(HLAboolean(true), nullptr), EncoderException);
}

TEST_CASE("the elements without octets of an extendable alternative count with the others")
{
   HLAvariableArray const empties{HLAfixedRecord()};
   HLAextendableVariantRecord element{octet(1)};
   element.addVariant(octet(1), empties);
   HLAfixedRecord both = record(element, empties);
   std::string const half = "01 00 00 00 00 00 00 04 00 00 80 00";
   CHECK(decodes(both, octets(half + " 00 00 80 00")));
   CHECK_FALSE(decodes(both, octets(half + " 00 00 80 01")));
}
