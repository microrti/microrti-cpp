// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// What every element does to a buffer: padding, bounded reads, element counts (IEEE 1516.2-2025, 4.14.10).
//
// Offsets count from the start of the element being encoded or decoded, wherever that is in the buffer: the
// headers have encodeInto append the encoding, and decodeFrom start at the index. A constructed element puts
// each part at a multiple of the octet boundary of the part, which is a multiple of every boundary inside it,
// so this is the padding the clause computes from the start of the outermost value.
//
// Nothing read from a buffer is trusted: every read is checked first, and a refusal is an EncoderException.
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <RTI/VariableLengthData.h>
#include <RTI/encoding/DataElement.h>

namespace microrti
{
   namespace internal
   {
      using rti1516_2025::DataElement;
      using rti1516_2025::Octet;

      typedef std::vector<Octet> Octets;

      // Size and octet boundary of an element count and of the length of an extendable alternative.
      unsigned int const COUNT_SIZE = 4;

      // The most array elements without octets in one value, as in the Rust crates and the Java client: the
      // count of such an array is all there is of them, so nothing else bounds what four octets claim.
      std::size_t const MOST_EMPTY_ELEMENTS = 65536;

      [[noreturn]] void refuse(std::wstring const& why);

      // Octets from `offset` to the next multiple of `boundary`.
      std::size_t paddingAt(std::size_t offset, unsigned int boundary);

      // Refuses unless `length` octets can be read at `index` of `size` octets.
      void need(std::size_t size, std::size_t index, std::size_t length);

      // The octets of an unsigned number at an address, most significant first if `bigEndian`. Defined here, where
      // the compiler knows the size: it makes one load or store of the loop.
      template <class Bits> void putBits(Octet* to, Bits bits, bool bigEndian)
      {
         for (unsigned int i = 0; i < sizeof(Bits); ++i) {
            unsigned int const shift = 8 * (bigEndian ? sizeof(Bits) - 1 - i : i);
            to[i] = static_cast<Octet>(static_cast<unsigned char>(bits >> shift));
         }
      }

      template <class Bits> Bits getBits(Octet const* from, bool bigEndian)
      {
         std::uint64_t bits = 0;
         for (unsigned int i = 0; i < sizeof(Bits); ++i) {
            unsigned int const shift = 8 * (bigEndian ? sizeof(Bits) - 1 - i : i);
            bits |= static_cast<std::uint64_t>(static_cast<unsigned char>(from[i])) << shift;
         }
         return static_cast<Bits>(bits);
      }

      // The same at the end of a buffer.
      template <class Bits> void appendBits(Octets& buffer, Bits bits, bool bigEndian)
      {
         std::size_t const at = buffer.size();
         buffer.resize(at + sizeof(Bits));
         putBits(&buffer[at], bits, bigEndian);
      }

      // The same at an index of `size` octets, checked.
      template <class Bits>
      Bits readBits(Octet const* data, std::size_t size, std::size_t index, bool bigEndian)
      {
         need(size, index, sizeof(Bits));
         return getBits<Bits>(data + index, bigEndian);
      }

      // An element count, an HLAinteger32BE (4.14.10.5). readCount refuses a negative count, and one above the
      // octets left: each element takes at least one.
      void appendCount(Octets& buffer, std::size_t count);
      std::size_t readCount(Octet const* data, std::size_t size, std::size_t index);

      // As readCount, for elements of any datatype: also accepts as many elements without octets as the value
      // may still have.
      std::size_t readElementCount(Octets const& buffer, std::size_t index);

      // Zeros up to a multiple of `boundary` from `start`, the index where the element that pads begins.
      void pad(Octets& buffer, std::size_t start, unsigned int boundary);

      // The index after that padding, whatever it holds: zeros are asked of the sender, and 4.14.10 says
      // nothing of a receiver that finds something else.
      std::size_t skip(Octets const& buffer, std::size_t start, std::size_t at, unsigned int boundary);

      // A part of the element that begins at `start`, at the octet boundary given. The part may be of a class of
      // the federate: what it does to the buffer and the index it returns are checked.
      void appendPart(DataElement const& part, unsigned int boundary, Octets& buffer, std::size_t start);
      std::size_t readPart(DataElement& part, unsigned int boundary, Octets const& buffer, std::size_t start,
                           std::size_t at);

      // The offset after a part whose encoding is asked for at `offset`.
      std::size_t endOfPart(DataElement const& part, unsigned int boundary, std::size_t offset);

      // The same at the octet boundary the part says it has.
      void appendPart(DataElement const& part, Octets& buffer, std::size_t start);
      std::size_t readPart(DataElement& part, Octets const& buffer, std::size_t start, std::size_t at);
      std::size_t endOfPart(DataElement const& part, std::size_t offset);

      // The other forms of encode and decode, by encodeInto and decodeFrom.
      rti1516_2025::VariableLengthData encoded(DataElement const& element);
      void encodeTo(DataElement const& element, rti1516_2025::VariableLengthData& data);
      void decodeAll(DataElement& element, rti1516_2025::VariableLengthData const& data);
      rti1516_2025::Integer64 hashOf(DataElement const& element);

      // A copy, never null.
      std::unique_ptr<DataElement> copyOf(DataElement const& element);

      // Takes back what was appended to a buffer unless `keep` is called: an element that cannot be encoded
      // leaves the buffer as it was.
      class Appending
      {
      public:
         explicit Appending(Octets& buffer) : _buffer(buffer), _start(buffer.size()) {}
         Appending(Appending const&) = delete;
         Appending& operator=(Appending const&) = delete;

         ~Appending()
         {
            if (!_kept && _buffer.size() > _start) {
               _buffer.resize(_start);
            }
         }

         std::size_t start() const
         {
            return _start;
         }

         void keep()
         {
            _kept = true;
         }

      private:
         Octets& _buffer;
         std::size_t const _start;
         bool _kept = false;
      };

      // The decoding of a constructed element, outermost or inside another. The elements without octets of one
      // outermost value count together, by thread, so that the count also holds across a class of the federate
      // that decodes elements of this library inside a value.
      class Decoding
      {
      public:
         Decoding();
         ~Decoding();
         Decoding(Decoding const&) = delete;
         Decoding& operator=(Decoding const&) = delete;

         static std::size_t emptyElementsLeft();

         // Counts an element of an array that was decoded from `length` octets.
         static void countElement(std::size_t length);
      };
   }
}
