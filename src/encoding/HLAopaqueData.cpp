// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// HLAopaqueData: a variable array of HLAbyte (IEEE 1516.2-2025, 4.14.6), octets that are not interpreted.

#include <RTI/encoding/HLAopaqueData.h>

#include <cstring>

#include <RTI/VariableLengthData.h>

#include "encoding/wire.h"

using namespace microrti::internal;

namespace rti1516_2025
{
   // Octets of its own, or in a buffer of the caller. The header gives that buffer by the address of a
   // pointer: the pointer is read at each use, so the caller may move its buffer. This library has not
   // allocated it and never replaces it: what does not fit is refused, and the buffer keeps its content.
   class HLAopaqueDataImplementation
   {
   public:
      HLAopaqueDataImplementation() = default;

      HLAopaqueDataImplementation(Octet const* data, size_t size)
      {
         set(data, size);
      }

      HLAopaqueDataImplementation(HLAopaqueDataImplementation const&) = delete;
      HLAopaqueDataImplementation& operator=(HLAopaqueDataImplementation const&) = delete;

      Octet const* data() const
      {
         return _lent != nullptr ? *_lent : _own.data();
      }

      size_t size() const
      {
         return _lent != nullptr ? _lentUsed : _own.size();
      }

      size_t capacity() const
      {
         return _lent != nullptr ? _lentSize : _own.size();
      }

      // The octets to encode: refuses a buffer the caller has taken away since.
      Octet const* readable() const
      {
         if (data() == nullptr && size() != 0) {
            refuse(L"HLAopaqueData: the pointer to the external memory is null");
         }
         return data();
      }

      void refer(Octet** lent, size_t bufferSize, size_t dataSize)
      {
         if (lent == nullptr || *lent == nullptr) {
            refuse(L"HLAopaqueData: null external memory");
         }
         if (bufferSize == 0) {
            refuse(L"HLAopaqueData: external memory of 0 octets");
         }
         checkFits(dataSize, bufferSize);
         _lent = lent;
         _lentSize = bufferSize;
         _lentUsed = dataSize;
         _own.clear();
      }

      void set(Octet const* data, size_t size)
      {
         if (data == nullptr && size != 0) {
            refuse(L"HLAopaqueData: a null pointer to " + std::to_wstring(size) + L" octet(s)");
         }
         if (_lent == nullptr) {
            // The new octets may be a part of the present ones: copied before those go.
            Octets copy;
            if (size != 0) {
               copy.assign(data, data + size);
            }
            _own.swap(copy);
            return;
         }
         checkFits(size, _lentSize);
         if (size != 0) {
            if (*_lent == nullptr) {
               refuse(L"HLAopaqueData: the pointer to the external memory is null");
            }
            std::memmove(*_lent, data, size);
         }
         _lentUsed = size;
      }

   private:
      static void checkFits(size_t dataSize, size_t bufferSize)
      {
         if (dataSize > bufferSize) {
            refuse(L"HLAopaqueData: " + std::to_wstring(dataSize) + L" octet(s) in external memory of "
               + std::to_wstring(bufferSize));
         }
      }

      Octets _own;
      Octet** _lent = nullptr;
      size_t _lentSize = 0;
      size_t _lentUsed = 0;
   };

   HLAopaqueData::HLAopaqueData() : _impl(new HLAopaqueDataImplementation()) {}

   HLAopaqueData::HLAopaqueData(Octet const* inData, size_t dataSize)
      : _impl(new HLAopaqueDataImplementation(inData, dataSize))
   {
   }

   HLAopaqueData::HLAopaqueData(Octet** inData, size_t bufferSize, size_t dataSize) : _impl(nullptr)
   {
      std::unique_ptr<HLAopaqueDataImplementation> impl(new HLAopaqueDataImplementation());
      impl->refer(inData, bufferSize, dataSize);
      _impl = impl.release();
   }

   HLAopaqueData::HLAopaqueData(HLAopaqueData const& rhs)
      : DataElement(rhs), _impl(new HLAopaqueDataImplementation(rhs._impl->readable(), rhs._impl->size()))
   {
   }

   HLAopaqueData::~HLAopaqueData()
   {
      delete _impl;
   }

   std::unique_ptr<DataElement> HLAopaqueData::clone() const
   {
      return std::unique_ptr<DataElement>(new HLAopaqueData(*this));
   }

   VariableLengthData HLAopaqueData::encode() const
   {
      return encoded(*this);
   }

   void HLAopaqueData::encode(VariableLengthData& inData) const
   {
      encodeTo(*this, inData);
   }

   void HLAopaqueData::encodeInto(std::vector<Octet>& buffer) const
   {
      Octet const* const data = _impl->readable();
      appendCount(buffer, _impl->size());
      if (_impl->size() != 0) {
         buffer.insert(buffer.end(), data, data + _impl->size());
      }
   }

   HLAopaqueData& HLAopaqueData::decode(VariableLengthData const& inData)
   {
      decodeAll(*this, inData);
      return *this;
   }

   size_t HLAopaqueData::decodeFrom(std::vector<Octet> const& buffer, size_t index)
   {
      size_t const count = readCount(buffer.data(), buffer.size(), index);
      size_t const first = index + COUNT_SIZE;
      _impl->set(buffer.data() + first, count);
      return first + count;
   }

   size_t HLAopaqueData::getEncodedLength() const
   {
      _impl->readable();
      Octets count;
      appendCount(count, _impl->size());
      return count.size() + _impl->size();
   }

   unsigned int HLAopaqueData::getOctetBoundary() const
   {
      return COUNT_SIZE;
   }

   size_t HLAopaqueData::bufferLength() const
   {
      return _impl->capacity();
   }

   size_t HLAopaqueData::dataLength() const
   {
      return _impl->size();
   }

   HLAopaqueData& HLAopaqueData::setDataPointer(Octet** inData, size_t bufferSize, size_t dataSize)
   {
      _impl->refer(inData, bufferSize, dataSize);
      return *this;
   }

   HLAopaqueData& HLAopaqueData::set(Octet const* inData, size_t dataSize)
   {
      _impl->set(inData, dataSize);
      return *this;
   }

   Octet const* HLAopaqueData::get() const
   {
      return _impl->data();
   }
}
