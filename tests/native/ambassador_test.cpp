// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The functions of an RTI ambassador, on a scripted link: the test plays the RTI.

#include <doctest.h>

#include <cmath>
#include <limits>

#include "core.h"

using namespace core;

namespace
{
   std::string const internalError = "RTIinternalError";
   std::string const notConnected = "NotConnected";
   std::string const withinCallback = "CallNotAllowedFromWithinCallback";

   struct Function
   {
      char const* name;
      std::function<int32_t(int64_t, mrti_buffer*)> call;
   };

   // Every function that takes the number of an ambassador and can fail, with arguments that are right.
   std::vector<Function> everyFunction(Receiver& receiver)
   {
      static std::string const request = field(listFederationExecutions, "");
      static std::string const text = "text";
      static int32_t out = 0;
      return {
         {"mrti_connect_receiver",
          [&receiver](int64_t id, mrti_buffer* failure) {
             return connectWith(id, MRTI_EVOKED, Receiver::deliver, Receiver::release, &receiver, nothing, nothing,
                                nullptr, failure);
          }},
         {"mrti_disconnect", [](int64_t id, mrti_buffer* failure) { return mrti_disconnect(id, failure); }},
         {"mrti_close", [](int64_t id, mrti_buffer* failure) { return mrti_close(id, failure); }},
         {"mrti_join",
          [](int64_t id, mrti_buffer* failure) {
             return mrti_join(id, nothing, lend(text), lend(text), nothing, nullptr, failure);
          }},
         {"mrti_resign", [](int64_t id, mrti_buffer* failure) { return mrti_resign(id, 5, failure); }},
         {"mrti_evoke_callback",
          [](int64_t id, mrti_buffer* failure) { return mrti_evoke_callback(id, 0, &out, failure); }},
         {"mrti_evoke_multiple_callbacks",
          [](int64_t id, mrti_buffer* failure) { return mrti_evoke_multiple_callbacks(id, 0, 0, &out, failure); }},
         {"mrti_enable_callbacks",
          [](int64_t id, mrti_buffer* failure) { return mrti_enable_callbacks(id, failure); }},
         {"mrti_disable_callbacks",
          [](int64_t id, mrti_buffer* failure) { return mrti_disable_callbacks(id, failure); }},
         {"mrti_state", [](int64_t id, mrti_buffer* failure) { return mrti_state(id, &out, failure); }},
         {"mrti_within_callback",
          [](int64_t id, mrti_buffer* failure) { return mrti_within_callback(id, &out, failure); }},
         {"mrti_call",
          [](int64_t id, mrti_buffer* failure) { return callInOnePiece(id, lend(request), nullptr, failure); }},
         {"mrti_send",
          [](int64_t id, mrti_buffer* failure) {
             mrti_message const message{};
             return mrti_send(id, sendInteraction, &message, nullptr, failure);
          }},
         {"mrti_mock_push_reply",
          [](int64_t id, mrti_buffer* failure) { return mrti_mock_push_reply(id, lend(request), failure); }},
         {"mrti_mock_push_exception",
          [](int64_t id, mrti_buffer* failure) {
             return mrti_mock_push_exception(id, lend(text), lend(text), failure);
          }},
         {"mrti_mock_push_no_reply",
          [](int64_t id, mrti_buffer* failure) { return mrti_mock_push_no_reply(id, failure); }},
         {"mrti_mock_push_callback",
          [](int64_t id, mrti_buffer* failure) { return mrti_mock_push_callback(id, lend(request), failure); }},
         {"mrti_mock_lose_connection",
          [](int64_t id, mrti_buffer* failure) { return mrti_mock_lose_connection(id, lend(text), failure); }},
         {"mrti_mock_take_requests",
          [](int64_t id, mrti_buffer* failure) { return mrti_mock_take_requests(id, nullptr, failure); }},
         {"mrti_mock_callback_responses",
          [](int64_t id, mrti_buffer* failure) { return mrti_mock_callback_responses(id, nullptr, failure); }},
      };
   }
}

TEST_CASE("a number that is unknown or released is refused by every function")
{
   Receiver receiver;
   int64_t const released = newMock();
   mrti_ambassador_free(released);
   std::vector<int64_t> const wrong{released, 0, -1, std::numeric_limits<int64_t>::max(),
                                    std::numeric_limits<int64_t>::min()};
   int refused = 0;
   for (int64_t const id : wrong) {
      for (Function const& function : everyFunction(receiver)) {
         CAPTURE(id);
         CAPTURE(function.name);
         Buffer failure;
         CHECK(function.call(id, failure) == MRTI_FAILED);
         CHECK(failure.name() == internalError);
         CHECK(failure.details() == "RTI ambassador " + std::to_string(id) + " does not exist or was released");
         ++refused;
      }
      mrti_ambassador_free(id);
   }
   CHECK(refused == 5 * 20);
   // Connect failed five times: its context was released each time.
   CHECK(receiver.released() == 5);
}

