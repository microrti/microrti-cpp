// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The messages of datatypes.proto the services and the callbacks are made of. The octets are written by hand
// here, not by the writer under test.

#include "core/codec.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "core/conveyed_region.h"
#include "doctest.h"

using namespace microrti::internal;
using namespace rti1516_2025;

namespace
{
   std::string bytes(Writer const& writer)
   {
      Octets const content = writer.content();
      return std::string(reinterpret_cast<char const*>(content.data), content.size);
   }

   std::string string(VariableLengthData const& data)
   {
      return std::string(static_cast<char const*>(data.data()), data.size());
   }

   VariableLengthData dataOf(Octets octets)
   {
      return VariableLengthData(octets.data, octets.size);
   }

   // A field of a message: its number and content, for short contents.
   std::string field(int number, std::string const& content)
   {
      return std::string(1, static_cast<char>(number << 3 | 2)) + static_cast<char>(content.size()) + content;
   }

   std::string number(int field, int value)
   {
      return std::string(1, static_cast<char>(field << 3)) + static_cast<char>(value);
   }

   template <class H>
   H make(std::string const& octets)
   {
      return makeHandle<H>(Octets(octets));
   }

   Reader read(std::string const& message)
   {
      return Reader{Octets(message)};
   }
}

TEST_CASE("handles, sets and maps")
{
   Writer writer;
   writeHandle(writer, 1, make<FederateHandle>("F"));
   writeHandle(writer, 2, FederateHandle());
   writeHandleSet(writer, 3, AttributeHandleSet{make<AttributeHandle>("b"), make<AttributeHandle>("a")});
   writeHandleSet(writer, 4, AttributeHandleSet());
   ParameterHandleValueMap values;
   values[make<ParameterHandle>("p")] = VariableLengthData("value", 5);
   values[make<ParameterHandle>("q")] = VariableLengthData();
   writeHandleValueMap(writer, 5, values);
   std::string const p = field(1, field(1, field(1, "p")) + field(2, "value"));
   std::string const q = field(1, field(1, field(1, "q")));
   CHECK(bytes(writer) == field(1, field(1, "F")) + field(2, "") +
                             field(3, field(1, field(1, "a")) + field(1, field(1, "b"))) + field(4, "") +
                             field(5, p + q));

   std::string const map = p + field(9, "unknown") + q;
   ParameterHandleValueMap const back = readHandleValueMap<ParameterHandleValueMap>(read(map));
   REQUIRE(back.size() == 2);
   CHECK(string(back.at(make<ParameterHandle>("p"))) == "value");
   CHECK(back.at(make<ParameterHandle>("q")).size() == 0);

   // The last value of a handle counts.
   std::string const again = field(1, field(1, field(1, "p")) + field(2, "other"));
   ParameterHandleValueMap const last = readHandleValueMap<ParameterHandleValueMap>(read(p + again));
   REQUIRE(last.size() == 1);
   CHECK(string(last.at(make<ParameterHandle>("p"))) == "other");

   std::string const set = field(1, field(1, "z")) + field(1, field(1, "y")) + number(3, 1);
   CHECK(readHandleSet<FederateHandleSet>(read(set)) ==
         FederateHandleSet{make<FederateHandle>("y"), make<FederateHandle>("z")});
}

TEST_CASE("received values are placed for any type, wherever they were in the message")
{
   std::string message;
   for (std::size_t length = 1; length <= 8; ++length) {
      message += field(1, field(1, field(1, std::string(length, 'h'))) + field(2, std::string(40, 'v')));
   }
   ParameterHandleValueMap const values = readHandleValueMap<ParameterHandleValueMap>(read(message));
   REQUIRE(values.size() == 8);
   for (auto const& value : values) {
      CHECK(string(value.second) == std::string(40, 'v'));
      CHECK(reinterpret_cast<std::uintptr_t>(value.second.data()) % alignof(double) == 0);
   }
}

TEST_CASE("a large received value is lent where any type may lie, and copied elsewhere")
{
   std::size_t const size = LENT_FROM;
   alignas(std::max_align_t) unsigned char place[2 * LENT_FROM];
   for (std::size_t offset = 0; offset < 2 * alignof(std::max_align_t); ++offset) {
      CAPTURE(offset);
      std::memset(place, 'v', sizeof place);
      VariableLengthData data;
      receive(data, Octets(place + offset, size));
      REQUIRE(data.size() == size);
      CHECK((data.data() == place + offset) == (offset % alignof(std::max_align_t) == 0));
      CHECK(reinterpret_cast<std::uintptr_t>(data.data()) % alignof(std::max_align_t) == 0);
      // What the federate keeps is its own.
      VariableLengthData const kept(data);
      VariableLengthData assigned;
      assigned = data;
      std::memset(place, 'x', sizeof place);
      CHECK(string(kept) == std::string(size, 'v'));
      CHECK(string(assigned) == std::string(size, 'v'));
   }
   VariableLengthData small;
   receive(small, Octets(place, size - 1));
   CHECK(small.data() != place);
   CHECK(small.size() == size - 1);
}

