// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// Between a string and the octets of an HLAunicodeString: UTF-16 code units, each an HLAoctetPairBE (IEEE
// 1516.2-2025, 4.14.4 and 4.14.6). The count of the string is in code units, so a character outside the Basic
// Multilingual Plane counts for two.
//
// A wchar_t is a code unit where it has 16 bits (Windows) and a character where it has 32. Both are written
// for any character type, so that both are tested on every system.
//
// The standard does not say what becomes of what is not Unicode. It is refused, both ways, as the Rust
// crates do: half a surrogate pair, a number above U+10FFFF, and a surrogate in a string of characters.
#pragma once

#include <cstdint>
#include <string>

#include "encoding/wire.h"

namespace microrti
{
   namespace internal
   {
      inline bool isHighSurrogate(std::uint32_t c)
      {
         return c >= 0xD800 && c <= 0xDBFF;
      }

      inline bool isLowSurrogate(std::uint32_t c)
      {
         return c >= 0xDC00 && c <= 0xDFFF;
      }

      template <class Char> std::uint32_t codeOf(Char c)
      {
         return sizeof(Char) == 2 ? static_cast<std::uint16_t>(c) : static_cast<std::uint32_t>(c);
      }

      [[noreturn]] inline void refuseCharacter(std::uint32_t c, std::size_t index)
      {
         static wchar_t const DIGITS[] = L"0123456789ABCDEF";
         std::wstring number;
         for (int shift = 28; shift >= 0; shift -= 4) {
            number.push_back(DIGITS[(c >> shift) & 0xF]);
         }
         refuse(L"HLAunicodeString: 0x" + number + L" at index " + std::to_wstring(index) + L" is no character");
      }

      // The number of code units of a string.
      template <class Char> std::size_t utf16Length(std::basic_string<Char> const& text)
      {
         std::size_t units = 0;
         for (std::size_t i = 0; i < text.size(); ++i) {
            std::uint32_t const c = codeOf(text[i]);
            if (sizeof(Char) == 2 && isHighSurrogate(c) && i + 1 < text.size()
                && isLowSurrogate(codeOf(text[i + 1]))) {
               ++i;
               units += 2;
            } else if (isHighSurrogate(c) || isLowSurrogate(c) || c > 0x10FFFF) {
               refuseCharacter(c, i);
            } else {
               units += c >= 0x10000 ? 2 : 1;
            }
         }
         return units;
      }

      // Appends the count and the code units of a string.
      template <class Char> void appendUtf16(std::basic_string<Char> const& text, Octets& buffer)
      {
         std::size_t const units = utf16Length(text);
         appendCount(buffer, units);
         std::size_t const at = buffer.size();
         buffer.resize(at + 2 * units);
         Octet* to = buffer.data() + at;
         auto const put = [&to](std::uint32_t unit) {
            putBits(to, static_cast<std::uint16_t>(unit), true);
            to += 2;
         };
         for (Char character : text) {
            std::uint32_t const c = codeOf(character);
            if (c >= 0x10000) {
               put(0xD800 + ((c - 0x10000) >> 10));
               put(0xDC00 + ((c - 0x10000) & 0x3FF));
            } else {
               put(c);
            }
         }
      }

      // Reads what appendUtf16 writes, and returns the index after it. `text` is only changed on success.
      template <class Char>
      std::size_t readUtf16(Octet const* data, std::size_t size, std::size_t index, std::basic_string<Char>& text)
      {
         std::size_t const count = readCount(data, size, index);
         std::size_t const first = index + COUNT_SIZE;
         need(size, first, 2 * count);
         auto const unit = [&](std::size_t i) {
            return std::uint32_t{getBits<std::uint16_t>(data + first + 2 * i, true)};
         };
         std::basic_string<Char> read;
         read.reserve(count);
         for (std::size_t i = 0; i < count; ++i) {
            std::uint32_t const c = unit(i);
            if (isHighSurrogate(c) && i + 1 < count && isLowSurrogate(unit(i + 1))) {
               std::uint32_t const low = unit(++i);
               if (sizeof(Char) == 2) {
                  read.push_back(static_cast<Char>(c));
                  read.push_back(static_cast<Char>(low));
               } else {
                  read.push_back(static_cast<Char>(0x10000 + ((c - 0xD800) << 10) + (low - 0xDC00)));
               }
            } else if (isHighSurrogate(c) || isLowSurrogate(c)) {
               refuseCharacter(c, i);
            } else {
               read.push_back(static_cast<Char>(c));
            }
         }
         text.swap(read);
         return first + 2 * count;
      }
   }
}
