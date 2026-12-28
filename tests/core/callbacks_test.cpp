// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The callbacks on the scripted link: what each carries, the two callback models, what a callback may do, what
// it throws, and the end of an ambassador.

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#else
#include <unistd.h>
#endif

#include <MicroRTI/Ambassador.h>
#include <RTI/NullFederateAmbassador.h>
#include <RTI/RtiConfiguration.h>
#include <RTI/auth/HLAnoCredentials.h>
#include <RTI/time/HLAfloat64Interval.h>
#include <RTI/time/HLAfloat64Time.h>

#include "core/delivery.h"
#include "core/federate_gate.h"
#include "core/mock.h"
#include "core/samples.h"
#include "doctest.h"

using namespace tests;
using microrti::internal::toUtf8;

namespace
{
   // Only a failing test waits that long.
   std::chrono::seconds const PATIENCE(30);

   struct Called
   {
      std::string message;
      std::map<std::string, std::string> fields;
   };

   class Recorder : public FederateAmbassador
   {
   public:
      std::vector<Called> calls;

      struct Record
      {
         Recorder& recorder;

         Record(Recorder& owner, char const* message) : recorder(owner)
         {
            recorder.calls.push_back(Called{message, {}});
         }
         template <class T>
         void field(char const* name, T const& value)
         {
            recorder.calls.back().fields[name] = say(value);
         }
      };

#include "core/recorder.inc"
   };

   // Runs a function in the callback `Federation Synchronized`, which any test can send.
   class Acting : public NullFederateAmbassador
   {
   public:
      std::function<void(std::wstring const&)> act;
      std::function<void(std::wstring const&)> lost;

      void federationSynchronized(std::wstring const& label, FederateHandleSet const&) override
      {
         if (act) {
            act(label);
         }
      }
      void connectionLost(std::wstring const& fault) override
      {
         if (lost) {
            lost(fault);
         }
      }
   };

   void synchronized(Mock& mock, std::string const& label)
   {
      mock.callback("FederationSynchronized", onTheWire(1, label));
   }

   // An event one thread waits for and another one announces.
   class Event
   {
   public:
      void announce()
      {
         std::lock_guard<std::mutex> const lock(_mutex);
         _happened = true;
         _changed.notify_all();
      }
      bool wait(std::chrono::milliseconds patience = PATIENCE)
      {
         std::unique_lock<std::mutex> lock(_mutex);
         return _changed.wait_for(lock, patience, [this] { return _happened; });
      }

   private:
      std::mutex _mutex;
      std::condition_variable _changed;
      bool _happened = false;
   };

   bool eventually(std::function<bool()> const& condition)
   {
      auto const deadline = std::chrono::steady_clock::now() + PATIENCE;
      while (!condition()) {
         if (std::chrono::steady_clock::now() > deadline) {
            return false;
         }
         std::this_thread::sleep_for(std::chrono::milliseconds(1));
      }
      return true;
   }

   // What the library tells about the exceptions of callbacks while this object lives.
   class Failures
   {
   public:
      Failures()
      {
         microrti::setCallbackFailureHandler([this](microrti::CallbackFailure const& failure) {
            std::lock_guard<std::mutex> const lock(_mutex);
            _told += toUtf8(failure.callback + L"|" + failure.exception + L"|" + failure.text + L"\n");
         });
      }
      ~Failures()
      {
         microrti::setCallbackFailureHandler(microrti::CallbackFailureHandler());
      }
      Failures(Failures const&) = delete;
      Failures& operator=(Failures const&) = delete;

      // A line for each: the callback, the exception and its text.
      std::string told()
      {
         std::lock_guard<std::mutex> const lock(_mutex);
         return _told;
      }

   private:
      std::mutex _mutex;
      std::string _told;
   };

