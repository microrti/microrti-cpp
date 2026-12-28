// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// What the two standardized time types have in common: copies, buffers, factories, and the refusal of a time
// or an interval of another type.

#include <memory>
#include <sstream>

#include <RTI/time/HLAlogicalTimeFactoryFactory.h>

#include "time/support.h"

using namespace rti1516_2025;
using support::encoded;
using support::messageOf;

namespace
{
   struct Integer
   {
      using Time = HLAinteger64Time;
      using Interval = HLAinteger64Interval;
      using Factory = HLAinteger64TimeFactory;
      using OtherTime = HLAfloat64Time;
      using OtherInterval = HLAfloat64Interval;
      static wchar_t const* name() { return L"HLAinteger64Time"; }
      static wchar_t const* otherName() { return L"HLAfloat64Time"; }
      static std::string three() { return "0000000000000003"; }
   };

   struct Float
   {
      using Time = HLAfloat64Time;
      using Interval = HLAfloat64Interval;
      using Factory = HLAfloat64TimeFactory;
      using OtherTime = HLAinteger64Time;
      using OtherInterval = HLAinteger64Interval;
      static wchar_t const* name() { return L"HLAfloat64Time"; }
      static wchar_t const* otherName() { return L"HLAinteger64Time"; }
      static std::string three() { return "4008000000000000"; }
   };

   // A time and an interval of a federation: classes of its own that say they are of a standard type.
   class ForeignInterval : public LogicalTimeInterval
   {
   public:
      explicit ForeignInterval(std::wstring const& name) : _name(name) {}

      void setZero() override {}
      bool isZero() const override { return false; }
      void setEpsilon() override {}
      bool isEpsilon() const override { return false; }
      LogicalTimeInterval& operator=(LogicalTimeInterval const&) override { return *this; }
      LogicalTimeInterval& operator+=(LogicalTimeInterval const&) override { return *this; }
      LogicalTimeInterval& operator-=(LogicalTimeInterval const&) override { return *this; }
      bool operator>(LogicalTimeInterval const&) const override { return false; }
      bool operator<(LogicalTimeInterval const&) const override { return false; }
      bool operator==(LogicalTimeInterval const&) const override { return true; }
      bool operator>=(LogicalTimeInterval const&) const override { return true; }
      bool operator<=(LogicalTimeInterval const&) const override { return true; }
      void setToDifference(LogicalTime const&, LogicalTime const&) override {}
      VariableLengthData encode() const override { return support::data("0000000000000003"); }
      size_t encode(void*, size_t) const override { return 0; }
      size_t encodedLength() const override { return 8; }
      void decode(VariableLengthData const&) override {}
      void decode(void const*, size_t) override {}
      std::wstring toString() const override { return L"foreign interval"; }
      std::wstring implementationName() const override { return _name; }

   private:
      std::wstring _name;
   };

   class ForeignTime : public LogicalTime
   {
   public:
      explicit ForeignTime(std::wstring const& name) : _name(name) {}

      void setInitial() override {}
      bool isInitial() const override { return false; }
      void setFinal() override {}
      bool isFinal() const override { return false; }
      LogicalTime& operator=(LogicalTime const&) override { return *this; }
      LogicalTime& operator+=(LogicalTimeInterval const&) override { return *this; }
      LogicalTime& operator-=(LogicalTimeInterval const&) override { return *this; }
      bool operator>(LogicalTime const&) const override { return false; }
      bool operator<(LogicalTime const&) const override { return false; }
      bool operator==(LogicalTime const&) const override { return true; }
      bool operator>=(LogicalTime const&) const override { return true; }
      bool operator<=(LogicalTime const&) const override { return true; }
      VariableLengthData encode() const override { return support::data("0000000000000003"); }
      size_t encode(void*, size_t) const override { return 0; }
      size_t encodedLength() const override { return 8; }
      void decode(VariableLengthData const&) override {}
      void decode(void const*, size_t) override {}
      std::wstring toString() const override { return L"foreign time"; }
      std::wstring implementationName() const override { return _name; }

