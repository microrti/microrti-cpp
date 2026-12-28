// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// Every generated service on the scripted link: the request it sends, field by field, what it makes of the
// answer, and each exception. The calls come from tools/gen_cpp.py; what they are checked against, the files
// of proto/ and the comments of RTI/RTIambassador.h, is read here.

#include <algorithm>
#include <cctype>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include <RTI/NullFederateAmbassador.h>
#include <RTI/RTIambassador.h>

#include "core/enums.h"
#include "core/mock.h"
#include "core/samples.h"
#include "doctest.h"
#include "foundation/exception_names.h"

using namespace tests;
using microrti::internal::toUtf8;

namespace
{
   // A result that comes back through a parameter.
   template <class T>
   struct Output
   {
      T held;
      T& value()
      {
         return held;
      }
      std::string text() const
      {
         return say(held);
      }
   };
   template <>
   struct Output<LogicalTime>
   {
      HLAinteger64Time held;
      LogicalTime& value()
      {
         return held;
      }
      std::string text() const
      {
         return say(static_cast<LogicalTime const&>(held));
      }
   };
   template <>
   struct Output<LogicalTimeInterval>
   {
      HLAinteger64Interval held;
      LogicalTimeInterval& value()
      {
         return held;
      }
      std::string text() const
      {
         return say(static_cast<LogicalTimeInterval const&>(held));
      }
   };

   // What a call is made with and what it returned, as text.
   struct Expected
   {
      std::map<std::string, std::string> fields;
      std::string returned = "nothing";

      template <class T>
      void field(char const* name, T const& value)
      {
         fields[name] = say(value);
      }
      template <class T>
      void result(T const& value)
      {
         returned = say(value);
      }
      template <class T>
      void result(Output<T> const& output)
      {
         returned = output.text();
      }
      template <class T>
      void result(bool defined, Output<T> const& output)
      {
         returned = say(defined) + " " + output.text();
      }
   };

   struct Case
   {
      std::string signature;
      std::string request;
      void (*run)(RTIambassador& rti, Expected& expected);
   };

   Case const CASES[] = {
#include "core/service_cases.inc"
   };

   // The methods with a state, written and tested by hand.
   std::set<std::string> const BY_HAND = {
      "connect", "disconnect", "joinFederationExecution", "resignFederationExecution", "evokeCallback",
      "evokeMultipleCallbacks", "enableCallbacks", "disableCallbacks", "getTimeFactory", "decodeFederateHandle",
      "decodeObjectClassHandle", "decodeInteractionClassHandle", "decodeObjectInstanceHandle",
      "decodeAttributeHandle", "decodeParameterHandle", "decodeDimensionHandle", "decodeMessageRetractionHandle",
      "decodeRegionHandle"};

   std::string responseOf(std::string const& request)
   {
      return request.substr(0, request.size() - 7) + "Response";
   }

   std::string withoutSpaces(std::string const& text)
   {
      std::string compact;
      for (char const c : text) {
         if (!std::isspace(static_cast<unsigned char>(c))) {
            compact += c;
         }
      }
      return compact;
   }

   // The type of a parameter, from its declaration: without const, &, name and default value.
   std::string typeOf(std::string declaration)
   {
      declaration = declaration.substr(0, declaration.find('='));
      std::vector<std::string> words;
      std::string word;
      int depth = 0;
      for (char const c : declaration + " ") {
         depth += c == '<' ? 1 : c == '>' ? -1 : 0;
         if ((std::isspace(static_cast<unsigned char>(c)) || c == '&') && depth == 0) {
            if (!word.empty() && word != "const") {
               words.push_back(word);
            }
            word.clear();
         } else if (!std::isspace(static_cast<unsigned char>(c))) {
            word += c;
         }
      }
      return words.at(0);
   }

