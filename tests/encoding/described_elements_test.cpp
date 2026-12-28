// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// Where the elements of an array are placed when not all of them describe their datatype.
//
// The octet boundary of an HLAvariantRecord is the largest of all its alternatives (IEEE 1516.2-2025, 4.14.10.2),
// so an element that was given only the variant it holds does not tell it, and isSameTypeAs of a template compares
// the class alone. The octets are those of the datatype or the element is refused: never others without a word.
//
// The datatype of most tests is a reading: an HLAinteger32BE discriminant, 1 for a text (octet boundary 4), 2 for a
// number (8), 3 for no variant. Its octet boundary is 8. It is put between two octets, where a wrong boundary moves
// everything.

#include <initializer_list>
#include <memory>
#include <string>

#include <RTI/encoding/HLAextendableVariantRecord.h>
#include <RTI/encoding/HLAvariantRecord.h>

#include "checks.h"
#include "described_values.h"
#include "foundation/text.h"

using namespace encoding_tests;

namespace
{
   typedef HLAvariantRecordT<HLAinteger32BE> Reading;
   typedef HLAvariableArrayT<Reading> Readings;
   typedef HLAvariantRecordT<HLAoctet> Choice;
   typedef HLAextendableVariantRecordT<HLAoctet> Extendable;

   int const TEXT = 1;
   int const NUMBER = 2;
   int const NOTHING = 3;

   // Every variant of the datatype.
   Reading reading(int discriminant, std::wstring const& text = L"", double number = 0)
   {
      Reading made;
      made.addVariant(int32(TEXT), HLAunicodeString(text)).addVariant(int32(NUMBER), float64(number));
      made.setDiscriminant(int32(NOTHING)).setDiscriminant(int32(discriminant));
      return made;
   }

   Reading text(std::wstring const& value) { return reading(TEXT, value); }
   Reading number(double value) { return reading(NUMBER, L"", value); }

   // Only the variant it holds.
   Reading textAlone(std::wstring const& value)
   {
      Reading made;
      made.addVariant(int32(TEXT), HLAunicodeString(value));
      return made;
   }

   Reading numberAlone(double value)
   {
      Reading made;
      made.addVariant(int32(NUMBER), float64(value));
      return made;
   }

   // A discriminant that was selected and given no variant.
   Reading declared(int discriminant)
   {
      Reading made;
      made.setDiscriminant(int32(discriminant));
      return made;
   }

   HLAfixedRecord framed(DataElement const& element) { return record(octet(7), element, octet(9)); }

   template <class Record> Record holding(DataElement const& variant)
   {
      Record made;
      made.addVariant(octet(1), record(float64(1.5), variant));
      return made;
   }

   // A record of the federate that says its octet boundary itself, and takes any reading for one of its datatype.
   class Eight : public Reading
   {
   public:
      using Reading::isSameTypeAs;
      Element clone() const override { return Element(new Eight(*this)); }
      bool isSameTypeAs(DataElement const& other) const override
      {
         return dynamic_cast<Reading const*>(&other) != nullptr;
      }
      unsigned int getOctetBoundary() const override { return 8; }
   };

   // One that encodes another element on the way.
   class Noting : public Reading
   {
   public:
      explicit Noting(Reading const& other) : _other(other) {}
      Element clone() const override { return Element(new Noting(*this)); }
      void encodeInto(Octets& buffer) const override
      {
         note = hex(_other.encode());
         Reading::encodeInto(buffer);
      }
      mutable std::string note;

   private:
      Reading _other;
   };

   std::string const PADDING_7 = " 00 00 00 00 00 00 00 ";

   // Framed: the text "ab", then the number 1.5.
   std::string const TEXT_AND_NUMBER = "07" + PADDING_7 + "00 00 00 02 00 00 00 00 "
      "00 00 00 01 00 00 00 00 00 00 00 02 00 61 00 62 00 00 00 02 00 00 00 00 3f f8 00 00 00 00 00 00 09";
   std::string const NO_READING = "07" + PADDING_7 + "00 00 00 00 09";

   std::wstring const NO_VARIANT_HERE =
      L"the discriminant has no variant in this HLAvariantRecord and has one in another of the same datatype";

   template <class Action> std::wstring refusal(Action action)
   {
      try {
         action();
      } catch (EncoderException const& e) {
         return e.what();
      }
      return L"";
   }

   bool says(std::wstring const& message, std::wstring const& part)
   {
      return message.find(part) != std::wstring::npos;
   }

   // The same refusal by every method that encodes, and nothing is written.
   std::wstring notEncoded(DataElement const& element)
   {
      std::wstring const message = refusal([&] { element.encode(); });
      CHECK(message != L"");
      CHECK(refusal([&] { element.getEncodedLength(); }) == message);
      Octets buffer = octets("01 02");
      CHECK(refusal([&] { element.encodeInto(buffer); }) == message);
      CHECK(hex(buffer) == "01 02");
      VariableLengthData data;
      CHECK(refusal([&] { element.encode(data); }) == message);
      return message;
   }

   std::wstring notDecoded(DataElement& element, std::string const& from)
   {
      std::wstring const message = refusal([&] { element.decode(data(from)); });
      CHECK(message != L"");
      return message;
   }

