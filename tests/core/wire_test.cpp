// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include "core/wire.h"

#include <string>
#include <vector>

#include "doctest.h"

using namespace microrti::internal;

namespace
{
   std::string bytes(Writer const& writer)
   {
      Octets const content = writer.content();
      return std::string(reinterpret_cast<char const*>(content.data), content.size);
   }

   std::string string(Octets octets)
   {
      return std::string(reinterpret_cast<char const*>(octets.data), octets.size);
   }

   // A field of a message, its length on as few octets as it takes, as protobuf has it.
   std::string field(int number, std::string const& content)
   {
      std::string octets(1, static_cast<char>(number << 3 | 2));
      std::size_t length = content.size();
      while (length >= 0x80) {
         octets += static_cast<char>(length | 0x80);
         length >>= 7;
      }
      return octets + static_cast<char>(length) + content;
   }

   // Reads every field with skip().
   void skipAll(std::string const& message)
   {
      Reader reader{Octets(message)};
      while (reader.next() != 0) {
         reader.skip();
      }
   }
}

TEST_CASE("the writer produces the protobuf wire format")
{
   SUBCASE("numbers")
   {
      Writer writer;
      writer.uint32(1, 150);
      writer.boolean(2, true);
      writer.number(3, 7);
      writer.uint32(16, 0xFFFFFFFF);
      CHECK(bytes(writer) == std::string("\x08\x96\x01\x10\x01\x18\x07\x80\x01\xFF\xFF\xFF\xFF\x0F", 14));
   }
   SUBCASE("a negative enumeration takes ten octets")
   {
      Writer writer;
      writer.number(1, -1);
      CHECK(bytes(writer) == std::string("\x08\xFF\xFF\xFF\xFF\xFF\xFF\xFF\xFF\xFF\x01", 11));
   }
   SUBCASE("text and octets")
   {
      Writer writer;
      writer.text(1, L"testing");
      writer.text(2, L"\u00E9");
      writer.octets(3, Octets("\0\xFF", 2));
      CHECK(bytes(writer) == std::string("\x0A\x07testing\x12\x02\xC3\xA9\x1A\x02\0\xFF", 17));
   }
   SUBCASE("defaults are left out, unless asked for")
   {
      Writer writer;
      writer.uint32(1, 0);
      writer.boolean(2, false);
      writer.number(3, 0);
      writer.text(4, L"");
      writer.octets(5, Octets());
      CHECK(bytes(writer).empty());
      writer.presentText(6, L"");
      writer.presentOctets(7, Octets());
      CHECK(bytes(writer) == std::string("\x32\0\x3A\0", 4));
   }
   SUBCASE("nested messages, of every size of length")
   {
      for (std::size_t const size : {0, 1, 127, 128, 16383, 16384, 2097152}) {
         CAPTURE(size);
         std::string const filler(size, 'x');
         Writer writer(0);
         std::size_t const outer = writer.begin(1);
         std::size_t const inner = writer.begin(2);
         writer.octets(3, Octets(filler));
         writer.end(inner);
         writer.uint32(4, 5);
         writer.end(outer);
         writer.uint32(6, 7);

         Reader reader(writer.content());
         REQUIRE(reader.next() == 1);
         Reader message = reader.message();
         REQUIRE(message.next() == 2);
         Reader nested = message.message();
         if (size != 0) {
            REQUIRE(nested.next() == 3);
            CHECK(string(nested.octets()) == filler);
         }
         CHECK(nested.next() == 0);
         REQUIRE(message.next() == 4);
         CHECK(message.uint32() == 5);
         CHECK(message.next() == 0);
         REQUIRE(reader.next() == 6);
         CHECK(reader.uint32() == 7);
         CHECK(reader.next() == 0);
      }
   }
}

