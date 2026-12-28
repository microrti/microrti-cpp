// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// Arrays whose prototype does not describe the datatype of the elements. The templates of the headers make their
// prototype with T(), which for a variant record has no variants, and accept every element of the class T. Elements
// that leave some variants out are the subject of described_elements_test.cpp.

#include <initializer_list>
#include <memory>
#include <string>

#include <RTI/encoding/HLAextendableVariantRecord.h>
#include <RTI/encoding/HLAvariantRecord.h>

#include "checks.h"

using namespace encoding_tests;

namespace
{
   typedef HLAvariantRecordT<HLAoctet> Variant;
   typedef HLAextendableVariantRecordT<HLAoctet> Extendable;
   typedef HLAvariableArrayT<Variant> Variants;

   // Octet boundary 8 by the first variant, which the second does not have.
   template <class Record> Record wide(int discriminant, double number = 1.0)
   {
      Record made;
      made.addVariant(octet(1), float64(number)).addVariant(octet(2), octet(0xAA));
      made.setDiscriminant(octet(discriminant));
      return made;
   }

   // The same class, with the octet boundary 4.
   Variant narrow()
   {
      Variant made;
      made.addVariant(octet(1), int32(5));
      return made;
   }

   // The class, with a discriminant declared without variant and nothing said of the others.
   Variant declaredOnly()
   {
      Variant made;
      made.setDiscriminant(octet(3));
      return made;
   }

   std::string const ONE = "01 00 00 00 00 00 00 00 3f f0 00 00 00 00 00 00";
   std::string const TWO = "02 00 00 00 00 00 00 00 aa";
   std::string const COUNT_2 = "00 00 00 02 00 00 00 00 ";
   std::string const PADDING_7 = " 00 00 00 00 00 00 00 ";

   template <class Action> std::wstring refusal(Action action)
   {
      try {
         action();
      } catch (EncoderException const& e) {
         return e.what();
      }
      return L"";
   }

   // The refusal tells the way out.
   template <class Action> bool refusedForItsPrototype(Action action)
   {
      return refusal(action).find(L"HLAvariableArray(prototype)") != std::wstring::npos;
   }

   // Refused wherever its octet boundary counts: `element` has an encoding, and nothing tells its octet boundary.
   void checkNotPlaced(DataElement const& element)
   {
      HLAfixedRecord around = record(octet(7), element);
      Octets buffer = octets("01");
      CHECK(refusedForItsPrototype([&] { around.encodeInto(buffer); }));
      CHECK(hex(buffer) == "01");
      CHECK(refusedForItsPrototype([&] { around.getEncodedLength(); }));
      CHECK(refusedForItsPrototype([&] { around.decode(data("07 00 00 00 00 00 00 00 00 00 00 00")); }));
      CHECK(refusedForItsPrototype([&] { fixedArray(element, element, element).encode(); }));
      // The only element of a fixed array begins where the array does, as the first field of a record.
      CHECK(hex(fixedArray(element, element).encode()) == hex(element.encode()));
      CHECK(hex(record(element, octet(7)).encode())
            == hex(element.encode()) + (element.getEncodedLength() == 0 ? "07" : " 07"));
      CHECK(refusedForItsPrototype([&] { variableArray(element, element).getEncodedLength(); }));

      // The padding of a variant record is that of all its variants, also of one that is not selected.
      HLAvariantRecord choice{octet(0)};
      choice.addVariant(octet(1), element).addVariant(octet(2), octet(5));
      CHECK(refusedForItsPrototype([&] { choice.encode(); }));
      CHECK(refusedForItsPrototype([&] { choice.getEncodedLength(); }));
      CHECK(refusedForItsPrototype([&] { choice.decode(data("02 05")); }));
      // Without a variant there is no padding, but the place of the record is not known either.
      choice.setDiscriminant(octet(3));
      CHECK(hex(choice.encode()) == "03");
      CHECK(refusedForItsPrototype([&] { record(octet(7), choice).encode(); }));
   }
}