   bool unknownPlace(std::wstring const& message)
   {
      return says(message, L"is not known") && says(message, L"HLAvariableArray(prototype)");
   }

   // Of an element whose description contradicts that of the array.
   bool ofAnotherDatatype(std::wstring const& message, int index)
   {
      std::wstring const element = L"the element at index " + std::to_wstring(index);
      return message.find(element + L" of an array is of another datatype") == 0;
   }

   void checkEncodes(DataElement const& element, std::string const& expected)
   {
      CHECK(hex(element.encode()) == expected);
      CHECK(element.getEncodedLength() == octets(expected).size());
   }
}

// ---- Somebody describes the datatype

TEST_CASE("one description serves every element of an array")
{
   Readings bare;
   HLAvariableArray const complete(static_cast<DataElement const&>(text(L"")));
   for (HLAvariableArray const* made : std::initializer_list<HLAvariableArray const*>{&bare, &complete}) {
      CAPTURE(made == &complete);
      HLAvariableArray described(*made), second(*made), first(*made), together(*made);
      described.addElement(text(L"ab")).addElement(number(1.5));
      checkEncodes(framed(described), TEXT_AND_NUMBER);
      second.addElement(textAlone(L"ab")).addElement(number(1.5));
      checkEncodes(framed(second), TEXT_AND_NUMBER);
      first.addElement(text(L"ab")).addElement(numberAlone(1.5));
      checkEncodes(framed(first), TEXT_AND_NUMBER);
      together.addElement(textAlone(L"ab")).addElement(numberAlone(1.5));
      checkEncodes(framed(together), TEXT_AND_NUMBER);
      // The array decodes with what it was told, in whatever element it was.
      for (HLAvariableArray* each : {&described, &second, &first, &together}) {
         HLAfixedRecord blank = framed(*each);
         std::string const numbers = hex(framed(variableArray(text(L""), number(1), number(2), text(L"c"))).encode());
         blank.decode(data(numbers));
         checkEncodes(blank, numbers);
      }
   }

   HLAvariableArray one(complete);
   one.addElement(textAlone(L"ab"));
   checkEncodes(framed(one),
                "07" + PADDING_7 + "00 00 00 01 00 00 00 00 00 00 00 01 00 00 00 00 00 00 00 02 00 61 00 62 09");
   HLAvariableArray nothing(complete);
   nothing.addElement(declared(NOTHING)).addElement(declared(NOTHING));
   checkEncodes(framed(nothing), "07" + PADDING_7 + "00 00 00 02 00 00 00 00 00 00 00 03 00 00 00 00 00 00 00 03 09");

   // An array of a fixed size, which has no count.
   std::string const fixed = "07" + PADDING_7 + "00 00 00 01 00 00 00 00 00 00 00 02 00 61 00 62 "
      "00 00 00 02 00 00 00 00 3f f8 00 00 00 00 00 00 09";
   HLAfixedArrayT<Reading> array(2);
   array.set(0, textAlone(L"ab")).set(1, number(1.5));
   checkEncodes(framed(array), fixed);
   HLAfixedArrayT<Reading> other(2);
   other.set(0, numberAlone(0)).set(1, textAlone(L""));
   HLAfixedRecord blank = framed(other);
   blank.decode(data(fixed));
   checkEncodes(blank, fixed);
}

// J8: behind a field of the octet boundary 8, the record is at the same place whatever its variant says.
TEST_CASE("a description serves the variants inside the elements")
{
   HLAfixedRecord const partial = record(float64(1.5), textAlone(L"a"));
   HLAfixedRecord const whole = record(float64(1.5), text(L"a"));
   std::string const one = "3f f8 00 00 00 00 00 00 00 00 00 01 00 00 00 00 00 00 00 01 00 61";
   std::string const two = one + " 00 00 " + one;
   checkEncodes(fixedArray(whole, whole, whole), two);
   checkEncodes(fixedArray(whole, partial, whole), two);
   checkEncodes(fixedArray(whole, whole, partial), two);
   checkEncodes(fixedArray(partial, partial, whole), two);
   checkEncodes(fixedArray(record(float64(0), Reading()), whole, partial), two);
   checkEncodes(variableArray(whole, partial), "00 00 00 01 00 00 00 00 " + one);

   HLAfixedArray into = fixedArray(partial, partial, whole);
   HLAfixedRecord const other = record(float64(1), number(2));
   std::string const numbers = hex(fixedArray(whole, other, record(float64(3), number(4))).encode());
   into.decode(data(numbers));
   checkEncodes(into, numbers);
   HLAvariableArray grown = variableArray(partial, whole);
   grown.decode(data("00 00 00 02 00 00 00 00 " + numbers));
   checkEncodes(grown, "00 00 00 02 00 00 00 00 " + numbers);

   // In an array, in a variant, in an extendable record and in an array of a fixed size.
   Readings partly, fully;
   partly.addElement(textAlone(L"a"));
   fully.addElement(text(L"a"));
   HLAfixedArray const expected = fixedArray(static_cast<DataElement const&>(fully), fully, fully);
   checkEncodes(fixedArray(static_cast<DataElement const&>(Readings()), partly, fully), hex(expected.encode()));

   checkEncodes(fixedArray(Choice(), holding<Choice>(textAlone(L"a")), holding<Choice>(text(L"a"))),
                hex(fixedArray(Choice(), holding<Choice>(text(L"a")), holding<Choice>(text(L"a"))).encode()));

   std::string const extendables =
      hex(fixedArray(Extendable(), holding<Extendable>(text(L"a")), holding<Extendable>(text(L"a"))).encode());
   HLAfixedArray extended =
      fixedArray(Extendable(), holding<Extendable>(textAlone(L"a")), holding<Extendable>(text(L"a")));
   checkEncodes(extended, extendables);
   extended.decode(data(extendables));
   checkEncodes(extended, extendables);

   HLAfixedArrayT<Reading> texts(2), numbered(2);
   texts.set(0, textAlone(L"a")).set(1, textAlone(L"b"));
   numbered.set(0, number(1)).set(1, number(2));
   HLAfixedArrayT<Reading> described(2);
   described.set(0, text(L"a")).set(1, text(L"b"));
   checkEncodes(fixedArray(HLAfixedArrayT<Reading>(2), texts, numbered),
                hex(fixedArray(HLAfixedArrayT<Reading>(2), described, numbered).encode()));
}