   // What a function writes on the standard error stream: less than a pipe holds.
   std::string writtenBy(std::function<void()> const& function)
   {
      int ends[2] = {-1, -1};
      std::fflush(stderr);
#ifdef _WIN32
      REQUIRE(_pipe(ends, 65536, _O_BINARY) == 0);
      int const kept = _dup(_fileno(stderr));
      REQUIRE(_dup2(ends[1], _fileno(stderr)) == 0);
#else
      REQUIRE(pipe(ends) == 0);
      int const kept = dup(fileno(stderr));
      REQUIRE(dup2(ends[1], fileno(stderr)) >= 0);
#endif
      function();
      std::fflush(stderr);
      std::string written(65536, '\0');
      // The writing ends are closed before the reading: without a line it finds the end, and does not wait.
#ifdef _WIN32
      _dup2(kept, _fileno(stderr));
      _close(kept);
      _close(ends[1]);
      int const size = _read(ends[0], &written[0], static_cast<unsigned int>(written.size()));
      _close(ends[0]);
#else
      dup2(kept, fileno(stderr));
      close(kept);
      close(ends[1]);
      auto const size = read(ends[0], &written[0], written.size());
      close(ends[0]);
#endif
      REQUIRE(size >= 0);
      written.resize(static_cast<std::size_t>(size));
      std::string text;
      for (char const c : written) {
         // A stream in text mode ends its lines with two characters on Windows.
         if (c != '\r') {
            text += c;
         }
      }
      return text;
   }

   // The name of the exception a call raises, or "nothing".
   std::string raisedBy(std::function<void()> const& call)
   {
      try {
         call();
      } catch (Exception const& exception) {
         return toUtf8(exception.name());
      }
      return "nothing";
   }
}

TEST_CASE("every callback reaches its method with what it carries")
{
   std::vector<Field> const& callbacks = Schema::get().message("CallbackRequest").fields;
   REQUIRE(callbacks.size() == 62);
   for (int variant = 0; variant < 7; ++variant) {
      Recorder recorder;
      Mock mock;
      mock.connect(recorder);
      mock.join();
      for (Field const& callback : callbacks) {
         CAPTURE(callback.type);
         CAPTURE(variant);
         if (callback.type == "ConnectionLost") {
            // Sent by the RTI it ends the connection: see its own test.
            continue;
         }
         std::string const content = Schema::get().sample(callback.type, variant);
         mock.callback(callback.type, content);
         recorder.calls.clear();
         mock.rti().evokeCallback(0);
         REQUIRE(recorder.calls.size() == 1);
         CHECK(recorder.calls[0].message == callback.type);
         CHECK(recorder.calls[0].fields == Schema::get().showFields(callback.type, content));
      }
      std::vector<std::string> const responses = mock.callbackResponses();
      CHECK(responses == std::vector<std::string>(callbacks.size() - 1, "ok"));
   }
}

TEST_CASE("a callback without its fields has the default values, and is refused without its time")
{
   Recorder recorder;
   Mock mock;
   mock.connect(recorder);
   mock.join();
   int refused = 0;
   for (Field const& callback : Schema::get().message("CallbackRequest").fields) {
      CAPTURE(callback.type);
      if (callback.type == "ConnectionLost") {
         continue;
      }
      bool timed = false;
      for (Field const& field : Schema::get().message(callback.type).fields) {
         timed = timed || field.type == "LogicalTime";
      }
      recorder.calls.clear();
      mock.callback(callback.type, "");
      mock.rti().evokeCallback(0);
      if (timed) {
         ++refused;
         CHECK(recorder.calls.empty());
         CHECK(mock.callbackResponses().back() ==
               "FederateInternalError: the callback lacks its logical time");
      } else {
         REQUIRE(recorder.calls.size() == 1);
         std::map<std::string, std::string> const fields = Schema::get().showFields(callback.type, "");
         for (auto const& field : fields) {
            CAPTURE(field.first);
            std::string const got = recorder.calls[0].fields.at(field.first);
            // A set, a map or a report that is absent is an empty one.
            bool const empty = got.size() > 4 && got.compare(got.size() - 4, 4, ": []}") == 0;
            bool const emptyList = got.find(": []}") != std::string::npos;
            CHECK((got == field.second || (field.second == "absent" && (empty || emptyList))));
         }
         CHECK(mock.callbackResponses().back() == "ok");
      }
   }
   CHECK(refused == 9);
}

