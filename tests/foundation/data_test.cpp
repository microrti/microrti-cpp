// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include <doctest.h>

#include <cstdint>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include <RTI/VariableLengthData.h>

#include "foundation/data.h"

using rti1516_2025::VariableLengthData;
using rti1516_2025::VariableLengthDataFriend;

namespace
{
   std::string content(VariableLengthData const& data)
   {
      return data.size() == 0 ? std::string() : std::string(static_cast<char const*>(data.data()), data.size());
   }

   int released = 0;
   void* releasedPointer = nullptr;

   void release(void* data)
   {
      ++released;
      releasedPointer = data;
   }
}

TEST_CASE("new data is empty")
{
   VariableLengthData const data;
   CHECK(data.size() == 0);
}

TEST_CASE("the constructor and setData copy the octets")
{
   char buffer[] = "abc";
   VariableLengthData data(buffer, 3);
   buffer[0] = 'x';
   CHECK(content(data) == "abc");
   data.setData(buffer, 2);
   buffer[0] = 'y';
   CHECK(content(data) == "xb");
   data.setData(nullptr, 0);
   CHECK(data.size() == 0);
}

TEST_CASE("setData accepts a part of the present octets")
{
   VariableLengthData data("abcdef", 6);
   data.setData(static_cast<char const*>(data.data()) + 2, 3);
   CHECK(content(data) == "cde");
}

TEST_CASE("few octets and many of them")
{
   std::string const many("0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ", 62);
   for (std::size_t const before : {0, 1, 31, 32, 33, 62}) {
      for (std::size_t const after : {0, 1, 31, 32, 33, 62}) {
         CAPTURE(before);
         CAPTURE(after);
         VariableLengthData data(many.data(), before);
         CHECK(content(data) == many.substr(0, before));
         VariableLengthData const copy(data);
         data.setData(many.data(), after);
         CHECK(content(data) == many.substr(0, after));
         CHECK(content(copy) == many.substr(0, before));
         if (after < before) {
            // The end of the present octets.
            VariableLengthData part(copy);
            part.setData(static_cast<char const*>(part.data()) + (before - after), after);
            CHECK(content(part) == many.substr(before - after, after));
         }
         std::string lent("lent");
         data.setDataPointer(&lent[0], lent.size());
         CHECK(data.data() == lent.data());
         CHECK(content(data) == "lent");
         data = copy;
         CHECK(content(data) == many.substr(0, before));
         CHECK(lent == "lent");
      }
   }
}

TEST_CASE("the octets are placed for any type")
{
   for (std::size_t const size : {1, 8, 32, 33, 1000}) {
      std::string const octets(size, 'x');
      VariableLengthData const data(octets.data(), octets.size());
      CHECK(reinterpret_cast<std::uintptr_t>(data.data()) % alignof(double) == 0);
   }
}

TEST_CASE("octets given by the library are kept, not copied")
{
   std::vector<char> octets(1000, 'x');
   char const* const place = octets.data();
   VariableLengthData data("abc", 3);
   CHECK(VariableLengthDataFriend::vector(data) == nullptr);
   VariableLengthDataFriend::give(data, std::move(octets));
   CHECK(data.data() == place);
   CHECK(data.size() == 1000);
   REQUIRE(VariableLengthDataFriend::vector(data) != nullptr);
   CHECK(VariableLengthDataFriend::vector(data)->data() == place);
   char lent[] = "lent";
   data.setDataPointer(lent, 4);
   CHECK(VariableLengthDataFriend::vector(data) == nullptr);
   VariableLengthDataFriend::give(data, std::vector<char>{'a', 'b'});
   CHECK(content(data) == "ab");
   VariableLengthDataFriend::give(data, std::vector<char>());
   CHECK(data.size() == 0);
   CHECK(VariableLengthDataFriend::vector(data) == nullptr);
}

TEST_CASE("a copy has octets of its own")
{
   char buffer[] = "abc";
   VariableLengthData lent;
   lent.setDataPointer(buffer, 3);
   CHECK(lent.data() == buffer);
   VariableLengthData const copy(lent);
   VariableLengthData assigned("zz", 2);
   assigned = lent;
   buffer[0] = 'x';
   CHECK(content(lent) == "xbc");
   CHECK(content(copy) == "abc");
   CHECK(content(assigned) == "abc");
   VariableLengthData const& self = assigned;
   assigned = self;
   CHECK(content(assigned) == "abc");
}

TEST_CASE("data given with a deletion function is released once")
{
   released = 0;
   char buffer[] = "abc";
   {
      VariableLengthData data;
      data.takeDataPointer(buffer, 3, &release);
      CHECK(data.data() == buffer);
      VariableLengthData const copy(data);
      CHECK(copy.data() != buffer);
      CHECK(released == 0);
      data.setData("z", 1);
      CHECK(released == 1);
      CHECK(releasedPointer == buffer);
      CHECK(content(data) == "z");
      data.takeDataPointer(buffer, 2, &release);
   }
   CHECK(released == 2);
}

TEST_CASE("data given without a deletion function comes from new[]")
{
   VariableLengthData data;
   char* given = new char[4];
   std::memcpy(given, "wxyz", 4);
   data.takeDataPointer(given, 4);
   CHECK(content(data) == "wxyz");
}