TEST_CASE("an array decodes with the variants that several elements told it")
{
   // Neither element has all, and each has what the other leaves out, at another depth.
   HLAvariableArray array(record(Extendable(), Reading()));
   array.addElement(record(holding<Extendable>(text(L"a")), Reading()));
   array.addElement(record(Extendable(), text(L"b")));
   HLAfixedRecord const whole = record(holding<Extendable>(text(L"c")), number(2.5));
   std::string const received = hex(variableArray(whole, whole, whole, whole).encode());
   array.decode(data(received));
   checkEncodes(array, received);
   Extendable const& decoded = as<Extendable>(as<HLAfixedRecord>(array.get(2)).get(0));
   Reading const& inner = as<Reading>(as<HLAfixedRecord>(decoded.getVariant()).get(1));
   CHECK(as<HLAunicodeString>(inner.getVariant()).get() == L"c");

   // A discriminant that one of them declared has no variant for the others either.
   Readings readings;
   readings.addElement(text(L"a")).addElement(numberAlone(1));
   std::string const nothings = "00 00 00 02 00 00 00 00 00 00 00 03 00 00 00 00 00 00 00 03";
   readings.decode(data(nothings));
   checkEncodes(readings, nothings);
}

TEST_CASE("a declared discriminant does not hide the variant that another element has")
{
   Reading other = textAlone(L"ab");
   other.setDiscriminant(int32(NUMBER)).setDiscriminant(int32(TEXT));
   std::string const expected = hex(fixedArray(text(L""), number(1.5), text(L"ab")).encode());
   checkEncodes(fixedArray(Reading(), numberAlone(1.5), other), expected);
   HLAfixedArray reversed = fixedArray(Reading(), other, numberAlone(1.5));
   checkEncodes(reversed, hex(fixedArray(text(L""), text(L"ab"), number(1.5)).encode()));
   reversed.decode(data(expected));
   checkEncodes(reversed, expected);
}

TEST_CASE("an element that holds a discriminant without the variant another has is refused")
{
   HLAvariableArray array = variableArray(Reading(), declared(NUMBER));
   CHECK(hex(declared(NUMBER).encode()) == "00 00 00 02");
   array.addElement(number(1.5));
   CHECK(notEncoded(array) == NO_VARIANT_HERE);
   CHECK(notEncoded(framed(array)) == NO_VARIANT_HERE);
   // Its copy takes the variant when it is decoded; the element of the caller stays as it is.
   std::string const numbers = hex(variableArray(text(L""), number(1), number(2)).encode());
   array.decode(data(numbers));
   checkEncodes(array, numbers);
   Reading lent = declared(NUMBER);
   array.setElementPointer(0, &lent);
   CHECK(notDecoded(array, numbers) == NO_VARIANT_HERE);
   CHECK(notEncoded(array) == NO_VARIANT_HERE);
   // With another discriminant it says nothing wrong.
   lent.setDiscriminant(int32(NOTHING));
   checkEncodes(array, hex(variableArray(text(L""), reading(NOTHING), number(2)).encode()));
}

TEST_CASE("an element of the caller may be described after it was added, and by the others")
{
   Reading later;
   HLAfixedRecord inner = record(float64(1.5));
   inner.appendElementPointer(&later);
   HLAvariableArray array(record(float64(0), Reading()));
   array.addElementPointer(&inner).addElement(record(float64(1.5), number(2)));
   later.addVariant(int32(TEXT), HLAunicodeString(L"a"));
   std::string const expected = hex(variableArray(record(float64(0), text(L"")), record(float64(1.5), text(L"a")),
                                                  record(float64(1.5), number(2))).encode());
   checkEncodes(array, expected);
   checkEncodes(HLAvariableArray(array), expected);
   array.decode(data(expected));
   checkEncodes(array, expected);
   CHECK(as<HLAunicodeString>(later.getVariant()).get() == L"a");
   // It was not given the number, and it is not for the array to add it.
   CHECK(says(notDecoded(array, hex(variableArray(record(float64(0), text(L"")), record(float64(1.5), number(2)),
                                                  record(float64(1.5), number(2))).encode())), L"has no variant"));

   // The array knows only by this element that there is a number.
   Readings readings;
   Reading lent;
   readings.addElement(textAlone(L"ab")).addElementPointer(&lent);
   lent.addVariant(int32(NUMBER), float64(1.5));
   checkEncodes(framed(readings), TEXT_AND_NUMBER);
   CHECK(readings.getOctetBoundary() == 8);
}

