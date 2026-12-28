// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include <doctest.h>

#include <string>

#include "foundation/text.h"

using microrti::internal::fromUtf8;
using microrti::internal::toUtf8;

TEST_CASE("text goes to UTF-8 and back")
{
   std::wstring const wide = L"a\u00E9\u20AC\U0001F600z";
   std::string const utf8 = "a\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80z";
   CHECK(toUtf8(wide) == utf8);
   CHECK(fromUtf8(utf8) == wide);
   CHECK(toUtf8(L"") == "");
   CHECK(fromUtf8(std::string("a\0b", 3)) == std::wstring(L"a\0b", 3));
}

TEST_CASE("what is not Unicode becomes the replacement character")
{
   std::wstring lone(L"a");
   lone.push_back(static_cast<wchar_t>(0xD800));
   lone.push_back(L'b');
   CHECK(toUtf8(lone) == "a\xEF\xBF\xBD" "b");
   if (sizeof(wchar_t) == 4) {
      CHECK(toUtf8(std::wstring(1, static_cast<wchar_t>(0x110000))) == "\xEF\xBF\xBD");
   }
}

TEST_CASE("malformed UTF-8 becomes the replacement character")
{
   CHECK(fromUtf8("a\x80z") == L"a\uFFFDz");           // a continuation octet alone
   CHECK(fromUtf8("a\xC0\xAFz") == L"a\uFFFD\uFFFDz"); // an overlong form
   CHECK(fromUtf8("a\xE2\x82z") == L"a\uFFFDz");       // cut by another character
   CHECK(fromUtf8("a\xF0\x9F\x98") == L"a\uFFFD");     // cut by the end
   CHECK(fromUtf8("\xED\xA0\x80") == L"\uFFFD\uFFFD\uFFFD"); // a surrogate
   CHECK(fromUtf8("\xF4\x90\x80\x80") == L"\uFFFD\uFFFD\uFFFD\uFFFD"); // above U+10FFFF
}