   // The exceptions RTI/RTIambassador.h documents, by signature without spaces.
   std::map<std::string, std::set<std::string>> const& documented()
   {
      static std::map<std::string, std::set<std::string>> const all = [] {
         std::map<std::string, std::set<std::string>> methods;
         std::string const header = readFile(MICRORTI_SOURCE_DIR "/include/RTI/RTIambassador.h");
         std::size_t at = 0;
         std::size_t previous = 0;
         while ((at = header.find("virtual ", at)) != std::string::npos) {
            std::size_t const open = header.find('(', at);
            std::size_t const end = header.find("= 0;", at);
            std::string const head = header.substr(at, open - at);
            if (head.find('~') != std::string::npos) {
               at = previous = open;
               continue;
            }
            std::size_t const close = header.rfind(')', end);
            std::size_t last = head.find_last_not_of(" \r\n\t");
            std::size_t first = last;
            while (std::isalnum(static_cast<unsigned char>(head[first - 1]))) {
               --first;
            }
            std::string signature = head.substr(first, last - first + 1) + "(";
            std::string parameter;
            int depth = 0;
            // A default value may have parentheses and a comma of its own only inside < >.
            for (char const c : header.substr(open + 1, close - open - 1) + ",") {
               depth += c == '<' ? 1 : c == '>' ? -1 : 0;
               if (c == ',' && depth == 0) {
                  if (!withoutSpaces(parameter).empty()) {
                     signature += (signature.back() == '(' ? "" : ",") + typeOf(parameter);
                  }
                  parameter.clear();
               } else {
                  parameter += c;
               }
            }
            std::set<std::string>& raised = methods[signature + ")"];
            std::string const comment = header.substr(previous, at - previous);
            for (std::size_t tag = 0; (tag = comment.find("@throws ", tag)) != std::string::npos;) {
               tag += 8;
               std::size_t stop = tag;
               while (std::isalnum(static_cast<unsigned char>(comment[stop]))) {
                  ++stop;
               }
               raised.insert(comment.substr(tag, stop - tag));
            }
            at = previous = end;
         }
         return methods;
      }();
      return all;
   }

   std::string nameOf(Exception const& exception)
   {
      return toUtf8(exception.name());
   }

   // The text of what the call should return, from the response it got.
   std::string resultIn(std::string const& response, std::string const& content)
   {
      Schema const& schema = Schema::get();
      std::vector<Field> const& fields = schema.message(response).fields;
      if (fields.empty()) {
         return "nothing";
      }
      REQUIRE(fields.size() == 1);
      std::map<std::string, std::string> const shown = schema.showFields(response, content);
      std::string const& type = fields[0].type;
      if (type != "MessageRetractionReturn" && type != "TimeQueryReturn") {
         return shown.at(fields[0].name);
      }
      // A value with a flag that says whether it counts.
      std::map<std::string, std::string> const parts = schema.showFields(type, splitMessage(content).at(0).content);
      if (type == "MessageRetractionReturn") {
         return parts.at("retractionHandleIsValid") == "true" ? parts.at("messageRetractionHandle") : "absent";
      }
      return parts.at("logicalTimeIsValid") == "true" ? "true " + parts.at("logicalTime")
                                                      : "false {data: #0000000000000000}";
   }
}

TEST_CASE("every method of the RTI ambassador is tested here or by hand")
{
   std::set<std::string> tested;
   for (Case const& service : CASES) {
      tested.insert(withoutSpaces(service.signature));
   }
   std::set<std::string> found;
   std::size_t byHand = 0;
   for (auto const& method : documented()) {
      std::string const name = method.first.substr(0, method.first.find('('));
      CAPTURE(method.first);
      if (BY_HAND.count(name) != 0) {
         ++byHand;
         CHECK(tested.count(method.first) == 0);
      } else {
         CHECK(tested.count(method.first) == 1);
         found.insert(method.first);
      }
      CHECK(!method.second.empty());
   }
   CHECK(found == tested);
   CHECK(documented().size() == 181);
   CHECK(byHand == 22);
}

