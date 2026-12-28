// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The extensions of the library: the RTI inside the process, and what an RTI ambassador does more.

#include <limits>
#include <stdexcept>

#include <MicroRTI/Ambassador.h>
#include <MicroRTI/EmbeddedRti.h>
#include <RTI/auth/HLAnoCredentials.h>
#include <RTI/auth/HLAplainTextPassword.h>

#include "core/federate.h"
#include "core/system.h"

using namespace tests;
using microrti::EmbeddedRti;

namespace
{
   RtiConfiguration address(std::wstring const& rtiAddress)
   {
      return RtiConfiguration::createConfiguration().withRtiAddress(rtiAddress);
   }

   std::wstring messageOf(std::function<void()> const& call)
   {
      try {
         call();
      } catch (rti1516_2025::Exception const& exception) {
         return exception.what();
      }
      return L"";
   }
}

TEST_CASE("the address embedded: and EmbeddedRti::shared are the same RTI")
{
   std::wstring const federation = uniqueName(L"shared by address");
   Events events;
   std::unique_ptr<RTIambassador> const first = makeAmbassador();
   std::unique_ptr<RTIambassador> const second = makeAmbassador();
   CHECK(first->connect(events, HLA_EVOKED, embedded()).addressUsed);
   CHECK(second->connect(events, HLA_IMMEDIATE, address(L"EMBEDDED:")).addressUsed);
   first->createFederationExecution(federation, fom("Fleet.xml"));
   FederateHandle const one = first->joinFederationExecution(L"one", L"test", federation);
   second->joinFederationExecution(L"two", L"test", federation);
   CHECK(second->getFederateName(one) == L"one");

   std::unique_ptr<RTIambassador> const third = EmbeddedRti::shared().createRTIambassador();
   third->connect(events, HLA_EVOKED);
   third->joinFederationExecution(L"three", L"test", federation);
   CHECK(third->getFederateHandle(L"one") == one);
   // Another RTI knows nothing of the federation execution.
   std::unique_ptr<RTIambassador> const elsewhere = EmbeddedRti().createRTIambassador();
   elsewhere->connect(events, HLA_EVOKED);
   CHECK_THROWS_AS(elsewhere->joinFederationExecution(L"test", federation), FederationExecutionDoesNotExist);

   for (RTIambassador* const rti : {first.get(), second.get(), third.get()}) {
      rti->resignFederationExecution(NO_ACTION);
   }
   first->destroyFederationExecution(federation);
}

TEST_CASE("a registered address scheme reaches its RTI until it is removed")
{
   Events events;
   std::unique_ptr<RTIambassador> const outside = makeAmbassador();
   {
      EmbeddedRti lab;
      lab.registerScheme(L"lab-test");
      std::unique_ptr<RTIambassador> const inside = lab.createRTIambassador();
      inside->connect(events, HLA_EVOKED);
      inside->createFederationExecution(L"In the lab", fom("Fleet.xml"));
      CHECK(outside->connect(events, HLA_EVOKED, address(L"lab-test:")).addressUsed);
      outside->joinFederationExecution(L"test", L"In the lab");
      outside->resignFederationExecution(NO_ACTION);
      outside->disconnect();

      CHECK(lab.unregisterScheme(L"LAB-TEST"));
      CHECK_FALSE(lab.unregisterScheme(L"lab-test"));
      std::wstring const refused =
         messageOf([&] { outside->connect(events, HLA_EVOKED, address(L"lab-test://here")); });
      CHECK(refused.find(L"lab-test") != std::wstring::npos);
      CHECK_THROWS_AS(outside->connect(events, HLA_EVOKED, address(L"lab-test:")), ConnectionFailed);
      CHECK_FALSE(microrti::isConnected(*outside));
   }

   // A scheme another RTI registered since is not the first one's to remove.
   EmbeddedRti first;
   EmbeddedRti second;
   first.registerScheme(L"lab-taken");
   second.registerScheme(L"lab-taken");
   CHECK_FALSE(first.unregisterScheme(L"lab-taken"));
   CHECK(second.unregisterScheme(L"lab-taken"));

   for (wchar_t const* const scheme : {L"", L"not a scheme", L"1lab", L"+lab", L"lab:", L"l\u00e4b"}) {
      CHECK_THROWS_AS(first.registerScheme(scheme), std::invalid_argument);
   }
   for (wchar_t const* const scheme : {L"x", L"Lab2+a-b.c"}) {
      first.registerScheme(scheme);
      CHECK(first.unregisterScheme(scheme));
   }
}

