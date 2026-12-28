// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The time elements with the predefined logical times, whose octets are those of the vectors of the Rust crate
// (logical_time_integer and the three others of rust-vectors.txt).

#include <limits>

#include <RTI/encoding/HLAlogicalTime.h>
#include <RTI/encoding/HLAlogicalTimeInterval.h>
#include <RTI/time/HLAfloat64Interval.h>
#include <RTI/time/HLAfloat64Time.h>
#include <RTI/time/HLAinteger64Interval.h>
#include <RTI/time/HLAinteger64Time.h>

#include "checks.h"

using namespace encoding_tests;

namespace
{
   // An element with a value, the octets, and the value a time of the same class gets from them. `other` is any
   // other value.
   template <class E, class V> void checkTime(V const& value, V other, std::string const& expected)
   {
      E const element(nullptr, value);
      E blank(nullptr, other);
      checkEncoding(element, blank, 4, expected);
      blank.get(other);
      CHECK((other == value));

      // The octets of a time and one more, and half a time.
      E wrong(nullptr);
      Octets longer = octets(expected);
      longer[3] = 9;
      longer.push_back(1);
      CHECK(decodes(wrong, longer));
      CHECK_THROWS_AS(wrong.get(other), EncoderException);
      wrong.decode(data("00 00 00 04 00 00 00 05"));
      CHECK_THROWS_AS(wrong.get(other), EncoderException);
      CHECK_THROWS_AS(E(nullptr).get(other), EncoderException);
   }
}

TEST_CASE("the predefined logical times in the time elements")
{
   checkTime<HLAlogicalTime>(HLAinteger64Time(5), HLAinteger64Time(1), "00 00 00 08 00 00 00 00 00 00 00 05");
   checkTime<HLAlogicalTime>(HLAfloat64Time(1.0), HLAfloat64Time(2.0), "00 00 00 08 3f f0 00 00 00 00 00 00");
   checkTime<HLAlogicalTimeInterval>(HLAinteger64Interval(-3), HLAinteger64Interval(1),
                                     "00 00 00 08 ff ff ff ff ff ff ff fd");
   checkTime<HLAlogicalTimeInterval>(HLAfloat64Interval(0.5), HLAfloat64Interval(1.0),
                                     "00 00 00 08 3f e0 00 00 00 00 00 00");
}

TEST_CASE("the time says which octets are a value, and is left as it was by the others")
{
   HLAfloat64Time time(1.5);
   HLAlogicalTime element(nullptr);
   // A NaN is no logical time; an infinity is one.
   element.decode(data("00 00 00 08 7f f8 00 00 00 00 00 00"));
   CHECK_THROWS_AS(element.get(time), EncoderException);
   CHECK(time.getTime() == 1.5);
   element.decode(data("00 00 00 08 7f f0 00 00 00 00 00 00"));
   element.get(time);
   CHECK(time.getTime() == std::numeric_limits<double>::infinity());
}
