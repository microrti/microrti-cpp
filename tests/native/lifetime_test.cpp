// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// What the header promises on threads and on the end of a connection: the C++ side destroys what the
// callbacks use as soon as the core has let go of it.

#include <doctest.h>

#include <array>
#include <atomic>
#include <memory>

#include "core.h"

using namespace core;

namespace
{
   // The three functions that end a connection.
   std::vector<std::pair<char const*, std::function<void(int64_t)>>> const endings{
      {"disconnect", [](int64_t id) { REQUIRE(Rti(id).disconnect() == ""); }},
      {"close", [](int64_t id) { REQUIRE(Rti(id).close() == ""); }},
      {"free", [](int64_t id) { mrti_ambassador_free(id); }},
   };

   // Evokes the callbacks of an ambassador on a thread, until its connection has ended.
   std::thread evoking(int64_t id)
   {
      return std::thread([id] {
         Rti rti(id);
         while (rti.state() > 0) {
            rti.evokeMultiple(0.05, 0.05);
         }
      });
   }

   // Long enough for a function that should wait and does not to return.
   void grace()
   {
      std::this_thread::sleep_for(std::chrono::milliseconds(30));
   }
}

TEST_CASE("a thread that ends a connection waits for the callback in progress and for the release")
{
   for (int32_t const model : {MRTI_EVOKED, MRTI_IMMEDIATE}) {
      for (auto const& ending : endings) {
         CAPTURE(model);
         CAPTURE(ending.first);
         Receiver receiver;
         Ambassador rti(newMock());
         Signal begun;
         Signal go;
         receiver.during = [&](std::string const&) {
            begun.set();
            go.wait();
            return std::string();
         };
         // A thread that is slow to release the context: the one that ends the connection waits for it too.
         receiver.atRelease = grace;
         REQUIRE(rti.connect(model, receiver) == "");
         std::thread evoker = model == MRTI_EVOKED ? evoking(rti.id) : std::thread();
         rti.push(federationSaved);
         rti.push(federationSaved);
         REQUIRE(begun.wait());

         bool inProgress = true;
         int released = -1;
         std::atomic<bool> returned{false};
         std::thread ender([&] {
            ending.second(rti.id);
            inProgress = receiver.inProgress();
            released = receiver.released();
            returned = true;
         });
         // The connection is over while the ender still waits.
         CHECK(eventually([&] { return rti.state() <= 0; }));
         grace();
         CHECK_FALSE(returned);
         CHECK(receiver.released() == 0);
         go.set();
         ender.join();
         CHECK_FALSE(inProgress);
         CHECK(released == 1);
         if (evoker.joinable()) {
            evoker.join();
         }
         // The second callback was not delivered, neither before nor after.
         CHECK(receiver.count() == 1);
         CHECK(receiver.released() == 1);
      }
   }
}

TEST_CASE("a callback that ends its own connection is the last one, and its context lives until it returns")
{
   for (int32_t const model : {MRTI_EVOKED, MRTI_IMMEDIATE}) {
      for (size_t const ending : {size_t(1), size_t(2)}) {
         CAPTURE(model);
         CAPTURE(endings[ending].first);
         Receiver receiver;
         Ambassador rti(newMock());
         Signal over;
         std::atomic<int> releasedInside{-1};
         std::string service;
         receiver.during = [&](std::string const&) {
            endings[ending].second(rti.id);
            releasedInside = receiver.released();
            service = Rti(rti.id).call(listFederationExecutions);
            return std::string();
         };
         receiver.atRelease = [&] { over.set(); };
         REQUIRE(rti.connect(model, receiver) == "");
         rti.push(federationSaved);
         rti.push(federationSaved);
         if (model == MRTI_EVOKED) {
            CHECK(rti.evokeMultiple(0, 60) == "");
            // Before the evoke function returns.
            CHECK(receiver.released() == 1);
         }
         REQUIRE(over.wait());
         REQUIRE(eventually([&] { return receiver.released() == 1; }));
         CHECK(receiver.count() == 1);
         CHECK(releasedInside == 0);
         CHECK(service == (ending == 1 ? "NotConnected" : "RTIinternalError"));
         CHECK_FALSE(receiver.afterRelease());
         CHECK(receiver.releasedBy() == receiver.callbacks()[0].thread);
         mrti_ambassador_free(rti.id);
         CHECK(receiver.released() == 1);
      }
   }
}