TEST_CASE("each ambassador has its number, and none is left once they are freed")
{
   int64_t const before = mrti_live_ambassadors();
   {
      Ambassador const first(newAmbassador());
      Ambassador const second(newMock());
      CHECK(first.id > 0);
      CHECK(second.id > first.id);
      CHECK(mrti_live_ambassadors() == before + 2);
      // A second release does nothing, to another one neither.
      mrti_ambassador_free(second.id);
      mrti_ambassador_free(second.id);
      CHECK(mrti_live_ambassadors() == before + 1);
   }
   CHECK(mrti_live_ambassadors() == before);
}

TEST_CASE("without a place for its number nothing is created")
{
   int64_t const ambassadors = mrti_live_ambassadors();
   int64_t const embedded = mrti_live_embedded();
   Embedded const rti;
   Buffer failure;
   CHECK(mrti_ambassador_new(nullptr, failure) == MRTI_FAILED);
   CHECK(mrti_mock_new(nullptr, failure) == MRTI_FAILED);
   CHECK(mrti_ambassador_new_embedded(rti.id, nullptr, failure) == MRTI_FAILED);
   CHECK(mrti_embedded_new(nothing, 0, nullptr, failure) == MRTI_FAILED);
   CHECK(failure.name() == internalError);
   CHECK(mrti_live_ambassadors() == ambassadors);
   CHECK(mrti_live_embedded() == embedded + 1);
}

TEST_CASE("the state of an ambassador, and what each service sends")
{
   Receiver receiver;
   Ambassador rti(newMock());
   CHECK(rti.state() == 0);
   CHECK(rti.connect(MRTI_EVOKED, receiver) == "");
   CHECK(rti.state() == 1);
   CHECK(rti.join("one", "Lunch") == "");
   CHECK(rti.state() == 2);
   CHECK(content(rti.answer, 1) == field(1, std::string("\0\0\0\1", 4)));
   CHECK(content(rti.answer, 2) == "HLAfloat64Time");
   CHECK(rti.resign() == "");
   CHECK(rti.state() == 1);
   CHECK(receiver.released() == 0);
   CHECK(rti.disconnect() == "");
   CHECK(rti.state() == 0);
   CHECK(receiver.released() == 1);

   std::vector<std::string> const requests = rti.requests();
   REQUIRE(requests.size() == 4);
   CHECK(requests[0] == field(1, ""));
   CHECK(requests[1] == field(17, field(1, "one") + field(2, "tester") + field(3, "Lunch")));
   CHECK(requests[2] == field(19, number(1, 5)));
   CHECK(requests[3] == field(5, ""));
   CHECK(rti.requests().empty());
}

TEST_CASE("Connect sends the configuration and the credentials it is given")
{
   std::string const configuration = field(1, "name") + field(2, "address") + field(3, "a=1");
   std::string const credentials = field(1, "HLAplainTextPassword") + field(2, "secret");
   struct Variant
   {
      mrti_bytes configuration;
      mrti_bytes credentials;
      std::string expected;
   };
   std::vector<Variant> const variants{
      {nothing, nothing, field(1, "")},
      {nothing, lend(credentials), field(2, field(1, credentials))},
      {lend(configuration), nothing, field(3, field(1, configuration))},
      {lend(configuration), lend(credentials), field(4, field(1, configuration) + field(2, credentials))},
   };
   for (Variant const& variant : variants) {
      Receiver receiver;
      Ambassador rti(newMock());
      Buffer result;
      Buffer failure;
      // The answer of the RTI: configuration used, settings applied.
      unsigned const response = alternative(variant.expected) + 1;
      std::string const answer = field(response, field(1, number(1, 1) + number(3, 2) + field(4, "read")));
      REQUIRE(mrti_mock_push_reply(rti.id, lend(answer), failure) == MRTI_OK);
      REQUIRE(connectWith(rti.id, MRTI_EVOKED, Receiver::deliver, Receiver::release, &receiver,
                          variant.configuration, variant.credentials, result, failure)
              == MRTI_OK);
      CHECK(rti.requests() == std::vector<std::string>{variant.expected});
      CHECK(value(result.text(), 1) == 1);
      CHECK(value(result.text(), 3) == 2);
      CHECK(content(result.text(), 4).find("read") != std::string::npos);
   }
}

