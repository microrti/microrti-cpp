// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include "foundation/text.h"

#include <cstdint>

namespace microrti
{
   namespace internal
   {
      namespace
      {
         char32_t const REPLACEMENT = 0xFFFD;

         bool isSurrogate(char32_t c)
         {
            return c >= 0xD800 && c <= 0xDFFF;
         }

         void appendUtf8(std::string& out, char32_t c)
         {
            if (c < 0x80) {
               out.push_back(static_cast<char>(c));
            } else if (c < 0x800) {
               out.push_back(static_cast<char>(0xC0 | (c >> 6)));
               out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
            } else if (c < 0x10000) {
               out.push_back(static_cast<char>(0xE0 | (c >> 12)));
               out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
               out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
            } else {
               out.push_back(static_cast<char>(0xF0 | (c >> 18)));
               out.push_back(static_cast<char>(0x80 | ((c >> 12) & 0x3F)));
               out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
               out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
            }
         }

         void appendWide(std::wstring& out, char32_t c)
         {
            if (sizeof(wchar_t) == 2 && c >= 0x10000) {
               char32_t const rest = c - 0x10000;
               out.push_back(static_cast<wchar_t>(0xD800 + (rest >> 10)));
               out.push_back(static_cast<wchar_t>(0xDC00 + (rest & 0x3FF)));
            } else {
               out.push_back(static_cast<wchar_t>(c));
            }
         }
      }

      std::string toUtf8(std::wstring const& text)
      {
         std::string out;
         out.reserve(text.size());
         for (std::size_t i = 0; i < text.size(); ++i) {
            char32_t c = sizeof(wchar_t) == 2 ? static_cast<char32_t>(static_cast<std::uint16_t>(text[i]))
                                              : static_cast<char32_t>(text[i]);
            if (sizeof(wchar_t) == 2 && c >= 0xD800 && c <= 0xDBFF && i + 1 < text.size()) {
               char32_t const low = static_cast<char32_t>(static_cast<std::uint16_t>(text[i + 1]));
               if (low >= 0xDC00 && low <= 0xDFFF) {
                  c = 0x10000 + ((c - 0xD800) << 10) + (low - 0xDC00);
                  ++i;
               }
            }
            appendUtf8(out, isSurrogate(c) || c > 0x10FFFF ? REPLACEMENT : c);
         }
         return out;
      }

      std::wstring fromUtf8(char const* data, std::size_t length)
      {
         std::wstring out;
         out.reserve(length);
         std::size_t i = 0;
         while (i < length) {
            unsigned char const lead = static_cast<unsigned char>(data[i++]);
            if (lead < 0x80) {
               out.push_back(static_cast<wchar_t>(lead));
               continue;
            }
            // The number of octets that follow, and the range of the first of them (Unicode, table 3-7).
            int more = 0;
            unsigned char low = 0x80;
            unsigned char high = 0xBF;
            char32_t c = 0;
            if (lead >= 0xC2 && lead <= 0xDF) {
               more = 1;
               c = lead & 0x1Fu;
            } else if (lead >= 0xE0 && lead <= 0xEF) {
               more = 2;
               c = lead & 0x0Fu;
               low = lead == 0xE0 ? 0xA0 : 0x80;
               high = lead == 0xED ? 0x9F : 0xBF;
            } else if (lead >= 0xF0 && lead <= 0xF4) {
               more = 3;
               c = lead & 0x07u;
               low = lead == 0xF0 ? 0x90 : 0x80;
               high = lead == 0xF4 ? 0x8F : 0xBF;
            } else {
               appendWide(out, REPLACEMENT);
               continue;
            }
            for (; more > 0; --more) {
               if (i >= length || static_cast<unsigned char>(data[i]) < low
                   || static_cast<unsigned char>(data[i]) > high) {
                  c = REPLACEMENT;
                  break;
               }
               c = (c << 6) | (static_cast<unsigned char>(data[i++]) & 0x3Fu);
               low = 0x80;
               high = 0xBF;
            }
            appendWide(out, c);
         }
         return out;
      }

      std::wstring fromUtf8(std::string const& text)
      {
         return fromUtf8(text.data(), text.size());
      }
   }
}
