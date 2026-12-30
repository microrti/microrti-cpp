// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The services and the callbacks a federate uses most have two paths across the interface of the core: without a
// message, the one of the library, and as a message, like every other. On both the RTI gets the same request and the
// federate the same callback, whatever they hold and whatever goes wrong.

#include <algorithm>
#include <functional>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include <RTI/NullFederateAmbassador.h>
#include <RTI/time/HLAfloat64Interval.h>
#include <RTI/time/HLAfloat64Time.h>

#include "core/ambassador.h"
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

   // Where two texts part, for a test to print: they may have megabytes, and any octet.
   std::string difference(std::string const& one, std::string const& other)
   {
      if (one == other) {
         return std::string();
      }
      std::size_t const shorter = std::min(one.size(), other.size());
      std::size_t place = 0;
      while (place < shorter && one[place] == other[place]) {
         ++place;
      }
      auto const around = [&](std::string const& text) {
         std::string part = text.substr(place < 100 ? 0 : place - 100, 300);
         std::replace_if(
            part.begin(), part.end(), [](char c) { return c != '\n' && (c < ' ' || c > '~'); }, '.');
         return part;
      };
      return "at " + std::to_string(place) + ":\n" + around(one) + "\n---- and ----\n" + around(other);
   }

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
         check(mrti_connect_receiver(mock.id(), MRTI_EVOKED, &receiver, notGiven(), notGiven(), result.out(),
                                     failure.out()),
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
      CHECK(difference(seen, messages.sees(type, content)) == "");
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
         CHECK(difference(seen, messages.sees(type, content)) == "");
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

   Came withoutAMessage(std::int64_t ambassador, std::string const& request, Arguments const& given)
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
         mrti_send(ambassador, numberOfRequest(request), &message, response.out(), failure.out());
      return Came{outcome, textOf(failure), response.octets().data != nullptr, textOf(response), std::string()};
   }

   Came asAMessage(std::int64_t ambassador, std::string const& request, Arguments const& given)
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
         mrti_call(ambassador, pieces.data(), pieces.size(), response.out(), failure.out());
      return Came{outcome, textOf(failure), response.octets().data != nullptr, textOf(response), std::string()};
   }

   typedef Came (*Path)(std::int64_t, std::string const&, Arguments const&);

   // The service on a link where the test sees the request.
   Came seen(Path path, Mock& mock, std::string const& request, Arguments const& given)
   {
      Came came = path(mock.id(), request, given);
      for (Mock::Request const& made : mock.requests()) {
         came.request += made.type + ": " + made.content;
      }
      return came;
   }

   // The same outcome on both paths. Without a message, a response that says nothing but its name stays empty.
   void checkSame(std::string const& request, Came const& direct, Came const& message)
   {
      CHECK(direct.outcome == message.outcome);
      CHECK(difference(direct.failure, message.failure) == "");
      CHECK(difference(direct.request, message.request) == "");
      if (direct.answered || !message.answered) {
         CHECK(difference(direct.response, message.response) == "");
         CHECK(direct.answered == message.answered);
      } else {
         CHECK(difference(message.response, onTheWire(numberOfRequest(request) + 1, std::string())) == "");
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
         Came const direct = seen(withoutAMessage, mock, request, given);
         CHECK(direct.outcome == MRTI_OK);
         CHECK(!direct.request.empty());
         checkSame(request, direct, seen(asAMessage, mock, request, given));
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
            auto const answered = [&](Path path) {
               if (state != 0) {
                  mock.replyOctets(answer);
               }
               return seen(path, mock, request, Arguments());
            };
            Came const direct = answered(withoutAMessage);
            // The core lets no answer through that is none.
            CHECK((direct.outcome == MRTI_OK) == (state != 0 && !answer.empty()));
            checkSame(request, direct, answered(asAMessage));
         }
      }
   }
}

// ---- A federation ----

namespace
{
   // A federate of the RTI inside the process whose callbacks take one of the two paths.
   class Member
   {
   public:
      Recorder recorder;
      std::int64_t id = 0;
      std::unique_ptr<RTIambassador> rti;

      explicit Member(std::int64_t embedded)
      {
         CoreBuffer failure;
         check(mrti_ambassador_new_embedded(embedded, &id, failure.out()), failure);
         rti.reset(new Ambassador(id));
      }

      void connect(bool asMessages)
      {
         mrti_receiver receiver = newReceiver(id, recorder);
         receiver.receive = asMessages ? nullptr : receiver.receive;
         CoreBuffer result;
         CoreBuffer failure;
         check(mrti_connect_receiver(id, MRTI_EVOKED, &receiver, notGiven(), notGiven(), result.out(), failure.out()),
               failure);
      }
   };

   // One service and what came of it, or the callbacks of a federate.
   struct Step
   {
      std::string what;
      std::string request;
      Came came;
      std::string callbacks;
   };

   // A federation execution on an RTI of its own: a sender in every state a service can meet, and a receiver. What
   // happens depends on nothing else than the services, so a second play has the same steps.
   class Play
   {
   public:
      std::vector<Step> steps;

