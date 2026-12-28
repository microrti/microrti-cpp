// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include "core/handles.h"

#include <climits>
#include <cstdint>
#include <cstring>
#include <ostream>
#include <type_traits>

#include "core/conveyed_region.h"

namespace microrti
{
   namespace internal
   {
      namespace
      {
         // Negative, zero or positive: the order of the octets, a beginning before what continues it. The invalid
         // handle, without octets, comes first.
         int compare(Octets left, Octets right)
         {
            std::size_t const common = left.size < right.size ? left.size : right.size;
            int const order = common == 0 ? 0 : std::memcmp(left.data, right.data, common);
            if (order != 0) {
               return order;
            }
            return left.size == right.size ? 0 : (left.size < right.size ? -1 : 1);
         }

         // FNV-1a.
         long hashOf(Octets octets)
         {
            std::uint32_t hash = 2166136261u;
            for (std::size_t i = 0; i < octets.size; ++i) {
               hash = (hash ^ octets.data[i]) * 16777619u;
            }
            return static_cast<long>(hash & static_cast<std::uint32_t>(LONG_MAX));
         }

         std::size_t copyTo(Octets octets, void* buffer, std::size_t size, wchar_t const* kind)
         {
            if (size < octets.size) {
               throw rti1516_2025::CouldNotEncode(std::wstring(kind) + L" takes " + std::to_wstring(octets.size) +
                                                  L" octets, the buffer has " + std::to_wstring(size));
            }
            if (octets.size != 0) {
               if (buffer == nullptr) {
                  throw rti1516_2025::CouldNotEncode(std::wstring(kind) + L": the buffer is null");
               }
               std::memcpy(buffer, octets.data, octets.size);
            }
            return octets.size;
         }

         // The kind and the octets in hexadecimal: not the name of what the handle designates. The ranges of a
         // conveyed region are written out, whose dimensions are never taken for regions in turn: the octets may
         // come from another federate, nested as deep as it likes.
         std::wstring describe(wchar_t const* kind, Octets octets, bool region)
         {
            std::wstring text(kind);
            if (octets.size == 0) {
               return text + L"(invalid)";
            }
            std::wstring const ranges = region ? describeConveyedRegion(octets) : std::wstring();
            if (!ranges.empty()) {
               return text + L'(' + ranges + L')';
            }
            text += L'(';
            for (std::size_t i = 0; i < octets.size; ++i) {
               text += L"0123456789abcdef"[octets.data[i] >> 4];
               text += L"0123456789abcdef"[octets.data[i] & 0xF];
            }
            return text + L')';
         }
      }
   }
}

namespace rti1516_2025
{
   using microrti::internal::Octets;
   using microrti::internal::octetsOf;

#define DEFINE_HANDLE(Kind)                                                                         \
   Kind::Kind() : _impl(nullptr) {}                                                                 \
                                                                                                    \
   Kind::~Kind() noexcept                                                                           \
   {                                                                                                \
      if (_impl != nullptr && _impl->release()) {                                                   \
         delete _impl;                                                                              \
      }                                                                                             \
   }                                                                                                \
                                                                                                    \
   Kind::Kind(Kind const& rhs) : _impl(rhs._impl)                                                   \
   {                                                                                                \
      if (_impl != nullptr) {                                                                       \
         _impl->retain();                                                                           \
      }                                                                                             \
   }                                                                                                \
                                                                                                    \
   Kind& Kind::operator=(Kind const& rhs)                                                           \
   {                                                                                                \
      if (rhs._impl != nullptr) {                                                                   \
         rhs._impl->retain();                                                                       \
      }                                                                                             \
      if (_impl != nullptr && _impl->release()) {                                                   \
         delete _impl;                                                                              \
      }                                                                                             \
      _impl = rhs._impl;                                                                            \
      return *this;                                                                                 \
   }                                                                                                \
                                                                                                    \
   Kind::Kind(Kind##Implementation* impl) : _impl(impl) {}                                          \
                                                                                                    \
   Kind::Kind(VariableLengthData const& encodedValue)                                               \
      : _impl(encodedValue.size() == 0                                                              \
                 ? nullptr                                                                          \
                 : new Kind##Implementation(Octets(encodedValue.data(), encodedValue.size())))      \
   {                                                                                                \
   }                                                                                                \
                                                                                                    \
   Kind##Implementation const* Kind::getImplementation() const                                      \
   {                                                                                                \
      return _impl;                                                                                 \
   }                                                                                                \
                                                                                                    \
   Kind##Implementation* Kind::getImplementation()                                                  \
   {                                                                                                \
      return _impl;                                                                                 \
   }                                                                                                \
                                                                                                    \
   bool Kind::isValid() const                                                                       \
   {                                                                                                \
      return _impl != nullptr;                                                                      \
   }                                                                                                \
                                                                                                    \
   bool Kind::operator==(Kind const& rhs) const                                                     \
   {                                                                                                \
      return _impl == rhs._impl || microrti::internal::compare(octetsOf(*this), octetsOf(rhs)) == 0; \
   }                                                                                                \
                                                                                                    \
   bool Kind::operator!=(Kind const& rhs) const                                                     \
   {                                                                                                \
      return !(*this == rhs);                                                                       \
   }                                                                                                \
                                                                                                    \
   bool Kind::operator<(Kind const& rhs) const                                                      \
   {                                                                                                \
      return _impl != rhs._impl && microrti::internal::compare(octetsOf(*this), octetsOf(rhs)) < 0; \
   }                                                                                                \
                                                                                                    \
   long Kind::hash() const                                                                          \
   {                                                                                                \
      return microrti::internal::hashOf(octetsOf(*this));                                           \
   }                                                                                                \
                                                                                                    \
   VariableLengthData Kind::encode() const                                                          \
   {                                                                                                \
      Octets const octets = octetsOf(*this);                                                        \
      return VariableLengthData(octets.data, octets.size);                                          \
   }                                                                                                \
                                                                                                    \
   void Kind::encode(VariableLengthData& buffer) const                                              \
   {                                                                                                \
      Octets const octets = octetsOf(*this);                                                        \
      buffer.setData(octets.data, octets.size);                                                     \
   }                                                                                                \
                                                                                                    \
   size_t Kind::encode(void* buffer, size_t bufferSize) const                                       \
   {                                                                                                \
      return microrti::internal::copyTo(octetsOf(*this), buffer, bufferSize, L## #Kind);            \
   }                                                                                                \
                                                                                                    \
   size_t Kind::encodedLength() const                                                               \
   {                                                                                                \
      return octetsOf(*this).size;                                                                  \
   }                                                                                                \
                                                                                                    \
   std::wstring Kind::toString() const                                                              \
   {                                                                                                \
      return microrti::internal::describe(L## #Kind, octetsOf(*this),                               \
                                          std::is_same<Kind, RegionHandle>::value);                 \
   }                                                                                                \
                                                                                                    \
   std::wostream& operator<<(std::wostream& stream, Kind const& handle)                             \
   {                                                                                                \
      return stream << handle.toString();                                                           \
   }

   MICRORTI_HANDLES(DEFINE_HANDLE)
#undef DEFINE_HANDLE
}