TEST_CASE("after a callback has closed its connection, another thread that frees still waits for it")
{
   Receiver receiver;
   Ambassador rti(newMock());
   Signal closed;
   Signal go;
   receiver.during = [&](std::string const&) {
      Rti(rti.id).close();
      closed.set();
      go.wait();
      return std::string();
   };
   receiver.atRelease = grace;
   REQUIRE(rti.connect(MRTI_IMMEDIATE, receiver) == "");
   rti.push(federationSaved);
   REQUIRE(closed.wait());
   int released = -1;
   std::atomic<bool> returned{false};
   std::thread ender([&] {
      mrti_ambassador_free(rti.id);
      released = receiver.released();
      returned = true;
   });
   grace();
   CHECK_FALSE(returned);
   go.set();
   ender.join();
   CHECK(released == 1);
}

TEST_CASE("threads that end a connection together all wait for the release")
{
   for (int round = 0; round < 50; ++round) {
      Receiver receiver;
      int64_t const id = newMock();
      receiver.atRelease = [] { std::this_thread::sleep_for(std::chrono::milliseconds(2)); };
      REQUIRE(Rti(id).connect(round % 2, receiver) == "");
      Rti(id).push(federationSaved);
      std::array<int, 4> released{};
      std::vector<std::thread> threads;
      for (size_t i = 0; i < released.size(); ++i) {
         threads.emplace_back([&, i] {
            Rti(id).close();
            released[i] = receiver.released();
         });
      }
      for (std::thread& thread : threads) {
         thread.join();
      }
      CHECK(released == std::array<int, 4>{1, 1, 1, 1});
      mrti_ambassador_free(id);
      CHECK_FALSE(receiver.afterRelease());
   }
}

TEST_CASE("a free ends the calls that wait on other threads")
{
   Receiver receiver;
   int64_t const id = newMock();
   REQUIRE(Rti(id).connect(MRTI_EVOKED, receiver) == "");
   Rti(id).requests();
   Buffer failure;
   REQUIRE(mrti_mock_push_no_reply(id, failure) == MRTI_OK);
   std::string service;
   std::string evoke;
   std::thread caller([&] { service = Rti(id).call(listFederationExecutions); });
   REQUIRE(eventually([&] { return !Rti(id).requests().empty(); }));
   std::thread evoker([&] { evoke = Rti(id).evoke(1e9); });
   grace();
   mrti_ambassador_free(id);
   CHECK(receiver.released() == 1);
   caller.join();
   evoker.join();
   CHECK(service == "NotConnected");
   // It was waiting, or came after the free on a slow machine.
   CHECK((evoke == "" || evoke == "RTIinternalError"));
}

TEST_CASE("a connection made while its ambassador is freed does not stay")
{
   Embedded const embedded;
   SUBCASE("the free comes during Connect")
   {
      int refused = 0;
      // Once is enough: the other rounds are for a machine too slow for the two graces.
      for (int round = 0; round < 50 && refused == 0; ++round) {
         Receiver first;
         Receiver second;
         int64_t const id = embedded.ambassador();
         Signal closed;
         Signal go;
         // Connect waits for the callback of the connection before it.
         first.during = [&](std::string const&) {
            Rti(id).close();
            closed.set();
            go.wait();
            return std::string();
         };
         REQUIRE(Rti(id).connect(MRTI_IMMEDIATE, first) == "");
         REQUIRE(Rti(id).call(listFederationExecutions) == "");
         REQUIRE(closed.wait());
         Rti connecting(id);
         std::string connected;
         std::thread connecter([&] { connected = connecting.connect(MRTI_IMMEDIATE, second); });
         grace();
         std::thread ender([&] { mrti_ambassador_free(id); });
         REQUIRE(eventually([&] { return Rti(id).state() == -1; }));
         grace();
         go.set();
         connecter.join();
         ender.join();
         CHECK(first.released() == 1);
         CHECK(second.released() == 1);
         refused += connecting.details == "the RTI ambassador was released during Connect" ? 1 : 0;
         CHECK((connected.empty() || connected == "RTIinternalError"));
      }
      CHECK(refused == 1);
   }
   SUBCASE("at any time")
   {
      for (int round = 0; round < 200; ++round) {
         Receiver receiver;
         int64_t const id = embedded.ambassador();
         Signal ready;
         std::thread connecter([&] {
            ready.set();
            Rti(id).connect(MRTI_IMMEDIATE, receiver);
         });
         ready.wait();
         std::this_thread::sleep_for(std::chrono::microseconds(round));
         mrti_ambassador_free(id);
         connecter.join();
         // Whichever came first, nothing uses the context any more.
         CHECK(receiver.released() == 1);
      }
   }
}

