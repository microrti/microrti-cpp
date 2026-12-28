// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include "core/handles.h"

#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <type_traits>
#include <vector>

#include <RTI/Exception.h>
#include <RTI/VariableLengthData.h>

#include "core/conveyed_region.h"
#include "doctest.h"

using namespace microrti::internal;
using namespace rti1516_2025;

namespace
{
   template <class H>
   H make(std::string const& octets)
   {
      return makeHandle<H>(Octets(octets));
   }

   std::string string(VariableLengthData const& data)
   {
      return std::string(static_cast<char const*>(data.data()), data.size());
   }
}

#define HANDLE_TYPES                                                                                             \
   FederateHandle, ObjectClassHandle, InteractionClassHandle, ObjectInstanceHandle, AttributeHandle,             \
      ParameterHandle, DimensionHandle, MessageRetractionHandle, RegionHandle, TransportationTypeHandle

TEST_CASE_TEMPLATE("an invalid handle", H, HANDLE_TYPES)
{
   H const none;
   H const same = make<H>("");
   CHECK_FALSE(none.isValid());
   CHECK_FALSE(same.isValid());
   CHECK(none == same);
   CHECK_FALSE(none != same);
   CHECK_FALSE(none < same);
   CHECK(none.hash() == same.hash());
   CHECK(none.encodedLength() == 0);
   CHECK(none.encode().size() == 0);
   H const some = make<H>(std::string("\0", 1));
   CHECK(some.isValid());
   CHECK(none != some);
   CHECK(none < some);
   CHECK_FALSE(some < none);
}

TEST_CASE_TEMPLATE("equality and order are those of the octets", H, HANDLE_TYPES)
{
   // In ascending order. The octets above 0x7F must not be taken for negative ones.
   std::vector<std::string> const octets = {"", std::string("\0", 1), std::string("\0\0", 2), "\x01", "\x01\x02",
                                            "\x7F", "\x80", "\xFF", "\xFF\x01"};
   for (std::size_t i = 0; i < octets.size(); ++i) {
      for (std::size_t j = 0; j < octets.size(); ++j) {
         CAPTURE(i);
         CAPTURE(j);
         H const left = make<H>(octets[i]);
         H const right = make<H>(octets[j]);
         CHECK((left == right) == (i == j));
         CHECK((left != right) == (i != j));
         CHECK((left < right) == (i < j));
         if (i == j) {
            CHECK(left.hash() == right.hash());
         }
      }
   }
   // Not all the same, or a hash table would be a list.
   std::set<long> hashes;
   for (int i = 0; i < 100; ++i) {
      hashes.insert(make<H>("handle " + std::to_string(i)).hash());
   }
   CHECK(hashes.size() > 90);
}

TEST_CASE_TEMPLATE("copies, assignments and destruction", H, HANDLE_TYPES)
{
   std::string const octets("abc");
   H copy;
   {
      H const original = make<H>(octets);
      copy = original;
      H const second(original);
      CHECK(second == original);
      CHECK(string(second.encode()) == octets);
   }
   CHECK(string(copy.encode()) == octets);
   H& itself = copy;
   copy = itself;
   CHECK(string(copy.encode()) == octets);
   copy = make<H>("other");
   CHECK(string(copy.encode()) == "other");
   copy = H();
   CHECK_FALSE(copy.isValid());
}

TEST_CASE_TEMPLATE("the three ways to encode", H, HANDLE_TYPES)
{
   std::string const octets("\x01\0\xFF", 3);
   H const handle = make<H>(octets);
   CHECK(handle.encodedLength() == 3);
   CHECK(string(handle.encode()) == octets);

   VariableLengthData data("something longer", 16);
   handle.encode(data);
   CHECK(string(data) == octets);

   char buffer[5] = {'.', '.', '.', '.', '.'};
   CHECK(handle.encode(buffer, 5) == 3);
   CHECK(std::string(buffer, 5) == octets + "..");
   CHECK(handle.encode(buffer, 3) == 3);
   buffer[0] = '.';
   CHECK_THROWS_AS(handle.encode(buffer, 2), CouldNotEncode);
   CHECK(buffer[0] == '.');
   CHECK_THROWS_AS(handle.encode(nullptr, 3), CouldNotEncode);
}

