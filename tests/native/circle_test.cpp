// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// Callbacks in progress on several threads that each wait for the next one: the thread that would close the
// circle does not wait, all the others do.

#include <doctest.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <memory>

#include "core.h"

using namespace core;

// What a callback uses is declared before the ambassadors, whose end waits for it. Within a callback `require`
// takes the place of REQUIRE, whose exception must not enter the core.

namespace
{
   std::string disable(int64_t id)
   {
      Buffer failure;
      return mrti_disable_callbacks(id, failure) == MRTI_OK ? std::string() : failure.name();
   }

   std::string enable(int64_t id)
   {
      Buffer failure;
      return mrti_enable_callbacks(id, failure) == MRTI_OK ? std::string() : failure.name();
   }

   std::string release(int64_t id)
   {
      mrti_ambassador_free(id);
      return std::string();
   }

   using Function = std::string (*)(int64_t);

   // What waits for the callback in progress of an ambassador.
   std::vector<std::pair<char const*, Function>> const waiting{
      {"disconnect", [](int64_t id) { return Rti(id).disconnect(); }},
      {"close", [](int64_t id) { return Rti(id).close(); }},
      {"free", release},
      {"disable", disable},
   };

   // A thread in a circle never comes back: nothing could be destroyed after that.
   void require(bool returned, char const* what)
   {
      if (!returned) {
         std::fprintf(stderr, "still waiting after %d s: %s\n", static_cast<int>(patience.count()), what);
         std::_Exit(1);
      }
   }

   // Several threads that wait for one another once.
   class Meeting
   {
   public:
      explicit Meeting(size_t expected) : _expected(expected)
      {
      }

      void arrive()
      {
         if (++_arrived == _expected) {
            _all.set();
         }
         require(_all.wait(), "the callbacks do not all begin");
      }

   private:
      size_t const _expected;
      std::atomic<size_t> _arrived{0};
      Signal _all;
   };

   // Evokes the callbacks of an ambassador until told to stop.
   class Evoker
   {
   public:
      explicit Evoker(int64_t id)
         : _thread([this, id] {
              Rti rti(id);
              while (!_stop) {
                 rti.evokeMultiple(0.01, 0.01);
              }
           })
      {
      }

      ~Evoker()
      {
         _stop = true;
         _thread.join();
      }

   private:
      std::atomic<bool> _stop{false};
      std::thread _thread;
   };

   // One federate of a circle: its callback acts on the ambassador of the next one.
   struct Member
   {
      Receiver receiver;
      int64_t id = 0;
      std::string outcome = "not done";
      // What was true when the function returned.
      bool nextInProgress = false;
      int nextReleased = -1;
      size_t nextCount = 0;
      std::string service;
      Signal done;
      std::unique_ptr<Evoker> evoker;
   };

   void circle(size_t size, int32_t model, Function function, bool ends, bool frees)
   {
      int64_t const before = mrti_live_ambassadors();
      std::vector<std::unique_ptr<Member>> members;
      // This thread too: it has to be done with the ambassadors before one of them is freed.
      Meeting meeting(size + 1);
      for (size_t i = 0; i < size; ++i) {
         members.emplace_back(new Member);
         members[i]->id = newMock();
      }
      for (size_t i = 0; i < size; ++i) {
         Member& self = *members[i];
         Member& next = *members[(i + 1) % size];
         auto first = std::make_shared<std::atomic<bool>>(true);
         self.receiver.during = [&, first, function](std::string const&) {
            if (first->exchange(false)) {
               meeting.arrive();
               self.outcome = function(next.id);
               self.nextInProgress = next.receiver.inProgress();
               self.nextReleased = next.receiver.released();
               self.nextCount = next.receiver.count();
               self.service = Rti(next.id).call(listFederationExecutions);
               self.done.set();
            }
            return std::string();
         };
         REQUIRE(Rti(self.id).connect(model, self.receiver) == "");
         // The second one waits behind the first.
         REQUIRE(Rti(self.id).push(federationSaved) == "");
         REQUIRE(Rti(self.id).push(federationSaved) == "");
      }
      if (model == MRTI_EVOKED) {
         for (auto const& member : members) {
            member->evoker.reset(new Evoker(member->id));
         }
      }
      meeting.arrive();
      size_t early = 0;
      for (auto const& member : members) {
         require(member->done.wait(), "a circle of callbacks");
         CHECK(member->outcome == "");
         early += member->nextInProgress ? 1 : 0;
         if (ends) {
            CHECK(member->service == (frees ? "RTIinternalError" : "NotConnected"));
            // Who waited finds the context released; who did not finds it in use.
            CHECK(member->nextReleased == (member->nextInProgress ? 0 : 1));
         }
      }
      // Only the thread that closed the circle did not wait.
      CHECK(early == 1);
      for (size_t i = 0; i < size; ++i) {
         Member* const member = members[i].get();
         if (ends) {
            require(eventually([&] { return member->receiver.released() == 1; }), "a context is not released");
            CHECK(member->receiver.count() == 1);
         } else {
            // The second callback may have begun before Disable Callbacks took effect, not after it returned.
            require(eventually([&] { return !member->receiver.inProgress(); }), "a callback does not return");
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
            CHECK(member->receiver.count() == members[(i + size - 1) % size]->nextCount);
            CHECK(enable(member->id) == "");
            CHECK(member->receiver.waitFor(2));
         }
         member->evoker.reset();
         mrti_ambassador_free(member->id);
         CHECK(member->receiver.released() == 1);
         CHECK_FALSE(member->receiver.afterRelease());
         CHECK(member->receiver.overlap() == 1);
      }
      CHECK(mrti_live_ambassadors() == before);
   }

