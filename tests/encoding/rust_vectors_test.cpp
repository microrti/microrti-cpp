// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The C++ elements encode what the Rust crate microrti-encoding encodes, octet for octet: rust-vectors.txt.
// Each vector has its counterpart here, by its name, as the value and as another value of its datatype to
// decode into.

#include <fstream>
#include <limits>
#include <map>
#include <set>
#include <sstream>

#include <RTI/encoding/HLAextendableVariantRecord.h>
#include <RTI/encoding/HLAlogicalTime.h>
#include <RTI/encoding/HLAlogicalTimeInterval.h>
#include <RTI/encoding/HLAopaqueData.h>
#include <RTI/encoding/HLAvariantRecord.h>

#include "checks.h"
#include "fake_times.h"

using namespace encoding_tests;

namespace
{
   struct Vector
   {
      std::string name;
      unsigned int boundary;
      std::string octets;
   };

   std::vector<Vector> readVectors()
   {
      std::ifstream file(MICRORTI_RUST_VECTORS);
      REQUIRE_MESSAGE(file.is_open(), "no file " MICRORTI_RUST_VECTORS);
      std::vector<Vector> vectors;
      for (std::string line; std::getline(file, line);) {
         if (line.empty() || line[0] == '#') {
            continue;
         }
         std::istringstream words(line);
         Vector vector;
         std::string equals;
         words >> vector.name >> vector.boundary >> equals;
         REQUIRE(equals == "=");
         std::string content;
         std::getline(words, content);
         vector.octets = hex(octets(content));
         vectors.push_back(vector);
      }
      return vectors;
   }

   struct Counterpart
   {
      Element element;
      Element blank;
   };

   typedef std::map<std::string, Counterpart> Counterparts;

   HLAoctetPairBE pairBE(int first, int second)
   {
      return HLAoctetPairBE(OctetPair(static_cast<Octet>(first), static_cast<Octet>(second)));
   }

   HLAoctetPairLE pairLE(int first, int second)
   {
      return HLAoctetPairLE(OctetPair(static_cast<Octet>(first), static_cast<Octet>(second)));
   }

   HLAASCIIstring ascii(std::string const& text) { return HLAASCIIstring(text); }
   HLAunicodeString unicode(std::wstring const& text) { return HLAunicodeString(text); }
   HLAboolean boolean(bool value) { return HLAboolean(value); }

   HLAopaqueData opaque(std::string const& hex)
   {
      Octets const content = octets(hex);
      return HLAopaqueData(content.data(), content.size());
   }

   // The logical times of the RTI, by their encoded form.
   HLAlogicalTime time(std::string const& hex)
   {
      HLAlogicalTime element(nullptr);
      element.decode(opaque(hex).encode());
      return element;
   }

   HLAlogicalTimeInterval interval(std::string const& hex)
   {
      HLAlogicalTimeInterval element(nullptr);
      element.decode(opaque(hex).encode());
      return element;
   }

   template <class E> E decoded(E element, std::string const& hex)
   {
      element.decode(data(hex));
      return element;
   }

   HLAfixedRecord pair(int number, int letter) { return record(int32(number), octet(letter)); }

   // HLAoctet discriminant: 1 selects an HLAinteger16BE, 2 an HLAfloat64BE, 3 has no alternative.
   HLAvariantRecord mixed(int discriminant, int small, double big)
   {
      HLAvariantRecord made{octet(0)};
      made.addVariant(octet(1), int16(small)).addVariant(octet(2), float64(big));
      // 3 is declared without alternative, whatever is selected.
      made.setDiscriminant(octet(3)).setDiscriminant(octet(discriminant));
      return made;
   }

   HLAvariantRecord example2(int discriminant, int number, int first, int second)
   {
      HLAvariantRecord made{octet(0)};
      made.addVariant(octet(1), int32(number)).addVariant(octet(2), record(octet(first), octet(second)));
      made.setDiscriminant(octet(discriminant));
      return made;
   }

   HLAextendableVariantRecord example3(int discriminant, float number, int first, int second)
   {
      HLAextendableVariantRecord made{octet(0)};
      made.addVariant(octet(1), HLAfloat32LE(number)).addVariant(octet(2), record(octet(first), octet(second)));
      made.setDiscriminant(octet(discriminant));
      return made;
   }

   HLAvariantRecord serverValue(int level, bool passed, int rating, std::wstring const& agency)
   {
      HLAvariantRecord made{int32(0)};
      made.addVariant(int32(0), boolean(passed)).addVariant(int32(3), int32(rating));
      made.addVariant(int32(4), unicode(agency)).setDiscriminant(int32(level));
      return made;
   }

