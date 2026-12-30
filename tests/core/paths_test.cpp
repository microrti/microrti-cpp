// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The services and the callbacks a federate uses most have two paths across the interface of the core: without a
// message, the one of the library, and as a message, like every other. On both the RTI gets the same request and the
// federate the same callback, whatever they hold and whatever goes wrong.

#include <algorithm>
#include <functional>
#include <stdexcept>
#include <string>
#include <vector>

#include <RTI/NullFederateAmbassador.h>

#include "core/codec.h"
#include "core/delivery.h"
#include "core/failure.h"
#include "core/mock.h"
#include "core/recorder.h"
#include "core/samples.h"
#include "doctest.h"
#include "foundation/exception_names.h"

using namespace tests;
using namespace microrti::internal;

namespace
{
   // The alternatives of CallRequest and of CallbackRequest that need no message.
   std::vector<std::string> const SENT = {"UpdateAttributeValuesRequest", "UpdateAttributeValuesWithTimeRequest",
                                          "SendInteractionRequest", "SendInteractionWithTimeRequest",
                                          "SendInteractionWithRegionsRequest",
                                          "SendInteractionWithRegionsAndTimeRequest",
                                          "TimeAdvanceRequestRequest", "TimeAdvanceRequestAvailableRequest",
                                          "NextMessageRequestRequest", "NextMessageRequestAvailableRequest",
                                          "FlushQueueRequestRequest"};
   std::vector<std::string> const RECEIVED = {"ReflectAttributeValues", "ReflectAttributeValuesWithTime",
                                              "ReceiveInteraction", "ReceiveInteractionWithTime",
                                              "TimeAdvanceGrant"};

   // ---- Callbacks ----

   int withoutMessage = 0;
   mrti_receive libraryReceive = nullptr;

   extern "C" void countAndReceive(void* context, mrti_received const* received, mrti_bytes timeName,
                                   mrti_buffer* failure)
   {
      ++withoutMessage;
      libraryReceive(context, received, timeName, failure);
   }

   // A joined federate whose callbacks take one of the two paths.
   class Side
   {
   public:
      Recorder recorder;
      Mock mock;

      explicit Side(bool asMessages)
      {
         mrti_receiver receiver = newReceiver(mock.id(), recorder);
         REQUIRE(receiver.receive != nullptr);
         libraryReceive = receiver.receive;
         receiver.receive = asMessages ? nullptr : &countAndReceive;
         CoreBuffer result;
         CoreBuffer failure;
         check(mrti_connect(mock.id(), MRTI_EVOKED, &receiver, notGiven(), notGiven(), result.out(), failure.out()),
               failure);
         mock.join();
      }

      // What the federate, the user of the library and the RTI see of one callback.
      std::string sees(std::string const& type, std::string const& content)
      {
         Failures failures;
         recorder.calls.clear();
         mock.callback(type, content);
         mock.rti().evokeCallback(0);
         std::string seen;
         for (Called const& call : recorder.calls) {
            seen += call.message;
            for (auto const& field : call.fields) {
               seen += "\n  " + field.first + " = " + field.second;
            }
         }
         return seen + "\ntold: " + failures.told() + "\nanswered: " + mock.callbackResponses().back();
      }
   };

   // The content of a message without its field `number`.
   std::string without(std::string const& type, std::string const& content, int number)
   {
      std::string left;
      for (WireField const& field : splitMessage(content)) {
         if (field.number != number) {
            bool enumeration = false;
            for (Field const& known : Schema::get().message(type).fields) {
               enumeration = enumeration || (known.number == field.number && Schema::get().isEnum(known.type));
            }
            left += enumeration ? onTheWire(field.number, field.varint) : onTheWire(field.number, field.content);
         }
      }
      return left;
   }

   std::string pairOnTheWire(std::string const& handle, std::string const& value)
   {
      return onTheWire(1, onTheWire(1, onTheWire(1, handle)) + onTheWire(2, value));
   }