TEST_CASE("the array of a template places variant records as 4.14.10 has it")
{
   Variants array;
   array.addElement(wide<Variant>(1)).addElement(wide<Variant>(2));
   Variants other;
   other.addElement(wide<Variant>(2));
   checkEncoding(array, other, 8, COUNT_2 + ONE + " " + TWO);

   Variants another;
   another.addElement(wide<Variant>(2));
   HLAfixedRecord around = record(octet(0), another);
   checkEncoding(record(octet(7), array), around, 8, "07" + PADDING_7 + COUNT_2 + ONE + " " + TWO);

   // As the array that was made from an element with its variants.
   HLAvariableArray const plain = variableArray(wide<Variant>(1), wide<Variant>(1), wide<Variant>(2));
   CHECK(hex(record(octet(7), plain).encode()) == hex(record(octet(7), array).encode()));
}

TEST_CASE_TEMPLATE("an array takes the variants of its first element", Record, Variant, Extendable)
{
   Record first = wide<Record>(2);
   HLAvariableArrayT<Record> added;
   added.addElement(first);
   HLAvariableArrayT<Record> pointed;
   pointed.addElementPointer(&first);
   HLAfixedArrayT<Record> set(1);
   set.set(0, first);
   HLAfixedArrayT<Record> referred(1);
   referred.setElementPointer(0, &first);
   HLAvariableArray const sent = variableArray(wide<Record>(1), wide<Record>(2), wide<Record>(1, 2.5));

   for (HLAvariableArray* array : std::initializer_list<HLAvariableArray*>{&added, &pointed}) {
      CHECK(array->getOctetBoundary() == 8);
      // The prototype stays when the element goes, and goes with the copies.
      array->decode(data("00 00 00 00"));
      CHECK(array->size() == 0);
      HLAvariableArray copy(*array);
      Element const clone = array->clone();
      for (DataElement* receiver : std::initializer_list<DataElement*>{array, &copy, clone.get()}) {
         CHECK(receiver->getOctetBoundary() == 8);
         receiver->decode(sent.encode());
         CHECK(hex(receiver->encode()) == hex(sent.encode()));
         Record const& second = as<Record>(as<HLAvariableArray>(*receiver).get(1));
         CHECK(as<HLAfloat64BE>(second.getVariant()).get() == 2.5);
      }
   }
   for (HLAfixedArray* array : std::initializer_list<HLAfixedArray*>{&set, &referred}) {
      CHECK(array->getOctetBoundary() == 8);
      array->decode(wide<Record>(1, 2.5).encode());
      CHECK(as<HLAfloat64BE>(as<Record>(array->get(0)).getVariant()).get() == 2.5);
   }
   CHECK(as<HLAfloat64BE>(first.getVariant()).get() == 2.5);
}

TEST_CASE("an element of another datatype is refused, whether the prototype has variants or took them")
{
   Variants taken;
   taken.addElement(wide<Variant>(1));
   HLAvariableArray given = variableArray(wide<Variant>(1), wide<Variant>(1));
   Variant lent = narrow();
   for (HLAvariableArray* array : std::initializer_list<HLAvariableArray*>{&taken, &given}) {
      std::string const before = hex(array->encode());
      CHECK(refusedForItsPrototype([&] { array->addElement(narrow()); }));
      CHECK(refusedForItsPrototype([&] { array->addElementPointer(&lent); }));
      CHECK(refusedForItsPrototype([&] { array->set(0, narrow()); }));
      CHECK(refusedForItsPrototype([&] { array->setElementPointer(0, &lent); }));
      CHECK(hex(array->encode()) == before);
      // Also if it is the variant alone that differs, in an element of the same octet boundary.
      Variant same = narrow();
      same.addVariant(octet(2), float64(1.0));
      CHECK(refusedForItsPrototype([&] { array->addElement(same); }));
      CHECK(hex(array->encode()) == before);
      CHECK(array->getOctetBoundary() == 8);
   }
   HLAfixedArray fixed(wide<Variant>(1), 1);
   CHECK(refusedForItsPrototype([&] { fixed.set(0, narrow()); }));
   CHECK(refusedForItsPrototype([&] { fixed.setElementPointer(0, &lent); }));

   // What the prototype says counts as what the elements say.
   HLAvariableArray small(static_cast<DataElement const&>(narrow()));
   CHECK((refusal([&] { small.addElement(wide<Variant>(1)); }).find(
             L"the element at index 0 of an array is of another datatype than the prototype") == 0));
   small.addElement(narrow());
   CHECK(hex(small.encode()) == "00 00 00 01 01 00 00 00 00 00 00 05");
}