TEST_CASE("the length of a nested message is as short as it can be, whatever is before and in it")
{
   for (std::size_t const size : {0, 1, 100, 127, 128, 16383, 16384, 2097152}) {
      for (std::size_t const before : {0, 1, 200, 20000}) {
         for (std::size_t const after : {0, 1, 300}) {
            CAPTURE(size);
            CAPTURE(before);
            CAPTURE(after);
            std::string const first(before, 'b');
            std::string const second(size, 's');
            std::string const third(after, 'a');
            Writer writer;
            std::size_t const outer = writer.begin(1);
            writer.presentOctets(2, Octets(first));
            writer.expect(size);
            std::size_t const inner = writer.begin(3);
            writer.presentOctets(4, Octets(second));
            writer.end(inner);
            writer.presentOctets(5, Octets(third));
            writer.end(outer);
            writer.uint32(6, 7);
            std::string const expected =
               field(1, field(2, first) + field(3, field(4, second)) + field(5, third)) + "\x30\x07";
            bool const same = bytes(writer) == expected;
            CHECK(same);
         }
      }
   }
}

TEST_CASE("messages nested deeper than any of the Federate Protocol")
{
   std::string const filler(20000, 'x');
   Writer writer;
   std::vector<std::size_t> marks;
   for (int depth = 0; depth < 30; ++depth) {
      marks.push_back(writer.begin(1));
   }
   writer.presentOctets(2, Octets(filler));
   std::string expected = field(2, filler);
   while (!marks.empty()) {
      writer.end(marks.back());
      marks.pop_back();
      expected = field(1, expected);
   }
   bool const same = bytes(writer) == expected;
   CHECK(same);
}

TEST_CASE("lent values stay where they are, and the lengths around them count them")
{
   // Sizes on both sides of what is lent, and of what a length takes.
   std::size_t const sizes[] = {0, 1, LENT_FROM - 1, LENT_FROM, 16383, 16384, 70000};
   for (std::size_t const first : sizes) {
      for (std::size_t const second : sizes) {
         for (std::size_t const third : sizes) {
            CAPTURE(first);
            CAPTURE(second);
            CAPTURE(third);
            std::string const a(first, 'a');
            std::string const b(second, 'b');
            std::string const c(third, 'c');
            Writer writer;
            std::size_t const outer = writer.begin(1);
            writer.lentOctets(2, Octets(a));
            std::size_t const inner = writer.begin(3);
            writer.uint32(4, 5);
            writer.lentOctets(6, Octets(b));
            std::size_t const innermost = writer.begin(7);
            writer.lentOctets(8, Octets(c));
            writer.end(innermost);
            writer.end(inner);
            writer.lentOctets(9, Octets(a));
            writer.end(outer);
            writer.lentOctets(10, Octets(b));
            auto const given = [](int number, std::string const& value) {
               return value.empty() ? std::string() : field(number, value);
            };
            std::string const expected =
               field(1, given(2, a) + field(3, "\x20\x05" + given(6, b) + field(7, given(8, c))) + given(9, a)) +
               given(10, b);
            std::vector<mrti_bytes> const pieces = writer.pieces();
            std::string together;
            std::size_t lent = 0;
            for (mrti_bytes const& piece : pieces) {
               together += string(Octets(piece.data, piece.length));
               for (std::string const* value : {&a, &b, &c}) {
                  lent += piece.data == reinterpret_cast<unsigned char const*>(value->data()) ? 1 : 0;
               }
            }
            bool const same = (pieces.empty() ? bytes(writer) : together) == expected;
            CHECK(same);
            CHECK(lent == (first >= LENT_FROM ? 2u : 0u) + (second >= LENT_FROM ? 2u : 0u) +
                             (third >= LENT_FROM ? 1u : 0u));
         }
      }
   }
}