TEST_CASE("the times of the callbacks are of the implementation of the Join")
{
   class Times : public NullFederateAmbassador
   {
   public:
      std::vector<std::wstring> seen;
      void timeAdvanceGrant(LogicalTime const& time) override
      {
         seen.push_back(time.implementationName() + L" " + time.toString());
      }
   };
   HLAfloat64Time const time(2.5);
   VariableLengthData const octets = time.encode();
   std::string const grant =
      onTheWire(1, onTheWire(1, std::string(static_cast<char const*>(octets.data()), octets.size())));
   Times federate;
   Mock mock;
   mock.connect(federate);
   // Before any Join there is no implementation.
   mock.callback("TimeAdvanceGrant", grant);
   mock.rti().evokeCallback(0);
   CHECK(federate.seen.empty());
   CHECK(mock.callbackResponses().back() ==
         "FederateInternalError: a logical time without a joined federation execution");

   mock.join(L"HLAfloat64Time");
   mock.callback("TimeAdvanceGrant", grant);
   mock.rti().evokeCallback(0);
   REQUIRE(federate.seen.size() == 1);
   CHECK(federate.seen[0] == L"HLAfloat64Time " + time.toString());

   mock.callback("TimeAdvanceGrant", onTheWire(1, onTheWire(1, "short")));
   mock.rti().evokeCallback(0);
   CHECK(federate.seen.size() == 1);
   CHECK(mock.callbackResponses().back().find("a logical time that HLAfloat64Time cannot decode") !=
         std::string::npos);

   // The same after a resignation and a Join with the other implementation.
   mock.rti().resignFederationExecution(NO_ACTION);
   mock.join(L"HLAinteger64Time");
   mock.callback("TimeAdvanceGrant", onTheWire(1, onTheWire(1, std::string("\0\0\0\0\0\0\0\x2A", 8))));
   mock.rti().evokeCallback(0);
   REQUIRE(federate.seen.size() == 2);
   CHECK(federate.seen[1] == L"HLAinteger64Time " + HLAinteger64Time(42).toString());
}

TEST_CASE("a callback knows the logical times of its Join before the Join has returned")
{
   Acting federate;
   std::wstring inside;
   Mock mock;
   federate.act = [&](std::wstring const&) { inside = microrti::internal::timeNameOfCallback(mock.id()); };
   mock.connect(federate);
   mock.join(L"HLAfloat64Time");
   synchronized(mock, "label");
   CHECK(microrti::internal::timeNameOfCallback(mock.id()).empty());
   mock.rti().evokeCallback(0);
   CHECK(inside == L"HLAfloat64Time");
   CHECK(microrti::internal::timeNameOfCallback(mock.id()).empty());
}

TEST_CASE("what a callback throws is told to the RTI and stops nothing else")
{
   Failures failures;
   Acting federate;
   federate.act = [](std::wstring const& label) {
      if (label == L"internal") {
         throw FederateInternalError(L"broken \u00E9");
      }
      if (label == L"other") {
         throw ObjectInstanceNotKnown(L"which one");
      }
      if (label == L"std") {
         throw std::runtime_error("standard");
      }
      if (label == L"int") {
         throw 42;
      }
   };
   CallbackModel model = HLA_EVOKED;
   SUBCASE("evoked") {}
   SUBCASE("immediate")
   {
      model = HLA_IMMEDIATE;
   }
   Mock mock;
   mock.connect(federate, model);
   for (char const* const label : {"internal", "other", "std", "int", "fine"}) {
      synchronized(mock, label);
   }
   if (model == HLA_EVOKED) {
      for (int i = 0; i < 5; ++i) {
         CHECK_NOTHROW(mock.rti().evokeCallback(0));
      }
   }
   REQUIRE(eventually([&] { return mock.callbackResponses().size() == 5; }));
   std::vector<std::string> const responses = mock.callbackResponses();
   CHECK(responses[0] == "FederateInternalError: broken \xC3\xA9");
   CHECK(responses[1] == "FederateInternalError: ObjectInstanceNotKnown: which one");
   CHECK(responses[2] == "FederateInternalError: standard");
   CHECK(responses[3] ==
            "FederateInternalError: the federate ambassador threw something that is no exception class");
   CHECK(responses[4] == "ok");
   // The federate is told before the RTI has the response.
   CHECK(failures.told() == "federationSynchronized|FederateInternalError|broken \xC3\xA9\n"
                            "federationSynchronized|ObjectInstanceNotKnown|which one\n"
                            "federationSynchronized|std::exception|standard\n"
                            "federationSynchronized||\n");
}

TEST_CASE("a callback that cannot be read is told as well")
{
   Failures failures;
   Acting federate;
   Mock mock;
   mock.connect(federate);
   mock.callback("TimeAdvanceGrant", "");
   mock.rti().evokeCallback(0);
   CHECK(failures.told() == "timeAdvanceGrant|RTIinternalError|the callback lacks its logical time\n");
}