TEST_CASE("an array of variant records nothing has described")
{
   Variants array;
   // Alone and without elements it is its count, whatever the datatype is.
   CHECK(hex(array.encode()) == "00 00 00 00");
   CHECK(array.getEncodedLength() == 4);
   array.decode(data("00 00 00 00"));
   CHECK(array.size() == 0);
   for (std::string const any : {"00 00 00 01 03", "00 00 00 01 00 00 00 00 01 00 00 00 00 00 00 00"}) {
      CAPTURE(any);
      CHECK(refusedForItsPrototype([&] { array.decode(data(any)); }));
      CHECK(array.size() == 0);
   }
   checkNotPlaced(array);
   checkNotPlaced(HLAfixedArrayT<Variant>(0));
   checkNotPlaced(record(array));
   checkNotPlaced(record(array, octet(0)));
   checkNotPlaced(HLAvariableArray(HLAvariantRecord{octet(0)}));

   // An extendable alternative begins at a multiple of 8, and states its length.
   HLAextendableVariantRecord choice{octet(0)};
   choice.addVariant(octet(1), array);
   CHECK(hex(record(octet(7), choice).encode())
         == "07" + PADDING_7 + "01 00 00 00 00 00 00 04 00 00 00 00");

   // Elements that do not say it either.
   array.addElement(declaredOnly());
   CHECK(refusedForItsPrototype([&] { array.encode(); }));
   CHECK(refusedForItsPrototype([&] { array.getEncodedLength(); }));
   CHECK(refusedForItsPrototype([&] { array.decode(data("00 00 00 01 03")); }));
   HLAfixedArrayT<Variant> fixed(2);
   CHECK(refusedForItsPrototype([&] { fixed.encode(); }));
   CHECK(refusedForItsPrototype([&] { fixed.decode(data(ONE + " " + TWO)); }));
}

TEST_CASE("a variant record without variants has no place in a record")
{
   checkNotPlaced(declaredOnly());
   // Alone it is its discriminant.
   CHECK(hex(declaredOnly().encode()) == "03");
   // In an array that knows its datatype it is put where the others are.
   Variants array;
   array.addElement(wide<Variant>(2)).addElement(declaredOnly());
   CHECK(hex(array.encode()) == COUNT_2 + TWO + PADDING_7 + "03");
   CHECK(array.getEncodedLength() == 25);
   // Also when it is of the caller, and decoded where it is.
   Variant lent = declaredOnly();
   array.setElementPointer(1, &lent);
   array.decode(data(COUNT_2 + TWO + PADDING_7 + "03"));
   CHECK(hex(array.encode()) == COUNT_2 + TWO + PADDING_7 + "03");
}

TEST_CASE("an array of extendable records nothing has described passes them on")
{
   std::string const received = COUNT_2 + "01 00 00 00 00 00 00 08 3f f0 00 00 00 00 00 00 "
      "02 00 00 00 00 00 00 01 aa";
   HLAvariableArrayT<Extendable> array;
   HLAfixedRecord around = record(octet(0), array);
   around.decode(data("07" + PADDING_7 + received));
   CHECK(hex(around.encode()) == "07" + PADDING_7 + received);
   array.decode(data(received));
   CHECK(array.size() == 2);
   CHECK_THROWS_AS(array.get(0).getVariant(), EncoderException);
   // Once an element says the variants, the elements that did not know them are decoded with them.
   array.addElement(wide<Extendable>(2));
   array.decode(data(received));
   CHECK(as<HLAfloat64BE>(array.get(0).getVariant()).get() == 1.0);
   CHECK(as<HLAoctet>(array.get(1).getVariant()).get() == static_cast<Octet>(0xAA));
   // The array knows them also without the element.
   HLAvariableArrayT<Extendable> taught;
   taught.addElement(wide<Extendable>(2)).set(0, Extendable());
   taught.decode(data(received));
   CHECK(as<HLAfloat64BE>(taught.get(0).getVariant()).get() == 1.0);
}

