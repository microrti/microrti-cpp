// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// HLAopaqueData: octets of its own, or in a buffer of the caller.

#include <cstring>
#include <memory>

#include <RTI/encoding/HLAopaqueData.h>

#include "checks.h"

using namespace encoding_tests;

namespace
{
   HLAopaqueData opaque(std::string const& hex)
   {
      Octets const content = octets(hex);
      return HLAopaqueData(content.data(), content.size());
   }

   std::string content(HLAopaqueData const& element)
   {
      return element.dataLength() == 0 ? std::string()
                                       : hex(Octets(element.get(), element.get() + element.dataLength()));
   }
}

TEST_CASE("opaque data is a count and the octets")
{
   HLAopaqueData blank = opaque("ff");
   checkEncoding(opaque("01 02 03"), blank, 4, "00 00 00 03 01 02 03");
   CHECK(content(blank) == "01 02 03");
   checkEncoding(HLAopaqueData(), blank, 4, "00 00 00 00");
   CHECK(blank.dataLength() == 0);
   CHECK_FALSE(blank.isSameTypeAs(HLAASCIIstring()));
}

TEST_CASE("large opaque data, from octets the data object owns or was lent")
{
   Octets const content(100000, 'x');
   HLAopaqueData const sent(content.data(), content.size());
   VariableLengthData const encoded = sent.encode();
   CHECK(encoded.size() == 4 + content.size());

   Octets around(1, '!');
   sent.encodeInto(around);
   VariableLengthData lent;
   lent.setDataPointer(around.data() + 1, around.size() - 1);
   for (VariableLengthData const* data : {&encoded, &static_cast<VariableLengthData const&>(lent)}) {
      HLAopaqueData received;
      received.decode(*data);
      REQUIRE(received.dataLength() == content.size());
      CHECK(std::memcmp(received.get(), content.data(), content.size()) == 0);
      CHECK(data->size() == 4 + content.size());
   }
}

TEST_CASE("opaque data keeps octets of its own")
{
   char source[] = "abc";
   HLAopaqueData element(source, 3);
   source[0] = 'x';
   CHECK(content(element) == "61 62 63");
   CHECK(element.bufferLength() == 3);
   CHECK(&element.set(source, 2) == &element);
   source[0] = 'y';
   CHECK(content(element) == "78 62");
   HLAopaqueData const copy(element);
   element.set("z", 1);
   CHECK(content(copy) == "78 62");
   CHECK(content(element) == "7a");
   element.set(nullptr, 0);
   CHECK(element.dataLength() == 0);
   CHECK_THROWS_AS(element.set(nullptr, 1), EncoderException);
   CHECK_THROWS_AS(HLAopaqueData(static_cast<Octet const*>(nullptr), 1), EncoderException);
}

TEST_CASE("opaque data can be set to a part of itself")
{
   HLAopaqueData element = opaque("01 02 03 04 05");
   element.set(element.get() + 1, 3);
   CHECK(content(element) == "02 03 04");
   char buffer[] = "abcdef";
   char* pointer = buffer;
   HLAopaqueData lent(&pointer, 6, 6);
   lent.set(lent.get() + 1, 4);
   CHECK(std::string(buffer, 6) == "bcdeef");
}

