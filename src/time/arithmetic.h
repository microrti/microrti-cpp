// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The arithmetic of the standardized time types, with the results of the Rust client of MicroRTI. A result
// the type cannot hold is IllegalTimeArithmetic, which the standard headers name for setToDifference alone.
#pragma once

#include <string>

#include <RTI/encoding/EncodingConfig.h>

namespace microrti
{
   namespace internal
   {
      rti1516_2025::Integer64 add(rti1516_2025::Integer64 a, rti1516_2025::Integer64 b);
      rti1516_2025::Integer64 subtract(rti1516_2025::Integer64 a, rti1516_2025::Integer64 b);

      // The rounded sum and difference; not finite is refused.
      double add(double a, double b);
      double subtract(double a, double b);

      // A time moved by an interval. An interval that is not zero always changes the time: when rounding
      // gives the time back, the result is its neighbour on the side of the interval (12.4.2).
      double moveForward(double time, double interval);
      double moveBack(double time, double interval);

      // The shortest decimal number that reads back as the value, with a point whatever the locale is.
      std::wstring toText(double value);
   }
}
