// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The regions conveyed with a reflected update or a received interaction (9.1.7). The Federate Protocol does
// not pass them as handles but as their ranges (12.13.3.3 c 1). The library makes the handle itself: its
// octets hold the ranges, so that it stays usable for Get Dimension Handle Set and Get Range Bounds (10.26,
// 10.27) as long as the federate keeps it, also after encoding and decoding. The RTI does not know such a
// handle: any other service refuses it.
#pragma once

#include <map>
#include <string>

#include <RTI/Handle.h>
#include <RTI/RangeBounds.h>
#include <RTI/Typedefs.h>

#include "core/wire.h"

namespace microrti
{
   namespace internal
   {
      typedef std::map<rti1516_2025::DimensionHandle, rti1516_2025::RangeBounds> ConveyedRanges;

      rti1516_2025::RegionHandle makeConveyedRegion(ConveyedRanges const& ranges);

      // True for the octets of a handle makeConveyedRegion made.
      bool isConveyedRegion(Octets octets);

      // The ranges of a conveyed region. Throws CouldNotDecode when the octets begin like one and are none.
      ConveyedRanges conveyedRanges(Octets octets);

      // What Get Dimension Handle Set and Get Range Bounds answer for a conveyed region; raise InvalidRegion for a
      // malformed one and RegionDoesNotContainSpecifiedDimension.
      rti1516_2025::DimensionHandleSet conveyedDimensions(rti1516_2025::RegionHandle const& region);
      rti1516_2025::RangeBounds conveyedRangeBounds(rti1516_2025::RegionHandle const& region,
                                                    rti1516_2025::DimensionHandle const& dimension);

      // A conveyed region for a person; empty for the octets of anything else.
      std::wstring describeConveyedRegion(Octets octets);
   }
}