      explicit Play(bool asMessages) : _asMessages(asMessages), _embedded(newEmbedded())
      {
         play();
      }
      ~Play()
      {
         _sender.rti.reset();
         _receiver.rti.reset();
         mrti_embedded_free(_embedded);
      }
      Play(Play const&) = delete;
      Play& operator=(Play const&) = delete;

   private:
      bool const _asMessages;
      std::int64_t const _embedded;
      Member _sender{_embedded};
      Member _receiver{_embedded};
      InteractionClassHandle _hail;
      InteractionClassHandle _tick;
      ParameterHandle _said;
      ObjectInstanceHandle _car;
      AttributeHandle _name;
      AttributeHandle _position;
      RegionHandle _region;
      RegionHandle _ofTheReceiver;
      double _now = 0;

      static std::int64_t newEmbedded()
      {
         std::int64_t embedded = 0;
         CoreBuffer failure;
         check(mrti_embedded_new(notGiven(), 0, &embedded, failure.out()), failure);
         return embedded;
      }

      template <class T>
      static std::string octets(T const& value)
      {
         Octets const data = octetsOf(value);
         return std::string(reinterpret_cast<char const*>(data.data), data.size);
      }

      static std::string encoded(double time)
      {
         return octets(HLAfloat64Time(time).encode());
      }

      void callbacks(std::string const& state)
      {
         for (Member* const member : {&_sender, &_receiver}) {
            while (member->rti->evokeCallback(0)) {
            }
            for (Called const& call : member->recorder.calls) {
               std::string text = call.message;
               for (auto const& field : call.fields) {
                  text += "\n  " + field.first + " = " + field.second;
               }
               steps.push_back(Step{state + (member == &_sender ? ", sender" : ", receiver"), "", Came(), text});
            }
            member->recorder.calls.clear();
         }
      }

      // Every service, rightly and wrongly.
      void services(std::string const& state)
      {
         for (std::string const& request : SENT) {
            bool const update = request.compare(0, 6, "Update") == 0;
            Arguments right;
            right.subject = update ? octets(_car) : octets(_hail);
            right.values[update ? makeHandle<ParameterHandle>(octetsOf(_position)) : _said] =
               VariableLengthData("value", 5);
            right.regions = {_region};
            right.time = encoded(_now + 10);
            std::vector<std::pair<std::string, Arguments>> all{{"right", right}};
            auto const but = [&](std::string const& what) -> Arguments& {
               all.emplace_back(what, right);
               return all.back().second;
            };
            but("no values, no tag").values.clear();
            all.back().second.tag.clear();
            but("large").values.begin()->second = VariableLengthData(std::string(5000, 'l').data(), 5000);
            but("unknown subject").subject = "unknown";
            but("no subject").subject.clear();
            but("class without the parameter").subject = octets(_tick);
            but("unknown value").values[sample<ParameterHandle>(3)] = VariableLengthData("x", 1);
            but("time gone by").time = encoded(-1);
            but("no time").time.clear();
            but("odd time").time = "odd";
            but("unknown region").regions = {sample<RegionHandle>(3)};
            but("region of the receiver").regions = {_ofTheReceiver};
            but("no region").regions.clear();
            // A region has no sense for a class without its dimension.
            but("region out of context").subject = octets(_tick);
            all.back().second.values.clear();
            for (auto const& given : all) {
               Path const path = _asMessages ? asAMessage : withoutAMessage;
               steps.push_back(Step{state + ", " + request + ", " + given.first, request,
                                    path(_sender.id, request, given.second), ""});
            }
         }
      }

      void step(std::string const& state)
      {
         services(state);
         callbacks(state);
      }

