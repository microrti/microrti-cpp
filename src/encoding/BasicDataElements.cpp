// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The basic data representations (IEEE 1516.2-2025, 4.14.3), the simple datatypes built on them (4.14.4,
// 4.14.5) and the two strings (4.14.6). Each class of the header is a Cell, which holds the value, and a
// codec, which knows its octets.

#include <RTI/encoding/BasicDataElements.h>

#include <cstring>

#include <RTI/VariableLengthData.h>

#include "encoding/utf16.h"
#include "encoding/wire.h"

namespace microrti
{
   namespace internal
   {
      namespace
      {
         // A value of its own, or one of the caller's.
         template <class T> class Cell
         {
         public:
            Cell() : _own(), _at(&_own) {}
            explicit Cell(T const& value) : _own(value), _at(&_own) {}
            explicit Cell(T* lent) : _own(), _at(lent != nullptr ? lent : &_own) {}
            Cell(Cell const&) = delete;
            Cell& operator=(Cell const&) = delete;

            T& value() const
            {
               return *_at;
            }

            void refer(T* lent)
            {
               if (lent == nullptr) {
                  refuse(L"setDataPointer: a null pointer");
               }
               _at = lent;
            }

         private:
            T _own;
            T* _at;
         };

         // A codec has the octet boundary of the datatype, the length of the encoding of a value, `append`, and
         // `read`, which returns the index after the value and only changes the value on success.

         template <unsigned int SIZE> struct BitsOf;
         template <> struct BitsOf<1> { typedef std::uint8_t Type; };
         template <> struct BitsOf<2> { typedef std::uint16_t Type; };
         template <> struct BitsOf<4> { typedef std::uint32_t Type; };
         template <> struct BitsOf<8> { typedef std::uint64_t Type; };

         // Integers, floats (their bits, those of a NaN included), characters and octets.
         template <class T, bool BIG_ENDIAN_FIRST> struct Number
         {
            typedef typename BitsOf<sizeof(T)>::Type Bits;
            static unsigned int const BOUNDARY = sizeof(T);

            static std::size_t length(T const&)
            {
               return sizeof(T);
            }

            static void append(T const& value, Octets& buffer)
            {
               Bits bits;
               std::memcpy(&bits, &value, sizeof(bits));
               appendBits(buffer, bits, sizeof(T), BIG_ENDIAN_FIRST);
            }

            static std::size_t read(Octet const* data, std::size_t size, std::size_t index, T& value)
            {
               Bits const bits = static_cast<Bits>(readBits(data, size, index, sizeof(T), BIG_ENDIAN_FIRST));
               std::memcpy(&value, &bits, sizeof(bits));
               return index + sizeof(T);
            }
         };

         // The header does not say which octet of the pair is the most significant: it is the first one, as it
         // is written.
         template <bool BIG_ENDIAN_FIRST> struct Pair
         {
            static unsigned int const BOUNDARY = 2;

            static std::size_t length(rti1516_2025::OctetPair const&)
            {
               return 2;
            }

            static void append(rti1516_2025::OctetPair const& value, Octets& buffer)
            {
               Octet const octets[] = {BIG_ENDIAN_FIRST ? value.first : value.second,
                                       BIG_ENDIAN_FIRST ? value.second : value.first};
               buffer.insert(buffer.end(), octets, octets + 2);
            }

            static std::size_t read(Octet const* data, std::size_t size, std::size_t index,
                                    rti1516_2025::OctetPair& value)
            {
               need(size, index, 2);
               value.first = data[BIG_ENDIAN_FIRST ? index : index + 1];
               value.second = data[BIG_ENDIAN_FIRST ? index + 1 : index];
               return index + 2;
            }
         };

         // An enumerated datatype on HLAinteger32BE with two enumerators (4.14.5).
         struct Boolean
         {
            static unsigned int const BOUNDARY = 4;

            static std::size_t length(bool const&)
            {
               return 4;
            }

            static void append(bool const& value, Octets& buffer)
            {
               appendBits(buffer, value ? 1 : 0, 4, true);
            }

            static std::size_t read(Octet const* data, std::size_t size, std::size_t index, bool& value)
            {
               std::uint64_t const number = readBits(data, size, index, 4, true);
               if (number > 1) {
                  refuse(L"HLAboolean: " + std::to_wstring(number) + L" is neither HLAfalse nor HLAtrue");
               }
               value = number == 1;
               return index + 4;
            }
         };