   private:
      std::wstring _name;
   };
}

TEST_CASE_TEMPLATE("a new time is the initial one, a new interval is zero", Type, Integer, Float)
{
   typename Type::Time time;
   CHECK(time.isInitial());
   CHECK_FALSE(time.isFinal());
   time.setFinal();
   CHECK(time.isFinal());
   CHECK_FALSE(time.isInitial());
   time.setInitial();
   CHECK(time.isInitial());

   typename Type::Interval interval;
   CHECK(interval.isZero());
   CHECK_FALSE(interval.isEpsilon());
   interval.setEpsilon();
   CHECK(interval.isEpsilon());
   CHECK_FALSE(interval.isZero());
   interval.setZero();
   CHECK(interval.isZero());
}

TEST_CASE_TEMPLATE("a copy is another value", Type, Integer, Float)
{
   typename Type::Time time(3);
   typename Type::Time const copy(time);
   LogicalTime const& abstractTime = time;
   typename Type::Time const fromAbstract(abstractTime);
   typename Type::Time assigned(8);
   CHECK(&(assigned = time) == &assigned);
   typename Type::Time assignedFromAbstract(8);
   CHECK(&(assignedFromAbstract = abstractTime) == &assignedFromAbstract);
   LogicalTime& self = time;
   time = self;
   CHECK(encoded(time) == Type::three());
   time.setFinal();
   CHECK(encoded(copy) == Type::three());
   CHECK(encoded(fromAbstract) == Type::three());
   CHECK(encoded(assigned) == Type::three());
   CHECK(encoded(assignedFromAbstract) == Type::three());

   typename Type::Interval interval(3);
   typename Type::Interval const intervalCopy(interval);
   LogicalTimeInterval const& abstractInterval = interval;
   typename Type::Interval const intervalFromAbstract(abstractInterval);
   typename Type::Interval intervalAssigned(8);
   CHECK(&(intervalAssigned = interval) == &intervalAssigned);
   typename Type::Interval intervalAssignedFromAbstract(8);
   CHECK(&(intervalAssignedFromAbstract = abstractInterval) == &intervalAssignedFromAbstract);
   interval.setEpsilon();
   CHECK(encoded(intervalCopy) == Type::three());
   CHECK(encoded(intervalFromAbstract) == Type::three());
   CHECK(encoded(intervalAssigned) == Type::three());
   CHECK(encoded(intervalAssignedFromAbstract) == Type::three());
}

TEST_CASE_TEMPLATE("the names and the texts", Type, Integer, Float)
{
   CHECK(typename Type::Time().implementationName() == Type::name());
   CHECK(typename Type::Interval().implementationName() == Type::name());
   CHECK(typename Type::Factory().getName() == Type::name());

   std::wostringstream stream;
   LogicalTime const& time = typename Type::Time(3);
   LogicalTimeInterval const& interval = typename Type::Interval(-4);
   CHECK(&(stream << time << L' ' << interval) == &stream);
   CHECK(stream.str() == L"3 -4");
}

TEST_CASE_TEMPLATE("encoding into a buffer writes eight octets and nothing else", Type, Integer, Float)
{
   typename Type::Time const time(3);
   typename Type::Interval const interval(3);
   CHECK(time.encodedLength() == 8);
   CHECK(interval.encodedLength() == 8);

   unsigned char exact[8] = {};
   CHECK(time.encode(exact, sizeof exact) == 8);
   CHECK(support::hex(exact, sizeof exact) == Type::three());

   unsigned char larger[11];
   std::memset(larger, 0x55, sizeof larger);
   CHECK(time.encode(larger, sizeof larger) == 8);
   CHECK(support::hex(larger, sizeof larger) == Type::three() + "555555");
   std::memset(larger, 0x55, sizeof larger);
   CHECK(interval.encode(larger, sizeof larger) == 8);
   CHECK(support::hex(larger, sizeof larger) == Type::three() + "555555");

   std::memset(larger, 0x55, sizeof larger);
   CHECK_THROWS_AS(time.encode(larger, 7), CouldNotEncode);
   CHECK_THROWS_AS(interval.encode(larger, 7), CouldNotEncode);
   CHECK_THROWS_AS(time.encode(larger, 0), CouldNotEncode);
   CHECK_THROWS_AS(time.encode(nullptr, 8), CouldNotEncode);
   CHECK_THROWS_AS(interval.encode(nullptr, 8), CouldNotEncode);
   CHECK(support::hex(larger, sizeof larger) == "5555555555555555555555");
}

