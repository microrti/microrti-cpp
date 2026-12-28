// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// Callbacks in progress on several threads that each act on the RTI ambassador of the next federate: all
// return, whatever their number, and the federate ambassador of a callback in progress is still used.

#include <MicroRTI/Ambassador.h>

#include <atomic>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <mutex>

#include "core/federates.h"
#include "core/system.h"

using namespace tests;

namespace
{
   // Several threads that wait for one another. A thread that never comes back would keep the test from ending:
   // the process then ends here.
   class Meeting
   {
   public:
      explicit Meeting(std::size_t expected) : _missing(expected)
      {
      }

      void arrive()
      {
         std::unique_lock<std::mutex> lock(_mutex);
         --_missing;
         _changed.notify_all();
         waitForAll(lock);
      }

      // Without waiting for the others.
      void pass()
      {
         std::lock_guard<std::mutex> const lock(_mutex);
         --_missing;
         _changed.notify_all();
      }

      void wait()
      {
         std::unique_lock<std::mutex> lock(_mutex);
         waitForAll(lock);
      }

   private:
      void waitForAll(std::unique_lock<std::mutex>& lock)
      {
         if (!_changed.wait_for(lock, PATIENCE, [this] { return _missing == 0; })) {
            std::fprintf(stderr, "callbacks still wait for each other\n");
            std::_Exit(1);
         }
      }

      std::mutex _mutex;
      std::condition_variable _changed;
      std::size_t _missing;
   };

   class Member : public NullFederateAmbassador
   {
   public:
      std::unique_ptr<RTIambassador> rti;
      std::function<void()> act;
      std::atomic<bool> inProgress{false};
      std::atomic<int> callbacks{0};
      bool nextInProgress = false;
      std::string raised;

      void reportFederationExecutions(FederationExecutionInformationVector const&) override
      {
         run();
      }

      void connectionLost(std::wstring const&) override
      {
         run();
      }

   private:
      void run()
      {
         inProgress = true;
         if (callbacks++ == 0) {
            act();
         }
         inProgress = false;
      }
   };

   using Action = void (*)(std::unique_ptr<RTIambassador>&);

   std::vector<std::pair<char const*, Action>> const actions{
      {"destroy", [](std::unique_ptr<RTIambassador>& rti) { rti.reset(); }},
      {"closeConnection", [](std::unique_ptr<RTIambassador>& rti) { microrti::closeConnection(*rti); }},
      {"disconnect", [](std::unique_ptr<RTIambassador>& rti) { rti->disconnect(); }},
      {"disableCallbacks", [](std::unique_ptr<RTIambassador>& rti) { rti->disableCallbacks(); }},
   };

   // `begin` makes the callbacks come, once all the federates are connected.
   void circle(std::size_t size, RtiConfiguration const& configuration, Action action,
               std::function<void(std::vector<std::unique_ptr<Member>> const&)> const& begin)
   {
      Meeting begun(size + 1);
      Meeting done(size);
      std::vector<std::unique_ptr<Member>> members;
      for (std::size_t i = 0; i < size; ++i) {
         members.emplace_back(new Member);
         members[i]->rti = makeAmbassador();
      }
      for (std::size_t i = 0; i < size; ++i) {
         Member& self = *members[i];
         Member& next = *members[(i + 1) % size];
         self.act = [&, action] {
            begun.arrive();
            try {
               action(next.rti);
            } catch (Exception const& error) {
               self.raised = narrow(error.name() + L": " + error.what());
            }
            self.nextInProgress = next.inProgress;
            done.pass();
         };
         self.rti->connect(self, HLA_IMMEDIATE, configuration);
      }
      begin(members);
      begun.arrive();
      done.wait();
      int early = 0;
      for (auto const& member : members) {
         CHECK(member->raised == "");
         early += member->nextInProgress ? 1 : 0;
      }
      // The one that closed the circle.
      CHECK(early == 1);
      for (auto const& member : members) {
         // Destroyed first: the callback in progress uses the federate ambassador, as the header says.
         member->rti.reset();
         auto const deadline = std::chrono::steady_clock::now() + PATIENCE;
         while (member->inProgress && std::chrono::steady_clock::now() < deadline) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
         }
         CHECK_FALSE(member->inProgress);
         CHECK(member->callbacks == 1);
      }
   }
}

TEST_CASE("callbacks that end each other's connection in a circle, or disable each other's callbacks, all return")
{
   for (std::size_t const size : {std::size_t(2), std::size_t(3)}) {
      for (auto const& action : actions) {
         CAPTURE(size);
         CAPTURE(action.first);
         circle(size, embedded(), action.second, [](std::vector<std::unique_ptr<Member>> const& members) {
            for (auto const& member : members) {
               member->rti->listFederationExecutions();
            }
         });
      }
   }
}

TEST_CASE("the server vanishes, and each Connection Lost ends the connection of the next federate")
{
   if (Server::binary().empty()) {
      MESSAGE("skipped: no microrti server; set MICRORTI_BIN or build ../microrti");
      return;
   }
   for (std::size_t const size : {std::size_t(2), std::size_t(3)}) {
      for (auto const& action : actions) {
         CAPTURE(size);
         CAPTURE(action.first);
         Server server({"tcp"});
         RtiConfiguration const configuration =
            RtiConfiguration::createConfiguration().withRtiAddress(server.address("tcp")).withAdditionalSettings(
               L"FED_TIMEOUT_RECONNECT=0.2\nFED_INT_RECONNECT=0.05\nFED_TIMEOUT_CONNECT=1");
         circle(size, configuration, action.second,
                [&](std::vector<std::unique_ptr<Member>> const&) { server.kill(); });
      }
   }
}

TEST_CASE("a circle through a thread that ends the same connection, and delivers no callback")
{
   // `outside` and the callback of `first` both close the connection of `second`, whose callback closes the one
   // of `first`: the callback of `first` waits for its turn behind `outside`.
   Meeting secondBegun(2);
   Meeting firstBegun(2);
   Meeting done(3);
   Member first;
   Member second;
   first.rti = makeAmbassador();
   second.rti = makeAmbassador();
   first.act = [&] {
      firstBegun.pass();
      microrti::closeConnection(*second.rti);
      done.pass();
   };
   second.act = [&] {
      secondBegun.pass();
      firstBegun.arrive();
      // Long enough for the callback of `first` to begin to wait.
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
      microrti::closeConnection(*first.rti);
      done.pass();
   };
   first.rti->connect(first, HLA_IMMEDIATE, embedded());
   second.rti->connect(second, HLA_IMMEDIATE, embedded());
   second.rti->listFederationExecutions();
   secondBegun.arrive();
   std::thread outside([&] {
      microrti::closeConnection(*second.rti);
      done.pass();
   });
   while (microrti::isConnected(*second.rti)) {
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
   }
   first.rti->listFederationExecutions();
   done.wait();
   outside.join();
   first.rti.reset();
   second.rti.reset();
}