TEST_CASE("without a function of the federate, an exception of a callback is one line on the standard error stream")
{
   Acting federate;
   Mock mock;
   mock.connect(federate);
   federate.act = [](std::wstring const& label) {
      if (label == L"api") {
         throw ObjectInstanceNotKnown(L"which \u00E9");
      }
      if (label == L"int") {
         throw 42;
      }
   };
   auto const written = [&](std::string const& label) {
      synchronized(mock, label);
      return writtenBy([&] { mock.rti().evokeCallback(0); });
   };
   std::string const line =
      "MicroRTI: the callback federationSynchronized failed: ObjectInstanceNotKnown: which \xC3\xA9\n";
   CHECK(written("api") == line);
   CHECK(written("int") ==
         "MicroRTI: the callback federationSynchronized failed: it threw something that is no exception class\n");
   CHECK(written("fine").empty());
   {
      Failures const failures;
      CHECK(written("api").empty());
   }
   // An empty function brings the line back.
   CHECK(written("api") == line);
   microrti::setCallbackFailureHandler([](microrti::CallbackFailure const&) {});
   CHECK(written("api").empty());
   microrti::setCallbackFailureHandler(microrti::CallbackFailureHandler());
}

TEST_CASE("the function told of the exceptions of callbacks may throw, replace itself and invoke services")
{
   Failures const restoring;
   Acting federate;
   Mock mock;
   int calls = 0;
   std::string name;
   std::string evoked;
   federate.act = [](std::wstring const&) { throw std::runtime_error("standard"); };
   microrti::setCallbackFailureHandler([&](microrti::CallbackFailure const&) {
      ++calls;
      mock.reply("GetFederateNameResponse", onTheWire(1, "myself"));
      name = toUtf8(mock.rti().getFederateName(sample<FederateHandle>(1)));
      // The callback is still in progress for the RTI (12.8).
      evoked = raisedBy([&] { mock.rti().evokeCallback(0); });
      microrti::setCallbackFailureHandler([&](microrti::CallbackFailure const&) {
         calls += 10;
         throw 42;
      });
      throw std::runtime_error("from the function");
   });
   mock.connect(federate);
   mock.join();
   for (int i = 0; i < 3; ++i) {
      synchronized(mock, "label");
      CHECK_NOTHROW(mock.rti().evokeCallback(0));
   }
   CHECK(calls == 21);
   CHECK(name == "myself");
   CHECK(evoked == "CallNotAllowedFromWithinCallback");
   CHECK(mock.callbackResponses() == std::vector<std::string>(3, "FederateInternalError: standard"));
}

TEST_CASE("the six services 12.8 forbids within a callback, and one it allows")
{
   CallbackModel model = HLA_EVOKED;
   SUBCASE("evoked") {}
   SUBCASE("immediate")
   {
      model = HLA_IMMEDIATE;
   }
   Acting federate;
   NullFederateAmbassador other;
   std::vector<std::string> raised;
   std::string allowed;
   Event done;
   Mock mock;
   federate.act = [&](std::wstring const&) {
      RTIambassador& rti = mock.rti();
      RtiConfiguration const configuration = RtiConfiguration::createConfiguration();
      HLAnoCredentials const credentials;
      raised.push_back(raisedBy([&] { rti.connect(other, HLA_EVOKED); }));
      raised.push_back(raisedBy([&] { rti.connect(other, HLA_EVOKED, configuration); }));
      raised.push_back(raisedBy([&] { rti.connect(other, HLA_EVOKED, credentials); }));
      raised.push_back(raisedBy([&] { rti.connect(other, HLA_EVOKED, configuration, credentials); }));
      raised.push_back(raisedBy([&] { rti.disconnect(); }));
      raised.push_back(raisedBy([&] { rti.joinFederationExecution(L"type", L"federation"); }));
      // Whatever else is wrong with the call.
      raised.push_back(
         raisedBy([&] { rti.joinFederationExecution(L"name", L"type", L"federation", {L"no such file"}); }));
      raised.push_back(raisedBy([&] { rti.resignFederationExecution(static_cast<ResignAction>(7)); }));
      raised.push_back(raisedBy([&] { rti.evokeCallback(0); }));
      raised.push_back(raisedBy([&] { rti.evokeMultipleCallbacks(0, 0); }));
      mock.reply("GetFederateNameResponse", onTheWire(1, "myself"));
      allowed = toUtf8(rti.getFederateName(sample<FederateHandle>(1)));
      done.announce();
   };
   mock.connect(federate, model);
   mock.join();
   synchronized(mock, "label");
   if (model == HLA_EVOKED) {
      mock.rti().evokeCallback(0);
   }
   REQUIRE(done.wait());
   REQUIRE(eventually([&] { return !mock.callbackResponses().empty(); }));
   CHECK(raised == std::vector<std::string>(10, "CallNotAllowedFromWithinCallback"));
   CHECK(allowed == "myself");
   CHECK(mock.callbackResponses().back() == "ok");
   // Outside the callback they are allowed again.
   CHECK_NOTHROW(mock.rti().resignFederationExecution(NO_ACTION));
   CHECK_NOTHROW(mock.rti().disconnect());
}

