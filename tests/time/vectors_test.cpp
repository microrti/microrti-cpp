// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The answers of the Rust client of MicroRTI, replayed through the abstract classes: same octets, same
// results, same exceptions. The header of rust-vectors.txt says how the file is made.

#include <fstream>
#include <memory>
#include <sstream>

#include <RTI/time/HLAlogicalTimeFactoryFactory.h>

#include "foundation/text.h"
#include "time/support.h"

using namespace rti1516_2025;
using support::data;
using support::encoded;

namespace
{
   std::string truth(bool value)
   {
      return value ? "true" : "false";
   }

   // The order of two values, on which the five operators have to agree.
   template <typename Value>
   std::string order(Value const& a, Value const& b)
   {
      int const less = (a < b) ? 1 : 0;
      int const equal = (a == b) ? 1 : 0;
      int const greater = (a > b) ? 1 : 0;
      if (less + equal + greater != 1 || (a <= b) != (less + equal == 1) || (a >= b) != (greater + equal == 1)) {
         return "operators that disagree";
      }
      return less == 1 ? "less" : equal == 1 ? "equal" : "greater";
   }

   std::string answer(LogicalTimeFactory& factory, std::string const& operation, std::string const& first,
      std::string const& second)
   {
      if (operation == "time-add" || operation == "time-subtract") {
         std::unique_ptr<LogicalTime> const time = factory.decodeLogicalTime(data(first));
         std::unique_ptr<LogicalTimeInterval> const interval = factory.decodeLogicalTimeInterval(data(second));
         return encoded(operation == "time-add" ? *time += *interval : *time -= *interval);
      }
      if (operation == "initial") {
         return encoded(*factory.makeInitial());
      }
      if (operation == "final") {
         return encoded(*factory.makeFinal());
      }
      if (operation == "zero") {
         return encoded(*factory.makeZero());
      }
      if (operation == "epsilon") {
         return encoded(*factory.makeEpsilon());
      }
      if (operation == "decode-time") {
         return encoded(*factory.decodeLogicalTime(data(first)));
      }
      if (operation == "decode-interval") {
         return encoded(*factory.decodeLogicalTimeInterval(data(first)));
      }
      if (operation == "time-is-initial") {
         return truth(factory.decodeLogicalTime(data(first))->isInitial());
      }
      if (operation == "time-is-final") {
         return truth(factory.decodeLogicalTime(data(first))->isFinal());
      }
      if (operation == "interval-is-zero") {
         return truth(factory.decodeLogicalTimeInterval(data(first))->isZero());
      }
      if (operation == "interval-is-epsilon") {
         return truth(factory.decodeLogicalTimeInterval(data(first))->isEpsilon());
      }
      if (operation == "time-difference") {
         std::unique_ptr<LogicalTimeInterval> const difference = factory.makeZero();
         difference->setToDifference(
            *factory.decodeLogicalTime(data(first)), *factory.decodeLogicalTime(data(second)));
         return encoded(*difference);
      }
      if (operation == "time-compare") {
         return order(*factory.decodeLogicalTime(data(first)), *factory.decodeLogicalTime(data(second)));
      }
      std::unique_ptr<LogicalTimeInterval> const a = factory.decodeLogicalTimeInterval(data(first));
      std::unique_ptr<LogicalTimeInterval> const b = factory.decodeLogicalTimeInterval(data(second));
      if (operation == "interval-add") {
         return encoded(*a += *b);
      }
      if (operation == "interval-subtract") {
         return encoded(*a -= *b);
      }
      if (operation == "interval-compare") {
         return order(*a, *b);
      }
      return "an operation this test does not know";
   }

   // Replays the vectors of one time type and returns how many they are.
   int replay(std::string const& representation)
   {
      std::ifstream file(MICRORTI_TIME_VECTORS);
      REQUIRE(file.is_open());
      std::unique_ptr<LogicalTimeFactory> const factory =
         HLAlogicalTimeFactoryFactory::makeLogicalTimeFactory(microrti::internal::fromUtf8(representation));
      REQUIRE(factory);
      int replayed = 0;
      for (std::string line; std::getline(file, line);) {
         if (line.compare(0, representation.size() + 1, representation + " ") != 0) {
            continue;
         }
         std::size_t const equals = line.find(" = ");
         REQUIRE(equals != std::string::npos);
         std::istringstream words(line.substr(0, equals));
         std::string name;
         std::string operation;
         std::string first;
         std::string second;
         words >> name >> operation >> first >> second;
         std::string actual;
         try {
            actual = answer(*factory, operation, first, second);
         } catch (Exception const& refused) {
            actual = microrti::internal::toUtf8(refused.name());
         }
         CAPTURE(line);
         CHECK(actual == line.substr(equals + 3));
         ++replayed;
      }
      return replayed;
   }
}

TEST_CASE("the integer time answers like the Rust client")
{
   CHECK(replay("HLAinteger64Time") == 455);
}

TEST_CASE("the float time answers like the Rust client")
{
   CHECK(replay("HLAfloat64Time") == 1108);
}