TEST_CASE("a Connect that fails releases its context before it returns")
{
   std::string const garbage = "\xff\xff";
   Receiver receiver;
   Ambassador rti(newMock());
   int released = 0;

   SUBCASE("for an unknown callback model")
   {
      CHECK(rti.connect(2, receiver) == "UnsupportedCallbackModel");
      CHECK(receiver.released() == ++released);
      CHECK(rti.connect(-1, receiver) == "UnsupportedCallbackModel");
      CHECK(receiver.released() == ++released);
      CHECK(rti.requests().empty());
      CHECK(rti.connect(MRTI_EVOKED, receiver) == "");
   }
   SUBCASE("for a message that is none")
   {
      Buffer failure;
      CHECK(connectWith(rti.id, MRTI_EVOKED, Receiver::deliver, Receiver::release, &receiver, lend(garbage),
                        nothing, nullptr, failure)
            == MRTI_FAILED);
      CHECK(failure.text().find("RTIinternalError\nmalformed RTI configuration") == 0);
      CHECK(receiver.released() == ++released);
      CHECK(connectWith(rti.id, MRTI_EVOKED, Receiver::deliver, Receiver::release, &receiver, nothing,
                        lend(garbage), nullptr, failure)
            == MRTI_FAILED);
      CHECK(failure.text().find("RTIinternalError\nmalformed credentials") == 0);
      CHECK(receiver.released() == ++released);
      CHECK(rti.connect(MRTI_EVOKED, receiver) == "");
   }
   SUBCASE("without a function that delivers")
   {
      Buffer failure;
      CHECK(connectWith(rti.id, MRTI_EVOKED, nullptr, Receiver::release, &receiver, nothing, nothing, nullptr,
                        failure)
            == MRTI_FAILED);
      CHECK(failure.name() == internalError);
      CHECK(receiver.released() == ++released);
      CHECK(mrti_connect_receiver(rti.id, MRTI_EVOKED, nullptr, nothing, nothing, nullptr, failure) == MRTI_FAILED);
      CHECK(failure.text() == "RTIinternalError\nthe receiver of the callbacks is missing");
      CHECK(rti.connect(MRTI_EVOKED, receiver) == "");
   }
   SUBCASE("for an exception of the RTI")
   {
      Buffer failure;
      REQUIRE(mrti_mock_push_exception(rti.id, lend("Unauthorized"), lend("no password"), failure) == MRTI_OK);
      CHECK(rti.connect(MRTI_IMMEDIATE, receiver) == "Unauthorized");
      CHECK(rti.details == "no password");
      CHECK(receiver.released() == ++released);
      CHECK(rti.state() == 0);
   }
   SUBCASE("for a second connection")
   {
      // Released below, before it is destroyed.
      Receiver first;
      REQUIRE(rti.connect(MRTI_IMMEDIATE, first) == "");
      CHECK(rti.connect(MRTI_IMMEDIATE, receiver) == "AlreadyConnected");
      CHECK(receiver.released() == ++released);
      CHECK(first.released() == 0);
      // The first one still receives.
      rti.push(federationSaved);
      CHECK(first.waitFor(1));
      CHECK(rti.close() == "");
      CHECK(first.released() == 1);
   }
   SUBCASE("for an RTI that cannot be reached")
   {
      Ambassador network(newAmbassador());
      CHECK(network.connect(MRTI_IMMEDIATE, receiver, "no-such-scheme://here") == "ConnectionFailed");
      CHECK(receiver.released() == ++released);
      CHECK(network.state() == 0);
   }
   SUBCASE("for the second connection of a link that serves one")
   {
      Receiver first;
      REQUIRE(rti.connect(MRTI_EVOKED, first) == "");
      REQUIRE(rti.disconnect() == "");
      CHECK(rti.connect(MRTI_EVOKED, receiver) == "ConnectionFailed");
      CHECK(receiver.released() == ++released);
      CHECK(first.released() == 1);
   }
   CHECK(receiver.count() == 0);
}

TEST_CASE("a connection without a release function")
{
   Receiver receiver;
   Ambassador rti(newMock());
   Buffer failure;
   REQUIRE(connectWith(rti.id, MRTI_EVOKED, Receiver::deliver, nullptr, &receiver, nothing, nothing, nullptr,
                       failure)
           == MRTI_OK);
   rti.push(federationSaved);
   CHECK(rti.evoke(0) == "");
   CHECK(receiver.count() == 1);
   CHECK(rti.disconnect() == "");
   CHECK(receiver.released() == 0);
}

TEST_CASE("without a connection")
{
   Ambassador rti(newMock());
   CHECK(rti.disconnect() == "");
   CHECK(rti.close() == "");
   CHECK(rti.join("one", "Lunch") == notConnected);
   CHECK(rti.resign() == notConnected);
   CHECK(rti.call(listFederationExecutions) == notConnected);
   CHECK(rti.evoke(0) == "");
   CHECK(rti.more == 0);
   CHECK(rti.evokeMultiple(0, 0) == "");
   CHECK(rti.requests().empty());
}