TEST_CASE("Evoke Callback delivers one callback, Evoke Multiple Callbacks all")
{
   Acting federate;
   std::vector<std::wstring> labels;
   federate.act = [&](std::wstring const& label) { labels.push_back(label); };
   Mock mock;
   CHECK_FALSE(mock.rti().evokeCallback(0));
   mock.connect(federate);
   CHECK_FALSE(mock.rti().evokeCallback(0));
   for (char const* const label : {"1", "2", "3", "4"}) {
      synchronized(mock, label);
   }
   CHECK(mock.rti().evokeCallback(0));
   CHECK(labels == std::vector<std::wstring>{L"1"});
   CHECK_FALSE(mock.rti().evokeMultipleCallbacks(0, 10));
   CHECK(labels == std::vector<std::wstring>{L"1", L"2", L"3", L"4"});
}

TEST_CASE("Evoke Callback waits for a callback that comes late")
{
   Acting federate;
   std::atomic<int> received{0};
   std::thread::id deliveredOn;
   federate.act = [&](std::wstring const&) {
      deliveredOn = std::this_thread::get_id();
      ++received;
   };
   Mock mock;
   mock.connect(federate);
   std::thread late([&] {
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
      synchronized(mock, "late");
   });
   mock.rti().evokeCallback(60);
   late.join();
   CHECK(received == 1);
   CHECK(deliveredOn == std::this_thread::get_id());
}

TEST_CASE("in the immediate model the callbacks come on a thread of the library")
{
   Acting federate;
   std::mutex mutex;
   std::vector<std::wstring> labels;
   std::set<std::thread::id> threads;
   federate.act = [&](std::wstring const& label) {
      std::lock_guard<std::mutex> const lock(mutex);
      labels.push_back(label);
      threads.insert(std::this_thread::get_id());
   };
   Mock mock;
   mock.connect(federate, HLA_IMMEDIATE);
   CHECK_FALSE(mock.rti().evokeCallback(5));
   CHECK_FALSE(mock.rti().evokeMultipleCallbacks(5, 5));
   std::vector<std::wstring> expected;
   for (int i = 0; i < 100; ++i) {
      synchronized(mock, std::to_string(i));
      expected.push_back(std::to_wstring(i));
   }
   mock.rti();
   REQUIRE(eventually([&] { return mock.callbackResponses().size() == 100; }));
   mock.rti().disconnect();
   CHECK(labels == expected);
   CHECK(threads.count(std::this_thread::get_id()) == 0);
}

TEST_CASE("disabled callbacks wait until they are enabled again")
{
   CallbackModel model = HLA_EVOKED;
   SUBCASE("evoked") {}
   SUBCASE("immediate")
   {
      model = HLA_IMMEDIATE;
   }
   Acting federate;
   std::atomic<int> received{0};
   federate.act = [&](std::wstring const&) { ++received; };
   Mock mock;
   mock.connect(federate, model);
   mock.rti().disableCallbacks();
   synchronized(mock, "kept");
   for (int i = 0; i < 3; ++i) {
      mock.rti().evokeMultipleCallbacks(0, 0.01);
   }
   std::this_thread::sleep_for(std::chrono::milliseconds(20));
   CHECK(received == 0);
   mock.rti().enableCallbacks();
   if (model == HLA_EVOKED) {
      mock.rti().evokeCallback(1);
   }
   CHECK(eventually([&] { return received == 1; }));
}

