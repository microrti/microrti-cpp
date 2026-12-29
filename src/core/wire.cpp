// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include "core/wire.h"

#include <cstring>

#include "foundation/text.h"

namespace microrti
{
   namespace internal
   {
      namespace
      {
         enum : unsigned
         {
            VARINT = 0,
            FIXED64 = 1,
            LENGTH_DELIMITED = 2,
            FIXED32 = 5
         };

         std::uint64_t const MAX_FIELD = 0x1FFFFFFF;

         std::size_t varintSize(std::uint64_t value)
         {
            std::size_t size = 1;
            while (value >= 0x80) {
               value >>= 7;
               ++size;
            }
            return size;
         }
      }

      // ---- Writer ----

      Writer::Writer(std::size_t capacity)
      {
         _octets.reserve(ROOM + capacity);
         _octets.resize(ROOM);
      }

      void Writer::varint(std::uint64_t value)
      {
         while (value >= 0x80) {
            _octets.push_back(static_cast<unsigned char>(value | 0x80));
            value >>= 7;
         }
         _octets.push_back(static_cast<unsigned char>(value));
      }

      void Writer::tag(int field, unsigned type)
      {
         varint((static_cast<std::uint64_t>(field) << 3) | type);
      }

      void Writer::boolean(int field, bool value)
      {
         if (value) {
            tag(field, VARINT);
            varint(1);
         }
      }

      void Writer::uint32(int field, std::uint32_t value)
      {
         if (value != 0) {
            tag(field, VARINT);
            varint(value);
         }
      }

      void Writer::number(int field, int value)
      {
         if (value != 0) {
            tag(field, VARINT);
            // A negative number takes ten octets: it is sign-extended to 64 bits.
            varint(static_cast<std::uint64_t>(static_cast<std::int64_t>(value)));
         }
      }

      void Writer::octets(int field, Octets value)
      {
         if (value.size != 0) {
            presentOctets(field, value);
         }
      }

      void Writer::text(int field, std::wstring const& value)
      {
         if (!value.empty()) {
            presentText(field, value);
         }
      }

      void Writer::presentOctets(int field, Octets value)
      {
         tag(field, LENGTH_DELIMITED);
         varint(value.size);
         if (value.size != 0) {
            _octets.insert(_octets.end(), value.data, value.data + value.size);
         }
      }

      void Writer::lentOctets(int field, Octets value)
      {
         if (value.size < LENT_FROM) {
            octets(field, value);
            return;
         }
         tag(field, LENGTH_DELIMITED);
         varint(value.size);
         _lent.push_back(Lent{_octets.size() - _first, value});
      }

      void Writer::presentText(int field, std::wstring const& value)
      {
         std::string const utf8 = toUtf8(value);
         presentOctets(field, Octets(utf8));
      }

      void Writer::expect(std::size_t size)
      {
         std::size_t const total = _octets.size() + size + size / 8 + 128;
         if (total > _octets.capacity()) {
            _octets.reserve(total);
         }
      }

      std::size_t Writer::begin(int field)
      {
         tag(field, LENGTH_DELIMITED);
         // One octet for the length; `end` makes room when it takes more.
         _octets.push_back(0);
         return _octets.size() - _first;
      }

      void Writer::end(std::size_t mark)
      {
         std::size_t const content = _octets.size() - _first - mark;
         std::uint64_t length = content;
         auto inside = _lent.end();
         while (inside != _lent.begin() && (inside - 1)->before > mark) {
            --inside;
            length += inside->value.size;
         }
         std::size_t const more = varintSize(length) - 1;
         for (; inside != _lent.end(); ++inside) {
            inside->before += more;
         }
         if (more <= _first && mark < content) {
            // What is before the content is shorter than the content, most often by far: that is what moves.
            std::memmove(&_octets[_first - more], &_octets[_first], mark);
            _first -= more;
         } else {
            _octets.insert(_octets.begin() + static_cast<std::ptrdiff_t>(_first + mark), more, 0);
         }
         std::size_t position = _first + mark - 1;
         while (length >= 0x80) {
            _octets[position++] = static_cast<unsigned char>(length | 0x80);
            length >>= 7;
         }
         _octets[position] = static_cast<unsigned char>(length);
      }

      std::vector<mrti_bytes> Writer::pieces() const
      {
         std::vector<mrti_bytes> pieces;
         if (!_lent.empty()) {
            pieces.reserve(2 * _lent.size() + 1);
            Octets const written = content();
            std::size_t from = 0;
            for (Lent const& lent : _lent) {
               pieces.push_back(mrti_bytes{written.data + from, lent.before - from});
               pieces.push_back(mrti_bytes{lent.value.data, lent.value.size});
               from = lent.before;
            }
            pieces.push_back(mrti_bytes{written.data + from, written.size - from});
         }
         return pieces;
      }

