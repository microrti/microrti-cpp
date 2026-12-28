// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// HLAfloat64Time and HLAfloat64Interval (12.4.2, table 21): the values.

#include <clocale>
#include <cmath>
#include <limits>

#include "time/support.h"

using namespace rti1516_2025;
using support::encoded;

namespace
{
   using Time = HLAfloat64Time;
   using Interval = HLAfloat64Interval;

   double const MAX = std::numeric_limits<double>::max();
   double const TINY = std::numeric_limits<double>::denorm_min();
   double const INF = std::numeric_limits<double>::infinity();
   // Quiet, signalling, negative, all bits set.
   std::string const NANS[] = {"7ff8000000000000", "7ff0000000000001", "fff8000000000000", "ffffffffffffffff"};

   std::string sum(double time, double interval)
   {
      Time result(time);
      result += Interval(interval);
      return encoded(result);
   }

   std::string difference(double time, double interval)
   {
      Time result(time);
      result -= Interval(interval);
      return encoded(result);
   }
}

TEST_CASE("float: the standard values are those of table 21")
{
   HLAfloat64TimeFactory factory;
   CHECK(encoded(*factory.makeInitial()) == "0000000000000000");
   CHECK(encoded(*factory.makeFinal()) == "7fefffffffffffff");
   CHECK(encoded(*factory.makeZero()) == "0000000000000000");
   CHECK(encoded(*factory.makeEpsilon()) == "0000000000000001");
}

TEST_CASE("float: only the standard values answer to their name")
{
   for (double const value : {TINY, -TINY, 1.0, std::nextafter(MAX, 0.0), -MAX, INF, -INF}) {
      CAPTURE(value);
      CHECK_FALSE(Time(value).isInitial());
      CHECK_FALSE(Time(value).isFinal());
   }
   for (double const value : {2 * TINY, -TINY, 1.0, MAX, INF, -INF}) {
      CAPTURE(value);
      CHECK_FALSE(Interval(value).isZero());
      CHECK_FALSE(Interval(value).isEpsilon());
   }
   CHECK(Time(0.0).isInitial());
   CHECK_FALSE(Time(0.0).isFinal());
   CHECK(Time(MAX).isFinal());
   CHECK_FALSE(Time(MAX).isInitial());
   CHECK(Interval(0.0).isZero());
   CHECK_FALSE(Interval(0.0).isEpsilon());
   CHECK(Interval(TINY).isEpsilon());
   CHECK_FALSE(Interval(TINY).isZero());
}

TEST_CASE("float: a value keeps its number")
{
   for (double const value : {0.0, 12.5, -0.1, TINY, MAX, -MAX, INF, -INF}) {
      CAPTURE(value);
      Time time(value);
      CHECK(time.getTime() == value);
      CHECK(static_cast<double>(time) == value);
      time.setTime(3.5);
      CHECK(time.getTime() == 3.5);
      time.setTime(value);
      CHECK(time.getTime() == value);

      Interval interval(value);
      CHECK(interval.getInterval() == value);
      CHECK(static_cast<double>(interval) == value);
      interval.setInterval(3.5);
      CHECK(interval.getInterval() == 3.5);
      interval.setInterval(value);
      CHECK(interval.getInterval() == value);
   }
}

TEST_CASE("float: a NaN is refused everywhere and changes nothing")
{
   HLAfloat64TimeFactory factory;
   for (std::string const& bits : NANS) {
      CAPTURE(bits);
      double const nan = support::fromBits(std::stoull(bits, nullptr, 16));
      CHECK_THROWS_AS(Time{nan}, InvalidLogicalTime);
      CHECK_THROWS_AS(factory.makeLogicalTime(nan), InvalidLogicalTime);
      CHECK_THROWS_AS(Interval{nan}, InvalidLogicalTimeInterval);
      CHECK_THROWS_AS(factory.makeLogicalTimeInterval(nan), InvalidLogicalTimeInterval);

      VariableLengthData const data = support::data(bits);
      Time time(1.5);
      CHECK_THROWS_AS(time.setTime(nan), InvalidLogicalTime);
      CHECK_THROWS_AS(time.decode(data), CouldNotDecode);
      CHECK_THROWS_AS(time.decode(data.data(), data.size()), CouldNotDecode);
      CHECK(time.getTime() == 1.5);
      Interval interval(1.5);
      CHECK_THROWS_AS(interval.setInterval(nan), InvalidLogicalTimeInterval);
      CHECK_THROWS_AS(interval.decode(data), CouldNotDecode);
      CHECK_THROWS_AS(interval.decode(data.data(), data.size()), CouldNotDecode);
      CHECK(interval.getInterval() == 1.5);

      CHECK_THROWS_AS(factory.decodeLogicalTime(data), CouldNotDecode);
      CHECK_THROWS_AS(factory.decodeLogicalTimeInterval(data), CouldNotDecode);
   }
}