TEST_CASE("Enable and Disable Callbacks during a save and a restore")
{
   NullFederateAmbassador federate;
   Mock mock;
   mock.connect(federate);
   mock.join();
   struct Phase
   {
      char const* begins;
      char const* ends;
      char const* refusal;
   };
   for (Phase const& phase : {Phase{"InitiateFederateSave", "FederationSaved", "SaveInProgress"},
                              Phase{"FederationRestoreBegun", "FederationRestored", "RestoreInProgress"}}) {
      CAPTURE(phase.begins);
      CHECK(raisedBy([&] { mock.rti().disableCallbacks(); }) == "nothing");
      CHECK(raisedBy([&] { mock.rti().enableCallbacks(); }) == "nothing");
      mock.callback(phase.begins, "");
      mock.rti().evokeCallback(0);
      CHECK(raisedBy([&] { mock.rti().disableCallbacks(); }) == phase.refusal);
      CHECK(raisedBy([&] { mock.rti().enableCallbacks(); }) == phase.refusal);
      mock.callback(phase.ends, "");
      mock.rti().evokeCallback(0);
      CHECK(raisedBy([&] { mock.rti().disableCallbacks(); }) == "nothing");
      CHECK(raisedBy([&] { mock.rti().enableCallbacks(); }) == "nothing");
   }
}

TEST_CASE("Disable Callbacks and Disconnect wait for the callback in progress")
{
   for (bool const disconnects : {false, true}) {
      CAPTURE(disconnects);
      Acting federate;
      Event entered;
      Event go;
      std::atomic<bool> over{false};
      federate.act = [&](std::wstring const&) {
         entered.announce();
         go.wait();
         over = true;
      };
      Mock mock;
      mock.connect(federate, HLA_IMMEDIATE);
      synchronized(mock, "slow");
      REQUIRE(entered.wait());
      std::thread release([&] {
         std::this_thread::sleep_for(std::chrono::milliseconds(30));
         go.announce();
      });
      if (disconnects) {
         mock.rti().disconnect();
      } else {
         mock.rti().disableCallbacks();
      }
      CHECK(over);
      release.join();
   }
}

TEST_CASE("Connection Lost")
{
   CallbackModel model = HLA_EVOKED;
   SUBCASE("evoked") {}
   SUBCASE("immediate")
   {
      model = HLA_IMMEDIATE;
   }
   Acting federate;
   Event lost;
   std::wstring fault;
   std::string within;
   Mock mock;
   federate.lost = [&](std::wstring const& description) {
      fault = description;
      within = raisedBy([&] { mock.rti().getFederateName(sample<FederateHandle>(1)); });
      lost.announce();
   };
   mock.connect(federate, model);
   mock.join();
   mock.loseConnection("cable \xC3\xA9");
   REQUIRE(eventually([&] {
      return raisedBy([&] { mock.rti().getFederateName(sample<FederateHandle>(1)); }) == "NotConnected";
   }));
   if (model == HLA_EVOKED) {
      mock.rti().evokeCallback(5);
   }
   REQUIRE(lost.wait());
   CHECK(fault.find(L"cable \u00E9") != std::wstring::npos);
   CHECK(within == "NotConnected");
   CHECK(raisedBy([&] { mock.rti().getTimeFactory(); }) == "NotConnected");
   CHECK(raisedBy([&] { mock.rti().joinFederationExecution(L"type", L"federation"); }) == "NotConnected");
   // 4.3.5 b: nothing to disconnect from is no error.
   CHECK(raisedBy([&] { mock.rti().disconnect(); }) == "nothing");
}

TEST_CASE("the end of a connected ambassador waits for the callback in progress and lets go of the federate")
{
   std::int64_t const before = mrti_live_ambassadors();
   std::unique_ptr<Acting> federate(new Acting());
   Event entered;
   std::atomic<int> received{0};
   std::atomic<bool> over{false};
   federate->act = [&](std::wstring const&) {
      ++received;
      entered.announce();
      std::this_thread::sleep_for(std::chrono::milliseconds(30));
      over = true;
   };
   Mock mock;
   CHECK(mrti_live_ambassadors() == before + 1);
   mock.connect(*federate, HLA_IMMEDIATE);
   mock.join();
   synchronized(mock, "first");
   synchronized(mock, "second");
   REQUIRE(entered.wait());
   mock.release();
   CHECK(over);
   int const atTheEnd = received;
   CHECK(mrti_live_ambassadors() == before);
   // Whatever came after the end would now be in a destroyed object.
   federate.reset();
   std::this_thread::sleep_for(std::chrono::milliseconds(20));
   CHECK(received == atTheEnd);
}