   // Long enough for the other callback to begin to wait. Were it not, the roles would change: no harm.
   void grace()
   {
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
   }
}

TEST_CASE("callbacks that wait for each other in a circle all return")
{
   for (size_t const size : {size_t(2), size_t(3), size_t(5)}) {
      for (int32_t const model : {MRTI_IMMEDIATE, MRTI_EVOKED}) {
         for (auto const& function : waiting) {
            std::string const name = function.first;
            CAPTURE(size);
            CAPTURE(model);
            CAPTURE(name);
            circle(size, model, function.second, name != "disable", name == "free");
         }
      }
   }
}

TEST_CASE("the callbacks of a lost connection that end each other's ambassador all return")
{
   for (size_t const size : {size_t(2), size_t(3)}) {
      for (auto const& function : waiting) {
         std::string const name = function.first;
         CAPTURE(size);
         CAPTURE(name);
         std::vector<std::unique_ptr<Member>> members;
         Meeting meeting(size + 1);
         for (size_t i = 0; i < size; ++i) {
            members.emplace_back(new Member);
            members[i]->id = newMock();
         }
         for (size_t i = 0; i < size; ++i) {
            Member& self = *members[i];
            Member& next = *members[(i + 1) % size];
            self.receiver.during = [&, function](std::string const&) {
               meeting.arrive();
               self.outcome = function.second(next.id);
               self.done.set();
               return std::string();
            };
            REQUIRE(Rti(self.id).connect(MRTI_IMMEDIATE, self.receiver) == "");
         }
         for (auto const& member : members) {
            Buffer failure;
            REQUIRE(mrti_mock_lose_connection(member->id, lend("the RTI vanished"), failure) == MRTI_OK);
         }
         meeting.arrive();
         for (auto const& member : members) {
            require(member->done.wait(), "a circle of lost connections");
            CHECK(member->outcome == "");
         }
         for (auto const& member : members) {
            mrti_ambassador_free(member->id);
            require(eventually([&] { return member->receiver.released() == 1; }), "a context is not released");
            CHECK(member->receiver.count() == 1);
            CHECK(alternative(member->receiver.callbacks()[0].request) == connectionLost);
            CHECK_FALSE(member->receiver.afterRelease());
         }
      }
   }
}

TEST_CASE("without a circle a callback still waits for the one of another ambassador")
{
   for (auto const& function : waiting) {
      CAPTURE(function.first);
      Signal begun;
      Signal go;
      Signal done;
      std::atomic<bool> returned{false};
      bool inProgress = true;
      Receiver receiver;
      Receiver other;
      Ambassador rti(newMock());
      Ambassador busy(newMock());
      other.during = [&](std::string const&) {
         begun.set();
         go.wait();
         return std::string();
      };
      receiver.during = [&](std::string const&) {
         function.second(busy.id);
         inProgress = other.inProgress();
         returned = true;
         done.set();
         return std::string();
      };
      REQUIRE(rti.connect(MRTI_IMMEDIATE, receiver) == "");
      REQUIRE(busy.connect(MRTI_IMMEDIATE, other) == "");
      busy.push(federationSaved);
      REQUIRE(begun.wait());
      rti.push(federationSaved);
      REQUIRE(receiver.waitFor(1));
      grace();
      CHECK_FALSE(returned);
      go.set();
      require(done.wait(), "a callback that waits for another one");
      CHECK_FALSE(inProgress);
   }
}