TEST_CASE("callbacks come one at a time while threads evoke, call and disable")
{
   Embedded const embedded;
   for (int32_t const model : {MRTI_EVOKED, MRTI_IMMEDIATE}) {
      CAPTURE(model);
      Receiver receiver;
      int64_t const id = embedded.ambassador();
      REQUIRE(Rti(id).connect(model, receiver) == "");
      constexpr size_t callers = 3;
      constexpr size_t calls = 200;
      std::atomic<int> wrong{0};
      std::atomic<bool> stop{false};
      // Now and then a callback calls a service itself, which brings one callback more.
      std::atomic<size_t> nested{0};
      receiver.during = [&](std::string const&) {
         if (nested < 50) {
            ++nested;
            wrong += Rti(id).call(listFederationExecutions).empty() ? 0 : 1;
         }
         return std::string();
      };
      std::vector<std::thread> threads;
      for (size_t i = 0; i < callers; ++i) {
         threads.emplace_back([&] {
            Rti rti(id);
            for (size_t call = 0; call < calls; ++call) {
               wrong += rti.call(listFederationExecutions).empty() ? 0 : 1;
            }
         });
      }
      for (int i = 0; i < 2; ++i) {
         threads.emplace_back([&] {
            Rti rti(id);
            while (!stop) {
               wrong += rti.evoke(0.001).empty() && rti.evokeMultiple(0, 0.001).empty() ? 0 : 1;
            }
         });
      }
      threads.emplace_back([&] {
         while (!stop) {
            Buffer failure;
            wrong += mrti_disable_callbacks(id, failure) == MRTI_OK ? 0 : 1;
            wrong += receiver.inProgress() ? 1 : 0;
            wrong += mrti_enable_callbacks(id, failure) == MRTI_OK ? 0 : 1;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
         }
      });
      CHECK(receiver.waitFor(callers * calls + 50));
      stop = true;
      for (std::thread& thread : threads) {
         thread.join();
      }
      mrti_ambassador_free(id);
      CHECK(wrong == 0);
      CHECK(receiver.overlap() == 1);
      CHECK(receiver.count() == callers * calls + 50);
      CHECK(receiver.released() == 1);
      CHECK_FALSE(receiver.afterRelease());
   }
}

TEST_CASE("connections begin and end on many threads, each with its own callbacks")
{
   Embedded const embedded;
   int64_t const before = mrti_live_ambassadors();
   std::atomic<int> wrong{0};
   std::vector<std::thread> threads;
   for (int i = 0; i < 4; ++i) {
      threads.emplace_back([&, i] {
         for (int round = 0; round < 40; ++round) {
            // On the heap and destroyed at once: a late callback would use what is gone.
            std::unique_ptr<Receiver> receiver(new Receiver);
            int64_t const id = embedded.ambassador();
            Rti rti(id);
            wrong += rti.connect((round + i) % 2, *receiver).empty() ? 0 : 1;
            for (int call = 0; call < 5; ++call) {
               wrong += rti.call(listFederationExecutions).empty() ? 0 : 1;
            }
            rti.evoke(0);
            mrti_ambassador_free(id);
            wrong += receiver->released() == 1 && !receiver->afterRelease() ? 0 : 1;
         }
      });
   }
   for (std::thread& thread : threads) {
      thread.join();
   }
   CHECK(wrong == 0);
   CHECK(mrti_live_ambassadors() == before);
}