   // The field with contents that say little or nothing, and with some that no RTI should give it.
   std::vector<std::string> oddities(Field const& field)
   {
      if (Schema::get().isEnum(field.type)) {
         return {onTheWire(field.number, 0ULL), onTheWire(field.number, 1ULL), onTheWire(field.number, 2ULL),
                 onTheWire(field.number, ~0ULL)};
      }
      std::vector<std::string> all{onTheWire(field.number, std::string())};
      if (field.type == "LogicalTime" || field.type.find("Handle") + 6 == field.type.size()) {
         all.push_back(onTheWire(field.number, onTheWire(1, std::string())));
         all.push_back(onTheWire(field.number, onTheWire(1, "odd")));
      }
      return all;
   }

   // Contents of the field with the values, each with its peculiarity.
   std::vector<std::string> valuesOnTheWire()
   {
      std::vector<std::string> all{
         std::string(),
         // Without a handle, without a value, without either, with a field nobody knows.
         onTheWire(1, onTheWire(2, "value")),
         onTheWire(1, onTheWire(1, onTheWire(1, "handle"))),
         onTheWire(1, std::string()),
         onTheWire(1, onTheWire(1, onTheWire(1, "handle")) + onTheWire(7, "unknown")),
         // The same handle twice, and handles out of their order.
         pairOnTheWire("one", "first") + pairOnTheWire("one", "second"),
         pairOnTheWire("two", "2") + pairOnTheWire("one", "1") + pairOnTheWire("three", "3"),
      };
      std::string many;
      for (int i = 0; i < 1000; ++i) {
         many += pairOnTheWire("handle " + std::to_string(i), std::string(static_cast<std::size_t>(i % 40), 'v'));
      }
      all.push_back(many);
      for (int const count : {8, 9}) {
         std::string some;
         for (int i = 0; i < count; ++i) {
            some += pairOnTheWire(std::to_string(i), std::to_string(i));
         }
         all.push_back(some);
      }
      for (std::size_t const size : {std::size_t{1}, std::size_t{32}, std::size_t{33}, std::size_t{4095},
                                     std::size_t{4096}, std::size_t{4097}, std::size_t{1} << 20}) {
         // Two of them: at different places in the message, so not both aligned.
         all.push_back(pairOnTheWire("a", std::string(size, 'a')) + pairOnTheWire("bcd", std::string(size, 'b')));
      }
      return all;
   }
}

TEST_CASE("a callback is the same on both paths")
{
   Side direct(false);
   Side messages(true);
   auto const same = [&](std::string const& type, std::string const& content) {
      std::string const seen = direct.sees(type, content);
      CHECK(seen == messages.sees(type, content));
      return seen;
   };
   for (std::string const& type : RECEIVED) {
      CAPTURE(type);
      withoutMessage = 0;
      for (int variant = 0; variant < 7; ++variant) {
         CAPTURE(variant);
         std::string const content = Schema::get().sample(type, variant);
         CHECK(same(type, content).find("answered: ok") != std::string::npos);
         for (Field const& field : Schema::get().message(type).fields) {
            CAPTURE(field.name);
            std::string const incomplete = without(type, content, field.number);
            same(type, incomplete);
            for (std::string const& odd : oddities(field)) {
               same(type, incomplete + odd);
               // Twice what may come once: the last one counts.
               same(type, content + odd);
            }
         }
      }
      same(type, std::string());
      std::string const content = without(type, Schema::get().sample(type, 1), 2);
      for (std::string const& values : valuesOnTheWire()) {
         CAPTURE(values.size());
         CHECK(same(type, content + onTheWire(2, values)).find("answered: ok") != std::string::npos);
      }
      // The one side did take the other path.
      CHECK(withoutMessage > 20);
   }
}

TEST_CASE("what a callback throws is told in the same way on both paths")
{
   Side direct(false);
   Side messages(true);
   std::vector<std::function<void()>> const throwing = {
      [] { throw FederateInternalError(L"broken \u00E9"); },
      [] { throw ObjectInstanceNotKnown(L"which one"); },
      [] { throw std::runtime_error("standard"); },
      [] { throw 42; },
   };
   for (std::string const& type : RECEIVED) {
      CAPTURE(type);
      std::string const content = Schema::get().sample(type, 1);
      for (std::function<void()> const& during : throwing) {
         direct.recorder.during = during;
         messages.recorder.during = during;
         withoutMessage = 0;
         std::string const seen = direct.sees(type, content);
         CHECK(withoutMessage == 1);
         CHECK(seen == messages.sees(type, content));
         CHECK(seen.find("answered: FederateInternalError: ") != std::string::npos);
      }
      direct.recorder.during = nullptr;
      messages.recorder.during = nullptr;
      // The connection goes on.
      CHECK(direct.sees(type, content).find("answered: ok") != std::string::npos);
   }
}

