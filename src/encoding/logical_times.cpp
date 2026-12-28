// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// HLAlogicalTime and HLAlogicalTimeInterval: in the standard MIM (IEEE 1516.1-2025, clause 11), variable
// arrays of HLAbyte that hold the encoded form of a time. The empty array is a time that is not defined.
//
// The elements hold that encoded form. LogicalTime has no way to make a copy, and the header has `get` give
// the value to a time of the caller, which decodes it: the element needs neither a time factory nor the
// ambassador it is constructed with, which may therefore be null, or not have joined.

#include <RTI/encoding/HLAlogicalTime.h>
#include <RTI/encoding/HLAlogicalTimeInterval.h>

#include <RTI/Exception.h>
#include <RTI/VariableLengthData.h>
#include <RTI/time/LogicalTime.h>
#include <RTI/time/LogicalTimeInterval.h>

#include "encoding/wire.h"

using namespace microrti::internal;

namespace
{
   using rti1516_2025::VariableLengthData;

   // The encoded form of a time or of an interval.
   class EncodedValue
   {
   public:
      // The exceptions of the time become an EncoderException, the only one the elements have.
      template <class T> void set(T const& value)
      {
         try {
            VariableLengthData const data = value.encode();
            Octet const* const first = static_cast<Octet const*>(data.data());
            Octets octets;
            if (data.size() != 0) {
               octets.assign(first, first + data.size());
            }
            _octets.swap(octets);
         } catch (rti1516_2025::Exception const& e) {
            refuse(L"the time could not be encoded: " + e.name() + L": " + e.what());
         }
      }

      template <class T> void get(T& value) const
      {
         if (_octets.empty()) {
            refuse(L"the element holds no time");
         }
         try {
            value.decode(VariableLengthData(_octets.data(), _octets.size()));
         } catch (rti1516_2025::Exception const& e) {
            refuse(L"the time could not be decoded: " + e.name() + L": " + e.what());
         }
         // A time that left octets is not the one that was sent.
         if (value.encodedLength() != _octets.size()) {
            refuse(L"a time of " + std::to_wstring(value.encodedLength()) + L" octet(s) decoded from "
               + std::to_wstring(_octets.size()));
         }
      }

      void append(Octets& buffer) const
      {
         appendCount(buffer, _octets.size());
         buffer.insert(buffer.end(), _octets.begin(), _octets.end());
      }

      size_t read(Octets const& buffer, size_t index)
      {
         size_t const count = readCount(buffer.data(), buffer.size(), index);
         Octet const* const first = buffer.data() + index + COUNT_SIZE;
         _octets.assign(first, first + count);
         return index + COUNT_SIZE + count;
      }

      size_t length() const
      {
         return COUNT_SIZE + _octets.size();
      }

   private:
      Octets _octets;
   };
}

#define DEFINE_TIME_ELEMENT(Name, Value)                                                                        \
   class Name##Implementation : public EncodedValue                                                             \
   {                                                                                                            \
   };                                                                                                           \
                                                                                                                \
   Name::Name(RTIambassador const*) : _impl(new Name##Implementation()) {}                                      \
                                                                                                                \
   Name::Name(RTIambassador const*, Value const& value) : _impl(nullptr)                                        \
   {                                                                                                            \
      std::unique_ptr<Name##Implementation> impl(new Name##Implementation());                                   \
      impl->set(value);                                                                                         \
      _impl = impl.release();                                                                                   \
   }                                                                                                            \
                                                                                                                \
   Name::Name(Name const& rhs) : DataElement(rhs), _impl(new Name##Implementation(*rhs._impl)) {}               \
   Name::~Name() { delete _impl; }                                                                              \
   std::unique_ptr<DataElement> Name::clone() const { return std::unique_ptr<DataElement>(new Name(*this)); }   \
   VariableLengthData Name::encode() const { return encoded(*this); }                                           \
   void Name::encode(VariableLengthData& inData) const { encodeTo(*this, inData); }                             \
   void Name::encodeInto(std::vector<Octet>& buffer) const { _impl->append(buffer); }                           \
                                                                                                                \
   Name& Name::decode(VariableLengthData const& inData)                                                         \
   {                                                                                                            \
      decodeAll(*this, inData);                                                                                 \
      return *this;                                                                                             \
   }                                                                                                            \
                                                                                                                \
   size_t Name::decodeFrom(std::vector<Octet> const& buffer, size_t index) { return _impl->read(buffer, index); } \
   size_t Name::getEncodedLength() const { return _impl->length(); }                                            \
   unsigned int Name::getOctetBoundary() const { return COUNT_SIZE; }                                           \
                                                                                                                \
   bool Name::isSameTypeAs(DataElement const& inData) const                                                     \
   {                                                                                                            \
      return dynamic_cast<Name const*>(&inData) != nullptr;                                                     \
   }                                                                                                            \
                                                                                                                \
   Name& Name::set(Value const& value)                                                                          \
   {                                                                                                            \
      _impl->set(value);                                                                                        \
      return *this;                                                                                             \
   }                                                                                                            \
                                                                                                                \
   void Name::get(Value& value) { _impl->get(value); }

namespace rti1516_2025
{
   DEFINE_TIME_ELEMENT(HLAlogicalTime, LogicalTime)
   DEFINE_TIME_ELEMENT(HLAlogicalTimeInterval, LogicalTimeInterval)
}
