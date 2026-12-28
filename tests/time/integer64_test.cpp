// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// HLAinteger64Time and HLAinteger64Interval (12.4.1, table 21): the values.

#include <limits>

#include "time/support.h"

using namespace rti1516_2025;
using support::encoded;

namespace
{
   using Time = HLAinteger64Time;
   using Interval = HLAinteger64Interval;

   Integer64 const MAX = std::numeric_limits<Integer64>::max();
   Integer64 const MIN = std::numeric_limits<Integer64>::min();
}

TEST_CASE("integer: the standard values are those of table 21")
{
   HLAinteger64TimeFactory factory;
   CHECK(encoded(*factory.makeInitial()) == "0000000000000000");
   CHECK(encoded(*factory.makeFinal()) == "7fffffffffffffff");
   CHECK(encoded(*factory.makeZero()) == "0000000000000000");
   CHECK(encoded(*factory.makeEpsilon()) == "0000000000000001");
}

TEST_CASE("integer: only the standard values answer to their name")
{
   for (Integer64 const value : {Integer64(1), Integer64(-1), Integer64(42), MAX - 1, MIN}) {
      CAPTURE(value);
      CHECK_FALSE(Time(value).isInitial());
      CHECK_FALSE(Time(value).isFinal());
   }
   for (Integer64 const value : {Integer64(2), Integer64(-1), MAX, MIN}) {
      CAPTURE(value);
      CHECK_FALSE(Interval(value).isZero());
      CHECK_FALSE(Interval(value).isEpsilon());
   }
   CHECK(Time(0).isInitial());
   CHECK_FALSE(Time(0).isFinal());
   CHECK(Time(MAX).isFinal());
   CHECK_FALSE(Time(MAX).isInitial());
   CHECK(Interval(0).isZero());
   CHECK_FALSE(Interval(0).isEpsilon());
   CHECK(Interval(1).isEpsilon());
   CHECK_FALSE(Interval(1).isZero());
}

TEST_CASE("integer: a value keeps its number")
{
   for (Integer64 const value : {Integer64(0), Integer64(7), Integer64(-7), MAX, MIN}) {
      CAPTURE(value);
      Time time(value);
      CHECK(time.getTime() == value);
      CHECK(static_cast<Integer64>(time) == value);
      time.setTime(3);
      CHECK(time.getTime() == 3);
      time.setTime(value);
      CHECK(time.getTime() == value);

      Interval interval(value);
      CHECK(interval.getInterval() == value);
      CHECK(static_cast<Integer64>(interval) == value);
      interval.setInterval(3);
      CHECK(interval.getInterval() == 3);
      interval.setInterval(value);
      CHECK(interval.getInterval() == value);
   }
}

TEST_CASE("integer: a time moves by an interval")
{
   Time time(42);
   Interval const seven(7);
   CHECK(&(time += seven) == &time);
   CHECK(time.getTime() == 49);
   CHECK(&(time -= Interval(50)) == &time);
   CHECK(time.getTime() == -1);
   time += Interval(-9);
   CHECK(time.getTime() == -10);
   time -= Interval(-10);
   CHECK(time.isInitial());
   CHECK(seven.getInterval() == 7);

   time.setTime(MAX - 1);
   time += Interval(1);
   CHECK(time.isFinal());
   time.setTime(MIN + 1);
   time -= Interval(1);
   CHECK(time.getTime() == MIN);
   time.setTime(-1);
   time -= Interval(MIN);
   CHECK(time.isFinal());
}

TEST_CASE("integer: a time that overflows is IllegalTimeArithmetic and stays as it was")
{
   auto const refused = [](Integer64 start, Integer64 step, bool add) {
      CAPTURE(start);
      CAPTURE(step);
      Time time(start);
      Interval const interval(step);
      if (add) {
         CHECK_THROWS_AS(time += interval, IllegalTimeArithmetic);
      } else {
         CHECK_THROWS_AS(time -= interval, IllegalTimeArithmetic);
      }
      CHECK(time.getTime() == start);

      Interval sum(start);
      if (add) {
         CHECK_THROWS_AS(sum += interval, IllegalTimeArithmetic);
      } else {
         CHECK_THROWS_AS(sum -= interval, IllegalTimeArithmetic);
      }
      CHECK(sum.getInterval() == start);
   };
   refused(MAX, 1, true);
   refused(1, MAX, true);
   refused(MIN, -1, true);
   refused(-1, MIN, true);
   refused(MIN, MIN, true);
   refused(MIN, 1, false);
   refused(-2, MAX, false);
   refused(MAX, -1, false);
   refused(0, MIN, false);
   refused(MAX, MIN, false);
}