TEST_CASE("the scheme embedded: leads to the shared RTI again once another RTI gave it back")
{
   Events events;
   EmbeddedRti other;
   other.registerScheme(L"embedded");
   std::unique_ptr<RTIambassador> const inside = other.createRTIambassador();
   inside->connect(events, HLA_EVOKED);
   inside->createFederationExecution(L"Instead of the shared RTI", fom("Fleet.xml"));
   std::unique_ptr<RTIambassador> const rti = makeAmbassador();
   rti->connect(events, HLA_EVOKED, embedded());
   rti->joinFederationExecution(L"test", L"Instead of the shared RTI");
   rti->resignFederationExecution(NO_ACTION);
   rti->disconnect();
   CHECK(other.unregisterScheme(L"embedded"));
   rti->connect(events, HLA_EVOKED, embedded());
   CHECK_THROWS_AS(rti->joinFederationExecution(L"test", L"Instead of the shared RTI"),
                   FederationExecutionDoesNotExist);
}

TEST_CASE("every Connect, and what the RTI inside the process does with the configuration")
{
   Events events;
   EmbeddedRti embeddedRti;
   std::unique_ptr<RTIambassador> const rti = embeddedRti.createRTIambassador();
   ConfigurationResult const plain = rti->connect(events, HLA_EVOKED);
   CHECK_FALSE(plain.configurationUsed);
   CHECK_FALSE(plain.addressUsed);
   CHECK(plain.additionalSettingsResult == SETTINGS_IGNORED);
   CHECK(plain.message.empty());
   CHECK_THROWS_AS(rti->connect(events, HLA_EVOKED), AlreadyConnected);
   rti->disconnect();
   rti->disconnect();

   // No network session: the settings of the federate side have no effect, the address reaches nothing, and the
   // RTI ignores the setting meant for it.
   RtiConfiguration const configuration =
      address(L"tcp://rti.example").withAdditionalSettings(L"FED_INT_HEART=5\ncolor=blue\n");
   ConfigurationResult const result = rti->connect(events, HLA_IMMEDIATE, configuration);
   CHECK_FALSE(result.configurationUsed);
   CHECK_FALSE(result.addressUsed);
   CHECK(result.additionalSettingsResult == SETTINGS_IGNORED);
   CHECK(result.message.find(L"FED_INT_HEART") != std::wstring::npos);
   CHECK(result.message.find(L"color") != std::wstring::npos);
   rti->disconnect();
   rti->connect(events, HLA_EVOKED, HLAnoCredentials());
   rti->disconnect();
   rti->connect(events, HLA_EVOKED, configuration, HLAnoCredentials());
   CHECK(microrti::isConnected(*rti));
   rti->disconnect();
   CHECK_FALSE(microrti::isConnected(*rti));
}

TEST_CASE("an RTI with a password wants it, an RTI without one refuses credentials")
{
   Events events;
   EmbeddedRti const guarded(EmbeddedRti::Settings().withPassword(L"s\u00e9same ouvre-toi"));
   std::unique_ptr<RTIambassador> const rti = guarded.createRTIambassador();
   CHECK_THROWS_AS(rti->connect(events, HLA_EVOKED), Unauthorized);
   CHECK_THROWS_AS(rti->connect(events, HLA_EVOKED, HLAnoCredentials()), Unauthorized);
   CHECK_THROWS_AS(rti->connect(events, HLA_EVOKED, HLAplainTextPassword(L"guess")), Unauthorized);
   CHECK_FALSE(microrti::isConnected(*rti));
   rti->connect(events, HLA_EVOKED, HLAplainTextPassword(L"s\u00e9same ouvre-toi"));
   rti->createFederationExecution(L"Guarded", fom("Fleet.xml"));
   rti->destroyFederationExecution(L"Guarded");
   rti->disconnect();

   // An empty password is a password.
   EmbeddedRti const empty(EmbeddedRti::Settings().withPassword(L""));
   std::unique_ptr<RTIambassador> const second = empty.createRTIambassador();
   CHECK_THROWS_AS(second->connect(events, HLA_EVOKED), Unauthorized);

   std::unique_ptr<RTIambassador> const open = EmbeddedRti().createRTIambassador();
   CHECK_THROWS_AS(open->connect(events, HLA_EVOKED, HLAplainTextPassword(L"s\u00e9same ouvre-toi")),
                   Unauthorized);
}

TEST_CASE("the tick period of an RTI is positive")
{
   double const nan = std::numeric_limits<double>::quiet_NaN();
   for (double const seconds : {0.0, -1.0, nan}) {
      CHECK_THROWS_AS(EmbeddedRti::Settings().withTickPeriod(std::chrono::duration<double>(seconds)),
                      std::invalid_argument);
   }
   EmbeddedRti const quick(EmbeddedRti::Settings().withTickPeriod(std::chrono::milliseconds(5)));
   Events events;
   std::unique_ptr<RTIambassador> const rti = quick.createRTIambassador();
   rti->connect(events, HLA_EVOKED);
   CHECK(microrti::isConnected(*rti));
}