         // One UTF-16 code unit. A wchar_t of 32 bits holds characters that take two: they do not fit.
         struct UnicodeCharacter
         {
            static unsigned int const BOUNDARY = 2;

            static std::size_t length(wchar_t const& value)
            {
               if (codeOf(value) > 0xFFFF) {
                  refuse(L"HLAunicodeChar: a character outside the Basic Multilingual Plane takes two code units");
               }
               return 2;
            }

            static void append(wchar_t const& value, Octets& buffer)
            {
               length(value);
               appendBits(buffer, codeOf(value), 2, true);
            }

            static std::size_t read(Octet const* data, std::size_t size, std::size_t index, wchar_t& value)
            {
               value = static_cast<wchar_t>(readBits(data, size, index, 2, true));
               return index + 2;
            }
         };

         // The strings are checked when they are encoded, not when they are set: `set` announces no
         // exception, and a string of the caller changes without this library knowing.
         struct AsciiString
         {
            static unsigned int const BOUNDARY = COUNT_SIZE;

            static void check(char const* text, std::size_t length)
            {
               for (std::size_t i = 0; i < length; ++i) {
                  if (static_cast<unsigned char>(text[i]) > 0x7F) {
                     refuse(L"HLAASCIIstring: the octet at index " + std::to_wstring(i) + L" is no ASCII character");
                  }
               }
            }

            static std::size_t length(std::string const& value)
            {
               check(value.data(), value.size());
               return COUNT_SIZE + value.size();
            }

            static void append(std::string const& value, Octets& buffer)
            {
               check(value.data(), value.size());
               appendCount(buffer, value.size());
               buffer.insert(buffer.end(), value.begin(), value.end());
            }

            static std::size_t read(Octet const* data, std::size_t size, std::size_t index, std::string& value)
            {
               std::size_t const count = readCount(data, size, index);
               std::size_t const first = index + COUNT_SIZE;
               if (count == 0) {
                  value.clear();
               } else {
                  check(data + first, count);
                  value.assign(data + first, count);
               }
               return first + count;
            }
         };

         struct UnicodeString
         {
            static unsigned int const BOUNDARY = COUNT_SIZE;

            static std::size_t length(std::wstring const& value)
            {
               return COUNT_SIZE + 2 * utf16Length(value);
            }

            static void append(std::wstring const& value, Octets& buffer)
            {
               appendUtf16(value, buffer);
            }

            static std::size_t read(Octet const* data, std::size_t size, std::size_t index, std::wstring& value)
            {
               return readUtf16(data, size, index, value);
            }
         };
      }
   }
}

using namespace microrti::internal;