   HLAextendableVariantRecord garnish(int discriminant, bool rim, int olives)
   {
      HLAextendableVariantRecord made{int32(0)};
      made.addVariant(int32(1), boolean(rim)).addVariant(int32(2), int32(olives));
      made.setDiscriminant(int32(discriminant));
      return made;
   }

   // HLAoctet discriminant: 5 selects an HLAinteger64BE, 4 an HLAunicodeString, 7 has no alternative.
   HLAextendableVariantRecord shapes(int discriminant, Integer64 wide, std::wstring const& note)
   {
      HLAextendableVariantRecord made{octet(0)};
      made.addVariant(octet(5), int64(wide)).addVariant(octet(4), unicode(note));
      made.setDiscriminant(octet(discriminant));
      return made;
   }

   HLAextendableVariantRecord wideDiscriminant(int discriminant, int number)
   {
      HLAextendableVariantRecord made{int64(0)};
      made.addVariant(int64(1), int16(number)).setDiscriminant(int64(discriminant));
      return made;
   }

   template <class Record, class Discriminant>
   Record holding(Discriminant const& discriminant, DataElement const& alternative)
   {
      Record made(discriminant);
      made.addVariant(discriminant, alternative);
      return made;
   }

   HLAvariableArray octetArray() { return HLAvariableArray(octet(0)); }