TEST_CASE("Join sends what it is given and refuses what is no text or no message")
{
   Receiver receiver;
   Ambassador rti(newMock());
   REQUIRE(rti.connect(MRTI_EVOKED, receiver) == "");
   rti.requests();
   std::string const module = field(1, field(1, field(1, "a.xml") + field(2, "<objectModel/>")));
   std::string const url = field(1, field(3, "file:///a.xml"));
   std::string const archive = field(1, field(2, "PK"));
   auto join = [&](mrti_bytes name, mrti_bytes type, mrti_bytes federation, mrti_bytes modules) {
      Buffer failure;
      int32_t const status = mrti_join(rti.id, name, type, federation, modules, nullptr, failure);
      return status == MRTI_OK ? std::string() : failure.text();
   };
   std::string const names = field(1, "t") + field(2, "f");
   CHECK(join(nothing, lend("t"), lend("f"), nothing) == "");
   CHECK(rti.requests() == std::vector<std::string>{field(15, names)});
   CHECK(join(nothing, lend("t"), lend("f"), lend(module + url + archive)) == "");
   CHECK(rti.requests() == std::vector<std::string>{field(16, names + field(3, module + url + archive))});
   CHECK(join(lend("n"), lend("t"), lend("f"), lend(url)) == "");
   CHECK(rti.requests()
         == std::vector<std::string>{field(18, field(1, "n") + field(2, "t") + field(3, "f") + field(4, url))});

   CHECK(join(nothing, nothing, lend("f"), nothing) == "RTIinternalError\nthe federate type is missing");
   CHECK(join(nothing, lend("t"), nothing, nothing)
         == "RTIinternalError\nthe federation execution name is missing");
   CHECK(join(lend("\xff"), lend("t"), lend("f"), nothing).find("RTIinternalError\nthe federate name is not UTF-8")
         == 0);
   CHECK(join(nothing, lend("t"), lend("f"), lend("\xff")).find("RTIinternalError\nmalformed set of FOM modules")
         == 0);
   CHECK(join(nothing, lend("t"), lend("f"), lend(field(1, "")))
         == "RTIinternalError\nFOM module without a known alternative");
   CHECK(rti.requests().empty());
}

TEST_CASE("a federation execution may have a logical time of its own")
{
   Receiver receiver;
   Ambassador rti(newMock());
   REQUIRE(rti.connect(MRTI_EVOKED, receiver) == "");
   rti.push(announceSynchronizationPoint, field(1, "before"));
   REQUIRE(rti.evoke(0) == "");
   Buffer failure;
   std::string const joined = field(18, field(1, field(1, field(1, "h")) + field(2, "DecimalTime")));
   REQUIRE(mrti_mock_push_reply(rti.id, lend(joined), failure) == MRTI_OK);
   REQUIRE(rti.join("one", "Lunch") == "");
   CHECK(content(rti.answer, 2) == "DecimalTime");
   rti.push(announceSynchronizationPoint, field(1, "during"));
   REQUIRE(rti.evoke(0) == "");
   REQUIRE(rti.resign() == "");
   rti.push(announceSynchronizationPoint, field(1, "after"));
   REQUIRE(rti.evoke(0) == "");

   std::vector<Receiver::Callback> const callbacks = receiver.callbacks();
   REQUIRE(callbacks.size() == 3);
   CHECK_FALSE(callbacks[0].timeGiven);
   CHECK(callbacks[1].timeName == "DecimalTime");
   // Sent before the resignation, for all one knows.
   CHECK(callbacks[2].timeName == "DecimalTime");
}

TEST_CASE("Resign refuses a number that is no resign action")
{
   Receiver receiver;
   Ambassador rti(newMock());
   REQUIRE(rti.connect(MRTI_EVOKED, receiver) == "");
   Buffer failure;
   CHECK(mrti_resign(rti.id, 6, failure) == MRTI_FAILED);
   CHECK(failure.name() == "InvalidResignAction");
   CHECK(mrti_resign(rti.id, -1, failure) == MRTI_FAILED);
   CHECK(rti.requests().size() == 1);
}

TEST_CASE("a service goes to the RTI as it is and its answer comes back as it is")
{
   Receiver receiver;
   Ambassador rti(newMock());
   REQUIRE(rti.connect(MRTI_EVOKED, receiver) == "");
   rti.requests();
   Buffer failure;

   SUBCASE("a response")
   {
      std::string const answer = field(136, field(1, field(1, std::string("\0\x07", 2))));
      REQUIRE(mrti_mock_push_reply(rti.id, lend(answer), failure) == MRTI_OK);
      Buffer response;
      std::string const request = field(135, field(1, "HLAinteractionRoot.\xc3\x89t\xc3\xa9"));
      CHECK(callInOnePiece(rti.id, lend(request), response, failure) == MRTI_OK);
      CHECK(response.text() == answer);
      CHECK(rti.requests() == std::vector<std::string>{request});
   }
   SUBCASE("an exception is an answer")
   {
      REQUIRE(mrti_mock_push_exception(rti.id, lend("NameNotFound"), lend("what?"), failure) == MRTI_OK);
      Buffer response;
      CHECK(callInOnePiece(rti.id, lend(field(135, "")), response, failure) == MRTI_OK);
      CHECK(response.text() == field(1, field(1, "NameNotFound") + field(2, "what?")));
      CHECK_FALSE(failure.given());
   }
   SUBCASE("what is no request is not sent")
   {
      Buffer response;
      CHECK(callInOnePiece(rti.id, nothing, response, failure) == MRTI_FAILED);
      CHECK(failure.text() == "RTIinternalError\nthe call request is missing");
      CHECK(callInOnePiece(rti.id, lend("\xff"), response, failure) == MRTI_FAILED);
      CHECK(failure.text().find("RTIinternalError\nmalformed call request") == 0);
      CHECK(callInOnePiece(rti.id, lend(std::string()), response, failure) == MRTI_FAILED);
      CHECK(failure.name() == internalError);
      // The services that have a function of their own.
      for (unsigned const service : {1u, 2u, 3u, 4u, 5u, 15u, 16u, 17u, 18u, 19u}) {
         CAPTURE(service);
         CHECK(callInOnePiece(rti.id, lend(field(service, "")), response, failure) == MRTI_FAILED);
         CHECK(failure.name() == internalError);
      }
      CHECK_FALSE(response.given());
      CHECK(rti.requests().empty());
      CHECK(rti.state() == 1);
   }
}