TEST_CASE("a disconnect that the RTI refuses, or a disable during a save, says so in a circle too")
{
   std::string refused;
   std::string saving;
   Signal saveBegun;
   Signal oneDone;
   Signal twoDone;
   Receiver first;
   Receiver second;
   Ambassador one(newMock());
   Ambassador two(newMock());
   Buffer failure;
   first.during = [&](std::string const& request) {
      if (alternative(request) == initiateFederateSave) {
         saveBegun.set();
         return std::string();
      }
      require(second.waitFor(1), "the other callback");
      Rti(two.id).close();
      oneDone.set();
      return std::string();
   };
   second.during = [&](std::string const&) {
      require(first.waitFor(2), "the other callback");
      grace();
      refused = Rti(one.id).disconnect();
      saving = disable(one.id);
      twoDone.set();
      return std::string();
   };
   REQUIRE(one.connect(MRTI_IMMEDIATE, first) == "");
   REQUIRE(one.join("one", "Saved") == "");
   REQUIRE(one.push(initiateFederateSave, field(1, "label")) == "");
   REQUIRE(saveBegun.wait());
   REQUIRE(mrti_mock_push_exception(one.id, lend("FederateIsExecutionMember"), lend("joined"), failure)
           == MRTI_OK);
   REQUIRE(two.connect(MRTI_IMMEDIATE, second) == "");
   REQUIRE(one.push(announceSynchronizationPoint, field(1, "point")) == "");
   REQUIRE(two.push(announceSynchronizationPoint, field(1, "point")) == "");
   require(oneDone.wait(), "the first callback");
   require(twoDone.wait(), "the second callback");
   CHECK(refused == "FederateIsExecutionMember");
   CHECK(saving == "SaveInProgress");
   // Neither changed anything: the connection goes on.
   REQUIRE(one.push(federationSaved) == "");
   CHECK(first.waitFor(3));
   CHECK(one.state() == 2);
}

TEST_CASE("an evoke function and a Connect that would close a circle do not wait")
{
   std::string evoked = "not done";
   std::string connected = "not done";
   Signal oneDone;
   Signal twoDone;
   Receiver third;
   Receiver first;
   Receiver second;
   Ambassador one(newMock());
   Ambassador two(newMock());
   // `one` is delivered by this thread, which evokes.
   first.during = [&](std::string const&) {
      require(second.waitFor(1), "the other callback");
      grace();
      Rti other(two.id);
      evoked = other.evoke(1e9);
      connected = other.connect(MRTI_IMMEDIATE, third) + ": " + other.details;
      oneDone.set();
      return std::string();
   };
   second.during = [&](std::string const&) {
      require(first.waitFor(1), "the other callback");
      Rti(two.id).close();
      Rti(one.id).close();
      twoDone.set();
      return std::string();
   };
   REQUIRE(one.connect(MRTI_EVOKED, first) == "");
   REQUIRE(two.connect(MRTI_EVOKED, second) == "");
   REQUIRE(one.push(federationSaved) == "");
   REQUIRE(two.push(federationSaved) == "");
   {
      Evoker const evoker(one.id);
      Evoker const other(two.id);
      require(oneDone.wait(), "an evoke inside a callback");
      require(twoDone.wait(), "a close inside a callback");
   }
   CHECK(evoked == "");
   CHECK(connected == "RTIinternalError: the callback in progress of the last connection waits for this one");
   // A Connect that fails releases its context.
   CHECK(third.released() == 1);
   CHECK(first.count() == 1);
}

TEST_CASE("Connect on a connected ambassador says so in a circle too")
{
   std::string again = "not done";
   std::string ended = "not done";
   Signal oneDone;
   Signal twoDone;
   Receiver third;
   Receiver first;
   Receiver second;
   Ambassador one(newMock());
   Ambassador two(newMock());
   first.during = [&](std::string const&) {
      require(second.waitFor(1), "the other callback");
      grace();
      again = Rti(two.id).connect(MRTI_IMMEDIATE, third);
      oneDone.set();
      return std::string();
   };
   second.during = [&](std::string const&) {
      if (second.count() == 1) {
         require(first.waitFor(1), "the other callback");
         ended = Rti(one.id).disconnect();
         twoDone.set();
      }
      return std::string();
   };
   REQUIRE(one.connect(MRTI_IMMEDIATE, first) == "");
   REQUIRE(two.connect(MRTI_IMMEDIATE, second) == "");
   REQUIRE(one.push(federationSaved) == "");
   REQUIRE(two.push(federationSaved) == "");
   require(oneDone.wait(), "a Connect inside a callback");
   require(twoDone.wait(), "a disconnect inside a callback");
   CHECK(again == "AlreadyConnected");
   CHECK(ended == "");
   CHECK(third.released() == 1);
   // The connection goes on, with the receiver it had.
   REQUIRE(two.push(federationSaved) == "");
   CHECK(second.waitFor(2));
   CHECK(third.count() == 0);
}