TEST_CASE("a callback that comes as a message is refused without one")
{
   Recorder recorder;
   CallbackTimes times;
   mrti_received received{};
   received.callback = 1;
   CHECK_THROWS_AS(dispatch(recorder, times, received), WireError);
   CHECK(recorder.calls.empty());
}

// ---- Services ----

namespace
{
   // What a service is given. An update gets the same values, as those of attributes with the same handles.
   struct Arguments
   {
      std::string subject = "subject";
      ParameterHandleValueMap values;
      std::string tag = "tag";
      std::string time = "time";
      RegionHandleSet regions;
   };

   AttributeHandleValueMap ofAttributes(ParameterHandleValueMap const& values)
   {
      AttributeHandleValueMap same;
      for (auto const& value : values) {
         same[makeHandle<AttributeHandle>(octetsOf(value.first))] = value.second;
      }
      return same;
   }

   // What came of a service: the outcome and the failure, the response, and the request the RTI got.
   struct Came
   {
      std::int32_t outcome;
      std::string failure;
      bool answered;
      std::string response;
      std::string request;
   };

   std::string textOf(CoreBuffer const& buffer)
   {
      Octets const octets = buffer.octets();
      return octets.data == nullptr ? std::string()
                                    : std::string(reinterpret_cast<char const*>(octets.data), octets.size);
   }

   int numberOfRequest(std::string const& request)
   {
      return Schema::get().alternative("CallRequest", request).number;
   }

   std::string requestSeenBy(Mock& mock)
   {
      std::string all;
      for (Mock::Request const& request : mock.requests()) {
         all += request.type + ": " + request.content;
      }
      return all;
   }

   Came withoutAMessage(Mock& mock, std::string const& request, Arguments const& given)
   {
      bool const update = request.compare(0, 6, "Update") == 0;
      AttributeHandleValueMap const attributes = update ? ofAttributes(given.values) : AttributeHandleValueMap();
      LentValues const ofUpdate(attributes);
      LentValues const ofInteraction(given.values);
      LentValues const& values = update ? ofUpdate : ofInteraction;
      Writer regions;
      writeHandles(regions, given.regions);
      mrti_message const message =
         values.with(Octets(given.subject), Octets(given.tag), Octets(given.time), regions.content());
      CoreBuffer response;
      CoreBuffer failure;
      std::int32_t const outcome =
         mrti_send(mock.id(), numberOfRequest(request), &message, response.out(), failure.out());
      return Came{outcome, textOf(failure), response.octets().data != nullptr, textOf(response),
                  requestSeenBy(mock)};
   }

   Came asAMessage(Mock& mock, std::string const& request, Arguments const& given)
   {
      AttributeHandleValueMap const attributes = ofAttributes(given.values);
      Writer writer;
      std::size_t const message = writer.begin(numberOfRequest(request));
      for (Field const& field : Schema::get().message(request).fields) {
         if (field.type == "ParameterHandleValueMap") {
            writeHandleValueMap(writer, field.number, given.values);
         } else if (field.type == "AttributeHandleValueMap") {
            writeHandleValueMap(writer, field.number, attributes);
         } else if (field.type == "bytes") {
            writer.lentOctets(field.number, Octets(given.tag));
         } else if (field.type == "LogicalTime") {
            writeData(writer, field.number, Octets(given.time));
         } else if (field.type == "RegionHandleSet") {
            writeHandleSet(writer, field.number, given.regions);
         } else {
            REQUIRE(field.number == 1);
            writeData(writer, 1, Octets(given.subject));
         }
      }
      writer.end(message);
      std::vector<mrti_bytes> pieces = writer.pieces();
      if (pieces.empty()) {
         pieces.push_back(lend(writer.content()));
      }
      CoreBuffer response;
      CoreBuffer failure;
      std::int32_t const outcome =
         mrti_call(mock.id(), pieces.data(), pieces.size(), response.out(), failure.out());
      return Came{outcome, textOf(failure), response.octets().data != nullptr, textOf(response),
                  requestSeenBy(mock)};
   }