      void play()
      {
         RTIambassador& sender = *_sender.rti;
         RTIambassador& receiver = *_receiver.rti;
         services("not connected");
         _sender.connect(_asMessages);
         _receiver.connect(_asMessages);
         step("connected");
         sender.createFederationExecution(L"Twins", fromUtf8(MICRORTI_SOURCE_DIR "/tests/core/foms/Fleet.xml"));
         sender.joinFederationExecution(L"sender", L"test", L"Twins");
         receiver.joinFederationExecution(L"receiver", L"test", L"Twins");
         _hail = sender.getInteractionClassHandle(L"Hail");
         _tick = sender.getInteractionClassHandle(L"Tick");
         _said = sender.getParameterHandle(_hail, L"Text");
         ObjectClassHandle const vehicle = sender.getObjectClassHandle(L"Vehicle");
         _name = sender.getAttributeHandle(vehicle, L"Name");
         _position = sender.getAttributeHandle(vehicle, L"Position");
         DimensionHandleSet const sector{sender.getDimensionHandle(L"Sector")};
         for (Member* const member : {&_sender, &_receiver}) {
            RegionHandle const region = member->rti->createRegion(sector);
            member->rti->setRangeBounds(region, *sector.begin(), RangeBounds(10, 20));
            member->rti->commitRegionModifications(RegionHandleSet{region});
            (member == &_sender ? _region : _ofTheReceiver) = region;
         }
         step("joined");

         AttributeHandleSet const attributes{_name, _position};
         sender.publishObjectClassAttributes(vehicle, attributes);
         sender.publishInteractionClass(_hail);
         sender.publishInteractionClass(_tick);
         receiver.setConveyRegionDesignatorSetsSwitch(true);
         receiver.subscribeObjectClassAttributes(vehicle, attributes);
         receiver.subscribeInteractionClass(_hail);
         _car = sender.registerObjectInstanceWithRegions(
            vehicle, AttributeHandleSetRegionHandleSetPairVector{{attributes, RegionHandleSet{_region}}});
         step("published");
         sender.unconditionalAttributeOwnershipDivestiture(_car, AttributeHandleSet{_position},
                                                           VariableLengthData());
         step("position not owned");
         sender.attributeOwnershipAcquisitionIfAvailable(_car, AttributeHandleSet{_position}, VariableLengthData());
         callbacks("position owned");

         sender.changeInteractionOrderType(_hail, TIMESTAMP);
         receiver.enableTimeConstrained();
         sender.enableTimeRegulation(HLAfloat64Interval(1));
         callbacks("time regulated");
         sender.changeInteractionOrderType(_hail, TIMESTAMP);
         _now = 10;
         step("regulating");
         receiver.nextMessageRequest(HLAfloat64Time(50));
         callbacks("the first messages");
         receiver.timeAdvanceRequest(HLAfloat64Time(20.5));
         callbacks("the receiver ahead of the sender");
         // The sender would have to advance to the time of the receiver first, and nobody regulates it.
         sender.disableTimeRegulation();
         sender.enableTimeConstrained();
         callbacks("nobody regulating");
         sender.enableTimeRegulation(HLAfloat64Interval(0));
         step("regulation pending");
         sender.disableTimeConstrained();
         receiver.enableTimeRegulation(HLAfloat64Interval(1));
         callbacks("both regulating");
         // The sender would have to wait for the receiver.
         sender.timeAdvanceRequest(HLAfloat64Time(100));
         sender.enableTimeConstrained();
         _now = 100;
         step("constraint pending");
         receiver.nextMessageRequest(HLAfloat64Time(99.5));
         callbacks("both constrained");
         step("advancing");
         receiver.flushQueueRequest(HLAfloat64Time(99.7));
         callbacks("every message");
         receiver.timeAdvanceRequest(HLAfloat64Time(2000));
         callbacks("advanced");

         sender.requestFederationSave(L"twins");
         step("save");
         for (Member* const member : {&_sender, &_receiver}) {
            member->rti->federateSaveBegun();
            member->rti->federateSaveComplete();
         }
         callbacks("saved");
         sender.requestFederationRestore(L"twins");
         step("restore");
         for (Member* const member : {&_sender, &_receiver}) {
            member->rti->federateRestoreComplete();
         }
         step("restored");
         sender.resignFederationExecution(CANCEL_THEN_DELETE_THEN_DIVEST);
         step("resigned");
      }
   };
}

TEST_CASE("a federation goes the same way on both paths, whatever its state")
{
   Play const direct(false);
   Play const messages(true);
   REQUIRE(direct.steps.size() == messages.steps.size());
   std::set<std::string> raised;
   std::set<std::string> done;
   std::string received;
   for (std::size_t i = 0; i < direct.steps.size(); ++i) {
      Step const& step = direct.steps[i];
      CAPTURE(step.what);
      CHECK(step.what == messages.steps[i].what);
      CHECK(difference(step.callbacks, messages.steps[i].callbacks) == "");
      received += step.callbacks + "\n";
      if (!step.request.empty()) {
         Came const& came = messages.steps[i].came;
         checkSame(step.request, step.came, came);
         std::vector<WireField> const answer = splitMessage(came.response);
         if (came.outcome != MRTI_OK) {
            raised.insert(came.failure.substr(0, came.failure.find('\n')));
         } else if (answer.at(0).number == 1) {
            raised.insert(splitMessage(answer[0].content).at(0).content);
         } else {
            done.insert(step.request);
         }
      }
   }
   // The play did go through everything these services and callbacks have.
   CHECK(done == std::set<std::string>(SENT.begin(), SENT.end()));
   for (char const* const name :
        {"NotConnected", "FederateNotExecutionMember", "SaveInProgress", "RestoreInProgress",
         "InteractionClassNotDefined", "InteractionParameterNotDefined", "InteractionClassNotPublished",
         "ObjectInstanceNotKnown", "AttributeNotDefined", "AttributeNotOwned", "InvalidLogicalTime",
         "LogicalTimeAlreadyPassed", "InTimeAdvancingState", "RequestForTimeRegulationPending",
         "RequestForTimeConstrainedPending", "InvalidRegion", "RegionNotCreatedByThisFederate",
         "InvalidRegionContext"}) {
      CAPTURE(name);
      CHECK(raised.count(name) == 1);
   }
   for (std::string const& type : RECEIVED) {
      CAPTURE(type);
      CHECK(received.find(type + "\n") != std::string::npos);
   }
   CHECK(received.find("optionalRetraction = {") != std::string::npos);
   CHECK(received.find("optionalSentRegions = {") != std::string::npos);
}