TEST_CASE("an element that says less than the prototype does not replace it")
{
   // The extendable record has no variants, the other has.
   HLAvariableArray array(record(Extendable(), wide<Variant>(1)));
   array.addElement(record(Extendable(), Variant()));
   array.decode(data("00 00 00 00"));
   CHECK(array.getOctetBoundary() == 8);
   std::string const one = "00 00 00 01 00 00 00 00 05 00 00 00 00 00 00 00 " + ONE;
   array.decode(data(one));
   CHECK(hex(array.encode()) == one);
}

TEST_CASE("an element of the caller that gets its variants after it was added")
{
   Variant lent;
   Variants array;
   array.addElementPointer(&lent);
   CHECK(refusedForItsPrototype([&] { array.encode(); }));
   lent.addVariant(octet(1), float64(1.0)).addVariant(octet(2), octet(0xAA));
   lent.setDiscriminant(octet(1));
   std::string const one = "00 00 00 01 00 00 00 00 " + ONE;
   CHECK(array.getOctetBoundary() == 8);
   CHECK(array.getEncodedLength() == 24);
   CHECK(hex(record(octet(7), array).encode()) == "07" + PADDING_7 + one);
   Variants copy(array);
   for (Variants* each : {&array, &copy}) {
      // Decoding keeps what the element said, also without elements.
      each->decode(data("00 00 00 00"));
      CHECK(each->getOctetBoundary() == 8);
      each->decode(data(COUNT_2 + ONE + " " + TWO));
      CHECK(hex(each->encode()) == COUNT_2 + ONE + " " + TWO);
   }
}

TEST_CASE("an element taken as the prototype holds arrays that only their elements describe")
{
   Variant lent;
   Variants variable;
   variable.addElementPointer(&lent);
   HLAfixedArrayT<Variant> fixed(1);
   fixed.setElementPointer(0, &lent);
   lent.addVariant(octet(1), float64(1.0)).addVariant(octet(2), octet(0xAA));
   HLAvariableArray array(record(Variants(), HLAfixedArrayT<Variant>(1)));
   array.addElement(record(variable, fixed));
   std::string const element = "00 00 00 01 00 00 00 00 " + ONE + " " + ONE;
   std::string const received = COUNT_2 + element + " " + element;
   array.decode(data(received));
   CHECK(hex(array.encode()) == received);
}

TEST_CASE("an element of the caller that gets another octet boundary after it was added")
{
   Variant lent = narrow();
   Variants array;
   array.addElement(narrow()).addElementPointer(&lent);
   HLAfixedArrayT<Variant> fixed(1);
   fixed.setElementPointer(0, &lent);
   CHECK(hex(array.encode()) == "00 00 00 02 01 00 00 00 00 00 00 05 01 00 00 00 00 00 00 05");
   // A variant more: it is one of the datatype, and the other element is placed by it too.
   lent.addVariant(octet(2), float64(1.0));
   lent.setDiscriminant(octet(1));
   std::string const five = "01 00 00 00 00 00 00 00 00 00 00 05";
   std::string const wider = COUNT_2 + five + " 00 00 00 00 " + five;
   CHECK(array.getOctetBoundary() == 8);
   CHECK(array.getEncodedLength() == octets(wider).size());
   CHECK(hex(array.encode()) == wider);
   CHECK(hex(fixed.encode()) == five);
   array.decode(data(wider));
   CHECK(hex(array.encode()) == wider);

   // The same class made for another datatype is refused, also if the array has nothing else.
   Variant other;
   Variants mixed;
   mixed.addElement(narrow()).addElementPointer(&other);
   HLAfixedArrayT<Variant> one(1);
   one.set(0, narrow()).setElementPointer(0, &other);
   other.addVariant(octet(1), float64(1.0));
   CHECK((refusal([&] { mixed.encode(); }).find(L"the element at index 1 of an array is of another datatype") == 0));
   CHECK(refusedForItsPrototype([&] { mixed.getEncodedLength(); }));
   CHECK(refusedForItsPrototype([&] { mixed.decode(data("00 00 00 01 01 00 00 00 00 00 00 05")); }));
   CHECK(refusedForItsPrototype([&] { one.encode(); }));
   CHECK(refusedForItsPrototype([&] { one.getEncodedLength(); }));
   CHECK(refusedForItsPrototype([&] { one.decode(data(ONE)); }));

   // The array has no octet boundary now, which also counts where the array is not encoded itself.
   HLAvariantRecord choice{octet(0)};
   choice.addVariantPointer(octet(1), &mixed).addVariant(octet(2), octet(5));
   CHECK(refusedForItsPrototype([&] { choice.encode(); }));
   Variant good = narrow();
   mixed.setElementPointer(1, &good);
   CHECK(hex(mixed.encode()) == "00 00 00 02 01 00 00 00 00 00 00 05 01 00 00 00 00 00 00 05");
   CHECK(hex(choice.setDiscriminant(octet(2)).encode()) == "02 00 00 00 05");
}