TEST_CASE_TEMPLATE("encoded data are eight octets, a buffer has at least eight", Type, Integer, Float)
{
   typename Type::Factory factory;
   typename Type::Time time(8);
   typename Type::Interval interval(8);
   std::string const before = encoded(time);

   std::string const three = Type::three();
   for (std::string const& wrong : {std::string(), std::string("03"), three.substr(2), three + "00"}) {
      CAPTURE(wrong);
      VariableLengthData const data = support::data(wrong);
      CHECK_THROWS_AS(time.decode(data), CouldNotDecode);
      CHECK_THROWS_AS(interval.decode(data), CouldNotDecode);
      CHECK_THROWS_AS(factory.decodeLogicalTime(data), CouldNotDecode);
      CHECK_THROWS_AS(factory.decodeLogicalTimeInterval(data), CouldNotDecode);
   }
   std::vector<unsigned char> const buffer = support::octets(Type::three() + "ffff");
   for (size_t const size : {size_t(0), size_t(1), size_t(7)}) {
      CAPTURE(size);
      CHECK_THROWS_AS(time.decode(buffer.data(), size), CouldNotDecode);
      CHECK_THROWS_AS(interval.decode(buffer.data(), size), CouldNotDecode);
      CHECK_THROWS_AS(factory.decodeLogicalTime(buffer.data(), size), CouldNotDecode);
      CHECK_THROWS_AS(factory.decodeLogicalTimeInterval(buffer.data(), size), CouldNotDecode);
   }
   CHECK_THROWS_AS(time.decode(nullptr, 8), CouldNotDecode);
   CHECK_THROWS_AS(interval.decode(nullptr, 8), CouldNotDecode);
   CHECK(encoded(time) == before);
   CHECK(encoded(interval) == before);

   time.decode(buffer.data(), buffer.size());
   CHECK(encoded(time) == Type::three());
   interval.decode(buffer.data(), buffer.size());
   CHECK(encoded(interval) == Type::three());
   CHECK(encoded(*factory.decodeLogicalTime(buffer.data(), 8)) == Type::three());
   CHECK(encoded(*factory.decodeLogicalTimeInterval(buffer.data(), buffer.size())) == Type::three());
   CHECK(encoded(*factory.decodeLogicalTime(support::data(Type::three()))) == Type::three());
   CHECK(encoded(*factory.decodeLogicalTimeInterval(support::data(Type::three()))) == Type::three());
}

TEST_CASE_TEMPLATE("a factory makes times and intervals of its type", Type, Integer, Float)
{
   typename Type::Factory factory;
   std::unique_ptr<typename Type::Time> const time = factory.makeLogicalTime(3);
   CHECK(encoded(*time) == Type::three());
   std::unique_ptr<typename Type::Interval> const interval = factory.makeLogicalTimeInterval(3);
   CHECK(encoded(*interval) == Type::three());

   CHECK(factory.makeInitial()->isInitial());
   CHECK(factory.makeFinal()->isFinal());
   CHECK(factory.makeZero()->isZero());
   CHECK(factory.makeEpsilon()->isEpsilon());
   CHECK(dynamic_cast<typename Type::Time*>(factory.makeInitial().get()) != nullptr);
   CHECK(dynamic_cast<typename Type::Time*>(factory.makeFinal().get()) != nullptr);
   CHECK(dynamic_cast<typename Type::Interval*>(factory.makeZero().get()) != nullptr);
   CHECK(dynamic_cast<typename Type::Interval*>(factory.makeEpsilon().get()) != nullptr);
}