TEST_CASE("the callback that is waited for may be evoked by the one that waits")
{
   // The callback of `one` evokes `two`, whose callback closes `three`, whose callback closes `one`.
   Signal done[2];
   Receiver receivers[3];
   Ambassador one(newMock());
   Ambassador two(newMock());
   Ambassador three(newMock());
   receivers[0].during = [&](std::string const&) {
      Rti(two.id).evoke(60);
      return std::string();
   };
   receivers[1].during = [&](std::string const&) {
      require(receivers[2].waitFor(1), "the other callback");
      Rti(three.id).close();
      done[0].set();
      return std::string();
   };
   receivers[2].during = [&](std::string const&) {
      require(receivers[1].waitFor(1), "the other callback");
      Rti(one.id).close();
      done[1].set();
      return std::string();
   };
   REQUIRE(one.connect(MRTI_IMMEDIATE, receivers[0]) == "");
   REQUIRE(two.connect(MRTI_EVOKED, receivers[1]) == "");
   REQUIRE(three.connect(MRTI_IMMEDIATE, receivers[2]) == "");
   REQUIRE(two.push(federationSaved) == "");
   REQUIRE(three.push(federationSaved) == "");
   REQUIRE(one.push(federationSaved) == "");
   require(done[0].wait(), "a close inside an evoked callback");
   require(done[1].wait(), "a close of the ambassador that evokes");
   for (Receiver& receiver : receivers) {
      CHECK(receiver.count() == 1);
      CHECK_FALSE(receiver.afterRelease());
   }
}

TEST_CASE("a circle through a thread that waits for its turn to end the same connection")
{
   // Two threads end `busy`: one that delivers no callback, one inside the callback of `rti`. The callback of
   // `busy` ends `rti`.
   for (auto const& ending : waiting) {
      if (std::string(ending.first) == "disable") {
         continue;
      }
      CAPTURE(ending.first);
      Signal go;
      Signal done;
      Signal otherDone;
      Receiver receiver;
      Receiver other;
      Ambassador rti(newMock());
      Ambassador busy(newMock());
      other.during = [&](std::string const&) {
         go.wait();
         Rti(rti.id).close();
         otherDone.set();
         return std::string();
      };
      receiver.during = [&](std::string const&) {
         ending.second(busy.id);
         done.set();
         return std::string();
      };
      REQUIRE(rti.connect(MRTI_IMMEDIATE, receiver) == "");
      REQUIRE(busy.connect(MRTI_IMMEDIATE, other) == "");
      busy.push(federationSaved);
      REQUIRE(other.waitFor(1));
      std::thread outside([&] { Rti(busy.id).close(); });
      REQUIRE(eventually([&] { return Rti(busy.id).state() == 0; }));
      rti.push(federationSaved);
      REQUIRE(receiver.waitFor(1));
      grace();
      go.set();
      require(done.wait(), "an end inside a callback");
      require(otherDone.wait(), "the callback both wait for");
      outside.join();
      CHECK(other.released() == 1);
      CHECK_FALSE(other.afterRelease());
   }
}

TEST_CASE("ambassadors that end each other at any time leave nothing behind")
{
   Embedded const embedded;
   int64_t const before = mrti_live_ambassadors();
   for (int round = 0; round < 300; ++round) {
      size_t const size = 2 + static_cast<size_t>(round % 3);
      // On the heap and destroyed at once: a late callback would use what is gone.
      std::vector<std::unique_ptr<Receiver>> receivers;
      std::vector<int64_t> ids;
      for (size_t i = 0; i < size; ++i) {
         receivers.emplace_back(new Receiver);
         ids.push_back(embedded.ambassador());
      }
      std::atomic<size_t> done{0};
      for (size_t i = 0; i < size; ++i) {
         auto first = std::make_shared<std::atomic<bool>>(true);
         receivers[i]->during = [&, first, i, round](std::string const&) {
            if (first->exchange(false)) {
               waiting[(static_cast<size_t>(round) + i) % waiting.size()].second(ids[(i + 1) % size]);
               ++done;
            }
            return std::string();
         };
         REQUIRE(Rti(ids[i]).connect(MRTI_IMMEDIATE, *receivers[i]) == "");
      }
      std::vector<std::thread> callers;
      for (int64_t const id : ids) {
         callers.emplace_back([id] {
            Rti(id).call(listFederationExecutions);
            Rti(id).call(listFederationExecutions);
         });
      }
      for (std::thread& caller : callers) {
         caller.join();
      }
      // An ambassador that was ended before its first callback takes no part.
      for (size_t i = 0; i < size; ++i) {
         mrti_ambassador_free(ids[i]);
         require(eventually([&] { return receivers[i]->released() == 1; }), "a context is not released");
         CHECK_FALSE(receivers[i]->afterRelease());
      }
      CHECK(done <= size);
   }
   CHECK(mrti_live_ambassadors() == before);
}