TEST_CASE("the values of a map cross in pieces")
{
   ParameterHandleValueMap values;
   std::string const large(LENT_FROM, 'l');
   std::string const small(LENT_FROM - 1, 's');
   values[make<ParameterHandle>("a")] = VariableLengthData(large.data(), large.size());
   values[make<ParameterHandle>("b")] = VariableLengthData(small.data(), small.size());
   values[make<ParameterHandle>("c")] = VariableLengthData(large.data(), large.size());
   values[make<ParameterHandle>("d")] = VariableLengthData();
   Writer writer;
   writeHandleValueMap(writer, 5, values);
   std::vector<mrti_bytes> const pieces = writer.pieces();
   REQUIRE(pieces.size() == 5);
   CHECK(pieces[1].data == values[make<ParameterHandle>("a")].data());
   CHECK(pieces[3].data == values[make<ParameterHandle>("c")].data());
   Reader reader(pieces.data(), pieces.size());
   REQUIRE(reader.next() == 5);
   ParameterHandleValueMap const back = readHandleValueMap<ParameterHandleValueMap>(reader.message());
   CHECK(reader.next() == 0);
   REQUIRE(back.size() == 4);
   for (auto const& value : values) {
      CHECK(string(back.at(value.first)) == string(value.second));
   }
}

TEST_CASE("attributes with their regions")
{
   AttributeHandleSetRegionHandleSetPairVector pairs;
   pairs.emplace_back(AttributeHandleSet{make<AttributeHandle>("a")},
                      RegionHandleSet{make<RegionHandle>("r"), make<RegionHandle>("s")});
   pairs.emplace_back(AttributeHandleSet(), RegionHandleSet());
   Writer writer;
   writeRegionPairs(writer, 1, pairs);
   std::string const first =
      field(1, field(1, field(1, "a"))) + field(2, field(1, field(1, "r")) + field(1, field(1, "s")));
   CHECK(bytes(writer) == field(1, field(1, first) + field(1, field(1, "") + field(2, ""))));
}

TEST_CASE("texts of a repeated field are all written, empty ones too")
{
   Writer writer;
   writeTexts(writer, 1, std::set<std::wstring>{L"", L"b", L"a"});
   CHECK(bytes(writer) == field(1, "") + field(1, "a") + field(1, "b"));
}

TEST_CASE("range bounds")
{
   Writer writer;
   writeRangeBounds(writer, 1, RangeBounds(1, 2));
   CHECK(bytes(writer) == field(1, number(1, 1) + number(2, 2)));
   CHECK(fitsTheProtocol(RangeBounds(0, 0xFFFFFFFF)));
   std::string const message = number(1, 5) + number(2, 6) + number(3, 7);
   RangeBounds const bounds = readRangeBounds(read(message));
   CHECK(bounds.getLowerBound() == 5);
   CHECK(bounds.getUpperBound() == 6);
   CHECK(describe(bounds) == L"[5, 6)");
   if (sizeof(unsigned long) > 4) {
      // A range that is invalid for any dimension stands for the bounds that do not fit.
      unsigned long const tooGreat = static_cast<unsigned long>(0x100000000ULL);
      for (RangeBounds const& unfit : {RangeBounds(0, tooGreat), RangeBounds(tooGreat, 1)}) {
         CHECK_FALSE(fitsTheProtocol(unfit));
         Writer other;
         writeRangeBounds(other, 1, unfit);
         CHECK(bytes(other) == field(1, "\x08\xFF\xFF\xFF\xFF\x0F"));
      }
   }
}

TEST_CASE("conveyed regions")
{
   std::string const range = field(1, field(1, field(1, "d")) + field(2, number(1, 3) + number(2, 4)));
   std::string const message = field(1, range) + field(1, "");
   RegionHandleSet const regions = readConveyedRegions(read(message));
   REQUIRE(regions.size() == 2);
   int withRanges = 0;
   for (RegionHandle const& region : regions) {
      if (conveyedDimensions(region).empty()) {
         continue;
      }
      ++withRanges;
      RangeBounds const bounds = conveyedRangeBounds(region, make<DimensionHandle>("d"));
      CHECK(bounds.getLowerBound() == 3);
      CHECK(bounds.getUpperBound() == 4);
   }
   CHECK(withRanges == 1);
}