TEST_CASE("integer: intervals add and subtract")
{
   Interval interval(7);
   CHECK(&(interval += Interval(5)) == &interval);
   CHECK(interval.getInterval() == 12);
   CHECK(&(interval -= Interval(20)) == &interval);
   CHECK(interval.getInterval() == -8);
   interval += interval;
   CHECK(interval.getInterval() == -16);
   interval -= interval;
   CHECK(interval.isZero());
   interval -= Interval(MAX);
   interval -= Interval(1);
   CHECK(interval.getInterval() == MIN);
}

TEST_CASE("integer: the difference of two times has the sign of minuend - subtrahend")
{
   Interval difference(99);
   difference.setToDifference(Time(10), Time(3));
   CHECK(difference.getInterval() == 7);
   difference.setToDifference(Time(3), Time(10));
   CHECK(difference.getInterval() == -7);
   difference.setToDifference(Time(MAX), Time(0));
   CHECK(difference.getInterval() == MAX);
   Time const same(5);
   difference.setToDifference(same, same);
   CHECK(difference.isZero());

   difference.setInterval(99);
   CHECK_THROWS_AS(difference.setToDifference(Time(MAX), Time(-1)), IllegalTimeArithmetic);
   CHECK_THROWS_AS(difference.setToDifference(Time(-2), Time(MAX)), IllegalTimeArithmetic);
   CHECK(difference.getInterval() == 99);
}

TEST_CASE("integer: the order is that of the numbers")
{
   Integer64 const ascending[] = {MIN, -2, -1, 0, 1, 42, MAX - 1, MAX};
   for (Integer64 const a : ascending) {
      for (Integer64 const b : ascending) {
         CAPTURE(a);
         CAPTURE(b);
         LogicalTime const& time = Time(a);
         CHECK((time < Time(b)) == (a < b));
         CHECK((time <= Time(b)) == (a <= b));
         CHECK((time > Time(b)) == (a > b));
         CHECK((time >= Time(b)) == (a >= b));
         CHECK((time == Time(b)) == (a == b));

         LogicalTimeInterval const& interval = Interval(a);
         CHECK((interval < Interval(b)) == (a < b));
         CHECK((interval <= Interval(b)) == (a <= b));
         CHECK((interval > Interval(b)) == (a > b));
         CHECK((interval >= Interval(b)) == (a >= b));
         CHECK((interval == Interval(b)) == (a == b));
      }
   }
}

TEST_CASE("integer: the encoded form is HLAinteger64BE")
{
   CHECK(encoded(Time(0x0102030405060708)) == "0102030405060708");
   CHECK(encoded(Time(-1)) == "ffffffffffffffff");
   CHECK(encoded(Time(-2)) == "fffffffffffffffe");
   CHECK(encoded(Time(MIN)) == "8000000000000000");
   CHECK(encoded(Interval(0x0102030405060708)) == "0102030405060708");
   CHECK(encoded(Interval(MIN)) == "8000000000000000");

   Time time;
   time.decode(support::data("0102030405060708"));
   CHECK(time.getTime() == 0x0102030405060708);
   time.decode(support::data("fffffffffffffffe"));
   CHECK(time.getTime() == -2);
   Interval interval;
   interval.decode(support::data("8000000000000000"));
   CHECK(interval.getInterval() == MIN);
}

TEST_CASE("integer: the text is the decimal number")
{
   CHECK(Time(0).toString() == L"0");
   CHECK(Time(-42).toString() == L"-42");
   CHECK(Time(MAX).toString() == L"9223372036854775807");
   CHECK(Interval(MIN).toString() == L"-9223372036854775808");
}