TEST_CASE("the scripted link is only for the tests")
{
   Receiver receiver;
   Ambassador rti(newAmbassador());
   int refused = 0;
   for (Function const& function : everyFunction(receiver)) {
      if (std::string(function.name).find("mrti_mock_") == 0) {
         CAPTURE(function.name);
         Buffer failure;
         CHECK(function.call(rti.id, failure) == MRTI_FAILED);
         CHECK(failure.text() == "RTIinternalError\nthis RTI ambassador has no scripted link");
         ++refused;
      }
   }
   CHECK(refused == 7);
}

TEST_CASE("the scripted link refuses what is missing or malformed")
{
   Ambassador const rti(newMock());
   Buffer failure;
   CHECK(mrti_mock_push_reply(rti.id, nothing, failure) == MRTI_FAILED);
   CHECK(mrti_mock_push_reply(rti.id, lend("\xff"), failure) == MRTI_FAILED);
   CHECK(mrti_mock_push_callback(rti.id, nothing, failure) == MRTI_FAILED);
   CHECK(mrti_mock_push_callback(rti.id, lend("\xff"), failure) == MRTI_FAILED);
   CHECK(mrti_mock_push_exception(rti.id, nothing, lend("d"), failure) == MRTI_FAILED);
   CHECK(mrti_mock_push_exception(rti.id, lend("n"), nothing, failure) == MRTI_FAILED);
   CHECK(mrti_mock_lose_connection(rti.id, nothing, failure) == MRTI_FAILED);
   CHECK(failure.name() == internalError);
}

TEST_CASE("Evoke delivers on the calling thread, one callback or several, and tells whether more are pending")
{
   Receiver receiver;
   Ambassador rti(newMock());
   REQUIRE(rti.connect(MRTI_EVOKED, receiver) == "");
   for (std::string const label : {"a", "b", "c", "d"}) {
      rti.push(announceSynchronizationPoint, field(1, label));
   }
   CHECK(receiver.count() == 0);
   CHECK(rti.evoke(0) == "");
   CHECK(rti.more == 1);
   CHECK(receiver.count() == 1);
   CHECK(rti.evokeMultiple(0, 60) == "");
   CHECK(rti.more == 0);

   std::vector<Receiver::Callback> const callbacks = receiver.callbacks();
   REQUIRE(callbacks.size() == 4);
   CHECK(callbacks[0].request == field(8, field(1, "a")));
   CHECK(callbacks[3].request == field(8, field(1, "d")));
   for (Receiver::Callback const& callback : callbacks) {
      CHECK(callback.thread == std::this_thread::get_id());
   }
   CHECK(rti.callbackResponses() == std::vector<std::string>(4, field(callbackSucceeded, "")));
}

TEST_CASE("the times given to Evoke")
{
   Receiver receiver;
   Ambassador rti(newMock());
   REQUIRE(rti.connect(MRTI_EVOKED, receiver) == "");
   // No time at all: these return at once.
   for (double const none : {0.0, -1.0, -std::numeric_limits<double>::infinity(), std::nan("")}) {
      CHECK(rti.evoke(none) == "");
      CHECK(rti.evokeMultiple(none, none) == "");
   }
   // Without end: they return with the callback another thread sends.
   for (double const endless : {std::numeric_limits<double>::infinity(), 1e300}) {
      size_t const before = receiver.count();
      std::thread sender([&] {
         std::this_thread::sleep_for(std::chrono::milliseconds(20));
         Rti(rti.id).push(federationSaved);
      });
      CHECK(rti.evoke(endless) == "");
      sender.join();
      CHECK(receiver.count() == before + 1);
   }
   // The minimum time is waited when nothing comes.
   auto const start = std::chrono::steady_clock::now();
   CHECK(rti.evoke(0.05) == "");
   CHECK(std::chrono::steady_clock::now() - start >= std::chrono::milliseconds(50));
}

TEST_CASE("what a callback reports as its failure is told to the RTI")
{
   Receiver receiver;
   Ambassador rti(newMock());
   REQUIRE(rti.connect(MRTI_EVOKED, receiver) == "");
   std::string const wrong = "the federate threw \xc3\xa9";
   receiver.during = [&](std::string const& request) { return request == field(12, "") ? wrong : std::string(); };
   rti.push(federationSaved);
   rti.push(announceSynchronizationPoint);
   CHECK(rti.evokeMultiple(0, 60) == "");
   std::vector<std::string> const expected{
      field(callbackFailed, field(1, "FederateInternalError") + field(2, wrong)), field(callbackSucceeded, "")};
   CHECK(rti.callbackResponses() == expected);
}