TEST_CASE("an array that was emptied keeps what its elements said")
{
   Reading lent;
   Readings array;
   array.addElement(textAlone(L"a")).addElementPointer(&lent);
   lent.addVariant(int32(NUMBER), float64(1));
   array.decode(data("00 00 00 00"));
   CHECK(array.size() == 0);
   checkEncodes(framed(array), NO_READING);
   HLAfixedRecord received = framed(array);
   received.decode(data(TEXT_AND_NUMBER));
   checkEncodes(received, TEXT_AND_NUMBER);

   // Also of an element of the caller that is replaced by another.
   Reading first, second = textAlone(L"ab");
   Readings replaced;
   replaced.addElementPointer(&first);
   first.addVariant(int32(NUMBER), float64(1));
   replaced.setElementPointer(0, &second);
   checkEncodes(framed(replaced),
                "07" + PADDING_7 + "00 00 00 01 00 00 00 00 00 00 00 01 00 00 00 00 00 00 00 02 00 61 00 62 09");
}

TEST_CASE("an array has what the elements of the caller were given, and so has its copy")
{
   // The class HLAvariantRecord compares the variants.
   HLAvariantRecord lentChoice{octet(0)}, sameChoice{octet(0)};
   HLAvariableArray choices(lentChoice);
   choices.addElementPointer(&lentChoice);
   CHECK(!choices.hasPrototypeSameTypeAs(sameChoice.addVariant(octet(1), int32(5))));
   lentChoice.addVariant(octet(1), int32(6));
   CHECK(choices.hasPrototypeSameTypeAs(sameChoice));
   CHECK(choices.isSameTypeAs(HLAvariableArray(sameChoice)));

   // In the copy, the element is one like the others: what it says stays when it goes.
   Reading lent;
   Readings array;
   HLAfixedArrayT<Reading> fixed(1);
   array.addElementPointer(&lent);
   fixed.setElementPointer(0, &lent);
   lent.addVariant(int32(TEXT), HLAunicodeString(L"a")).addVariant(int32(NUMBER), float64(1));
   Readings copy(array);
   copy.set(0, textAlone(L"ab"));
   checkEncodes(framed(copy),
                "07" + PADDING_7 + "00 00 00 01 00 00 00 00 00 00 00 01 00 00 00 00 00 00 00 02 00 61 00 62 09");

   // The prototype of an array of arrays takes it from the copy.
   Choice several;
   several.addVariant(octet(1), array).addVariant(octet(2), fixed);
   HLAvariableArrayT<Choice> nested;
   nested.addElement(several);
   Readings numbers;
   numbers.addElement(number(1)).addElement(number(2));
   HLAfixedArrayT<Reading> one(1);
   one.set(0, number(3));
   Choice first, second;
   first.addVariant(octet(2), one).addVariant(octet(1), numbers);
   second.addVariant(octet(1), numbers).addVariant(octet(2), one);
   std::string const received = hex(variableArray(several, second, first, second).encode());
   nested.decode(data(received));
   checkEncodes(nested, received);
}

TEST_CASE("what was known of an element that was replaced is known by the array too")
{
   std::string const none = "00 00 00 00";
   HLAfixedRecord replaced = record(octet(1), number(1));
   replaced.set(1, textAlone(L"ab"));
   HLAvariableArray array(record(octet(0), textAlone(L"")));
   array.addElement(replaced);
   array.decode(data(none));
   CHECK(array.getOctetBoundary() == 8);

   // Known of the prototype, which then takes a variant of an element.
   Reading third;
   third.addVariant(int32(4), int32(5));
   HLAvariableArray other(replaced);
   other.addElement(record(octet(1), third));
   other.decode(data(none));
   CHECK(other.getOctetBoundary() == 8);
}

// ---- Elements of the federate

TEST_CASE("an element of the federate that says its octet boundary is taken at its word")
{
   Choice partial, whole;
   partial.addVariant(octet(1), octet(5));
   whole.addVariant(octet(2), float64(0)).addVariant(octet(1), octet(5));
   Reading partly, fully;
   partly.addVariant(int32(NUMBER), record(float64(1), octet(2), partial));
   fully.addVariant(int32(NUMBER), record(float64(1), octet(2), whole));
   std::string const expected = hex(variableArray(fully, fully, fully).encode());
   HLAvariableArray array(static_cast<DataElement const&>(Eight()));
   array.addElement(partly).addElement(fully);
   checkEncodes(array, expected);
   array.decode(data(expected));
   checkEncodes(array, expected);
}

TEST_CASE("an element of the federate encodes another by what that one says")
{
   Noting noting(textAlone(L"a"));
   noting.addVariant(int32(NUMBER), float64(1)).addVariant(int32(TEXT), HLAunicodeString(L"b"));
   HLAvariableArray array(noting);
   array.addElementPointer(&noting);
   checkEncodes(array, hex(variableArray(text(L""), text(L"b")).encode()));
   CHECK(noting.note == "00 00 00 01 00 00 00 01 00 61");
}

