// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include "encoding/wire.h"

#include <cstring>

#include <RTI/encoding/EncodingExceptions.h>

using rti1516_2025::Integer64;
using rti1516_2025::VariableLengthData;

namespace microrti
{
   namespace internal
   {
      namespace
      {
         std::size_t const GREATEST_COUNT = 0x7FFFFFFF;

         struct EmptyElements
         {
            unsigned int nested = 0;
            std::size_t left = 0;
         };

         thread_local EmptyElements emptyElements;

         std::size_t countWithin(Octet const* data, std::size_t size, std::size_t index, std::size_t withoutOctets)
         {
            std::uint64_t const count = readBits(data, size, index, COUNT_SIZE, true);
            std::size_t const remaining = size - index - COUNT_SIZE;
            if (count > GREATEST_COUNT) {
               refuse(L"a negative count at index " + std::to_wstring(index));
            }
            if (count > static_cast<std::uint64_t>(remaining) + withoutOctets) {
               refuse(L"a count of " + std::to_wstring(count) + L" with " + std::to_wstring(remaining)
                  + L" octet(s) left");
            }
            return static_cast<std::size_t>(count);
         }
      }

      void refuse(std::wstring const& why)
      {
         throw rti1516_2025::EncoderException(why);
      }

      std::size_t paddingAt(std::size_t offset, unsigned int boundary)
      {
         std::size_t const beyond = boundary <= 1 ? 0 : offset % boundary;
         return beyond == 0 ? 0 : boundary - beyond;
      }

      void need(std::size_t size, std::size_t index, std::size_t length)
      {
         if (index > size || length > size - index) {
            refuse(L"truncated input: " + std::to_wstring(length) + L" octet(s) needed at index "
               + std::to_wstring(index) + L" of " + std::to_wstring(size));
         }
      }

      void appendBits(Octets& buffer, std::uint64_t bits, unsigned int size, bool bigEndian)
      {
         Octet octets[sizeof(bits)];
         for (unsigned int i = 0; i < size; ++i) {
            unsigned int const shift = 8 * (bigEndian ? size - 1 - i : i);
            octets[i] = static_cast<Octet>(static_cast<unsigned char>(bits >> shift));
         }
         buffer.insert(buffer.end(), octets, octets + size);
      }

      std::uint64_t readBits(Octet const* data, std::size_t size, std::size_t index, unsigned int length,
                             bool bigEndian)
      {
         need(size, index, length);
         std::uint64_t bits = 0;
         for (unsigned int i = 0; i < length; ++i) {
            unsigned int const shift = 8 * (bigEndian ? length - 1 - i : i);
            bits |= static_cast<std::uint64_t>(static_cast<unsigned char>(data[index + i])) << shift;
         }
         return bits;
      }

      void appendCount(Octets& buffer, std::size_t count)
      {
         if (count > GREATEST_COUNT) {
            refuse(std::to_wstring(count) + L" elements: an element count is an HLAinteger32BE");
         }
         appendBits(buffer, count, COUNT_SIZE, true);
      }

      std::size_t readCount(Octet const* data, std::size_t size, std::size_t index)
      {
         return countWithin(data, size, index, 0);
      }

      std::size_t readElementCount(Octets const& buffer, std::size_t index)
      {
         return countWithin(buffer.data(), buffer.size(), index, Decoding::emptyElementsLeft());
      }

      void pad(Octets& buffer, std::size_t start, unsigned int boundary)
      {
         buffer.resize(buffer.size() + paddingAt(buffer.size() - start, boundary));
      }

      std::size_t skip(Octets const& buffer, std::size_t start, std::size_t at, unsigned int boundary)
      {
         std::size_t const padding = paddingAt(at - start, boundary);
         need(buffer.size(), at, padding);
         return at + padding;
      }

      void appendPart(DataElement const& part, unsigned int boundary, Octets& buffer, std::size_t start)
      {
         pad(buffer, start, boundary);
         std::size_t const at = buffer.size();
         part.encodeInto(buffer);
         if (buffer.size() < at) {
            refuse(L"an element removed octets from the buffer it encodes into");
         }
      }

      std::size_t readPart(DataElement& part, unsigned int boundary, Octets const& buffer, std::size_t start,
                           std::size_t at)
      {
         std::size_t const from = skip(buffer, start, at, boundary);
         std::size_t const end = part.decodeFrom(buffer, from);
         if (end < from || end > buffer.size()) {
            refuse(L"an element decoded from index " + std::to_wstring(from) + L" ends at index "
               + std::to_wstring(end) + L" of " + std::to_wstring(buffer.size()));
         }
         return end;
      }

      std::size_t endOfPart(DataElement const& part, unsigned int boundary, std::size_t offset)
      {
         return offset + paddingAt(offset, boundary) + part.getEncodedLength();
      }

      void appendPart(DataElement const& part, Octets& buffer, std::size_t start)
      {
         appendPart(part, part.getOctetBoundary(), buffer, start);
      }

      std::size_t readPart(DataElement& part, Octets const& buffer, std::size_t start, std::size_t at)
      {
         return readPart(part, part.getOctetBoundary(), buffer, start, at);
      }

      std::size_t endOfPart(DataElement const& part, std::size_t offset)
      {
         return endOfPart(part, part.getOctetBoundary(), offset);
      }

      VariableLengthData encoded(DataElement const& element)
      {
         VariableLengthData data;
         encodeTo(element, data);
         return data;
      }

      void encodeTo(DataElement const& element, VariableLengthData& data)
      {
         Octets buffer;
         element.encodeInto(buffer);
         data.setData(buffer.data(), buffer.size());
      }

      void decodeAll(DataElement& element, VariableLengthData const& data)
      {
         Octets buffer(data.size());
         if (!buffer.empty()) {
            std::memcpy(buffer.data(), data.data(), buffer.size());
         }
         element.decodeFrom(buffer, 0);
      }

      Integer64 hashOf(DataElement const& element)
      {
         // FNV-1a, 64 bits.
         Octets buffer;
         element.encodeInto(buffer);
         std::uint64_t hash = 0xCBF29CE484222325u;
         for (Octet octet : buffer) {
            hash = (hash ^ static_cast<unsigned char>(octet)) * 0x100000001B3u;
         }
         return static_cast<Integer64>(hash);
      }

      std::unique_ptr<DataElement> copyOf(DataElement const& element)
      {
         std::unique_ptr<DataElement> copy = element.clone();
         if (!copy) {
            refuse(L"an element whose clone is null");
         }
         return copy;
      }

      Decoding::Decoding()
      {
         if (emptyElements.nested++ == 0) {
            emptyElements.left = MOST_EMPTY_ELEMENTS;
         }
      }

      Decoding::~Decoding()
      {
         --emptyElements.nested;
      }

      std::size_t Decoding::emptyElementsLeft()
      {
         return emptyElements.left;
      }

      void Decoding::countElement(std::size_t length)
      {
         if (length == 0) {
            if (emptyElements.left == 0) {
               refuse(L"more than " + std::to_wstring(MOST_EMPTY_ELEMENTS)
                  + L" array elements without octets in one value");
            }
            --emptyElements.left;
         }
      }
   }
}