   Counterparts counterparts()
   {
      Counterparts all;
      auto const add = [&all](std::string const& name, DataElement const& element, DataElement const& blank) {
         Counterpart counterpart{element.clone(), blank.clone()};
         REQUIRE(all.insert(std::make_pair(name, std::move(counterpart))).second);
      };
      add("octet", octet(0xAB), octet(0));
      add("octet_pair_be", pairBE(0x12, 0x34), pairBE(0, 0));
      add("octet_pair_le", pairLE(0x12, 0x34), pairLE(0, 0));
      add("integer16_be", int16(-2), int16(0));
      add("integer16_le", HLAinteger16LE(Integer16(-2)), HLAinteger16LE());
      add("integer32_be", int32(0x01020304), int32(0));
      add("integer32_le", HLAinteger32LE(0x01020304), HLAinteger32LE());
      add("integer32_be_min", int32(-2147483647 - 1), int32(0));
      add("integer32_le_min", HLAinteger32LE(-2147483647 - 1), HLAinteger32LE());
      add("integer64_be", int64(0x0102030405060708), int64(0));
      add("integer64_le", HLAinteger64LE(Integer64(0x0102030405060708)), HLAinteger64LE());
      add("integer64_be_minus_two", int64(-2), int64(0));
      add("integer64_le_minus_two", HLAinteger64LE(Integer64(-2)), HLAinteger64LE());
      add("unsigned_integer16_be", HLAunsignedInteger16BE(UnsignedInteger16(0xFFFE)), HLAunsignedInteger16BE());
      add("unsigned_integer16_le", HLAunsignedInteger16LE(UnsignedInteger16(0xFFFE)), HLAunsignedInteger16LE());
      add("unsigned_integer32_be", HLAunsignedInteger32BE(0xDEADBEEFu), HLAunsignedInteger32BE());
      add("unsigned_integer32_le", HLAunsignedInteger32LE(0xDEADBEEFu), HLAunsignedInteger32LE());
      add("unsigned_integer64_be", HLAunsignedInteger64BE(UnsignedInteger64(0xFEDCBA9876543210)),
          HLAunsignedInteger64BE());
      add("unsigned_integer64_le", HLAunsignedInteger64LE(UnsignedInteger64(0xFEDCBA9876543210)),
          HLAunsignedInteger64LE());
      add("unsigned_integer64_be_max", HLAunsignedInteger64BE(~UnsignedInteger64(0)), HLAunsignedInteger64BE());
      add("float32_be", HLAfloat32BE(-2.5f), HLAfloat32BE());
      add("float32_le", HLAfloat32LE(-2.5f), HLAfloat32LE());
      add("float32_le_nan_with_payload", decoded(HLAfloat32LE(), "2a 00 c0 7f"), HLAfloat32LE());
      add("float64_be", float64(-2.5), float64(0));
      add("float64_le", HLAfloat64LE(-2.5), HLAfloat64LE());
      add("float64_be_infinity", float64(std::numeric_limits<double>::infinity()), float64(0));
      add("float64_le_negative_zero", HLAfloat64LE(-0.0), HLAfloat64LE());
      add("float64_be_nan_with_payload", decoded(float64(0), "7f f8 00 00 00 00 00 2a"), float64(0));

      add("ascii_char", HLAASCIIchar('A'), HLAASCIIchar());
      add("ascii_char_above_7_bits", HLAASCIIchar('\xE9'), HLAASCIIchar());
      add("unicode_char", HLAunicodeChar(L'\u20AC'), HLAunicodeChar());
      add("byte", HLAbyte(Octet(7)), HLAbyte());
      add("boolean_false", boolean(false), boolean(true));
      add("boolean_true", boolean(true), boolean(false));
      add("ascii_string_empty", ascii(""), ascii("x"));
      add("ascii_string", ascii("HLA"), ascii(""));
      add("unicode_string_empty", unicode(L""), unicode(L"x"));
      add("unicode_string", unicode(L"H\u00E9"), unicode(L""));
      add("unicode_string_outside_the_bmp", unicode(L"a\U0001F600"), unicode(L""));
      add("unicode_string_with_byte_order_mark", unicode(L"\uFEFFx"), unicode(L""));
      add("opaque_data_empty", opaque(""), opaque("01"));
      add("opaque_data", opaque("01 02 03"), opaque(""));

      // The headers declare no class for the handles table 26 names: the encoded form of a handle in an
      // HLAopaqueData has the same octets.
      for (char const* handle : {"federate", "object_class", "interaction_class", "attribute", "parameter",
                                 "dimension", "transportation_type"}) {
         add(std::string(handle) + "_handle", opaque("00 00 00 07"), opaque(""));
      }
      add("object_instance_handle", opaque("01 02 03 04 05 06 07 08"), opaque(""));
      add("region_handle", opaque("01 02 03 04 05 06 07 08"), opaque(""));
      add("message_retraction_handle", opaque("aa bb cc"), opaque(""));
      add("federate_handle_without_value", opaque(""), opaque("01"));
      add("logical_time_integer", HLAlogicalTime(nullptr, FakeTime(5)), time(""));
      add("logical_time_float", time("3f f0 00 00 00 00 00 00"), time(""));
      add("logical_time_not_defined", time(""), time("01"));
      add("logical_time_interval_integer", HLAlogicalTimeInterval(nullptr, FakeInterval(-3)), interval(""));
      add("logical_time_interval_float", interval("3f e0 00 00 00 00 00 00"), interval(""));
      add("logical_time_interval_not_defined", interval(""), interval("01"));
      HLAfixedRecord const subscription = record(opaque(""), boolean(false));
      add("interaction_subscription_list",
          variableArray(subscription, record(opaque("00 00 00 09"), boolean(true)),
                        record(opaque("00 00 00 0a 0b"), boolean(false))),
          variableArray(subscription));

      add("fixed_array_integer16", fixedArray(int16(0), int16(1), int16(2), int16(3)), HLAfixedArray(int16(0), 3));
      add("fixed_array_example_4_14_10_4", fixedArray(pair(0, 0), pair(5, 0xAA), pair(6, 0xBB)),
          HLAfixedArray(pair(0, 0), 2));
      add("fixed_array_of_octets_empty", HLAfixedArray(octet(0), 0), HLAfixedArray(octet(1), 0));
      add("fixed_array_of_float64_empty", HLAfixedArray(float64(0), 0), HLAfixedArray(float64(1), 0));
      add("variable_array_integer64", variableArray(int64(0), int64(1), int64(2)), variableArray(int64(0)));
      add("variable_array_example_4_14_10_5", variableArray(float64(0), float64(1)), variableArray(float64(0)));
      add("variable_array_octets", variableArray(octet(0), octet(1), octet(2), octet(3)), octetArray());
      add("variable_array_integer16", variableArray(int16(0), int16(1), int16(2)), variableArray(int16(0)));
      add("variable_array_of_records", variableArray(pair(0, 0), pair(5, 0xAA), pair(6, 0xBB)),
          variableArray(pair(0, 0)));
      add("variable_array_of_variable_arrays",
          variableArray(octetArray(), variableArray(octet(0), octet(1)),
                        variableArray(octet(0), octet(2), octet(3))),
          variableArray(octetArray()));
      add("variable_array_of_strings", variableArray(unicode(L""), unicode(L"a"), unicode(L"bc")),
          variableArray(unicode(L"")));
      add("variable_array_of_ascii_strings", variableArray(ascii(""), ascii("abc"), ascii(""), ascii("d")),
          variableArray(ascii("")));
      add("variable_array_of_wide_arrays",
          variableArray(variableArray(int64(0)), variableArray(int64(0), int64(9)), variableArray(int64(0))),
          variableArray(variableArray(int64(0))));
      add("variable_array_integer64_empty", variableArray(int64(0)), variableArray(int64(0), int64(1)));
      add("variable_array_octets_empty", octetArray(), variableArray(octet(0), octet(1)));

      add("fixed_record_example_4_14_10_1", record(octet(0xAA), boolean(true), float64(1)),
          record(octet(0), boolean(false), float64(0)));
      add("fixed_record_example_4_14_10_1_reversed", record(float64(1), boolean(true), octet(0xAA)),
          record(float64(0), boolean(false), octet(0)));
      add("fixed_record_octet_then_integer32", record(octet(0xAA), int32(5)), record(octet(0), int32(0)));
      add("fixed_record_integer32_then_octet", pair(5, 0xAA), pair(0, 0));
      add("fixed_record_of_four_sizes", record(octet(1), int16(0x0203), octet(4), int64(5)),
          record(octet(0), int16(0), octet(0), int64(0)));
      add("fixed_record_empty", record(), record());
      add("fixed_record_nested",
          record(octet(1), record(int16(0x0203), float64(1)), variableArray(int16(0), int16(1), int16(2))),
          record(octet(0), record(int16(0), float64(0)), variableArray(int16(0))));
      HLAunsignedInteger16LE const small;
      add("fixed_record_of_many_datatypes",
          record(HLAfloat64LE(1.0),
                 variableArray(small, HLAunsignedInteger16LE(UnsignedInteger16(0x0102)),
                               HLAunsignedInteger16LE(UnsignedInteger16(0x0304))),
                 fixedArray(HLAfloat32BE(), HLAfloat32BE(1.0f), HLAfloat32BE(2.0f)), boolean(true),
                 opaque("09 08 07"), unicode(L"z")),
          record(HLAfloat64LE(), variableArray(small), HLAfixedArray(HLAfloat32BE(), 2), boolean(false), opaque(""),
                 unicode(L"")));
      add("fixed_record_empty_array_then_octet", record(variableArray(int64(0)), octet(7)),
          record(variableArray(int64(0)), octet(0)));
      add("fixed_record_array_then_octet", record(variableArray(int64(0), int64(9)), octet(7)),
          record(variableArray(int64(0)), octet(0)));
      add("fixed_record_octet_then_empty_array", record(octet(7), variableArray(float64(0))),
          record(octet(0), variableArray(float64(0), float64(1))));
      add("fixed_record_octet_empty_fixed_array_octet", record(octet(7), HLAfixedArray(float64(0), 0), octet(8)),
          record(octet(0), HLAfixedArray(float64(0), 0), octet(0)));

      add("variant_record_example_4_14_10_2_integer", example2(1, 0x01020304, 0, 0), example2(2, 0, 0, 0));
      add("variant_record_example_4_14_10_2_record", example2(2, 0, 0xAA, 0xBB), example2(1, 0, 0, 0));
      add("variant_record_small_alternative", mixed(1, 0x0102, 0), mixed(2, 0, 0));
      add("variant_record_big_alternative", mixed(2, 0, 1), mixed(1, 0, 0));
      add("variant_record_without_alternative", mixed(3, 0, 0), mixed(1, 0, 0));
      add("variant_record_then_octet", record(mixed(1, 0x0102, 0), octet(9)), record(mixed(2, 0, 0), octet(0)));
      add("variant_record_without_alternative_then_octet", record(mixed(3, 0, 0), octet(9)),
          record(mixed(2, 0, 0), octet(0)));
      add("variable_array_of_variant_records", variableArray(mixed(1, 0, 0), mixed(3, 0, 0), mixed(1, 5, 0)),
          variableArray(mixed(1, 0, 0)));
      add("variant_record_boolean_alternative", serverValue(0, true, 0, L""), serverValue(3, false, 0, L""));
      add("variant_record_integer_alternative", serverValue(3, false, 2, L""), serverValue(0, false, 0, L""));
      add("variant_record_string_alternative", serverValue(4, false, 0, L"Ab"), serverValue(0, false, 0, L""));
      add("variant_record_in_variant_record", holding<HLAvariantRecord>(int16(7), mixed(2, 0, 1)),
          holding<HLAvariantRecord>(int16(7), mixed(1, 0, 0)));
      add("variant_record_without_alternative_in_variant_record",
          holding<HLAvariantRecord>(int16(7), mixed(3, 0, 0)), holding<HLAvariantRecord>(int16(7), mixed(1, 0, 0)));
      add("variant_record_with_wide_discriminant", holding<HLAvariantRecord>(float64(0), octet(5)),
          holding<HLAvariantRecord>(float64(0), octet(0)));

      add("extendable_example_4_14_10_3_float", example3(1, 1.0f, 0, 0), example3(2, 0, 0, 0));
      add("extendable_example_4_14_10_3_record", example3(2, 0, 0xAA, 0xBB), example3(1, 0, 0, 0));
      add("extendable_boolean_alternative", garnish(1, true, 0), garnish(2, false, 0));
      add("extendable_integer_alternative", garnish(2, false, 3), garnish(1, false, 0));
      add("extendable_wide_alternative", shapes(5, 1, L""), shapes(4, 0, L""));
      add("extendable_without_alternative", shapes(7, 0, L""), shapes(4, 0, L""));
      add("extendable_string_alternative", shapes(4, 0, L"ab"), shapes(5, 0, L""));
      add("extendable_wide_discriminant", wideDiscriminant(1, 7), wideDiscriminant(2, 0));
      add("extendable_wide_discriminant_without_alternative", wideDiscriminant(2, 0), wideDiscriminant(1, 0));
      add("extendable_in_record", record(octet(4), garnish(2, false, 3), octet(9)),
          record(octet(0), garnish(1, false, 0), octet(0)));
      add("extendable_wide_discriminant_without_alternative_then_octet",
          record(wideDiscriminant(2, 0), octet(9)), record(wideDiscriminant(1, 0), octet(0)));
      add("variable_array_of_extendable",
          variableArray(garnish(1, false, 0), garnish(1, false, 0), garnish(2, false, 3)),
          variableArray(garnish(1, false, 0)));
      add("extendable_record_alternative",
          holding<HLAextendableVariantRecord>(octet(1), record(octet(0xAA), int64(5))),
          holding<HLAextendableVariantRecord>(octet(1), record(octet(0), int64(0))));
      add("extendable_in_extendable", holding<HLAextendableVariantRecord>(octet(9), garnish(2, false, 3)),
          holding<HLAextendableVariantRecord>(octet(9), garnish(1, false, 0)));
      add("extendable_in_variant_record", holding<HLAvariantRecord>(octet(9), garnish(2, false, 3)),
          holding<HLAvariantRecord>(octet(9), garnish(1, false, 0)));
      add("extendable_octets_passed_on", decoded(shapes(5, 0, L""), "07 00 00 00 00 00 00 02 01 02"),
          shapes(5, 0, L""));
      return all;
   }

