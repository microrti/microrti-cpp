// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include "foundation/data.h"

#include <cstddef>
#include <cstring>
#include <utility>

namespace rti1516_2025
{
   // Octets of its own, or octets elsewhere: lent by setDataPointer, or given by takeDataPointer. A copy always
   // has octets of its own.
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
         releaseTaken();
      }

      void const* data() const
      {
         return _data;
      }

      size_t size() const
      {
         return _size;
      }

      void assign(void const* data, size_t size)
      {
         if (data == nullptr) {
            size = 0;
         }
         // The new octets may be the present ones, or a part of them: copied before anything is released.
         std::vector<char> many;
         if (size > sizeof _few) {
            char const* const first = static_cast<char const*>(data);
            many.assign(first, first + size);
         } else if (size != 0) {
            std::memmove(_few, data, size);
         }
         own(std::move(many), size);
      }

      void give(std::vector<char>&& octets)
      {
         if (octets.size() > sizeof _few) {
            std::size_t const size = octets.size();
            own(std::move(octets), size);
         } else {
            assign(octets.data(), octets.size());
         }
      }

      std::vector<char> const* vector() const
      {
         return _data != nullptr && _data == _many.data() ? &_many : nullptr;
      }

      void refer(void* data, size_t size, VariableLengthDataDeleteFunction release, bool take)
      {
         releaseTaken();
         _many = std::vector<char>();
         _data = data;
         _size = data == nullptr ? 0 : size;
         _taken = take ? data : nullptr;
         _release = release;
      }

   private:
      // `size` octets of its own, in `many` or already in `_few`.
      void own(std::vector<char>&& many, size_t size)
      {
         releaseTaken();
         _many = std::move(many);
         _data = size == 0 ? nullptr : (size > sizeof _few ? _many.data() : _few);
         _size = size;
      }

      void releaseTaken()
      {
         if (_taken != nullptr) {
            if (_release != nullptr) {
               _release(_taken);
            } else {
               delete[] static_cast<char*>(_taken);
            }
         }
         _taken = nullptr;
      }

      void const* _data = nullptr;
      size_t _size = 0;
      void* _taken = nullptr;
      VariableLengthDataDeleteFunction _release = nullptr;
      // Its own octets: a number, a time or a handle takes no second allocation.
      std::vector<char> _many;
      alignas(std::max_align_t) char _few[32];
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

   void VariableLengthDataFriend::give(VariableLengthData& data, std::vector<char>&& octets)
   {
      data._impl->give(std::move(octets));
   }

   std::vector<char> const* VariableLengthDataFriend::vector(VariableLengthData const& data)
   {
      return data._impl->vector();
   }
}
