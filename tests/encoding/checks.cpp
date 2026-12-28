// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include "checks.h"

#include <algorithm>
#include <sstream>

namespace encoding_tests
{
   std::string hex(Octets const& octets)
   {
      static char const DIGITS[] = "0123456789abcdef";
      std::string text;
      for (Octet octet : octets) {
         unsigned char const number = static_cast<unsigned char>(octet);
         if (!text.empty()) {
            text.push_back(' ');
         }
         text.push_back(DIGITS[number >> 4]);
         text.push_back(DIGITS[number & 0xF]);
      }
      return text;
   }

   std::string hex(VariableLengthData const& data)
   {
      Octet const* const first = static_cast<Octet const*>(data.data());
      return data.size() == 0 ? std::string() : hex(Octets(first, first + data.size()));
   }

   Octets octets(std::string const& hex)
   {
      Octets octets;
      std::istringstream words(hex);
      for (std::string word; words >> word;) {
         octets.push_back(static_cast<Octet>(std::stoi(word, nullptr, 16)));
      }
      return octets;
   }

   VariableLengthData data(std::string const& hex)
   {
      Octets const content = octets(hex);
      return VariableLengthData(content.data(), content.size());
   }

   Octets filled(std::size_t count, int value)
   {
      return Octets(count, static_cast<Octet>(value));
   }

   bool decodes(DataElement& element, Octets const& octets)
   {
      try {
         element.decode(VariableLengthData(octets.data(), octets.size()));
         return true;
      } catch (EncoderException const& e) {
         CHECK(!e.what().empty());
         return false;
      }
   }

   void checkEncoding(DataElement const& element, DataElement& blank, unsigned int boundary,
                      std::string const& expected, std::vector<std::size_t> const& accepted)
   {
      CAPTURE(expected);
      Octets const encoding = octets(expected);
      Element const other = blank.clone();

      CHECK(hex(element.encode()) == expected);
      CHECK(element.getEncodedLength() == encoding.size());
      CHECK(element.getOctetBoundary() == boundary);
      VariableLengthData replaced("before", 6);
      element.encode(replaced);
      CHECK(hex(replaced) == expected);

      Element const copy = element.clone();
      REQUIRE(copy != nullptr);
      CHECK(hex(copy->encode()) == expected);
      CHECK(copy->hash() == element.hash());
      CHECK(copy->isSameTypeAs(element));
      CHECK(element.isSameTypeAs(*copy));
      CHECK(element.isSameTypeAs(blank));

      // Appended and read at an index: the same octets, whatever the index is a multiple of.
      for (std::size_t before : {std::size_t(1), std::size_t(8)}) {
         CAPTURE(before);
         Octets buffer = filled(before, 0xEE);
         element.encodeInto(buffer);
         CHECK(hex(buffer) == hex(filled(before, 0xEE)) + (expected.empty() ? "" : " ") + expected);
         buffer.insert(buffer.end(), 20, static_cast<Octet>(0xEE));
         CHECK(other->decodeFrom(buffer, before) == before + encoding.size());
         CHECK(hex(other->encode()) == expected);
      }

      CHECK(&blank.decode(data(expected)) == &blank);
      CHECK(hex(blank.encode()) == expected);

      for (std::size_t length = 0; length < encoding.size(); ++length) {
         CAPTURE(length);
         Octets const prefix(encoding.begin(), encoding.begin() + static_cast<std::ptrdiff_t>(length));
         bool const taken = std::find(accepted.begin(), accepted.end(), length) != accepted.end();
         CHECK(decodes(*element.clone(), prefix) == taken);
      }
      CHECK_THROWS_AS(other->decodeFrom(encoding, encoding.size() + 1), EncoderException);
   }

   Triplet::Triplet(int value, Fault fault, unsigned int boundary) : value(value), fault(fault), boundary(boundary)
   {
   }

   Element Triplet::clone() const
   {
      return fault == NULL_CLONE ? Element() : Element(new Triplet(*this));
   }

   VariableLengthData Triplet::encode() const
   {
      VariableLengthData data;
      encode(data);
      return data;
   }

   void Triplet::encode(VariableLengthData& inData) const
   {
      Octets buffer;
      encodeInto(buffer);
      inData.setData(buffer.data(), buffer.size());
   }

   void Triplet::encodeInto(Octets& buffer) const
   {
      if (fault == REMOVES_OCTETS) {
         buffer.clear();
         return;
      }
      for (int shift = 16; shift >= 0; shift -= 8) {
         buffer.push_back(static_cast<Octet>(value >> shift));
      }
   }

   Triplet& Triplet::decode(VariableLengthData const& inData)
   {
      Octet const* const first = static_cast<Octet const*>(inData.data());
      decodeFrom(Octets(first, first + inData.size()), 0);
      return *this;
   }

   size_t Triplet::decodeFrom(Octets const& buffer, size_t index)
   {
      if (fault == ENDS_BEFORE) {
         return index - 1;
      }
      if (fault == ENDS_AFTER) {
         return buffer.size() + 1;
      }
      if (buffer.size() < index + 3) {
         throw EncoderException(L"truncated Triplet");
      }
      value = 0;
      for (int i = 0; i < 3; ++i) {
         value = value << 8 | static_cast<unsigned char>(buffer[index++]);
      }
      return index;
   }

   size_t Triplet::getEncodedLength() const
   {
      return 3;
   }

   unsigned int Triplet::getOctetBoundary() const
   {
      return boundary;
   }
}