// ---- One element after another in the same place

TEST_CASE("an element that replaces another in a record is placed by what both say")
{
   std::string const expected = "07" + PADDING_7 + "00 00 00 01 00 00 00 00 00 00 00 02 00 61 00 62 09";
   Reading const partial = textAlone(L"ab");
   Reading lent = textAlone(L"ab");
   HLAfixedRecord fields = framed(number(1.5));
   fields.set(1, partial);
   checkEncodes(fields, expected);
   checkEncodes(HLAfixedRecord(fields), expected);
   fields.decode(data(expected));
   checkEncodes(fields, expected);
   // The copy has the variants it was made with, and takes no other.
   CHECK(says(notDecoded(fields, hex(framed(number(2.5)).encode())), L"has no variant"));
   fields.setElementPointer(1, &lent);
   checkEncodes(fields, expected);
   checkEncodes(HLAfixedRecord(fields), expected);
   CHECK(&fields.get(1) == &lent);
   lent.setVariant(int32(TEXT), HLAunicodeString(L"cd"));
   checkEncodes(fields, "07" + PADDING_7 + "00 00 00 01 00 00 00 00 00 00 00 02 00 63 00 64 09");

   HLAvariantRecord choice{octet(0)};
   choice.addVariant(octet(1), framed(number(1.5)));
   choice.setVariant(octet(1), framed(partial));
   checkEncodes(choice, "01" + PADDING_7 + expected);
   HLAfixedRecord lentRecord = framed(partial);
   choice.setVariantPointer(octet(1), &lentRecord);
   checkEncodes(choice, "01" + PADDING_7 + expected);

   // A value of another datatype is refused, and changes nothing.
   Reading other;
   other.addVariant(int32(TEXT), float64(1));
   std::string const before = hex(fields.encode());
   std::wstring const refused = L"does not have the datatype of the field at index 1";
   CHECK(says(refusal([&] { fields.set(1, other); }), refused));
   CHECK(says(refusal([&] { fields.setElementPointer(1, &other); }), refused));
   checkEncodes(fields, before);
   CHECK(says(refusal([&] { choice.setVariant(octet(1), framed(other)); }),
              L"does not have the datatype of the variant"));
}

TEST_CASE("an element of the caller may be described after it replaced another")
{
   std::string const expected = "07" + PADDING_7 + "00 00 00 01 00 00 00 00 00 00 00 02 00 61 00 62 09";
   Reading first = textAlone(L"ab"), second = textAlone(L"ab");
   HLAfixedRecord fields = framed(textAlone(L""));
   fields.setElementPointer(1, &first);
   first.addVariant(int32(NUMBER), float64(1)).setDiscriminant(int32(TEXT));
   checkEncodes(fields, expected);
   fields.setElementPointer(1, &second);
   checkEncodes(fields, expected);
}

TEST_CASE("elements that contradicted each other are forgotten when another replaces them")
{
   Reading lent;
   Readings contradictory, good;
   contradictory.addElement(number(1)).addElementPointer(&lent);
   lent.addVariant(int32(NUMBER), int32(5));
   good.addElement(text(L"ab")).addElement(number(1.5));
   Choice contradictoryChoice, goodChoice;
   contradictoryChoice.addVariantPointer(octet(1), &contradictory);
   goodChoice.addVariant(octet(1), good);

   HLAfixedRecord fields = framed(Readings()), choices = framed(Choice());
   fields.setElementPointer(1, &contradictory);
   choices.setElementPointer(1, &contradictoryChoice);
   CHECK(ofAnotherDatatype(notEncoded(fields), 1));
   CHECK(ofAnotherDatatype(notEncoded(choices), 1));
   HLAfixedRecord copy(fields), copiedChoices(choices);
   copy.set(1, good);
   checkEncodes(copy, TEXT_AND_NUMBER);
   fields.setElementPointer(1, &good);
   checkEncodes(fields, TEXT_AND_NUMBER);
   std::string const chosen = hex(framed(goodChoice).encode());
   copiedChoices.set(1, goodChoice);
   checkEncodes(copiedChoices, chosen);
   choices.setElementPointer(1, &goodChoice);
   checkEncodes(choices, chosen);
}

TEST_CASE("an element of another class with the same octet boundary is refused")
{
   HLAfixedRecord fields = record(int32(1));
   Choice choice;
   choice.addVariant(octet(1), int32(1));
   HLAfloat32BE other(1);
   CHECK(says(refusal([&] { fields.set(0, other); }), L"does not have the datatype of the field at index 0"));
   CHECK(says(refusal([&] { fields.setElementPointer(0, &other); }), L"does not have the datatype of the field"));
   CHECK(says(refusal([&] { choice.setVariant(octet(1), other); }), L"does not have the datatype of the variant"));
   checkEncodes(fields, "00 00 00 01");
}

