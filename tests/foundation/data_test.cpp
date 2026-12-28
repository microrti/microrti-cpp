// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include <doctest.h>

#include <cstring>
#include <string>

#include <RTI/VariableLengthData.h>

using rti1516_2025::VariableLengthData;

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
