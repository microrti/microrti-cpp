// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include "time/arithmetic.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>

#include <RTI/Exception.h>

using rti1516_2025::IllegalTimeArithmetic;
using rti1516_2025::Integer64;

namespace microrti
{
   namespace internal
   {
      namespace
      {
         Integer64 const LOWEST = std::numeric_limits<Integer64>::min();
         Integer64 const HIGHEST = std::numeric_limits<Integer64>::max();
         double const INFINITE = std::numeric_limits<double>::infinity();

         double finite(double value, double a, wchar_t const* operation, double b)
         {
            if (!std::isfinite(value)) {
               throw IllegalTimeArithmetic(toText(a) + operation + toText(b) + L" has no finite result");
            }
            return value;
         }

         // `result`, unless it is `time` again: then its neighbour on the side of `direction`, if there is one.
         double moved(double time, double result, double direction)
         {
            if (result == time && direction != 0.0) {
               return std::nextafter(time, direction > 0.0 ? INFINITE : -INFINITE);
            }
            return result;
         }
      }

      Integer64 add(Integer64 a, Integer64 b)
      {
         if (b > 0 ? a > HIGHEST - b : a < LOWEST - b) {
            throw IllegalTimeArithmetic(std::to_wstring(a) + L" + " + std::to_wstring(b) + L" overflows");
         }
         return a + b;
      }

      Integer64 subtract(Integer64 a, Integer64 b)
      {
         if (b > 0 ? a < LOWEST + b : a > HIGHEST + b) {
            throw IllegalTimeArithmetic(std::to_wstring(a) + L" - " + std::to_wstring(b) + L" overflows");
         }
         return a - b;
      }

      double add(double a, double b)
      {
         return finite(a + b, a, L" + ", b);
      }

      double subtract(double a, double b)
      {
         return finite(a - b, a, L" - ", b);
      }

      double moveForward(double time, double interval)
      {
         return finite(moved(time, time + interval, interval), time, L" + ", interval);
      }

      double moveBack(double time, double interval)
      {
         return finite(moved(time, time - interval, -interval), time, L" - ", interval);
      }

      std::wstring toText(double value)
      {
         if (std::isnan(value)) {
            return L"nan";
         }
         if (std::isinf(value)) {
            return value > 0.0 ? L"inf" : L"-inf";
         }
         // The least number of decimals that is enough; sixteen always are. The functions of C write and
         // read with the point of the same locale.
         char buffer[64];
         int decimals = 0;
         for (; decimals < 17; ++decimals) {
            std::snprintf(buffer, sizeof buffer, "%.*e", decimals, value);
            if (std::strtod(buffer, nullptr) == value) {
               break;
            }
         }
         long const exponent = std::strtol(std::strchr(buffer, 'e') + 1, nullptr, 10);
         if (exponent >= -5 && exponent < 17) {
            int const places = decimals > exponent ? decimals - static_cast<int>(exponent) : 0;
            std::snprintf(buffer, sizeof buffer, "%.*f", places, value);
         }
         std::wstring text;
         for (char const* c = buffer; *c != '\0'; ++c) {
            if ((*c >= '0' && *c <= '9') || *c == '-' || *c == '+' || *c == 'e') {
               text.push_back(static_cast<wchar_t>(*c));
            } else if (text.back() != L'.') {
               text.push_back(L'.');
            }
         }
         return text;
      }
   }
}