   // The same outcome on both paths. Without a message, a response that says nothing but its name stays empty.
   void checkSame(std::string const& request, Came const& direct, Came const& message)
   {
      CHECK(direct.outcome == message.outcome);
      CHECK(direct.failure == message.failure);
      CHECK(direct.request == message.request);
      if (direct.answered || !message.answered) {
         CHECK(direct.response == message.response);
         CHECK(direct.answered == message.answered);
      } else {
         CHECK(message.response == onTheWire(numberOfRequest(request) + 1, std::string()));
      }
   }

   std::vector<Arguments> everyArguments()
   {
      std::vector<Arguments> all(3);
      all[1].subject.clear();
      all[1].tag.clear();
      all[1].time.clear();
      all[2].values = sample<ParameterHandleValueMap>(1);
      all[2].regions = {sample<RegionHandle>(1), RegionHandle(), sample<RegionHandle>(2)};
      for (std::size_t const size : {std::size_t{1}, std::size_t{4095}, std::size_t{4096}, std::size_t{4097},
                                     std::size_t{1} << 20}) {
         Arguments sized;
         std::string const octets(size, 'o');
         sized.values[sample<ParameterHandle>(1)] = VariableLengthData(octets.data(), octets.size());
         sized.values[ParameterHandle()] = VariableLengthData("few", 3);
         sized.values[sample<ParameterHandle>(2)] = VariableLengthData(octets.data(), octets.size());
         sized.tag = octets;
         all.push_back(sized);
      }
      for (int const count : {8, 9, 1000}) {
         Arguments many;
         for (int i = 0; i < count; ++i) {
            many.values[sample<ParameterHandle>(i)] = VariableLengthData(&i, i % 2 == 0 ? sizeof i : 0);
         }
         all.push_back(many);
      }
      return all;
   }
}

TEST_CASE("a service makes the same request on both paths")
{
   NullFederateAmbassador federate;
   Mock mock;
   mock.connect(federate);
   mock.join();
   for (std::string const& request : SENT) {
      CAPTURE(request);
      for (Arguments const& given : everyArguments()) {
         CAPTURE(given.values.size());
         CAPTURE(given.tag.size());
         Came const direct = withoutAMessage(mock, request, given);
         CHECK(direct.outcome == MRTI_OK);
         CHECK(!direct.request.empty());
         checkSame(request, direct, asAMessage(mock, request, given));
      }
   }
}

TEST_CASE("the answer to a service is the same on both paths")
{
   std::vector<std::string> const names = {
#define NAME_OF(Name) #Name,
      MICRORTI_EXCEPTIONS(NAME_OF)
#undef NAME_OF
      "NoSuchException", ""};
   NullFederateAmbassador federate;
   Mock mock;
   // Not connected, connected, joined: the same failure, and then the answer of the RTI.
   for (int state = 0; state < 3; ++state) {
      CAPTURE(state);
      if (state == 1) {
         mock.connect(federate);
      } else if (state == 2) {
         mock.join();
      }
      mock.requests();
      for (std::string const& request : SENT) {
         CAPTURE(request);
         std::string const response = request.substr(0, request.size() - 7) + "Response";
         int const number = Schema::get().alternative("CallResponse", response).number;
         REQUIRE(number == numberOfRequest(request) + 1);
         std::vector<std::string> answers = {
            std::string(),
            onTheWire(number + 1, std::string()),
            onTheWire(number - 1, std::string()),
            onTheWire(number, std::string()),
            onTheWire(number, Schema::get().sample(response, 0)),
            onTheWire(number, Schema::get().sample(response, 1)),
         };
         for (std::string const& name : names) {
            answers.push_back(onTheWire(1, onTheWire(1, name) + onTheWire(2, "why \xC3\xA9")));
         }
         for (std::string const& answer : answers) {
            CAPTURE(answer);
            auto const answered = [&](Came (*call)(Mock&, std::string const&, Arguments const&)) {
               if (state != 0) {
                  mock.replyOctets(answer);
               }
               return call(mock, request, Arguments());
            };
            Came const direct = answered(withoutAMessage);
            // The core lets no answer through that is none.
            CHECK((direct.outcome == MRTI_OK) == (state != 0 && !answer.empty()));
            checkSame(request, direct, answered(asAMessage));
         }
      }
   }
}