TEST_CASE("a request may come in pieces, cut anywhere")
{
   Receiver receiver;
   Ambassador rti(newMock());
   REQUIRE(rti.connect(MRTI_EVOKED, receiver) == "");
   rti.requests();
   Buffer failure;
   Buffer response;
   std::string const request = field(135, field(1, "HLAinteractionRoot.Ping"));
   std::string const empty;
   for (size_t cut = 0; cut <= request.size(); ++cut) {
      CAPTURE(cut);
      std::string const front = request.substr(0, cut);
      std::string const back = request.substr(cut);
      mrti_bytes const pieces[] = {lend(front), lend(empty), lend(back)};
      CHECK(mrti_call(rti.id, pieces, 3, response, failure) == MRTI_OK);
      CHECK(rti.requests() == std::vector<std::string>{request});
   }
   mrti_bytes const incomplete[] = {lend(request), nothing};
   for (mrti_bytes const* pieces : {static_cast<mrti_bytes const*>(nullptr), incomplete}) {
      CHECK(mrti_call(rti.id, pieces, pieces == nullptr ? 0 : 2, response, failure) == MRTI_FAILED);
      CHECK(failure.text() == "RTIinternalError\nthe call request is missing");
   }
   CHECK(mrti_call(rti.id, incomplete, 0, response, failure) == MRTI_FAILED);
   CHECK(rti.requests().empty());
}

TEST_CASE("the octets of a service with values may change once it has returned")
{
   Receiver receiver;
   Ambassador rti(newMock());
   REQUIRE(rti.connect(MRTI_EVOKED, receiver) == "");
   rti.requests();
   for (size_t const size : {size_t{0}, size_t{1}, size_t{4095}, size_t{4096}, size_t{4097}, size_t{1} << 20}) {
      CAPTURE(size);
      std::string subject = "class";
      std::string handle = "handle";
      std::string value(size, 'v');
      std::string tag(size, 't');
      mrti_pair const pair{lend(handle), lend(value)};
      std::string const values = size == 0 ? field(1, field(1, field(1, handle)))
                                           : field(1, field(1, field(1, handle)) + field(2, value));
      std::string const expected =
         field(1, field(1, subject)) + field(2, values) + (size == 0 ? std::string() : field(3, tag));
      Buffer response;
      Buffer failure;
      mrti_message const message{lend(subject), &pair, 1, lend(tag), nothing, nothing};
      CHECK(mrti_send(rti.id, sendInteraction, &message, response, failure) == MRTI_OK);
      CHECK_FALSE(response.given());
      CHECK_FALSE(failure.given());
      for (std::string* octets : {&subject, &handle, &value, &tag}) {
         octets->assign(octets->size(), 'x');
      }
      CHECK(rti.requests() == std::vector<std::string>{field(sendInteraction, expected)});
   }
}

TEST_CASE("a service with values that is asked for wrongly does not reach the RTI")
{
   Receiver receiver;
   Ambassador rti(newMock());
   REQUIRE(rti.connect(MRTI_EVOKED, receiver) == "");
   rti.requests();
   Buffer response;
   Buffer failure;
   mrti_message const message{};
   for (int32_t const service : {0, -1, 1, 38, 1000}) {
      CHECK(mrti_send(rti.id, service, &message, response, failure) == MRTI_FAILED);
      CHECK(failure.text() == "RTIinternalError\nthe service " + std::to_string(service) + " takes a message");
   }
   CHECK(mrti_send(rti.id, sendInteraction, nullptr, response, failure) == MRTI_FAILED);
   CHECK(failure.text() == "RTIinternalError\nthe message is missing");
   std::string const regions = "regions";
   mrti_message const wrong{nothing, nullptr, 0, nothing, nothing, lend(regions)};
   CHECK(mrti_send(rti.id, sendInteraction, &wrong, response, failure) == MRTI_FAILED);
   CHECK(failure.name() == "RTIinternalError");
   CHECK(failure.text().find("region handle set") != std::string::npos);
   CHECK_FALSE(response.given());
   CHECK(rti.requests().empty());
   // Without a place for the answer it is lost, and nothing else.
   REQUIRE(mrti_mock_push_exception(rti.id, lend("SaveInProgress"), lend("wait"), failure) == MRTI_OK);
   CHECK(mrti_send(rti.id, sendInteraction, &message, nullptr, nullptr) == MRTI_OK);
   CHECK(rti.requests().size() == 1);
}