TEST_CASE("the reports of federation executions and members")
{
   std::string const message = field(1, field(1, "Exercise") + field(2, "HLAinteger64Time")) + field(1, "");
   FederationExecutionInformationVector const executions = readFederationExecutions(read(message));
   REQUIRE(executions.size() == 2);
   CHECK(executions[0].federationExecutionName == L"Exercise");
   CHECK(executions[0].logicalTimeImplementationName == L"HLAinteger64Time");
   CHECK(executions[1].federationExecutionName.empty());
   FederationExecutionMemberInformationVector const members = readFederationExecutionMembers(read(message));
   REQUIRE(members.size() == 2);
   CHECK(members[0].federateName == L"Exercise");
   CHECK(members[0].federateType == L"HLAinteger64Time");
}

TEST_CASE("the statuses of a save and of a restore")
{
   std::string const saves = field(1, field(1, field(1, "F")) + number(2, 3)) + field(1, field(1, field(1, "G")));
   FederateHandleSaveStatusPairVector const save = readSaveStatuses(read(saves));
   REQUIRE(save.size() == 2);
   CHECK(save[0].first == make<FederateHandle>("F"));
   CHECK(save[0].second == FEDERATE_WAITING_FOR_FEDERATION_TO_SAVE);
   CHECK(save[1].second == NO_SAVE_IN_PROGRESS);

   std::string const restores =
      field(1, field(1, field(1, "F")) + field(2, field(1, "G")) + number(3, 4)) + field(1, "");
   FederateRestoreStatusVector const restore = readRestoreStatuses(read(restores));
   REQUIRE(restore.size() == 2);
   CHECK(restore[0].preRestoreHandle == make<FederateHandle>("F"));
   CHECK(restore[0].postRestoreHandle == make<FederateHandle>("G"));
   CHECK(restore[0].status == FEDERATE_RESTORING);
   CHECK(restore[1].status == NO_RESTORE_IN_PROGRESS);
   CHECK_FALSE(restore[1].preRestoreHandle.isValid());

   // A status the API does not have is not passed for another one.
   std::string const unknown = field(1, number(2, 99));
   CHECK_THROWS_AS(readSaveStatuses(read(unknown)), WireError);
   std::string const unknownRestore = field(1, number(3, 99));
   CHECK_THROWS_AS(readRestoreStatuses(read(unknownRestore)), WireError);
}

TEST_CASE("the result of Connect")
{
   std::string const message = number(1, 1) + number(2, 1) + number(3, 1) + field(4, "why");
   ConfigurationResult const result = readConfigurationResult(read(message));
   CHECK(result.configurationUsed);
   CHECK(result.addressUsed);
   CHECK(result.additionalSettingsResult == SETTINGS_FAILED_TO_PARSE);
   CHECK(result.message == L"why");
   ConfigurationResult const nothing = readConfigurationResult(read(""));
   CHECK_FALSE(nothing.configurationUsed);
   CHECK_FALSE(nothing.addressUsed);
   CHECK(nothing.additionalSettingsResult == SETTINGS_IGNORED);
}

TEST_CASE("the results of services")
{
   std::string const one = number(1, 1);
   CHECK(resultBoolean(read(one)));
   CHECK_FALSE(resultBoolean(read("")));
   CHECK(resultUint32(read(one)) == 1);
   CHECK(resultNumber(read(one)) == 1);
   std::string const text = field(1, "name");
   CHECK(resultText(read(text)) == L"name");
   std::string const real("\x09\0\0\0\0\0\0\xF8\x3F", 9);
   CHECK(resultFloat64(read(real)) == 1.5);
   CHECK(string(dataOf(readData(resultMessage(read(field(1, field(1, "x"))))))) == "x");
   CHECK_THROWS_AS(resultMessage(read(number(2, 1))), WireError);
}

TEST_CASE("the retraction handle of a message")
{
   std::string const valid = number(1, 1) + field(2, field(1, "m"));
   CHECK(readMessageRetraction(read(valid)) == make<MessageRetractionHandle>("m"));
   // Not valid: the handle does not count, whatever it holds.
   std::string const notValid = field(2, field(1, "m"));
   CHECK_FALSE(readMessageRetraction(read(notValid)).isValid());
   CHECK_FALSE(readMessageRetraction(read("")).isValid());
   CHECK_THROWS_AS(readMessageRetraction(read(number(1, 1))), WireError);
}

TEST_CASE("the answer to a query of a time")
{
   Octets time;
   std::string const valid = number(1, 1) + field(2, field(1, "12345678"));
   CHECK(readTimeQuery(read(valid), time));
   CHECK(string(dataOf(time)) == "12345678");
   Octets untouched;
   CHECK_FALSE(readTimeQuery(read(""), untouched));
   CHECK(untouched.size == 0);
   CHECK_THROWS_AS(readTimeQuery(read(number(1, 1)), untouched), WireError);
}