   // A length of 0 with fewer octets than its padding after it ends a record (4.14.10.3): these prefixes are
   // whole values.
   std::vector<std::size_t> wholePrefixes(std::string const& name)
   {
      if (name == "extendable_wide_discriminant_without_alternative") {
         return {12, 13, 14, 15};
      }
      if (name == "extendable_wide_discriminant_without_alternative_then_octet") {
         return {13, 14, 15};
      }
      return {};
   }
}

TEST_CASE("the C++ elements encode what the Rust crate encodes")
{
   Counterparts const all = counterparts();
   std::set<std::string> seen;
   for (Vector const& vector : readVectors()) {
      CAPTURE(vector.name);
      CHECK(seen.insert(vector.name).second);
      Counterparts::const_iterator const found = all.find(vector.name);
      REQUIRE(found != all.end());
      Counterpart const& counterpart = found->second;
      CHECK(hex(counterpart.blank->encode()) != (vector.octets.empty() ? "none" : vector.octets));
      checkEncoding(*counterpart.element, *counterpart.blank, vector.boundary, vector.octets,
                    wholePrefixes(vector.name));
   }
   CHECK(seen.size() == all.size());
   CHECK(seen.size() == 117);
}

TEST_CASE("a vector that is changed is decoded or refused, and what is decoded encodes back")
{
   Counterparts const all = counterparts();
   int taken = 0;
   int refused = 0;
   for (Vector const& vector : readVectors()) {
      CAPTURE(vector.name);
      Octets const original = octets(vector.octets);
      for (std::size_t i = 0; i < original.size(); ++i) {
         for (int value : {0, 1, 2, 3, 4, 7, 8, 0x7F, 0x80, 0xFE, 0xFF}) {
            Octets changed = original;
            changed[i] = static_cast<Octet>(value);
            Element const element = all.at(vector.name).blank->clone();
            if (!decodes(*element, changed)) {
               ++refused;
               continue;
            }
            ++taken;
            std::string const encoding = hex(element->encode());
            Element const again = all.at(vector.name).blank->clone();
            REQUIRE(decodes(*again, octets(encoding)));
            REQUIRE(hex(again->encode()) == encoding);
         }
      }
   }
   CHECK(taken > 1000);
   CHECK(refused > 1000);
}