TEST_CASE("float: negative zero keeps its sign and equals zero")
{
   CHECK(encoded(Time(-0.0)) == "8000000000000000");
   CHECK(encoded(Interval(-0.0)) == "8000000000000000");
   CHECK(Time(-0.0).isInitial());
   CHECK(Interval(-0.0).isZero());
   CHECK((Time(0.0) == Time(-0.0)));
   CHECK((Interval(-0.0) == Interval(0.0)));
   CHECK_FALSE((Time(-0.0) < Time(0.0)));
   Time time(1.0);
   time.decode(support::data("8000000000000000"));
   CHECK(encoded(time) == "8000000000000000");
   CHECK(encoded(Time(time)) == "8000000000000000");
}

TEST_CASE("float: a time moves by an interval")
{
   Time time(1.5);
   Interval const quarter(0.25);
   CHECK(&(time += quarter) == &time);
   CHECK(time.getTime() == 1.75);
   CHECK(&(time -= Interval(2.0)) == &time);
   CHECK(time.getTime() == -0.25);
   CHECK(quarter.getInterval() == 0.25);
   CHECK(sum(0.1, 0.2) == "3fd3333333333334");
   for (double const value : {0.0, 1.0e9, -3.5, MAX, -MAX}) {
      CAPTURE(value);
      CHECK(sum(value, 0.0) == encoded(Time(value)));
      CHECK(difference(value, 0.0) == encoded(Time(value)));
      CHECK(sum(value, -0.0) == encoded(Time(value)));
   }
}

TEST_CASE("float: an interval that rounding would absorb moves a time to its neighbour")
{
   // 1.0e9 is 41cdcd6500000000 (12.4.2).
   CHECK(sum(1.0e9, TINY) == "41cdcd6500000001");
   CHECK(difference(1.0e9, TINY) == "41cdcd64ffffffff");
   CHECK(sum(-1.0, TINY) == "bfefffffffffffff");
   CHECK(difference(-1.0, TINY) == "bff0000000000001");
   CHECK(difference(MAX, TINY) == "7feffffffffffffe");
   CHECK(sum(1.0, 1.0e-17) == "3ff0000000000001");
   CHECK(sum(1.0, -1.0e-17) == "3fefffffffffffff");
   CHECK(difference(1.0, 1.0e-17) == "3fefffffffffffff");
   CHECK(difference(1.0, -1.0e-17) == "3ff0000000000001");
   // Around zero epsilon is exact.
   CHECK(sum(0.0, TINY) == "0000000000000001");
   CHECK(sum(-0.0, TINY) == "0000000000000001");
   CHECK(difference(0.0, TINY) == "8000000000000001");
   CHECK(difference(TINY, TINY) == "0000000000000000");
}

TEST_CASE("float: a time that is not finite is IllegalTimeArithmetic and stays as it was")
{
   auto const refused = [](double start, double step, bool add) {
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
   };
   refused(MAX, TINY, true);
   refused(MAX, MAX, true);
   refused(-MAX, -MAX, true);
   refused(1.0, INF, true);
   refused(INF, 1.0, true);
   refused(INF, -INF, true);
   refused(-MAX, TINY, false);
   refused(MAX, -MAX, false);
   refused(1.0, INF, false);
   refused(INF, INF, false);
}

TEST_CASE("float: intervals add and subtract, rounded like any sum")
{
   Interval interval(0.5);
   CHECK(&(interval += Interval(0.25)) == &interval);
   CHECK(interval.getInterval() == 0.75);
   CHECK(&(interval -= Interval(1.0)) == &interval);
   CHECK(interval.getInterval() == -0.25);
   interval += interval;
   CHECK(interval.getInterval() == -0.5);
   interval -= interval;
   CHECK(interval.isZero());

   // No change is forced on an interval: the C++ API does not ask it.
   interval.setInterval(1.0e9);
   interval += Interval(TINY);
   CHECK(encoded(interval) == "41cdcd6500000000");
   interval -= Interval(TINY);
   CHECK(encoded(interval) == "41cdcd6500000000");
}