      // ---- Reader ----

      Reader::Reader(Octets message) : _position(message.data), _end(message.data)
      {
         if (message.size != 0) {
            _end += message.size;
         }
      }

      Reader::Reader(mrti_bytes const* pieces, std::size_t count) : _next(pieces)
      {
         for (std::size_t i = 0; i < count; ++i) {
            _beyond += pieces[i].length;
         }
         settle();
      }

      void Reader::nextPiece()
      {
         do {
            mrti_bytes const piece = *_next++;
            std::size_t const here = piece.length < _beyond ? piece.length : _beyond;
            _position = piece.data;
            _end = piece.data + here;
            _beyond -= here;
         } while (_position == _end && _beyond != 0);
      }

      std::uint64_t Reader::varint()
      {
         std::uint64_t value = 0;
         for (unsigned shift = 0; shift < 64; shift += 7) {
            settle();
            if (_position == _end) {
               throw WireError("truncated varint");
            }
            unsigned char const octet = *_position++;
            value |= static_cast<std::uint64_t>(octet & 0x7F) << shift;
            if ((octet & 0x80) == 0) {
               return value;
            }
         }
         throw WireError("varint longer than ten octets");
      }

      int Reader::next()
      {
         if (remaining() == 0) {
            return 0;
         }
         std::uint64_t const tag = varint();
         _type = static_cast<unsigned>(tag & 7);
         std::uint64_t const field = tag >> 3;
         if (field == 0 || field > MAX_FIELD) {
            throw WireError("invalid field number " + std::to_string(field));
         }
         return static_cast<int>(field);
      }

      void Reader::expect(unsigned type, char const* what) const
      {
         if (_type != type) {
            throw WireError(std::string("a field that should be ") + what + " has the wire type " +
                            std::to_string(_type));
         }
      }

      std::size_t Reader::length()
      {
         std::uint64_t const length = varint();
         if (length > remaining()) {
            throw WireError("a field of " + std::to_string(length) + " octets runs past the end of its message");
         }
         return static_cast<std::size_t>(length);
      }

      Octets Reader::take(std::size_t count)
      {
         if (remaining() < count) {
            throw WireError("truncated field");
         }
         if (count != 0) {
            settle();
         }
         if (static_cast<std::size_t>(_end - _position) < count) {
            throw WireError("a value of " + std::to_string(count) + " octets is cut in two");
         }
         Octets const value(_position, count);
         _position += count;
         return value;
      }

      bool Reader::boolean()
      {
         expect(VARINT, "a bool");
         return varint() != 0;
      }

      std::uint32_t Reader::uint32()
      {
         expect(VARINT, "a uint32");
         return static_cast<std::uint32_t>(varint());
      }

      int Reader::number()
      {
         expect(VARINT, "an enumeration");
         // Of a 64-bit value the low 32 bits count, as in every protobuf implementation.
         return static_cast<std::int32_t>(static_cast<std::uint32_t>(varint()));
      }

      double Reader::float64()
      {
         expect(FIXED64, "a double");
         unsigned char const* const first = take(8).data;
         std::uint64_t bits = 0;
         for (int i = 7; i >= 0; --i) {
            bits = (bits << 8) | first[i];
         }
         double value;
         static_assert(sizeof value == sizeof bits, "double has 64 bits");
         std::memcpy(&value, &bits, sizeof value);
         return value;
      }

      Octets Reader::octets()
      {
         expect(LENGTH_DELIMITED, "octets");
         return take(length());
      }

      std::wstring Reader::text()
      {
         Octets const utf8 = octets();
         return fromUtf8(reinterpret_cast<char const*>(utf8.data), utf8.size);
      }

      Reader Reader::message()
      {
         expect(LENGTH_DELIMITED, "a message");
         std::size_t const size = length();
         Reader nested = *this;
         std::size_t const here = static_cast<std::size_t>(_end - _position);
         if (size <= here) {
            nested._end = _position + size;
            nested._beyond = 0;
            _position += size;
            return nested;
         }
         nested._beyond = size - here;
         // Past the pieces of the nested message, to where it ends.
         std::size_t left = size - here;
         _position = _end;
         while (left != 0) {
            nextPiece();
            std::size_t const present = static_cast<std::size_t>(_end - _position);
            std::size_t const passed = left < present ? left : present;
            _position += passed;
            left -= passed;
         }
         return nested;
      }

      void Reader::skip()
      {
         switch (_type) {
            case VARINT:
               varint();
               break;
            case FIXED64:
               take(8);
               break;
            case LENGTH_DELIMITED:
               message();
               break;
            case FIXED32:
               take(4);
               break;
            default:
               throw WireError("unsupported wire type " + std::to_string(_type));
         }
      }
   }
}