TEST_CASE("an ambassador may end inside its own callback")
{
   CallbackModel model = HLA_EVOKED;
   SUBCASE("evoked") {}
   SUBCASE("immediate")
   {
      model = HLA_IMMEDIATE;
   }
   std::int64_t const before = mrti_live_ambassadors();
   Acting federate;
   Event pushed;
   Event done;
   int received = 0;
   std::unique_ptr<Mock> mock(new Mock());
   federate.act = [&](std::wstring const&) {
      ++received;
      // With HLA_IMMEDIATE the first callback may come before the second announcement is made, and nothing can be
      // announced to an ambassador that is gone.
      pushed.wait();
      mock->release();
      done.announce();
   };
   mock->connect(federate, model);
   mock->join();
   synchronized(*mock, "first");
   synchronized(*mock, "second");
   pushed.announce();
   if (model == HLA_EVOKED) {
      CHECK_FALSE(mock->rti().evokeMultipleCallbacks(1, 1));
   }
   REQUIRE(done.wait());
   CHECK(eventually([&] { return mrti_live_ambassadors() == before; }));
   // The gate of the federate ambassador is free again: another connection gets its callbacks.
   Mock next;
   Event again;
   federate.act = [&](std::wstring const&) { again.announce(); };
   next.connect(federate, HLA_IMMEDIATE);
   synchronized(next, "next");
   CHECK(again.wait());
   CHECK(received == 1);
}

TEST_CASE("a federate ambassador given to several connections is entered by one thread at a time")
{
   Acting federate;
   std::atomic<int> inside{0};
   std::atomic<int> most{0};
   std::atomic<int> received{0};
   federate.act = [&](std::wstring const&) {
      int const now = ++inside;
      int seen = most;
      while (now > seen && !most.compare_exchange_weak(seen, now)) {
      }
      std::this_thread::sleep_for(std::chrono::microseconds(200));
      --inside;
      ++received;
   };
   Mock first;
   Mock second;
   Mock third;
   for (Mock* const mock : {&first, &second, &third}) {
      mock->connect(federate, HLA_IMMEDIATE);
   }
   for (int i = 0; i < 50; ++i) {
      for (Mock* const mock : {&first, &second, &third}) {
         synchronized(*mock, "label");
      }
   }
   REQUIRE(eventually([&] { return received == 150; }));
   CHECK(most == 1);
}

TEST_CASE("two federate ambassadors are entered at the same time")
{
   // The witness of the test above: without a common federate ambassador nothing waits.
   Acting one;
   Acting other;
   Event oneInside;
   Event otherInside;
   std::atomic<bool> met{false};
   one.act = [&](std::wstring const&) {
      oneInside.announce();
      met = otherInside.wait();
   };
   other.act = [&](std::wstring const&) {
      otherInside.announce();
      oneInside.wait();
   };
   Mock first;
   Mock second;
   first.connect(one, HLA_IMMEDIATE);
   second.connect(other, HLA_IMMEDIATE);
   synchronized(first, "label");
   synchronized(second, "label");
   CHECK(eventually([&] { return !first.callbackResponses().empty() && !second.callbackResponses().empty(); }));
   CHECK(met);
}

namespace
{
   // In the first callback of a federate ambassador: waits until the thread of another connection has come for the
   // second one, and stands at the gate.
   bool secondIsWaiting(FederateAmbassador const& federate)
   {
      return eventually([&] { return microrti::internal::FederateGate::of(&federate)->arrivals() == 2; });
   }
}

TEST_CASE("a callback ends another connection of the same federate ambassador while that one is waiting to enter")
{
   // The callback of the second connection waits for the first to leave the federate ambassador, and the first
   // waits for the second to end: the library must let the second through meanwhile.
   enum How
   {
      DISCONNECTS,
      CLOSES,
      DESTROYS,
      DISABLES
   };
   for (How const how : {DISCONNECTS, CLOSES, DESTROYS, DISABLES}) {
      CAPTURE(static_cast<int>(how));
      Acting federate;
      Event done;
      std::atomic<int> second{0};
      Mock first;
      Mock other;
      federate.act = [&](std::wstring const& label) {
         if (label != L"first") {
            ++second;
            return;
         }
         synchronized(other, "second");
         // Before its thread is at the gate, the end of the second connection would drop the callback.
         CHECK(secondIsWaiting(federate));
         CHECK(second == 0);
         if (how == DISCONNECTS) {
            other.rti().disconnect();
         } else if (how == CLOSES) {
            other.close();
         } else if (how == DESTROYS) {
            other.release();
         } else {
            other.rti().disableCallbacks();
         }
         CHECK(second == 1);
         done.announce();
      };
      first.connect(federate, HLA_IMMEDIATE);
      other.connect(federate, HLA_IMMEDIATE);
      synchronized(first, "first");
      REQUIRE(done.wait());
      REQUIRE(eventually([&] { return !first.callbackResponses().empty(); }));
      CHECK(first.callbackResponses().back() == "ok");
   }
}