// `...` is the codec: a template argument list has commas.
#define DEFINE_BASIC_ELEMENT(Name, Type, ...)                                                                   \
   class Name##Implementation : public Cell<Type>                                                               \
   {                                                                                                            \
   public:                                                                                                      \
      typedef __VA_ARGS__ Codec;                                                                                \
      using Cell<Type>::Cell;                                                                                   \
      Name##Implementation() = default;                                                                         \
   };                                                                                                           \
                                                                                                                \
   Name::Name() : _impl(new Name##Implementation()) {}                                                          \
   Name::Name(Type const& inData) : _impl(new Name##Implementation(inData)) {}                                  \
   Name::Name(Type* inData) : _impl(new Name##Implementation(inData)) {}                                        \
   Name::Name(Name const& rhs) : DataElement(rhs), _impl(new Name##Implementation(rhs._impl->value())) {}       \
   Name::~Name() { delete _impl; }                                                                              \
                                                                                                                \
   Name& Name::operator=(Name const& rhs)                                                                       \
   {                                                                                                            \
      _impl->value() = rhs._impl->value();                                                                      \
      return *this;                                                                                             \
   }                                                                                                            \
                                                                                                                \
   std::unique_ptr<DataElement> Name::clone() const { return std::unique_ptr<DataElement>(new Name(*this)); }   \
   VariableLengthData Name::encode() const { return encoded(*this); }                                           \
   void Name::encode(VariableLengthData& inData) const { encodeTo(*this, inData); }                             \
                                                                                                                \
   void Name::encodeInto(std::vector<Octet>& buffer) const                                                      \
   {                                                                                                            \
      Name##Implementation::Codec::append(_impl->value(), buffer);                                              \
   }                                                                                                            \
                                                                                                                \
   Name& Name::decode(VariableLengthData const& inData)                                                         \
   {                                                                                                            \
      decodeAll(*this, inData);                                                                                 \
      return *this;                                                                                             \
   }                                                                                                            \
                                                                                                                \
   size_t Name::decodeFrom(std::vector<Octet> const& buffer, size_t index)                                      \
   {                                                                                                            \
      return Name##Implementation::Codec::read(buffer.data(), buffer.size(), index, _impl->value());            \
   }                                                                                                            \
                                                                                                                \
   size_t Name::getEncodedLength() const { return Name##Implementation::Codec::length(_impl->value()); }        \
   unsigned int Name::getOctetBoundary() const { return Name##Implementation::Codec::BOUNDARY; }                \
   Integer64 Name::hash() const { return hashOf(*this); }                                                       \
   void Name::setDataPointer(Type* inData) { _impl->refer(inData); }                                            \
                                                                                                                \
   Name& Name::set(Type inData)                                                                                 \
   {                                                                                                            \
      _impl->value() = inData;                                                                                  \
      return *this;                                                                                             \
   }                                                                                                            \
                                                                                                                \
   Type Name::get() const { return _impl->value(); }                                                            \
   Name& Name::operator=(Type rhs) { return set(rhs); }                                                         \
   Name::operator Type() const { return get(); }

namespace rti1516_2025
{
   DEFINE_BASIC_ELEMENT(HLAASCIIchar, char, Number<char, true>)
   DEFINE_BASIC_ELEMENT(HLAASCIIstring, std::string, AsciiString)
   DEFINE_BASIC_ELEMENT(HLAboolean, bool, Boolean)
   DEFINE_BASIC_ELEMENT(HLAbyte, Octet, Number<Octet, true>)
   DEFINE_BASIC_ELEMENT(HLAfloat32BE, float, Number<float, true>)
   DEFINE_BASIC_ELEMENT(HLAfloat32LE, float, Number<float, false>)
   DEFINE_BASIC_ELEMENT(HLAfloat64BE, double, Number<double, true>)
   DEFINE_BASIC_ELEMENT(HLAfloat64LE, double, Number<double, false>)
   DEFINE_BASIC_ELEMENT(HLAinteger16LE, Integer16, Number<Integer16, false>)
   DEFINE_BASIC_ELEMENT(HLAinteger16BE, Integer16, Number<Integer16, true>)
   DEFINE_BASIC_ELEMENT(HLAinteger32BE, Integer32, Number<Integer32, true>)
   DEFINE_BASIC_ELEMENT(HLAinteger32LE, Integer32, Number<Integer32, false>)
   DEFINE_BASIC_ELEMENT(HLAinteger64BE, Integer64, Number<Integer64, true>)
   DEFINE_BASIC_ELEMENT(HLAinteger64LE, Integer64, Number<Integer64, false>)
   DEFINE_BASIC_ELEMENT(HLAunsignedInteger16LE, UnsignedInteger16, Number<UnsignedInteger16, false>)
   DEFINE_BASIC_ELEMENT(HLAunsignedInteger16BE, UnsignedInteger16, Number<UnsignedInteger16, true>)
   DEFINE_BASIC_ELEMENT(HLAunsignedInteger32BE, UnsignedInteger32, Number<UnsignedInteger32, true>)
   DEFINE_BASIC_ELEMENT(HLAunsignedInteger32LE, UnsignedInteger32, Number<UnsignedInteger32, false>)
   DEFINE_BASIC_ELEMENT(HLAunsignedInteger64BE, UnsignedInteger64, Number<UnsignedInteger64, true>)
   DEFINE_BASIC_ELEMENT(HLAunsignedInteger64LE, UnsignedInteger64, Number<UnsignedInteger64, false>)
   DEFINE_BASIC_ELEMENT(HLAoctet, Octet, Number<Octet, true>)
   DEFINE_BASIC_ELEMENT(HLAoctetPairBE, OctetPair, Pair<true>)
   DEFINE_BASIC_ELEMENT(HLAoctetPairLE, OctetPair, Pair<false>)
   DEFINE_BASIC_ELEMENT(HLAunicodeChar, wchar_t, UnicodeCharacter)
   DEFINE_BASIC_ELEMENT(HLAunicodeString, std::wstring, UnicodeString)
}
