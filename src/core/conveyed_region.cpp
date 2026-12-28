// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include "core/conveyed_region.h"

#include <cstdint>
#include <cstring>

#include <RTI/Exception.h>

#include "core/handles.h"

namespace microrti
{
   namespace internal
   {
      using namespace rti1516_2025;

      namespace
      {
         // How the octets of a conveyed region begin; no RTI is expected to make a region handle like it. The
         // clients of MicroRTI in other languages write the same form.
         char const MAGIC[] = "MicroRTI/conveyed-region/1:";
         std::size_t const MAGIC_SIZE = sizeof MAGIC - 1;

         void appendUint32(std::string& octets, std::uint32_t value)
         {
            for (int shift = 24; shift >= 0; shift -= 8) {
               octets += static_cast<char>(static_cast<unsigned char>(value >> shift));
            }
         }

         std::uint32_t takeUint32(Octets& rest)
         {
            if (rest.size < 4) {
               throw CouldNotDecode(L"truncated conveyed region");
            }
            std::uint32_t value = 0;
            for (int i = 0; i < 4; ++i) {
               value = (value << 8) | rest.data[i];
            }
            rest = Octets(rest.data + 4, rest.size - 4);
            return value;
         }

         ConveyedRanges rangesOf(RegionHandle const& region)
         {
            try {
               return conveyedRanges(octetsOf(region));
            } catch (CouldNotDecode const& error) {
               throw InvalidRegion(error.what());
            }
         }
      }

      RegionHandle makeConveyedRegion(ConveyedRanges const& ranges)
      {
         // In the order of the dimensions: equal regions have equal octets.
         std::string octets(MAGIC, MAGIC_SIZE);
         appendUint32(octets, static_cast<std::uint32_t>(ranges.size()));
         for (auto const& range : ranges) {
            Octets const dimension = octetsOf(range.first);
            appendUint32(octets, static_cast<std::uint32_t>(dimension.size));
            if (dimension.size != 0) {
               octets.append(reinterpret_cast<char const*>(dimension.data), dimension.size);
            }
            appendUint32(octets, static_cast<std::uint32_t>(range.second.getLowerBound()));
            appendUint32(octets, static_cast<std::uint32_t>(range.second.getUpperBound()));
         }
         return makeHandle<RegionHandle>(Octets(octets));
      }

      bool isConveyedRegion(Octets octets)
      {
         return octets.size >= MAGIC_SIZE && std::memcmp(octets.data, MAGIC, MAGIC_SIZE) == 0;
      }

      ConveyedRanges conveyedRanges(Octets octets)
      {
         if (!isConveyedRegion(octets)) {
            throw CouldNotDecode(L"not a conveyed region");
         }
         Octets rest(octets.data + MAGIC_SIZE, octets.size - MAGIC_SIZE);
         std::uint32_t const count = takeUint32(rest);
         ConveyedRanges ranges;
         for (std::uint32_t i = 0; i < count; ++i) {
            std::uint32_t const length = takeUint32(rest);
            if (length > rest.size) {
               throw CouldNotDecode(L"conveyed region with a truncated dimension");
            }
            DimensionHandle const dimension = makeHandle<DimensionHandle>(Octets(rest.data, length));
            rest = Octets(rest.data + length, rest.size - length);
            std::uint32_t const lower = takeUint32(rest);
            std::uint32_t const upper = takeUint32(rest);
            ranges[dimension] = RangeBounds(lower, upper);
         }
         if (rest.size != 0) {
            throw CouldNotDecode(L"conveyed region with octets after its ranges");
         }
         return ranges;
      }

      DimensionHandleSet conveyedDimensions(RegionHandle const& region)
      {
         DimensionHandleSet dimensions;
         for (auto const& range : rangesOf(region)) {
            dimensions.insert(range.first);
         }
         return dimensions;
      }

      RangeBounds conveyedRangeBounds(RegionHandle const& region, DimensionHandle const& dimension)
      {
         ConveyedRanges const ranges = rangesOf(region);
         auto const found = ranges.find(dimension);
         if (found == ranges.end()) {
            throw RegionDoesNotContainSpecifiedDimension(L"the region has no range for " + dimension.toString());
         }
         return found->second;
      }

      std::wstring describeConveyedRegion(Octets octets)
      {
         if (!isConveyedRegion(octets)) {
            return std::wstring();
         }
         std::wstring text = L"conveyed";
         try {
            for (auto const& range : conveyedRanges(octets)) {
               text += L' ' + range.first.toString() + L"=[" + std::to_wstring(range.second.getLowerBound()) +
                       L", " + std::to_wstring(range.second.getUpperBound()) + L')';
            }
         } catch (CouldNotDecode const&) {
            text += L", malformed";
         }
         return text;
      }
   }
}