TEST_CASE("opaque data in the memory of the caller")
{
   // The buffer has exactly its size, so that a sanitizer sees one octet too many.
   std::unique_ptr<char[]> buffer(new char[4]);
   std::memcpy(buffer.get(), "abcd", 4);
   char* pointer = buffer.get();
   HLAopaqueData element(&pointer, 4, 2);
   CHECK(element.bufferLength() == 4);
   CHECK(element.dataLength() == 2);
   CHECK(element.get() == buffer.get());
   CHECK(hex(element.encode()) == "00 00 00 02 61 62");

   // What the caller writes is encoded, what the element is given is written.
   buffer[1] = 'z';
   CHECK(hex(element.encode()) == "00 00 00 02 61 7a");
   element.set("1234", 4);
   CHECK(std::string(buffer.get(), 4) == "1234");
   element.decode(data("00 00 00 03 78 79 7a"));
   CHECK(std::string(buffer.get(), 4) == "xyz4");
   CHECK(element.dataLength() == 3);
   CHECK(element.bufferLength() == 4);

   // What does not fit is refused, and nothing is written.
   CHECK_THROWS_AS(element.set("12345", 5), EncoderException);
   CHECK_THROWS_AS(element.decode(data("00 00 00 05 01 02 03 04 05")), EncoderException);
   CHECK(std::string(buffer.get(), 4) == "xyz4");
   CHECK(element.dataLength() == 3);

   // A copy has octets of its own.
   HLAopaqueData copy(element);
   Element const clone = element.clone();
   copy.set("12345", 5);
   CHECK(std::string(buffer.get(), 4) == "xyz4");
   buffer[0] = '!';
   CHECK(hex(clone->encode()) == "00 00 00 03 78 79 7a");
}

TEST_CASE("the caller may move the buffer of opaque data")
{
   char first[] = "ab";
   char second[] = "cd";
   char* pointer = first;
   HLAopaqueData element(&pointer, 2, 2);
   pointer = second;
   CHECK(hex(element.encode()) == "00 00 00 02 63 64");
   element.set("xy", 2);
   CHECK(std::string(first) == "ab");
   CHECK(std::string(second) == "xy");
   pointer = nullptr;
   CHECK_THROWS_AS(element.encode(), EncoderException);
   CHECK_THROWS_AS(element.getEncodedLength(), EncoderException);
   CHECK_THROWS_AS(element.set("xy", 2), EncoderException);
   CHECK_THROWS_AS(element.clone(), EncoderException);
}

TEST_CASE("opaque data goes from its own memory to that of the caller")
{
   char buffer[] = "abcd";
   char* pointer = buffer;
   HLAopaqueData element = opaque("01 02 03 04 05");
   CHECK(&element.setDataPointer(&pointer, 4, 1) == &element);
   CHECK(content(element) == "61");
   element.set("xy", 2);
   CHECK(std::string(buffer) == "xycd");
}

TEST_CASE("external memory that is none is refused")
{
   char buffer[] = "abcd";
   char* pointer = buffer;
   char* null = nullptr;
   HLAopaqueData element = opaque("01");
   CHECK_THROWS_AS(HLAopaqueData(static_cast<Octet**>(nullptr), 4, 1), EncoderException);
   CHECK_THROWS_AS(HLAopaqueData(&null, 4, 1), EncoderException);
   CHECK_THROWS_AS(HLAopaqueData(&pointer, 0, 0), EncoderException);
   CHECK_THROWS_AS(HLAopaqueData(&pointer, 4, 5), EncoderException);
   CHECK_THROWS_AS(element.setDataPointer(nullptr, 4, 1), EncoderException);
   CHECK_THROWS_AS(element.setDataPointer(&null, 4, 1), EncoderException);
   CHECK_THROWS_AS(element.setDataPointer(&pointer, 0, 0), EncoderException);
   CHECK_THROWS_AS(element.setDataPointer(&pointer, 4, 5), EncoderException);
   CHECK(content(element) == "01");
}

TEST_CASE("more octets than a count can say are refused before any is read")
{
   char buffer[] = "abcd";
   char* pointer = buffer;
   std::size_t const tooMany = 0x80000000u;
   HLAopaqueData const element(&pointer, tooMany, tooMany);
   Octets encoding = octets("01");
   CHECK_THROWS_AS(element.encodeInto(encoding), EncoderException);
   CHECK(hex(encoding) == "01");
   CHECK_THROWS_AS(element.getEncodedLength(), EncoderException);
}

TEST_CASE("counts of opaque data that cannot be honest are refused")
{
   HLAopaqueData element = opaque("01 02");
   for (char const* wrong : {"ff ff ff ff 01", "80 00 00 00", "7f ff ff ff 01 02", "00 00 00 02 01", "00 00 00"}) {
      CAPTURE(wrong);
      CHECK_THROWS_AS(element.decode(data(wrong)), EncoderException);
      CHECK(content(element) == "01 02");
   }
}