TEST_CASE("an element that replaces itself stays as it is")
{
   // One that cannot be encoded yet.
   Choice lent;
   HLAfixedRecord fields = record(Choice(), octet(1));
   HLAvariableArrayT<Choice> array;
   array.addElement(lent);
   fields.setElementPointer(0, &lent);
   array.addElementPointer(&lent);
   fields.set(0, lent);
   array.set(1, lent);
   CHECK(&fields.get(0) == &lent);
   DataElement const& field = fields.get(1);
   DataElement const& element = array.get(0);
   fields.set(1, field);
   array.set(0, array.get(0));
   CHECK(&fields.get(1) == &field);
   CHECK(&array.get(0) == &element);
}

TEST_CASE("an element that replaces another is not given a value it does not have")
{
   // It holds a discriminant whose variant only the one before it had.
   HLAfixedRecord fields = framed(number(1.5));
   fields.set(1, declared(NUMBER));
   CHECK(notEncoded(fields) == NO_VARIANT_HERE);
   fields.set(1, number(2.5));
   checkEncodes(fields, hex(framed(number(2.5)).encode()));

   // What an extendable record received and does not know is passed on.
   std::string const received = "01 00 00 00 00 00 00 12 3f f8 00 00 00 00 00 00 00 00 00 01 00 00 00 01 00 61";
   Extendable unknown;
   unknown.decode(data(received));
   HLAfixedRecord around = framed(holding<Extendable>(textAlone(L"b")));
   around.set(1, unknown);
   checkEncodes(around, "07" + PADDING_7 + received + " 09");
}

TEST_CASE("a value goes into an element of the caller that describes more, or less")
{
   // The octets between the two are placed by both.
   HLAfixedRecord lent = framed(reading(TEXT, L"x", 2.5));
   HLAfixedRecord fields;
   fields.appendElementPointer(&lent);
   fields.set(0, framed(textAlone(L"ab")));
   checkEncodes(lent, "07" + PADDING_7 + "00 00 00 01 00 00 00 00 00 00 00 02 00 61 00 62 09");

   HLAfixedRecord less = record(int16(1), textAlone(L"x"), octet(9));
   HLAvariableArray array(record(int16(0), textAlone(L""), octet(0)));
   array.addElementPointer(&less);
   array.set(0, record(int16(7), text(L"ab"), octet(8)));
   HLAfixedRecord const whole = record(int16(7), text(L"ab"), octet(8));
   checkEncodes(array, hex(variableArray(whole, whole).encode()));

   // Only the value says where its empty array is.
   Readings empty;
   empty.addElement(text(L"")).decode(data("00 00 00 00"));
   HLAfixedRecord unknown = framed(Readings());
   HLAfixedRecord holder;
   holder.appendElementPointer(&unknown);
   holder.set(0, record(octet(5), empty, octet(6)));
   CHECK(as<HLAoctet>(unknown.get(0)).get() == static_cast<Octet>(5));
   CHECK(as<HLAoctet>(unknown.get(2)).get() == static_cast<Octet>(6));

   // The element of the caller became another one, of which the array does not know yet.
   Reading changed;
   Readings readings;
   readings.addElementPointer(&changed);
   changed.addVariant(int32(NUMBER), int32(5));
   CHECK(says(refusal([&] { readings.set(0, number(1.5)); }), L"does not have the datatype of the element of the "
                                                             L"caller"));
   CHECK(hex(changed.encode()) == "00 00 00 02 00 00 00 05");
}

// ---- Nobody does

TEST_CASE("a variant record nobody describes has its place where no other octet comes before it")
{
   Readings alone;
   checkEncodes(alone, "00 00 00 00");
   CHECK(alone.decode(data("00 00 00 00")).size() == 0);
   HLAfixedRecord first = record(Readings(), octet(9));
   checkEncodes(first, "00 00 00 00 09");
   first.decode(data("00 00 00 00 08"));
   CHECK(as<HLAoctet>(first.get(1)).get() == static_cast<Octet>(8));
   // encodeInto counts from where the element begins, whatever the buffer holds.
   Octets buffer = octets("01");
   alone.encodeInto(buffer);
   CHECK(hex(buffer) == "01 00 00 00 00");

   CHECK(unknownPlace(notDecoded(alone, "00 00 00 01 00 00 00 00 00 00 00 01 00 00 00 00 00 00 00 00")));
   CHECK(unknownPlace(notDecoded(first, "00 00 00 01 00 00 00 00 00 00 00 01 00 00 00 00 00 00 00 00 09")));

   // Elsewhere it has none, in whatever holds it.
   HLAfixedRecord behind = framed(Readings());
   CHECK(unknownPlace(notEncoded(behind)));
   CHECK(unknownPlace(notDecoded(behind, NO_READING)));
   CHECK(unknownPlace(notEncoded(framed(record(Readings())))));
   CHECK(unknownPlace(notEncoded(framed(HLAfixedArrayT<Reading>(0)))));
   CHECK(unknownPlace(notEncoded(framed(declared(NOTHING)))));
   DataElement const& empty = alone;
   checkEncodes(fixedArray(empty, alone), "00 00 00 00");
   HLAfixedArray two = fixedArray(empty, alone, alone);
   CHECK(unknownPlace(notEncoded(two)));
   CHECK(unknownPlace(notDecoded(two, "00 00 00 00 00 00 00 00 00 00 00 00")));
   CHECK(unknownPlace(notEncoded(variableArray(empty, alone))));
   // Elements that only declare a discriminant do not say what the prototype leaves out.
   Readings nothings;
   nothings.addElement(declared(NOTHING)).addElement(declared(NOTHING));
   CHECK(unknownPlace(notEncoded(nothings)));
   CHECK(unknownPlace(notDecoded(nothings, "00 00 00 01 00 00 00 00 00 00 00 03")));
   nothings.addElement(number(1.5));
   checkEncodes(nothings, hex(variableArray(text(L""), reading(NOTHING), reading(NOTHING), number(1.5)).encode()));
}