TEST_CASE("a message in pieces is read like one in one piece, wherever it is cut")
{
   // The octets of a value or of a double are never cut by the core; everything else may be.
   std::string const inner = field(1, "") + field(2, "value") + "\x18\x96\x01" + field(4, field(5, "deep"));
   std::string const message = field(6, inner) + "\x39" "12345678" + field(8, "last") + field(9, "");
   auto const text = [](Reader reader) {
      std::string all;
      while (int const number = reader.next()) {
         all += std::to_string(number) + ':';
         if (number == 6 || number == 4) {
            Reader nested = reader.message();
            while (int const within = nested.next()) {
               all += std::to_string(within) + '=';
               if (within == 3) {
                  all += std::to_string(nested.uint32());
               } else if (within == 4) {
                  Reader deep = nested.message();
                  all += std::to_string(deep.next()) + string(deep.octets()) + std::to_string(deep.next());
               } else {
                  all += string(nested.octets());
               }
            }
         } else if (number == 7) {
            all += std::to_string(reader.float64());
         } else {
            all += string(reader.octets());
         }
         all += ';';
      }
      return all;
   };
   auto const skipped = [](Reader reader) {
      int fields = 0;
      while (reader.next() != 0) {
         reader.skip();
         ++fields;
      }
      return fields;
   };
   std::string const expected = text(Reader{Octets(message)});
   std::size_t refused = 0;
   for (std::size_t first = 0; first <= message.size(); ++first) {
      for (std::size_t second = first; second <= message.size(); ++second) {
         CAPTURE(first);
         CAPTURE(second);
         auto const* const data = reinterpret_cast<unsigned char const*>(message.data());
         mrti_bytes const pieces[] = {{data, first},
                                      {data + first, second - first},
                                      {data + second, 0},
                                      {data + second, message.size() - second}};
         try {
            std::string const got = text(Reader(pieces, 4));
            CHECK(got == expected);
         } catch (WireError const& error) {
            CHECK(std::string(error.what()).find("is cut in two") != std::string::npos);
            ++refused;
         }
         // One octet less is a truncated message, not a read past its end.
         if (second != message.size()) {
            mrti_bytes const less[] = {pieces[0], pieces[1], {data + second, message.size() - second - 1}};
            CHECK_THROWS_AS(text(Reader(less, 3)), WireError);
         }
      }
   }
   // Inside "value", "deep", the double and "last".
   std::size_t const n = message.size() + 1;
   std::size_t const harmless = n - (4 + 3 + 7 + 3);
   CHECK(refused == n * (n + 1) / 2 - harmless * (harmless + 1) / 2);
   // A number that its nested message truncates does not go on in what follows, which is in the same piece.
   unsigned char const truncated[] = {0x32, 1, 0x18, 0x38, 1};
   mrti_bytes const cut[] = {{truncated, 2}, {truncated + 2, 3}};
   Reader outer(cut, 2);
   REQUIRE(outer.next() == 6);
   Reader nested = outer.message();
   REQUIRE(nested.next() == 3);
   CHECK_THROWS_AS(nested.uint32(), WireError);
   CHECK(outer.next() == 7);
   mrti_bytes const nothing[] = {{nullptr, 0}, {nullptr, 0}};
   CHECK(skipped(Reader(nothing, 2)) == 0);
   CHECK(skipped(Reader(nullptr, 0)) == 0);
}

TEST_CASE("the reader reads each type")
{
   std::string const message("\x08\x96\x01"                              // 1: varint 150
                             "\x11\0\0\0\0\0\0\xF8\x3F"                  // 2: double 1.5
                             "\x1A\x03" "a\xC3\xA9"                      // 3: text
                             "\x20\x01"                                  // 4: true
                             "\x28\xFE\xFF\xFF\xFF\xFF\xFF\xFF\xFF\xFF\x01" // 5: -2
                             "\x32\0",                                   // 6: empty
                             32);
   Reader reader{Octets(message)};
   REQUIRE(reader.next() == 1);
   CHECK(reader.uint32() == 150);
   REQUIRE(reader.next() == 2);
   CHECK(reader.float64() == 1.5);
   REQUIRE(reader.next() == 3);
   CHECK(reader.text() == L"a\u00E9");
   REQUIRE(reader.next() == 4);
   CHECK(reader.boolean());
   REQUIRE(reader.next() == 5);
   CHECK(reader.number() == -2);
   REQUIRE(reader.next() == 6);
   Octets const none = reader.octets();
   CHECK(none.size == 0);
   CHECK(none.data != nullptr);
   CHECK(reader.next() == 0);
   CHECK(reader.next() == 0);
}