TEST_CASE("the large values of a callback are pieces of their own, and nothing else is")
{
   struct Seen
   {
      std::vector<std::string> pieces;
   } seen;
   auto deliver = [](void* context, mrti_bytes const* request, size_t pieces, mrti_bytes, mrti_buffer*) {
      for (size_t i = 0; i < pieces; ++i) {
         static_cast<Seen*>(context)->pieces.emplace_back(reinterpret_cast<char const*>(request[i].data),
                                                          request[i].length);
      }
   };
   Ambassador rti(newMock());
   Buffer failure;
   REQUIRE(connectWith(rti.id, MRTI_EVOKED, deliver, nullptr, &seen, nothing, nothing, nullptr, failure)
           == MRTI_OK);
   std::string const small(4095, 's');
   std::string const large(4096, 'l');
   std::string const larger(70000, 'L');
   auto const pair = [](std::string const& handle, std::string const& value) {
      return field(1, field(1, field(1, handle)) + field(2, value));
   };
   // The class, the values, the tag.
   std::string const values = pair("1", small) + pair("2", large) + pair("3", larger);
   std::string const content = field(1, field(1, "C")) + field(2, values) + field(3, large);
   CHECK(rti.push(receiveInteraction, content) == "");
   CHECK(rti.evokeMultiple(0, 60) == "");
   REQUIRE(seen.pieces.size() >= 6);
   CHECK(seen.pieces[1] == large);
   CHECK(seen.pieces[3] == larger);
   CHECK(seen.pieces[5] == large);
   std::string together;
   for (std::string const& piece : seen.pieces) {
      together += piece;
   }
   CHECK(together == field(receiveInteraction, content));
   CHECK(seen.pieces[0].find(small) != std::string::npos);
}

TEST_CASE("an empty failure is a failure, and text that is no UTF-8 is repaired")
{
   Ambassador rti(newMock());
   Buffer failure;
   auto deliver = [](void* context, mrti_bytes const*, size_t, mrti_bytes, mrti_buffer* wrong) {
      bool& first = *static_cast<bool*>(context);
      mrti_buffer_set(wrong, first ? nothing : lend("\xff!"));
      first = false;
   };
   bool first = true;
   REQUIRE(connectWith(rti.id, MRTI_EVOKED, deliver, nullptr, &first, nothing, nothing, nullptr, failure)
           == MRTI_OK);
   rti.push(federationSaved);
   rti.push(federationSaved);
   CHECK(rti.evokeMultiple(0, 60) == "");
   std::vector<std::string> const expected{field(callbackFailed, field(1, "FederateInternalError")),
                                           field(callbackFailed, field(1, "FederateInternalError")
                                                                    + field(2, "\xef\xbf\xbd!"))};
   CHECK(rti.callbackResponses() == expected);
   CHECK(rti.close() == "");
}

TEST_CASE("a callback request without a known alternative does not reach the federate")
{
   Receiver receiver;
   Ambassador rti(newMock());
   REQUIRE(rti.connect(MRTI_EVOKED, receiver) == "");
   Buffer failure;
   REQUIRE(mrti_mock_push_callback(rti.id, lend(std::string()), failure) == MRTI_OK);
   CHECK(rti.evoke(0) == "");
   CHECK(receiver.count() == 0);
   std::vector<std::string> const responses = rti.callbackResponses();
   REQUIRE(responses.size() == 1);
   CHECK(alternative(responses[0]) == callbackFailed);
}

TEST_CASE("callbacks wait while they are disabled")
{
   Receiver receiver;
   Ambassador rti(newMock());
   int32_t model = MRTI_EVOKED;
   SUBCASE("evoked")
   {
   }
   SUBCASE("immediate")
   {
      model = MRTI_IMMEDIATE;
   }
   REQUIRE(rti.connect(model, receiver) == "");
   CHECK(rti.call(listFederationExecutions) == "");
   Buffer failure;
   REQUIRE(mrti_disable_callbacks(rti.id, failure) == MRTI_OK);
   rti.push(federationSaved);
   CHECK(rti.evoke(0.05) == "");
   std::this_thread::sleep_for(std::chrono::milliseconds(model == MRTI_IMMEDIATE ? 100 : 0));
   CHECK(receiver.count() == 0);
   REQUIRE(mrti_enable_callbacks(rti.id, failure) == MRTI_OK);
   CHECK(rti.evoke(0) == "");
   CHECK(receiver.waitFor(1));
   CHECK(receiver.count() == 1);
}

TEST_CASE("callbacks are neither enabled nor disabled during a save")
{
   Receiver receiver;
   Ambassador rti(newMock());
   REQUIRE(rti.connect(MRTI_EVOKED, receiver) == "");
   rti.push(initiateFederateSave, field(1, "label"));
   REQUIRE(rti.evoke(0) == "");
   Buffer failure;
   CHECK(mrti_disable_callbacks(rti.id, failure) == MRTI_FAILED);
   CHECK(failure.name() == "SaveInProgress");
   CHECK(mrti_enable_callbacks(rti.id, failure) == MRTI_FAILED);
   CHECK(failure.name() == "SaveInProgress");
   rti.push(federationSaved);
   REQUIRE(rti.evoke(0) == "");
   CHECK(mrti_disable_callbacks(rti.id, failure) == MRTI_OK);
}