TEST_CASE("an ambassador outlives the object of its RTI, which moves")
{
   Events events;
   std::unique_ptr<RTIambassador> first;
   std::unique_ptr<RTIambassador> second;
   {
      EmbeddedRti rti;
      first = rti.createRTIambassador();
      EmbeddedRti moved(std::move(rti));
      second = moved.createRTIambassador();
      EmbeddedRti assigned;
      std::unique_ptr<RTIambassador> const before = assigned.createRTIambassador();
      assigned = std::move(moved);
      before->connect(events, HLA_EVOKED);
      before->createFederationExecution(L"On the RTI let go", fom("Fleet.xml"));
      std::unique_ptr<RTIambassador> const third = assigned.createRTIambassador();
      third->connect(events, HLA_EVOKED);
      third->createFederationExecution(L"Moved", fom("Fleet.xml"));
      CHECK_THROWS_AS(third->joinFederationExecution(L"test", L"On the RTI let go"),
                      FederationExecutionDoesNotExist);
      // An object moved from is no RTI.
      CHECK_THROWS_AS(rti.createRTIambassador(), RTIinternalError);
   }
   first->connect(events, HLA_EVOKED);
   first->joinFederationExecution(L"one", L"test", L"Moved");
   second->connect(events, HLA_EVOKED);
   second->joinFederationExecution(L"two", L"test", L"Moved");
   CHECK(second->getFederateName(second->getFederateHandle(L"one")) == L"one");
}

TEST_CASE("closeConnection ends the connection of a joined federate, which the RTI resigns")
{
   for (CallbackModel const model : BOTH_MODELS) {
      CAPTURE(model);
      EmbeddedRti const rti;
      Federate leaving(rti.createRTIambassador(), model);
      Federate watcher(rti.createRTIambassador(), model);
      leaving.rti->connect(leaving.events, model);
      watcher.rti->connect(watcher.events, model);
      watcher.rti->createFederationExecution(L"Closing", fom("Fleet.xml"));
      leaving.handle = leaving.rti->joinFederationExecution(L"leaving", L"test", L"Closing");
      watcher.rti->joinFederationExecution(L"watcher", L"test", L"Closing");
      Fleet const fleet(*leaving.rti);
      leaving.rti->publishObjectClassAttributes(fleet.vehicle, AttributeHandleSet{fleet.name});
      watcher.rti->subscribeObjectClassAttributes(fleet.vehicle, AttributeHandleSet{fleet.name});
      leaving.rti->setAutomaticResignDirective(DELETE_OBJECTS);
      ObjectInstanceHandle const car = leaving.rti->registerObjectInstance(fleet.vehicle);
      CHECK(watcher.await("discoverObjectInstance").object == car);

      CHECK_THROWS_AS(leaving.rti->disconnect(), FederateIsExecutionMember);
      microrti::closeConnection(*leaving.rti);
      CHECK_FALSE(microrti::isConnected(*leaving.rti));
      CHECK(watcher.await("removeObjectInstance").object == car);
      CHECK_THROWS_AS(leaving.rti->getObjectClassHandle(L"Vehicle"), NotConnected);
      CHECK(leaving.events.named("connectionLost").empty());
      microrti::closeConnection(*leaving.rti);
      // The ambassador connects again, and its federate name is free.
      leaving.rti->connect(leaving.events, model);
      leaving.rti->joinFederationExecution(L"leaving", L"test", L"Closing");
      CHECK(microrti::isConnected(*leaving.rti));
   }
}

TEST_CASE("the destructor of an ambassador lets the RTI resign its federate")
{
   EmbeddedRti const rti;
   Events events;
   std::unique_ptr<RTIambassador> const stays = rti.createRTIambassador();
   stays->connect(events, HLA_EVOKED);
   stays->createFederationExecution(L"Destroyed", fom("Fleet.xml"));
   std::unique_ptr<RTIambassador> goes = rti.createRTIambassador();
   goes->connect(events, HLA_IMMEDIATE);
   goes->joinFederationExecution(L"test", L"Destroyed");
   CHECK_THROWS_AS(stays->destroyFederationExecution(L"Destroyed"), FederatesCurrentlyJoined);
   goes.reset();
   stays->destroyFederationExecution(L"Destroyed");
}