TEST_CASE("unknown fields of every wire type are skipped")
{
   std::string const message("\x78\x96\x01"              // 15: varint
                             "\x79" "12345678"           // 15: 64 bits
                             "\x7A\x02" "ab"             // 15: length-delimited
                             "\x7D" "1234"               // 15: 32 bits
                             "\x08\x2A",                 // 1: 42
                             23);
   Reader reader{Octets(message)};
   for (int i = 0; i < 4; ++i) {
      REQUIRE(reader.next() == 15);
      reader.skip();
   }
   REQUIRE(reader.next() == 1);
   CHECK(reader.uint32() == 42);
   CHECK(reader.next() == 0);
}

TEST_CASE("a truncated message is refused, wherever it ends")
{
   // One field per message, so that only the whole message is well formed.
   for (std::string const& whole :
        {std::string("\x80\x01\x96\x01", 4), std::string("\x79" "12345678", 9), std::string("\x7A\x03" "abc", 5),
         std::string("\x7D" "1234", 5)}) {
      CHECK_NOTHROW(skipAll(whole));
      for (std::size_t length = 1; length < whole.size(); ++length) {
         CAPTURE(length);
         CHECK_THROWS_AS(skipAll(whole.substr(0, length)), WireError);
      }
   }
   std::string const shortDouble("\x09" "1234567", 8);
   Reader reader{Octets(shortDouble)};
   REQUIRE(reader.next() == 1);
   CHECK_THROWS_AS(reader.float64(), WireError);
}

TEST_CASE("malformed messages are refused")
{
   // A length beyond 2^63, which must not wrap around.
   CHECK_THROWS_AS(skipAll(std::string("\x0A\xFF\xFF\xFF\xFF\xFF\xFF\xFF\xFF\xFF\x01" "abc", 14)), WireError);
   // A varint of eleven octets.
   CHECK_THROWS_AS(skipAll(std::string("\x08") + std::string(10, '\xFF') + '\x01'), WireError);
   // Groups, wire types 6 and 7.
   for (int const type : {3, 4, 6, 7}) {
      CHECK_THROWS_AS(skipAll(std::string(1, static_cast<char>(8 | type))), WireError);
   }
   // The field numbers 0 and 2^29.
   CHECK_THROWS_AS(skipAll(std::string("\0\x01", 2)), WireError);
   CHECK_THROWS_AS(skipAll(std::string("\x80\x80\x80\x80\x10\x01", 6)), WireError);
   CHECK_NOTHROW(skipAll(std::string("\xF8\xFF\xFF\xFF\x0F\x01", 6)));
}

TEST_CASE("a field of another wire type than expected is refused")
{
   std::string const number("\x08\x01", 2);
   std::string const octets("\x0A\x01" "a", 3);
   Reader reader{Octets(number)};
   REQUIRE(reader.next() == 1);
   CHECK_THROWS_AS(reader.octets(), WireError);
   CHECK_THROWS_AS(reader.text(), WireError);
   CHECK_THROWS_AS(reader.message(), WireError);
   CHECK_THROWS_AS(reader.float64(), WireError);
   CHECK(reader.uint32() == 1);
   Reader other{Octets(octets)};
   REQUIRE(other.next() == 1);
   CHECK_THROWS_AS(other.boolean(), WireError);
   CHECK_THROWS_AS(other.uint32(), WireError);
   CHECK_THROWS_AS(other.number(), WireError);
}