TEST_CASE("within a callback six services are refused and the others work, in both models")
{
   Receiver receiver;
   Receiver unused;
   Ambassador rti(newMock());
   Ambassador other(newMock());
   int32_t model = MRTI_EVOKED;
   SUBCASE("evoked")
   {
   }
   SUBCASE("immediate")
   {
      model = MRTI_IMMEDIATE;
   }
   auto within = [](int64_t id) {
      int32_t answer = -1;
      Buffer failure;
      return mrti_within_callback(id, &answer, failure) == MRTI_OK ? answer : -1;
   };
   std::vector<std::string> refused;
   std::vector<std::string> accepted;
   std::vector<int32_t> told;
   Signal done;
   receiver.during = [&](std::string const&) {
      Rti here(rti.id);
      refused = {here.connect(MRTI_EVOKED, unused), here.disconnect(), here.join("one", "Lunch"),
                 here.resign(),                     here.evoke(0),     here.evokeMultiple(0, 0)};
      Buffer failure;
      accepted = {here.call(listFederationExecutions), Rti(other.id).evoke(0)};
      told = {within(rti.id), within(other.id), here.state(), mrti_disable_callbacks(rti.id, failure),
              mrti_enable_callbacks(rti.id, failure)};
      std::thread([&] { told.push_back(within(rti.id)); }).join();
      done.set();
      return std::string();
   };
   REQUIRE(rti.connect(model, receiver) == "");
   CHECK(within(rti.id) == 0);
   rti.push(federationSaved);
   CHECK(rti.evoke(0) == "");
   REQUIRE(done.wait());
   CHECK(refused == std::vector<std::string>(6, withinCallback));
   CHECK(accepted == std::vector<std::string>(2));
   CHECK(told == std::vector<int32_t>{1, 0, 1, MRTI_OK, MRTI_OK, 0});
   CHECK(unused.released() == 1);
   CHECK(rti.disconnect() == "");
   CHECK((receiver.callbacks()[0].thread == std::this_thread::get_id()) == (model == MRTI_EVOKED));
}

TEST_CASE("Connect before a loss was told does not replace the Connection Lost")
{
   Receiver receiver;
   Receiver second;
   Ambassador rti(newMock());
   Buffer failure;
   REQUIRE(rti.connect(MRTI_EVOKED, receiver) == "");
   REQUIRE(mrti_mock_lose_connection(rti.id, lend("cable cut"), failure) == MRTI_OK);
   CHECK(rti.connect(MRTI_EVOKED, second) == "AlreadyConnected");
   CHECK(second.released() == 1);
   CHECK(rti.evokeMultiple(0, 60) == "");
   REQUIRE(receiver.count() == 1);
   CHECK(alternative(receiver.callbacks()[0].request) == connectionLost);
}

TEST_CASE("a connection that is lost is told once, and keeps its context until the ambassador is done with it")
{
   for (int32_t const model : {MRTI_EVOKED, MRTI_IMMEDIATE}) {
      for (std::string const ending : {"disconnect", "close", "free"}) {
         CAPTURE(model);
         CAPTURE(ending);
         Receiver receiver;
         Ambassador rti(newMock());
         REQUIRE(rti.connect(model, receiver) == "");
         REQUIRE(rti.join("one", "Lunch") == "");
         rti.push(federationSaved);
         Buffer failure;
         REQUIRE(mrti_mock_lose_connection(rti.id, lend("cable cut"), failure) == MRTI_OK);
         CHECK(rti.evokeMultiple(0.01, 60) == "");
         REQUIRE(receiver.waitFor(1));
         REQUIRE(eventually([&] {
            rti.evoke(0);
            return alternative(receiver.callbacks().back().request) == connectionLost;
         }));
         CHECK(rti.state() == 0);
         CHECK(rti.evoke(0) == "");
         std::vector<Receiver::Callback> const callbacks = receiver.callbacks();
         CHECK(callbacks.back().request == field(connectionLost, field(1, "cable cut")));
         CHECK_FALSE(callbacks.back().timeGiven);
         CHECK(rti.call(listFederationExecutions) == notConnected);
         CHECK(receiver.released() == 0);
         if (ending == "disconnect") {
            CHECK(rti.disconnect() == "");
         } else if (ending == "close") {
            CHECK(rti.close() == "");
         } else {
            mrti_ambassador_free(rti.id);
         }
         CHECK(receiver.released() == 1);
         CHECK(receiver.callbacks().size() == callbacks.size());
      }
   }
}

TEST_CASE("an ambassador connects again, with another context")
{
   Embedded const embedded;
   Receiver first;
   Receiver second;
   Ambassador rti(embedded.ambassador());
   REQUIRE(rti.connect(MRTI_EVOKED, first) == "");
   REQUIRE(rti.close() == "");
   CHECK(first.released() == 1);
   REQUIRE(rti.connect(MRTI_EVOKED, second) == "");
   CHECK(second.released() == 0);
   CHECK(rti.disconnect() == "");
   CHECK(second.released() == 1);
   CHECK(first.released() == 1);
}