TEST_CASE("the text of a handle names its kind and its octets")
{
#define CHECK_TEXT(Kind)                                          \
   CHECK(Kind().toString() == L## #Kind L"(invalid)");            \
   CHECK(make<Kind>("\x0F\xA0").toString() == L## #Kind L"(0fa0)"); \
   {                                                              \
      std::wostringstream stream;                                 \
      stream << make<Kind>("\x01");                               \
      CHECK(stream.str() == L## #Kind L"(01)");                   \
   }
   MICRORTI_HANDLES(CHECK_TEXT)
#undef CHECK_TEXT
}

TEST_CASE("handles of different kinds do not mix")
{
   CHECK_FALSE(std::is_convertible<AttributeHandle, ParameterHandle>::value);
   CHECK_FALSE(std::is_constructible<ObjectClassHandle, InteractionClassHandle>::value);
}

TEST_CASE("the copies of a handle are shared by several threads")
{
   // The leak and thread checkers of the build with sanitizers look at the count of owners.
   FederateHandle const shared = make<FederateHandle>("shared");
   std::vector<std::thread> threads;
   std::atomic<int> wrong{0};
   for (int t = 0; t < 4; ++t) {
      threads.emplace_back([&] {
         for (int i = 0; i < 20000; ++i) {
            FederateHandle const mine(shared);
            FederateHandle other;
            other = mine;
            if (other != shared) {
               ++wrong;
            }
         }
      });
   }
   for (std::thread& thread : threads) {
      thread.join();
   }
   CHECK(wrong == 0);
   CHECK(string(shared.encode()) == "shared");
}

TEST_CASE("a conveyed region holds its ranges")
{
   DimensionHandle const x = make<DimensionHandle>("x");
   DimensionHandle const y = make<DimensionHandle>("y");
   ConveyedRanges ranges;
   ranges[y] = RangeBounds(0, 0xFFFFFFFF);
   ranges[x] = RangeBounds(3, 7);
   RegionHandle const region = makeConveyedRegion(ranges);
   REQUIRE(region.isValid());
   CHECK(isConveyedRegion(octetsOf(region)));
   CHECK(conveyedDimensions(region) == DimensionHandleSet{x, y});
   CHECK(conveyedRangeBounds(region, x).getLowerBound() == 3);
   CHECK(conveyedRangeBounds(region, x).getUpperBound() == 7);
   CHECK(conveyedRangeBounds(region, y).getUpperBound() == 0xFFFFFFFF);
   CHECK_THROWS_AS(conveyedRangeBounds(region, make<DimensionHandle>("z")), RegionDoesNotContainSpecifiedDimension);
   CHECK(region.toString() ==
         L"RegionHandle(conveyed DimensionHandle(78)=[3, 7) DimensionHandle(79)=[0, 4294967295))");
   // Equal ranges make equal handles, whatever the order they came in.
   ConveyedRanges again;
   again[x] = RangeBounds(3, 7);
   again[y] = RangeBounds(0, 0xFFFFFFFF);
   CHECK(makeConveyedRegion(again) == region);
   // Without a range: still a valid handle.
   RegionHandle const empty = makeConveyedRegion(ConveyedRanges());
   CHECK(empty.isValid());
   CHECK(conveyedDimensions(empty).empty());

   CHECK_FALSE(isConveyedRegion(octetsOf(make<RegionHandle>("12345678"))));
   CHECK_FALSE(isConveyedRegion(Octets()));
}

TEST_CASE("the octets of a conveyed region are read with care")
{
   ConveyedRanges ranges;
   ranges[make<DimensionHandle>("dimension")] = RangeBounds(1, 2);
   std::string const whole = string(makeConveyedRegion(ranges).encode());
   CHECK_NOTHROW(conveyedRanges(Octets(whole)));
   for (std::size_t length = 0; length < whole.size(); ++length) {
      CAPTURE(length);
      std::string const cut = whole.substr(0, length);
      CHECK_THROWS_AS(conveyedRanges(Octets(cut)), CouldNotDecode);
   }
   CHECK_THROWS_AS(conveyedRanges(Octets(whole + "x")), CouldNotDecode);
   // A malformed one is no region for the services that read it.
   RegionHandle const malformed = make<RegionHandle>(whole + "x");
   CHECK_THROWS_AS(conveyedDimensions(malformed), InvalidRegion);
   CHECK(malformed.toString() == L"RegionHandle(conveyed, malformed)");
}

TEST_CASE("a region whose dimension has the octets of a region is written without going into it")
{
   // As another federate may send it in a value, nested as deep as it likes: here a hundred thousand times.
   auto const number = [](std::size_t value) {
      std::string octets;
      for (int shift = 24; shift >= 0; shift -= 8) {
         octets += static_cast<char>(static_cast<unsigned char>(value >> shift));
      }
      return octets;
   };
   std::string const magic = "MicroRTI/conveyed-region/1:";
   std::size_t const levels = 100000;
   std::size_t const each = magic.size() + 16;
   std::string octets;
   for (std::size_t level = 1; level <= levels; ++level) {
      octets += magic + number(1) + number(each * (levels - level) + 1);
   }
   octets += "x";
   for (std::size_t level = 0; level < levels; ++level) {
      octets += number(3) + number(7);
   }
   RegionHandle const region = make<RegionHandle>(octets);
   DimensionHandleSet const dimensions = conveyedDimensions(region);
   REQUIRE(dimensions.size() == 1);
   std::wstring const inner = dimensions.begin()->toString();
   CHECK(inner.compare(0, 24, L"DimensionHandle(4d696372") == 0);
   CHECK(inner.size() == 2 * dimensions.begin()->encodedLength() + 17);
   CHECK(region.toString() == L"RegionHandle(conveyed " + inner + L"=[3, 7))");
}