TEST_CASE("the elements of a fixed array that were not set")
{
   HLAfixedArrayT<Variant> array(3);
   Variant lent;
   array.set(1, wide<Variant>(2));
   // They have no value, and it is not that of the element that was set.
   CHECK_THROWS_AS(array.encode(), EncoderException);
   CHECK_THROWS_AS(array.get(0).getVariant(), EncoderException);
   std::string const three = ONE + " " + TWO + PADDING_7 + ONE;
   array.decode(data(three));
   CHECK(hex(array.encode()) == three);
   // An element of the caller is not replaced: it must have its variants to take one.
   HLAfixedArrayT<Variant> pointed(2);
   pointed.set(0, wide<Variant>(1)).setElementPointer(1, &lent);
   CHECK_THROWS_AS(pointed.decode(data(ONE + " " + TWO)), EncoderException);
   CHECK(&pointed.get(1) == &lent);
   lent.addVariant(octet(1), float64(0)).addVariant(octet(2), octet(0));
   pointed.decode(data(ONE + " " + TWO));
   CHECK(as<HLAoctet>(lent.getVariant()).get() == static_cast<Octet>(0xAA));
}

TEST_CASE("arrays of arrays of variant records")
{
   // The inner array that was not set is one without elements.
   HLAfixedArrayT<Variants> outer(3);
   CHECK(refusedForItsPrototype([&] { outer.encode(); }));
   Variants inner;
   inner.addElement(wide<Variant>(2));
   outer.set(1, inner);
   std::string const octetsOfAll =
      "00 00 00 00 00 00 00 00 00 00 00 01 00 00 00 00 " + TWO + PADDING_7 + "00 00 00 00";
   Variants otherInner;
   otherInner.addElement(wide<Variant>(1));
   HLAfixedArrayT<Variants> other(3);
   other.set(0, otherInner);
   checkEncoding(outer, other, 8, octetsOfAll);
   other.decode(data("00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 01 00 00 00 00 " + ONE));
   CHECK(as<HLAfloat64BE>(other.get(2).get(0).getVariant()).get() == 1.0);

   HLAvariableArray nested(static_cast<DataElement const&>(Variants()));
   CHECK(hex(nested.encode()) == "00 00 00 00");
   checkNotPlaced(nested);
   nested.addElement(Variants()).addElement(inner);
   CHECK(hex(record(octet(7), nested).encode())
         == "07" + PADDING_7 + COUNT_2 + "00 00 00 00 00 00 00 00 00 00 00 01 00 00 00 00 " + TWO);
}

TEST_CASE("a prototype that holds a variant record without variants")
{
   HLAvariableArray array(record(octet(0), Variant()));
   checkNotPlaced(array);
   array.addElement(record(octet(5), wide<Variant>(2)));
   std::string const expected = "00 00 00 01 00 00 00 00 05" + PADDING_7 + TWO;
   HLAvariableArray other(record(octet(0), Variant()));
   other.addElement(record(octet(0), wide<Variant>(1)));
   checkEncoding(array, other, 8, expected);
   CHECK(refusedForItsPrototype([&] { array.addElement(record(octet(5), narrow())); }));
   // In a record, the array of a template is replaced by one that has its elements.
   HLAfixedRecord whole = record(octet(7), Variants());
   Variants filledArray;
   filledArray.addElement(wide<Variant>(2));
   whole.set(1, filledArray);
   CHECK(hex(whole.encode()) == "07" + PADDING_7 + "00 00 00 01 00 00 00 00 " + TWO);
   whole.decode(data("07" + PADDING_7 + "00 00 00 01 00 00 00 00 " + ONE));
   CHECK(hex(whole.encode()) == "07" + PADDING_7 + "00 00 00 01 00 00 00 00 " + ONE);
}
