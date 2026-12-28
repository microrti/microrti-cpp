// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include <RTI/VariableLengthData.h>

#include <memory>
#include <vector>

namespace rti1516_2025
{
   // Octets of its own (`owned`), or octets elsewhere: lent by setDataPointer (no `release`), or given by
   // takeDataPointer. A copy always has octets of its own.
   class VariableLengthDataImplementation
   {
   public:
      VariableLengthDataImplementation() = default;

      VariableLengthDataImplementation(void const* data, size_t size)
      {
         assign(data, size);
      }

      VariableLengthDataImplementation(VariableLengthDataImplementation const&) = delete;
      VariableLengthDataImplementation& operator=(VariableLengthDataImplementation const&) = delete;

      ~VariableLengthDataImplementation()
      {
         releaseForeign();
      }

      void const* data() const
      {
         return _foreign != nullptr ? _foreign : (_owned.empty() ? nullptr : _owned.data());
      }

      size_t size() const
      {
         return _foreign != nullptr ? _foreignSize : _owned.size();
      }

      void assign(void const* data, size_t size)
      {
         // The new octets may be the present ones, or a part of them: copy before anything is released.
         unsigned char const* first = static_cast<unsigned char const*>(data);
         std::vector<unsigned char> copy;
         if (first != nullptr && size != 0) {
            copy.assign(first, first + size);
         }
         releaseForeign();
         _owned.swap(copy);
      }

      void refer(void* data, size_t size, VariableLengthDataDeleteFunction release, bool take)
      {
         releaseForeign();
         _owned.clear();
         if (data != nullptr) {
            _foreign = data;
            _foreignSize = size;
            _release = release;
            _taken = take;
         }
      }

   private:
      void releaseForeign()
      {
         if (_foreign != nullptr && _taken) {
            if (_release != nullptr) {
               _release(_foreign);
            } else {
               delete[] static_cast<char*>(_foreign);
            }
         }
         _foreign = nullptr;
         _foreignSize = 0;
         _release = nullptr;
         _taken = false;
      }

      std::vector<unsigned char> _owned;
      void* _foreign = nullptr;
      size_t _foreignSize = 0;
      VariableLengthDataDeleteFunction _release = nullptr;
      bool _taken = false;
   };

   VariableLengthData::VariableLengthData() : _impl(new VariableLengthDataImplementation()) {}

   VariableLengthData::VariableLengthData(void const* inData, size_t inSize)
      : _impl(new VariableLengthDataImplementation(inData, inSize))
   {
   }

   VariableLengthData::VariableLengthData(VariableLengthData const& rhs)
      : _impl(new VariableLengthDataImplementation(rhs.data(), rhs.size()))
   {
   }

   VariableLengthData::~VariableLengthData()
   {
      delete _impl;
   }

   VariableLengthData& VariableLengthData::operator=(VariableLengthData const& rhs)
   {
      if (this != &rhs) {
         _impl->assign(rhs.data(), rhs.size());
      }
      return *this;
   }

   void const* VariableLengthData::data() const
   {
      return _impl->data();
   }

   size_t VariableLengthData::size() const
   {
      return _impl->size();
   }

   void VariableLengthData::setData(void const* inData, size_t inSize)
   {
      _impl->assign(inData, inSize);
   }

   void VariableLengthData::setDataPointer(void* inData, size_t inSize)
   {
      _impl->refer(inData, inSize, nullptr, false);
   }

   void VariableLengthData::takeDataPointer(void* inData, size_t inSize, VariableLengthDataDeleteFunction func)
   {
      _impl->refer(inData, inSize, func, true);
   }
}