TEST_CASE_TEMPLATE("a time or an interval of another type is refused and changes nothing", Type, Integer, Float)
{
   typename Type::Time time(3);
   typename Type::Interval interval(3);
   typename Type::OtherTime const other(3);
   typename Type::OtherInterval const otherInterval(3);
   // The name is not the type: the numbers of these classes cannot be read.
   ForeignTime const foreign(Type::name());
   ForeignInterval const foreignInterval(Type::name());

   LogicalTime const* const wrongTimes[] = {&other, &foreign};
   for (LogicalTime const* const wrong : wrongTimes) {
      CHECK_THROWS_AS(typename Type::Time{*wrong}, InvalidLogicalTime);
      CHECK_THROWS_AS(time = *wrong, InvalidLogicalTime);
      CHECK_THROWS_AS((void) (time > *wrong), InvalidLogicalTime);
      CHECK_THROWS_AS((void) (time < *wrong), InvalidLogicalTime);
      CHECK_THROWS_AS((void) (time == *wrong), InvalidLogicalTime);
      CHECK_THROWS_AS((void) (time >= *wrong), InvalidLogicalTime);
      CHECK_THROWS_AS((void) (time <= *wrong), InvalidLogicalTime);
      CHECK_THROWS_AS(interval.setToDifference(*wrong, time), InvalidLogicalTime);
      CHECK_THROWS_AS(interval.setToDifference(time, *wrong), InvalidLogicalTime);
   }
   LogicalTimeInterval const* const wrongIntervals[] = {&otherInterval, &foreignInterval};
   for (LogicalTimeInterval const* const wrong : wrongIntervals) {
      CHECK_THROWS_AS(typename Type::Interval{*wrong}, InvalidLogicalTimeInterval);
      CHECK_THROWS_AS(interval = *wrong, InvalidLogicalTimeInterval);
      CHECK_THROWS_AS(interval += *wrong, InvalidLogicalTimeInterval);
      CHECK_THROWS_AS(interval -= *wrong, InvalidLogicalTimeInterval);
      CHECK_THROWS_AS((void) (interval > *wrong), InvalidLogicalTimeInterval);
      CHECK_THROWS_AS((void) (interval < *wrong), InvalidLogicalTimeInterval);
      CHECK_THROWS_AS((void) (interval == *wrong), InvalidLogicalTimeInterval);
      CHECK_THROWS_AS((void) (interval >= *wrong), InvalidLogicalTimeInterval);
      CHECK_THROWS_AS((void) (interval <= *wrong), InvalidLogicalTimeInterval);
      CHECK_THROWS_AS(time += *wrong, InvalidLogicalTimeInterval);
      CHECK_THROWS_AS(time -= *wrong, InvalidLogicalTimeInterval);
   }
   CHECK(encoded(time) == Type::three());
   CHECK(encoded(interval) == Type::three());

   std::wstring const message = messageOf([&] { time = static_cast<LogicalTime const&>(other); });
   CHECK(message.find(Type::name()) != std::wstring::npos);
   CHECK(message.find(Type::otherName()) != std::wstring::npos);
}

TEST_CASE("a class derived from a standard one is of its type")
{
   class Derived : public HLAinteger64Interval
   {
   public:
      Derived() : HLAinteger64Interval(4) {}
   };
   HLAinteger64Time time(3);
   time += Derived();
   CHECK(time.getTime() == 7);
}

TEST_CASE("the standard factories are found by name, float being the default")
{
   auto const nameOf = [](std::wstring const& name) {
      auto const factory = HLAlogicalTimeFactoryFactory::makeLogicalTimeFactory(name);
      return factory ? factory->getName() : std::wstring(L"none");
   };
   CHECK(nameOf(L"HLAinteger64Time") == HLAinteger64TimeName);
   CHECK(nameOf(L"HLAfloat64Time") == HLAfloat64TimeName);
   CHECK(nameOf(L"") == HLAfloat64TimeName);
   CHECK(nameOf(L"HLAfloat64time") == L"none");
   CHECK(nameOf(L"HLAinteger64Interval") == L"none");
   CHECK(nameOf(L" ") == L"none");
}