TEST_CASE("a callback connects another ambassador again, whose Connection Lost is waiting to enter")
{
   // The Connect ends the lost connection first, after its callback: the library must let that one through.
   Acting federate;
   Event done;
   std::atomic<int> lost{0};
   std::string raised;
   Mock first;
   Mock other;
   federate.lost = [&](std::wstring const&) { ++lost; };
   federate.act = [&](std::wstring const&) {
      other.loseConnection("gone");
      CHECK(secondIsWaiting(federate));
      CHECK(lost == 0);
      raised = raisedBy([&] { other.connect(federate, HLA_IMMEDIATE); });
      CHECK(lost == 1);
      done.announce();
   };
   first.connect(federate, HLA_IMMEDIATE);
   other.connect(federate, HLA_IMMEDIATE);
   synchronized(first, "label");
   REQUIRE(done.wait());
   // The scripted link is lost for good. That an ambassador reaches another RTI is a test of the network.
   CHECK(raised == "ConnectionFailed");
}

TEST_CASE("a callback evokes the callbacks of another connection of the same federate ambassador")
{
   for (bool const multiple : {false, true}) {
      CAPTURE(multiple);
      Acting federate;
      Mock first;
      Mock second;
      std::vector<std::wstring> labels;
      federate.act = [&](std::wstring const& label) {
         labels.push_back(label);
         if (label == L"outer") {
            if (multiple) {
               second.rti().evokeMultipleCallbacks(0, 1);
            } else {
               second.rti().evokeCallback(0);
            }
            labels.push_back(L"outer again");
         }
      };
      first.connect(federate);
      second.connect(federate);
      synchronized(first, "outer");
      synchronized(second, "inner");
      first.rti().evokeCallback(0);
      CHECK(labels == std::vector<std::wstring>{L"outer", L"inner", L"outer again"});
   }
}

TEST_CASE("a callback has the federate ambassador for itself again after a service that let others in")
{
   Acting federate;
   Mock first;
   Mock second;
   Mock third;
   std::atomic<bool> alone{false};
   std::atomic<bool> disturbed{false};
   Event entered;
   federate.act = [&](std::wstring const& label) {
      if (label == L"third") {
         disturbed = alone.load();
         entered.announce();
      } else if (label == L"outer") {
         second.rti().evokeCallback(0);
         alone = true;
         synchronized(third, "third");
         // Long enough for a thread that does not wait; one that waits is let in below.
         CHECK_FALSE(entered.wait(std::chrono::milliseconds(100)));
         alone = false;
      }
   };
   first.connect(federate);
   second.connect(federate);
   third.connect(federate, HLA_IMMEDIATE);
   synchronized(first, "outer");
   first.rti().evokeCallback(0);
   CHECK(entered.wait());
   CHECK_FALSE(disturbed);
}

TEST_CASE("the end of an ambassador frees a thread that waits for the RTI")
{
   NullFederateAmbassador federate;
   Mock mock;
   mock.connect(federate);
   mock.join();
   mock.replyNothing();
   std::string raised;
   std::thread waiting([&] { raised = raisedBy([&] { mock.rti().getFederateName(sample<FederateHandle>(1)); }); });
   REQUIRE(eventually([&] { return !mock.requests().empty(); }));
   mock.close();
   waiting.join();
   CHECK(raised == "NotConnected");
}

TEST_CASE("Disconnect and close wait for a Connect in progress on another thread")
{
   for (bool const closes : {false, true}) {
      CAPTURE(closes);
      Acting federate;
      Mock mock;
      mock.replyNothing();
      std::thread connecting([&] {
         // Without an answer it fails once the test ends the link.
         raisedBy([&] { mock.connect(federate); });
      });
      REQUIRE(eventually([&] { return !mock.requests().empty(); }));
      std::atomic<bool> ended{false};
      std::thread ending([&] {
         if (closes) {
            mock.close();
         } else {
            mock.rti().disconnect();
         }
         ended = true;
      });
      // The Connect has not returned: it cannot before the link ends below.
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
      CHECK_FALSE(ended);
      mock.loseConnection("the end of the test");
      connecting.join();
      ending.join();
   }
}
