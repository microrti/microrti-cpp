// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// What the library does with a VariableLengthData that its header does not offer.
#pragma once

#include <vector>

#include <RTI/VariableLengthData.h>

namespace rti1516_2025
{
   // The header names this class for the implementation to define.
   class VariableLengthDataFriend
   {
   public:
      // As setData, with octets that are not needed any more: `data` keeps them instead of a copy.
      static void give(VariableLengthData& data, std::vector<char>&& octets);

      // The octets where they are, null when they are in no vector: few of them, or octets of the federate.
      static std::vector<char> const* vector(VariableLengthData const& data);
   };
}