TEST_CASE("float: an interval that is not finite is IllegalTimeArithmetic and stays as it was")
{
   Interval interval(MAX);
   CHECK_THROWS_AS(interval += Interval(MAX), IllegalTimeArithmetic);
   CHECK_THROWS_AS(interval -= Interval(-MAX), IllegalTimeArithmetic);
   CHECK_THROWS_AS(interval += Interval(INF), IllegalTimeArithmetic);
   CHECK_THROWS_AS(interval -= Interval(INF), IllegalTimeArithmetic);
   CHECK(interval.getInterval() == MAX);
}

TEST_CASE("float: the difference of two times has the sign of minuend - subtrahend")
{
   Interval interval(99.0);
   interval.setToDifference(Time(10.0), Time(3.5));
   CHECK(interval.getInterval() == 6.5);
   interval.setToDifference(Time(3.5), Time(10.0));
   CHECK(interval.getInterval() == -6.5);
   Time const same(5.0);
   interval.setToDifference(same, same);
   CHECK(interval.isZero());

   interval.setInterval(99.0);
   CHECK_THROWS_AS(interval.setToDifference(Time(MAX), Time(-MAX)), IllegalTimeArithmetic);
   CHECK_THROWS_AS(interval.setToDifference(Time(INF), Time(1.0)), IllegalTimeArithmetic);
   CHECK_THROWS_AS(interval.setToDifference(Time(INF), Time(INF)), IllegalTimeArithmetic);
   CHECK(interval.getInterval() == 99.0);
}

TEST_CASE("float: the order is that of the numbers")
{
   double const ascending[] = {-INF, -MAX, -1.0, -TINY, 0.0, TINY, 0.5, 1.0, MAX, INF};
   for (double const a : ascending) {
      for (double const b : ascending) {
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

TEST_CASE("float: the encoded form is HLAfloat64BE")
{
   CHECK(encoded(Time(12.5)) == "4029000000000000");
   CHECK(encoded(Time(0.1)) == "3fb999999999999a");
   CHECK(encoded(Time(-INF)) == "fff0000000000000");
   CHECK(encoded(Interval(-0.25)) == "bfd0000000000000");

   Time time;
   time.decode(support::data("3fb999999999999a"));
   CHECK(time.getTime() == 0.1);
   time.decode(support::data("7ff0000000000000"));
   CHECK(time.getTime() == INF);
   Interval interval;
   interval.decode(support::data("bfd0000000000000"));
   CHECK(interval.getInterval() == -0.25);
}

TEST_CASE("float: the text is the shortest decimal number that reads back as the value")
{
   CHECK(Time(0.0).toString() == L"0");
   CHECK(Time(-0.0).toString() == L"-0");
   CHECK(Time(1.0).toString() == L"1");
   CHECK(Time(-12.5).toString() == L"-12.5");
   CHECK(Time(0.1).toString() == L"0.1");
   CHECK(Time(0.1 + 0.2).toString() == L"0.30000000000000004");
   CHECK(Time(100.0).toString() == L"100");
   CHECK(Time(1234.5).toString() == L"1234.5");
   CHECK(Time(1.0e9).toString() == L"1000000000");
   CHECK(Time(1.0e16).toString() == L"10000000000000000");
   CHECK(Time(1.0e17).toString() == L"1e+17");
   CHECK(Time(1.25e-5).toString() == L"0.0000125");
   CHECK(Time(1.0e-6).toString() == L"1e-06");
   CHECK(Time(MAX).toString() == L"1.7976931348623157e+308");
   CHECK(Interval(TINY).toString() == L"5e-324");
   CHECK(Interval(INF).toString() == L"inf");
   CHECK(Interval(-INF).toString() == L"-inf");
}

TEST_CASE("float: the text has a point whatever the locale of the program is")
{
   std::string const before = std::setlocale(LC_NUMERIC, nullptr);
   bool changed = false;
   for (char const* const name : {"de_DE.UTF-8", "de_DE.utf8", "de_DE", "German_Germany.1252"}) {
      if (std::setlocale(LC_NUMERIC, name) != nullptr) {
         changed = true;
         break;
      }
   }
   std::wstring const plain = Time(0.1).toString();
   std::wstring const scientific = Time(1.5e300).toString();
   std::setlocale(LC_NUMERIC, before.c_str());
   if (!changed) {
      MESSAGE("no locale with a decimal comma on this system");
   }
   CHECK(plain == L"0.1");
   CHECK(scientific == L"1.5e+300");
}
