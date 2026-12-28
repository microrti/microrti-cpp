// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The protobuf wire format, as far as the Federate Protocol messages use it (Annex D of IEEE Std
// 1516.1-2025).
#pragma once

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

namespace microrti
{
   namespace internal
   {
      // Octets that belong to somebody else.
      struct Octets
      {
         unsigned char const* data = nullptr;
         std::size_t size = 0;

         Octets() = default;
         Octets(void const* first, std::size_t length)
            : data(static_cast<unsigned char const*>(first)), size(length)
         {
         }
         explicit Octets(std::string const& text) : Octets(text.data(), text.size()) {}
      };

      // A message that cannot be read. It never leaves the library: a service raises RTIinternalError instead,
      // and a callback reports a failure to the RTI.
      class WireError : public std::runtime_error
      {
      public:
         using std::runtime_error::runtime_error;
      };

      // Writes one message. As proto3 has it, a field with the default value of its type is left out; the
      // functions named present... write it whatever its value, for repeated fields and alternatives.
      class Writer
      {
      public:
         explicit Writer(std::size_t capacity = 128);

         void boolean(int field, bool value);
         void uint32(int field, std::uint32_t value);
         // The number of an enumeration.
         void number(int field, int value);
         void octets(int field, Octets value);
         void text(int field, std::wstring const& value);
         void presentOctets(int field, Octets value);
         void presentText(int field, std::wstring const& value);

         // Makes room for `size` octets at once, and for the handles and the fields around them.
         void expect(std::size_t size);

         // A nested message: what is written between `begin` and `end` is its content. `end` takes what `begin`
         // returned.
         std::size_t begin(int field);
         void end(std::size_t mark);

         Octets content() const
         {
            return Octets(_octets.data() + _first, _octets.size() - _first);
         }

      private:
         void tag(int field, unsigned type);
         void varint(std::uint64_t value);

         // The message begins at `_first`. The octets in front of it are room for the lengths of nested messages:
         // a length is known once the content is written, and a large content should not move to make place for it.
         // What `begin` returns counts from `_first`, so it holds when the message grows on that side.
         enum : std::size_t
         {
            ROOM = 16
         };
         std::vector<unsigned char> _octets;
         std::size_t _first = ROOM;
      };

      // Reads one message, field after field:
      //    while (int field = reader.next()) { read the value, or skip() }
      // A field that has another wire type than the one asked for, and anything truncated, is a WireError.
      class Reader
      {
      public:
         Reader() = default;
         explicit Reader(Octets message);

         // The number of the next field, 0 at the end of the message.
         int next();

         bool boolean();
         std::uint32_t uint32();
         int number();
         double float64();
         // The octets stay those of the message.
         Octets octets();
         std::wstring text();
         Reader message();
         void skip();

      private:
         std::uint64_t varint();
         std::size_t length();
         void expect(unsigned type, char const* what) const;
         void advance(std::size_t count);

         unsigned char const* _position = nullptr;
         unsigned char const* _end = nullptr;
         unsigned _type = 0;
      };
   }
}
