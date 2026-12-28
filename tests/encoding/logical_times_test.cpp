// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// HLAlogicalTime and HLAlogicalTimeInterval: arrays of HLAbyte in the standard MIM (IEEE 1516.1-2025,
// clause 11), with the encoded form of a time.

#include <RTI/encoding/HLAlogicalTime.h>
#include <RTI/encoding/HLAlogicalTimeInterval.h>

#include "checks.h"
#include "fake_times.h"

using namespace encoding_tests;

namespace
{
   struct Times
   {
      typedef HLAlogicalTime Element;
      typedef FakeTime Value;
   };

   struct Intervals
   {
      typedef HLAlogicalTimeInterval Element;
      typedef FakeInterval Value;
   };

   // An ambassador is not used: the element works before any federate has joined.
   RTIambassador const* const NO_AMBASSADOR = nullptr;
}

TEST_CASE_TEMPLATE("a time is a count and its encoded form", T, Times, Intervals)
{
   typedef typename T::Element E;
   typedef typename T::Value V;
   E const element(NO_AMBASSADOR, V(5));
   E blank(NO_AMBASSADOR, V(-1));
   checkEncoding(element, blank, 4, "00 00 00 08 00 00 00 00 00 00 00 05");
   V value(0);
   blank.get(value);
   CHECK(value.value == 5);
   CHECK(&blank.set(V(-3)) == &blank);
   blank.get(value);
   CHECK(value.value == -3);
   CHECK(hex(blank.encode()) == "00 00 00 08 ff ff ff ff ff ff ff fd");
}

TEST_CASE_TEMPLATE("a time that is not defined is the empty array", T, Times, Intervals)
{
   typedef typename T::Element E;
   typedef typename T::Value V;
   E blank(NO_AMBASSADOR, V(5));
   checkEncoding(E(NO_AMBASSADOR), blank, 4, "00 00 00 00");
   V value(7);
   CHECK_THROWS_AS(blank.get(value), EncoderException);
   CHECK(value.value == 7);
   try {
      blank.get(value);
   } catch (EncoderException const& e) {
      CHECK((e.what() == L"the element holds no time"));
   }
}

TEST_CASE_TEMPLATE("a time element keeps and copies the value it is given", T, Times, Intervals)
{
   typedef typename T::Element E;
   typedef typename T::Value V;
   V value(5);
   E element(NO_AMBASSADOR, value);
   E copy(element);
   value.value = 6;
   element.set(value);
   copy.get(value);
   CHECK(value.value == 5);
   element.get(value);
   CHECK(value.value == 6);
}

TEST_CASE_TEMPLATE("the exceptions of a time become an EncoderException that names them", T, Times, Intervals)
{
   typedef typename T::Element E;
   typedef typename T::Value V;
   V const mute(1, TimeFault::DOES_NOT_ENCODE);
   CHECK_THROWS_AS(E(NO_AMBASSADOR, mute), EncoderException);
   E element(NO_AMBASSADOR, V(5));
   CHECK_THROWS_AS(element.set(mute), EncoderException);
   V value(0);
   element.get(value);
   CHECK(value.value == 5);
   for (TimeFault fault : {TimeFault::DOES_NOT_DECODE, TimeFault::INTERNAL_ERROR, TimeFault::IS_SHORTER}) {
      V wrong(0, fault);
      CHECK_THROWS_AS(element.get(wrong), EncoderException);
   }
   V deaf(0, TimeFault::DOES_NOT_DECODE);
   try {
      element.get(deaf);
   } catch (EncoderException const& e) {
      CHECK((e.what() == L"the time could not be decoded: CouldNotDecode: not a time"));
   }
}

TEST_CASE_TEMPLATE("octets that are no time are refused when the value is asked for", T, Times, Intervals)
{
   typedef typename T::Element E;
   typedef typename T::Value V;
   E element(NO_AMBASSADOR);
   V value(7);
   element.decode(data("00 00 00 02 01 02"));
   CHECK_THROWS_AS(element.get(value), EncoderException);
   // A time that reads the first octets only is not what was sent.
   element.decode(data("00 00 00 09 01 02 03 04 05 06 07 08 09"));
   CHECK_THROWS_AS(element.get(value), EncoderException);
   for (char const* wrong : {"ff ff ff ff", "00 00 00 08 00 00", "7f ff ff ff 00"}) {
      CHECK_THROWS_AS(element.decode(data(wrong)), EncoderException);
   }
   CHECK(hex(element.encode()) == "00 00 00 09 01 02 03 04 05 06 07 08 09");
}

TEST_CASE("the types of the time elements, and times inside other elements")
{
   HLAlogicalTime const time(NO_AMBASSADOR, FakeTime(1));
   HLAlogicalTimeInterval const interval(NO_AMBASSADOR, FakeInterval(2));
   CHECK(time.isSameTypeAs(HLAlogicalTime(NO_AMBASSADOR)));
   CHECK_FALSE(time.isSameTypeAs(interval));
   CHECK_FALSE(interval.isSameTypeAs(time));
   HLAfixedRecord blank = record(octet(0), HLAlogicalTime(NO_AMBASSADOR), HLAlogicalTimeInterval(NO_AMBASSADOR));
   checkEncoding(record(octet(9), time, interval), blank, 4,
                 "09 00 00 00 00 00 00 08 00 00 00 00 00 00 00 01 00 00 00 08 00 00 00 00 00 00 00 02");
}