TEST_CASE("a record given some of its variants is taken at its word where nothing says there are others")
{
   HLAfixedRecord blank = framed(textAlone(L""));
   checkEncoding(framed(textAlone(L"a")), blank, 4, "07 00 00 00 00 00 00 01 00 00 00 01 00 61 09");
}

// ---- Descriptions that are not of one datatype

TEST_CASE("elements that describe different datatypes are refused")
{
   Reading other;
   other.addVariant(int32(TEXT), float64(1));
   Readings array;
   array.addElement(text(L"ab"));
   std::string const before = hex(array.encode());
   CHECK(ofAnotherDatatype(refusal([&] { array.addElement(other); }), 1));
   CHECK(ofAnotherDatatype(refusal([&] { array.addElementPointer(&other); }), 1));
   CHECK(ofAnotherDatatype(refusal([&] { array.set(0, other); }), 0));
   CHECK(ofAnotherDatatype(refusal([&] { array.setElementPointer(0, &other); }), 0));
   checkEncodes(array, before);

   // The octet boundary of the whole is the same, and that of a variant is not.
   Reading swapped;
   swapped.addVariant(int32(TEXT), float64(1)).addVariant(int32(NUMBER), HLAunicodeString(L"a"));
   CHECK(ofAnotherDatatype(refusal([&] { array.addElement(swapped); }), 1));
   HLAfixedArray fixed(record(float64(0), text(L"")), 2);
   CHECK(ofAnotherDatatype(refusal([&] { fixed.set(1, record(float64(0), other)); }), 1));

   // Records that have not as many fields, or parts that are not of one kind.
   HLAfixedRecord const shorter = record(octet(0), Reading()), longer = record(octet(0), Reading(), Reading());
   Reading const single;
   Readings const several;
   DataElement const* const pairs[][2] = {{&shorter, &longer}, {&longer, &shorter}, {&single, &several}};
   for (DataElement const* const(&pair)[2] : pairs) {
      Choice one, another;
      one.addVariant(octet(1), *pair[0]);
      another.addVariant(octet(1), *pair[1]);
      HLAvariableArray choices(one);
      CHECK(ofAnotherDatatype(refusal([&] { choices.addElement(another); }), 0));
   }

   // An element of the caller that became another one after it was added: refused until it is replaced.
   Reading lent = textAlone(L"ab");
   array.addElementPointer(&lent);
   lent.addVariant(int32(NUMBER), int32(5));
   CHECK(ofAnotherDatatype(notEncoded(array), 1));
   CHECK(ofAnotherDatatype(notEncoded(HLAvariableArray(array)), 1));
   CHECK(ofAnotherDatatype(notEncoded(framed(array)), 1));
   CHECK(ofAnotherDatatype(notDecoded(array, before), 1));
   HLAfixedRecord behind = framed(array);
   CHECK(ofAnotherDatatype(notDecoded(behind, NO_READING), 1));
   HLAfixedRecord inFront = record(array, octet(9));
   CHECK(ofAnotherDatatype(notEncoded(inFront), 1));
   Reading good = textAlone(L"cd");
   array.setElementPointer(1, &good);
   checkEncodes(array, hex(variableArray(text(L""), text(L"ab"), text(L"cd")).encode()));

   // Also the one element of an array of one, which has its place whatever the others say.
   Reading only;
   HLAfixedRecord onlyRecord;
   onlyRecord.appendElementPointer(&only);
   HLAfixedArray one(text(L""), 1), oneRecord(record(text(L"")), 1);
   one.setElementPointer(0, &only);
   oneRecord.setElementPointer(0, &onlyRecord);
   only.addVariant(int32(NUMBER), int32(5));
   CHECK(ofAnotherDatatype(notEncoded(one), 0));
   CHECK(ofAnotherDatatype(notEncoded(oneRecord), 0));
   CHECK(ofAnotherDatatype(notDecoded(oneRecord, "00 00 00 02 00 00 00 05"), 0));

   // In an extendable record, which has its place whatever is in it, the one that holds the array is refused.
   Extendable first, second;
   good.addVariant(int32(NUMBER), int32(5));
   first.addVariant(octet(2), HLAoctet()).addVariantPointer(octet(1), &array);
   second.addVariant(octet(1), Readings()).addVariant(octet(2), octet(5));
   HLAvariableArrayT<Extendable> extendables;
   extendables.addElementPointer(&first).addElement(second);
   CHECK(ofAnotherDatatype(notEncoded(extendables), 1));
   first.setDiscriminant(octet(2));
   checkEncodes(extendables,
                "00 00 00 02 00 00 00 00 02 00 00 00 00 00 00 01 00" + PADDING_7 + "02 00 00 00 00 00 00 01 05");
}