TEST_CASE("services need a connection, then a federation execution")
{
   EmbeddedRti const embeddedRti;
   Events events;
   std::unique_ptr<RTIambassador> const rti = embeddedRti.createRTIambassador();
   CHECK_FALSE(microrti::isConnected(*rti));
   // Without a connection no module is looked for: Not Connected comes first.
   CHECK_THROWS_AS(rti->createFederationExecution(L"Nowhere", L"no such file.xml"), NotConnected);
   CHECK_THROWS_AS(rti->createFederationExecutionWithMIM(L"Nowhere", {L"no such file.xml"}, L"no such mim.xml"),
                   NotConnected);
   CHECK_THROWS_AS(rti->joinFederationExecution(L"test", L"Nowhere"), NotConnected);
   std::vector<std::wstring> const missing{L"no such file.xml"};
   CHECK_THROWS_AS(rti->joinFederationExecution(L"test", L"Nowhere", missing), NotConnected);
   CHECK_THROWS_AS(rti->resignFederationExecution(NO_ACTION), NotConnected);
   CHECK_THROWS_AS(rti->getObjectClassHandle(L"Vehicle"), NotConnected);
   CHECK_THROWS_AS(rti->getTimeFactory(), NotConnected);
   CHECK_FALSE(rti->evokeCallback(0.0));
   CHECK_FALSE(rti->evokeMultipleCallbacks(0.0, 0.0));
   rti->disableCallbacks();
   rti->enableCallbacks();
   rti->disconnect();

   rti->connect(events, HLA_EVOKED);
   CHECK_THROWS_AS(rti->getObjectClassHandle(L"Vehicle"), FederateNotExecutionMember);
   CHECK_THROWS_AS(rti->getTimeFactory(), FederateNotExecutionMember);
   CHECK_THROWS_AS(rti->resignFederationExecution(NO_ACTION), FederateNotExecutionMember);
}

TEST_CASE("the policy and the time limit of the FOM modules an RTI reads by URL")
{
   using microrti::FomUrlPolicy;
   EmbeddedRti rti;
   CHECK(rti.fomUrlPolicy().kind() == FomUrlPolicy::UNRESTRICTED);
   CHECK(rti.fomUrlPolicy().directoryPath().empty());
   rti.setFomUrlPolicy(FomUrlPolicy::refused());
   CHECK(rti.fomUrlPolicy().kind() == FomUrlPolicy::REFUSED);
   rti.setFomUrlPolicy(FomUrlPolicy::directory(fom("")));
   FomUrlPolicy const inDirectory = rti.fomUrlPolicy();
   CHECK(inDirectory.kind() == FomUrlPolicy::DIRECTORY);
   // The RTI follows the symbolic links of the path: only its end is sure.
   CHECK(inDirectory.directoryPath().find(L"foms") != std::wstring::npos);
   CHECK_THROWS_AS(rti.setFomUrlPolicy(FomUrlPolicy::directory(fom("no such directory"))), RTIinternalError);
   CHECK_THROWS_AS(rti.setFomUrlPolicy(FomUrlPolicy::directory(fom("Fleet.xml"))), RTIinternalError);
   CHECK(rti.fomUrlPolicy().directoryPath() == inDirectory.directoryPath());

   CHECK(rti.fomUrlTimeout().count() == 30);
   rti.setFomUrlTimeout(std::chrono::milliseconds(2500));
   CHECK(rti.fomUrlTimeout().count() == 2.5);
   CHECK(rti.fomUrlPolicy().kind() == FomUrlPolicy::DIRECTORY);
   rti.setFomUrlTimeout(std::chrono::seconds(0));
   CHECK(rti.fomUrlTimeout().count() == 0.001);
   rti.setFomUrlTimeout(std::chrono::hours(5));
   CHECK(rti.fomUrlTimeout().count() == 3600);
   CHECK_THROWS_AS(rti.setFomUrlTimeout(std::chrono::seconds(-1)), std::invalid_argument);
   CHECK(rti.fomUrlTimeout().count() == 3600);
   rti.setFomUrlPolicy(FomUrlPolicy::unrestricted());
   CHECK(rti.fomUrlPolicy().kind() == FomUrlPolicy::UNRESTRICTED);
}

TEST_CASE("an RTI that cannot be reached is a failure of the connection")
{
   Events events;
   std::unique_ptr<RTIambassador> const rti = makeAmbassador();
   RtiConfiguration const configuration =
      address(L"tcp://127.0.0.1:" + std::to_wstring(closedPort())).withAdditionalSettings(L"FED_TIMEOUT_CONNECT=2");
   CHECK_THROWS_AS(rti->connect(events, HLA_EVOKED, configuration), ConnectionFailed);
   CHECK_FALSE(microrti::isConnected(*rti));
   CHECK_THROWS_AS(rti->createFederationExecution(L"Nowhere", fom("Fleet.xml")), NotConnected);
   // The ambassador is as good as new.
   rti->connect(events, HLA_EVOKED, embedded());
   CHECK(microrti::isConnected(*rti));
}