TEST_CASE("every service sends its request and returns the answer")
{
   NullFederateAmbassador federate;
   // Enough for every enumerator; the odd ones without what is optional.
   for (int variant = 0; variant < 7; ++variant) {
      sampleVariant() = variant;
      Mock mock;
      mock.connect(federate);
      mock.join();
      for (Case const& service : CASES) {
         CAPTURE(service.signature);
         CAPTURE(service.request);
         CAPTURE(variant);
         std::string const response = responseOf(service.request);
         std::string const content = Schema::get().sample(response, variant);
         mock.reply(response, content);
         Expected expected;
         service.run(mock.rti(), expected);

         std::vector<Mock::Request> const requests = mock.requests();
         REQUIRE(requests.size() == 1);
         CHECK(requests[0].type == service.request);
         CHECK(Schema::get().showFields(requests[0].type, requests[0].content) == expected.fields);
         CHECK(expected.returned == resultIn(response, content));
      }
   }
   sampleVariant() = 0;
}

TEST_CASE("every service raises the exceptions of its declaration, and any other as RTIinternalError")
{
   std::vector<std::string> const names = {
#define NAME_OF(Name) #Name,
      MICRORTI_EXCEPTIONS(NAME_OF)
#undef NAME_OF
      "NoSuchException"};
   NullFederateAmbassador federate;
   std::size_t raisedAsThemselves = 0;
   for (Case const& service : CASES) {
      std::set<std::string> const& allowed = documented().at(withoutSpaces(service.signature));
      Mock mock;
      mock.connect(federate);
      mock.join();
      for (std::string const& name : names) {
         CAPTURE(service.signature);
         CAPTURE(name);
         mock.replyException(name, "why \xC3\xA9");
         Expected expected;
         std::string raised = "nothing";
         std::string details;
         try {
            service.run(mock.rti(), expected);
         } catch (Exception const& exception) {
            raised = nameOf(exception);
            details = toUtf8(exception.what());
         }
         if (allowed.count(name) != 0) {
            CHECK(raised == name);
            CHECK(details == "why \xC3\xA9");
            ++raisedAsThemselves;
         } else {
            CHECK(raised == "RTIinternalError");
            CHECK(details == name + ": why \xC3\xA9");
         }
      }
   }
   // Every pair of a service and an exception of its declaration.
   std::size_t declared = 0;
   for (Case const& service : CASES) {
      declared += documented().at(withoutSpaces(service.signature)).size();
   }
   CHECK(raisedAsThemselves == declared);
   CHECK(declared > 1000);
}

TEST_CASE("an answer that cannot be read is an RTIinternalError")
{
   NullFederateAmbassador federate;
   Mock mock;
   mock.connect(federate);
   mock.join();
   for (Case const& service : CASES) {
      CAPTURE(service.signature);
      std::string const response = responseOf(service.request);
      int const number = Schema::get().alternative("CallResponse", response).number;
      std::vector<std::string> wrong = {
         // The response of another service, and none at all.
         onTheWire(number == 7 ? 8 : 7, std::string()),
         std::string(),
      };
      // The core refuses octets that are no protobuf message. What it lets through is a response without its
      // result, or with an enumerator nobody knows.
      std::vector<Field> const& fields = Schema::get().message(response).fields;
      if (!fields.empty() && Schema::get().isEnum(fields[0].type)) {
         wrong.push_back(onTheWire(number, onTheWire(1, 99ULL)));
      } else if (!fields.empty() && Schema::get().isMessage(fields[0].type)) {
         wrong.push_back(onTheWire(number, std::string()));
         if (fields[0].type == "MessageRetractionReturn" || fields[0].type == "TimeQueryReturn") {
            // Said to be valid, and not there.
            wrong.push_back(onTheWire(number, onTheWire(1, onTheWire(1, 1ULL))));
         }
         if (fields[0].type == "LogicalTime" || fields[0].type == "LogicalTimeInterval") {
            wrong.push_back(onTheWire(number, onTheWire(1, onTheWire(1, "short"))));
         }
      }
      for (std::string const& octets : wrong) {
         mock.replyOctets(octets);
         Expected expected;
         CHECK_THROWS_AS(service.run(mock.rti(), expected), RTIinternalError);
      }
   }
}

