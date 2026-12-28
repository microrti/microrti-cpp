// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// HLAASCIIstring and HLAunicodeString (IEEE 1516.2-2025, 4.14.6).

#include <string>

#include "checks.h"
#include "encoding/utf16.h"

using namespace encoding_tests;

namespace
{
   // The members of a string class, for a value and its encoding.
   template <class E, class V> void checkString(V const& value, V const& other, std::string const& expected)
   {
      E const element(value);
      E blank(other);
      checkEncoding(element, blank, 4, expected);
      CHECK((blank.get() == value));
      CHECK((static_cast<V>(element) == value));

      V outside = other;
      E lent(&outside);
      lent.decode(data(expected));
      CHECK((outside == value));
      E copy(lent);
      copy = other;
      CHECK((copy.get() == other));
      CHECK((outside == value));
      outside = other;
      CHECK(hex(lent.encode()) == hex(E(other).encode()));
      lent = element;
      CHECK((outside == value));
      CHECK_THROWS_AS(lent.setDataPointer(nullptr), EncoderException);
      blank.setDataPointer(&outside);
      blank.set(other);
      CHECK((outside == other));
   }

   template <class Char> std::string utf16(std::basic_string<Char> const& text)
   {
      Octets buffer;
      microrti::internal::appendUtf16(text, buffer);
      CHECK(buffer.size() == 4 + 2 * microrti::internal::utf16Length(text));
      std::basic_string<Char> back;
      CHECK(microrti::internal::readUtf16(buffer.data(), buffer.size(), 0, back) == buffer.size());
      CHECK((back == text));
      return hex(buffer);
   }

   template <class Char> std::basic_string<Char> fromUtf16(std::string const& hex)
   {
      Octets const buffer = octets(hex);
      std::basic_string<Char> text(1, Char('x'));
      microrti::internal::readUtf16(buffer.data(), buffer.size(), 0, text);
      return text;
   }
}

TEST_CASE("ASCII strings")
{
   checkString<HLAASCIIstring>(std::string("HLA"), std::string("other"), "00 00 00 03 48 4c 41");
   checkString<HLAASCIIstring>(std::string(), std::string("other"), "00 00 00 00");
   checkString<HLAASCIIstring>(std::string("\0\x7F", 2), std::string(), "00 00 00 02 00 7f");
}

TEST_CASE("a character that is not ASCII is refused both ways")
{
   for (std::string const& text : {std::string("ab\x80"), std::string("\xC3\xA9")}) {
      HLAASCIIstring const string(text);
      Octets buffer = octets("01");
      CHECK_THROWS_AS(string.encodeInto(buffer), EncoderException);
      CHECK(hex(buffer) == "01");
      CHECK_THROWS_AS(string.encode(), EncoderException);
      CHECK_THROWS_AS(string.getEncodedLength(), EncoderException);
      CHECK_THROWS_AS(string.hash(), EncoderException);
   }
   HLAASCIIstring kept(std::string("kept"));
   CHECK_THROWS_AS(kept.decode(data("00 00 00 02 41 80")), EncoderException);
   CHECK(kept.get() == "kept");
}

TEST_CASE("Unicode strings")
{
   checkString<HLAunicodeString>(std::wstring(L"H\u00E9"), std::wstring(L"other"), "00 00 00 02 00 48 00 e9");
   checkString<HLAunicodeString>(std::wstring(), std::wstring(L"other"), "00 00 00 00");
   checkString<HLAunicodeString>(std::wstring(L"a\0b", 3), std::wstring(), "00 00 00 03 00 61 00 00 00 62");
   // Two code units, whatever the size of wchar_t.
   checkString<HLAunicodeString>(std::wstring(L"a\U0001F600"), std::wstring(L"b"), "00 00 00 03 00 61 d8 3d de 00");
   // A byte order mark is a character like the others.
   checkString<HLAunicodeString>(std::wstring(L"\uFEFFx"), std::wstring(L"b"), "00 00 00 02 fe ff 00 78");
}

TEST_CASE("half a surrogate pair is refused both ways")
{
   for (int number : {0xD800, 0xDBFF, 0xDC00, 0xDFFF}) {
      CAPTURE(number);
      std::wstring text = L"ab";
      text.insert(1, 1, static_cast<wchar_t>(number));
      HLAunicodeString const string(text);
      Octets buffer = octets("01");
      CHECK_THROWS_AS(string.encodeInto(buffer), EncoderException);
      CHECK(hex(buffer) == "01");
      CHECK_THROWS_AS(string.getEncodedLength(), EncoderException);
   }
   HLAunicodeString kept(std::wstring(L"kept"));
   for (char const* wrong : {"00 00 00 01 d8 3d", "00 00 00 01 de 00", "00 00 00 02 de 00 d8 3d",
                             "00 00 00 03 d8 3d d8 3d de 00", "00 00 00 02 d8 3d 00 41"}) {
      CAPTURE(wrong);
      CHECK_THROWS_AS(kept.decode(data(wrong)), EncoderException);
      CHECK((kept.get() == L"kept"));
   }
}

TEST_CASE("the count is in code units, two octets each")
{
   HLAunicodeString kept(std::wstring(L"kept"));
   CHECK_THROWS_AS(kept.decode(data("00 00 00 04 00 61 00 62")), EncoderException);
   CHECK((kept.get() == L"kept"));
}

TEST_CASE("a wchar_t of 16 bits and one of 32 bits give the same octets")
{
   std::string const expected = "00 00 00 05 00 61 20 ac d8 3d de 00 ff ff";
   CHECK(utf16(std::u16string(u"a\u20AC\U0001F600\uFFFF")) == expected);
   CHECK(utf16(std::u32string(U"a\u20AC\U0001F600\uFFFF")) == expected);
   CHECK((fromUtf16<char16_t>(expected) == u"a\u20AC\U0001F600\uFFFF"));
   CHECK((fromUtf16<char32_t>(expected) == U"a\u20AC\U0001F600\uFFFF"));
   // The ends of what takes two code units.
   CHECK(utf16(std::u32string(1, char32_t(0x10000))) == "00 00 00 02 d8 00 dc 00");
   CHECK(utf16(std::u32string(1, char32_t(0x10FFFF))) == "00 00 00 02 db ff df ff");
   CHECK(utf16(std::u16string{char16_t(0xDBFF), char16_t(0xDFFF)}) == "00 00 00 02 db ff df ff");
}

TEST_CASE("what is not Unicode is refused for both sizes of wchar_t")
{
   CHECK_THROWS_AS(utf16(std::u16string{char16_t(0xD83D)}), EncoderException);
   CHECK_THROWS_AS(utf16(std::u16string{char16_t(0xDE00), char16_t(0xD83D)}), EncoderException);
   CHECK_THROWS_AS(utf16(std::u16string{char16_t(0xD83D), char16_t('a')}), EncoderException);
   CHECK_THROWS_AS(utf16(std::u32string{char32_t(0x110000)}), EncoderException);
   CHECK_THROWS_AS(utf16(std::u32string{char32_t(0xFFFFFFFF)}), EncoderException);
   // With 32 bits a character is one element of the string: a pair written as two is not one.
   CHECK_THROWS_AS(utf16(std::u32string{char32_t(0xD83D), char32_t(0xDE00)}), EncoderException);
   CHECK_THROWS_AS(fromUtf16<char16_t>("00 00 00 01 d8 3d"), EncoderException);
   CHECK_THROWS_AS(fromUtf16<char32_t>("00 00 00 01 d8 3d"), EncoderException);
}