// ---- Elements of the federate

namespace
{
   // A record of the federate with members of its own, as the pointer methods are made for, that is encoded after
   // it was prepared.
   class Shot : public HLAfixedRecord
   {
   public:
      explicit Shot(double range, Reading const& what) : _range(range), _what(what), _prepared(0)
      {
         appendElementPointer(&_range).appendElementPointer(&_what);
      }

      Shot(Shot const& rhs) : HLAfixedRecord(), _range(rhs._range), _what(rhs._what), _prepared(rhs._prepared)
      {
         appendElementPointer(&_range).appendElementPointer(&_what);
      }

      Element clone() const override { return Element(new Shot(*this)); }

      using HLAfixedRecord::encode;
      void encodeInto(Octets& buffer) const override
      {
         _prepared++;
         HLAfixedRecord::encodeInto(buffer);
      }

      int prepared() const { return _prepared; }

   private:
      HLAfloat64BE _range;
      Reading _what;
      mutable int _prepared;
   };

   // One that has an encoding of its own: 3 octets, wherever it is.
   class Sealed : public HLAfixedRecord
   {
   public:
      Sealed() { appendElement(float64(0)); }
      Element clone() const override { return Element(new Sealed(*this)); }
      bool isSameTypeAs(DataElement const& other) const override
      {
         return dynamic_cast<Sealed const*>(&other) != nullptr;
      }

      void encodeInto(Octets& buffer) const override { buffer.insert(buffer.end(), {'a', 'b', 'c'}); }
      size_t decodeFrom(Octets const&, size_t index) override { return index + 3; }
      size_t getEncodedLength() const override { return 3; }
      unsigned int getOctetBoundary() const override { return 1; }
   };
}

TEST_CASE("a class of the federate derived from a constructed element keeps its methods")
{
   Shot partial(1.5, textAlone(L"a"));
   Shot const whole(1.5, number(2));
   HLAvariableArray array(whole);
   array.addElementPointer(&partial).addElement(whole);
   std::string const expected = hex(variableArray(record(float64(0), text(L"")), record(float64(1.5), text(L"a")),
                                                  record(float64(1.5), number(2))).encode());
   checkEncodes(array, expected);
   CHECK(partial.prepared() == 1);
   HLAvariableArray received(whole);
   received.addElement(partial);
   received.decode(data(expected));
   checkEncodes(received, expected);
   CHECK(as<Shot>(received.get(0)).prepared() == 1);
   CHECK(as<Shot>(received.get(1)).prepared() == 1);

   HLAfixedRecord fields = record(octet(7), Sealed(), octet(9));
   checkEncodes(fields, "07 61 62 63 09");
   fields.decode(data("07 61 62 63 08"));
   checkEncodes(fields, "07 61 62 63 08");
   checkEncodes(variableArray(Sealed(), Sealed(), Sealed()), "00 00 00 02 61 62 63 61 62 63");
}

// ---- Any datatype, any description

// Values of datatypes drawn at random. Every array has a prototype or an element that describes it, or none does: the
// library then gives the octets of the encoder of the test, and refuses only in the last case. What it decodes is the
// value.
TEST_CASE("the octets are those of the datatype, or there are none")
{
   int right = 0, refused = 0, decoded = 0, notTaken = 0;
   for (unsigned int seed = 1; seed <= 10000; ++seed) {
      DescribedValues values(seed);
      DescribedValues::Type const type = values.type();
      DescribedValues::Value const value = values.value(type);
      std::string const expected = hex(DescribedValues::octets(type, value));
      std::string const what = "seed " + std::to_string(seed) + ", " + type.text();
      CAPTURE(what);

      // Everything described: the same octets both ways, without exception.
      Element element = values.element(type, value);
      REQUIRE(hex(element->encode()) == expected);
      REQUIRE(element->getEncodedLength() == octets(expected).size());
      REQUIRE(element->getOctetBoundary() == type.boundary());
      Element blank = values.blank(type);
      blank->decode(data(expected));
      REQUIRE(hex(blank->encode()) == expected);

      // Some descriptions left out where others remain, or all of them.
      values.leaveOut();
      element = values.element(type, value);
      std::wstring why = refusal([&] { element->encode(); });
      if (why.empty()) {
         REQUIRE(hex(element->encode()) == expected);
         REQUIRE(element->getEncodedLength() == octets(expected).size());
         REQUIRE(hex(element->clone()->encode()) == expected);
         ++right;
      } else {
         INFO("refused: " << microrti::internal::toUtf8(why));
         REQUIRE(values.undescribed());
         ++refused;
      }
      blank = values.blank(type);
      why = refusal([&] { blank->decode(data(expected)); });
      if (why.empty()) {
         REQUIRE(hex(blank->encode()) == expected);
         ++decoded;
      } else {
         INFO("refused: " << microrti::internal::toUtf8(why));
         bool const allowed = values.undescribed() || values.partial();
         REQUIRE(allowed);
         ++notTaken;
      }
   }
   // Each path was walked often enough to mean something.
   for (int count : {right, refused, decoded, notTaken}) {
      CHECK(count >= 50);
   }
}