TEST_CASE("every service needs a connection")
{
   Mock mock;
   for (Case const& service : CASES) {
      CAPTURE(service.signature);
      Expected expected;
      CHECK_THROWS_AS(service.run(mock.rti(), expected), NotConnected);
   }
}

namespace
{
   template <class E>
   void checkEnumeration(char const* type)
   {
      std::map<int, std::string> const& inProto = Schema::get().enumerators(type);
      std::vector<Enumerator> const& inApi = enumerators(E());
      CAPTURE(type);
      REQUIRE(inProto.size() == inApi.size());
      for (Enumerator const& enumerator : inApi) {
         CAPTURE(enumerator.name);
         int const number = microrti::internal::numberOf(static_cast<E>(enumerator.value));
         REQUIRE(inProto.count(number) == 1);
         CHECK(inProto.at(number) == enumerator.name);
      }
   }
}

TEST_CASE("the enumerations of the API and of the Federate Protocol")
{
   using namespace microrti::internal;
   checkEnumeration<AdditionalSettingsResultCode>("AdditionalSettingsResultCode");
   checkEnumeration<OrderType>("OrderType");
   checkEnumeration<ResignAction>("ResignAction");
   checkEnumeration<RestoreFailureReason>("RestoreFailureReason");
   checkEnumeration<RestoreStatus>("RestoreStatus");
   checkEnumeration<SaveFailureReason>("SaveFailureReason");
   checkEnumeration<SaveStatus>("SaveStatus");
   checkEnumeration<ServiceGroup>("ServiceGroup");
   checkEnumeration<SynchronizationPointFailureReason>("SynchronizationPointFailureReason");
   // The way back.
   CHECK(orderType(0) == RECEIVE);
   CHECK(orderType(1) == TIMESTAMP);
   for (int const number : {-1, 2, 99}) {
      CHECK_THROWS_AS(orderType(number), WireError);
   }
}

TEST_CASE("a value that is no enumerator")
{
   // Each within the range of its type, that of the bits of the greatest enumerator: a conversion of a number out
   // of that range would be undefined.
   NullFederateAmbassador federate;
   Mock mock;
   OrderType const order = static_cast<OrderType>(3);
   ServiceGroup const group = static_cast<ServiceGroup>(7);
   ObjectClassHandle const objectClass = sample<ObjectClassHandle>(1);
   AttributeHandleSet const attributes = sample<AttributeHandleSet>(2);
   auto const refused = [&](char const* expected) {
      CAPTURE(expected);
      auto const raises = [&](std::function<void()> const& call) {
         try {
            call();
         } catch (Exception const& exception) {
            return nameOf(exception);
         }
         return std::string("nothing");
      };
      std::string const orderRefusal = expected[0] == '\0' ? "InvalidOrderType" : expected;
      std::string const groupRefusal = expected[0] == '\0' ? "InvalidServiceGroup" : expected;
      CHECK(raises([&] { mock.rti().getOrderName(order); }) == orderRefusal);
      CHECK(raises([&] { mock.rti().normalizeServiceGroup(group); }) == groupRefusal);
      CHECK(raises([&] { mock.rti().setAutomaticResignDirective(static_cast<ResignAction>(6)); }) ==
            (expected[0] == '\0' ? "InvalidResignAction" : expected));
      // This one documents no exception for it.
      std::string const other = expected[0] == '\0' ? "RTIinternalError" : expected;
      CHECK(raises([&] { mock.rti().changeDefaultAttributeOrderType(objectClass, attributes, order); }) == other);
   };
   refused("NotConnected");
   mock.connect(federate);
   refused("FederateNotExecutionMember");
   mock.join();
   refused("");
   // Nothing of it reached the RTI.
   CHECK(mock.requests().empty());
}
