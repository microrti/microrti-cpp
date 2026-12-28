// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// Federates of a server in a process of its own, through every transport. Without a server (see Server::binary)
// these tests say so and do nothing.

#include <MicroRTI/Ambassador.h>
#include <RTI/auth/HLAplainTextPassword.h>

#include "core/federate.h"
#include "core/system.h"

using namespace tests;

namespace
{
   bool serverMissing()
   {
      bool const missing = Server::binary().empty();
      if (missing) {
         MESSAGE("skipped: no microrti server; set MICRORTI_BIN or build ../microrti");
      }
      return missing;
   }

   void connect(Federate& federate, std::wstring const& address, std::wstring const& settings = L"")
   {
      ConfigurationResult const result =
         federate.rti->connect(federate.events, federate.model,
                               RtiConfiguration::createConfiguration().withRtiAddress(address).withAdditionalSettings(
                                  settings));
      CHECK(result.addressUsed);
   }

   // A federate that gives a lost server up at once.
   wchar_t const* const IMPATIENT = L"FED_TIMEOUT_RECONNECT=1\nFED_INT_RECONNECT=0.1\nFED_TIMEOUT_CONNECT=1";

   void exchangeThrough(std::string const& transport, CallbackModel model)
   {
      CAPTURE(transport);
      CAPTURE(model);
      Server const server({transport});
      Federate owner(makeAmbassador(), model);
      Federate watcher(makeAmbassador(), model);
      connect(owner, server.address(transport));
      connect(watcher, server.address(transport));
      // The module is a file of this machine: the library reads it and sends its content.
      owner.rti->createFederationExecution(L"Network", fom("Fleet.xml"));
      owner.handle = owner.rti->joinFederationExecution(L"owner", L"test", L"Network");
      watcher.handle = watcher.rti->joinFederationExecution(L"watcher", L"test", L"Network");
      Fleet const fleet(*owner.rti);
      // Handles are the same octets for every federate of the federation execution.
      CHECK(watcher.rti->getObjectClassHandle(L"Vehicle") == fleet.vehicle);
      CHECK(watcher.rti->getFederateHandle(L"owner") == owner.handle);
      owner.rti->publishObjectClassAttributes(fleet.vehicle, AttributeHandleSet{fleet.name});
      owner.rti->publishInteractionClass(fleet.hail);
      watcher.rti->subscribeObjectClassAttributes(fleet.vehicle, AttributeHandleSet{fleet.name});
      watcher.rti->subscribeInteractionClass(fleet.hail);
      ObjectInstanceHandle const car = owner.rti->registerObjectInstance(fleet.vehicle);
      Event const discovered = watcher.await("discoverObjectInstance");
      CHECK(discovered.object == car);
      CHECK(discovered.federate == owner.handle);
      owner.rti->updateAttributeValues(car, AttributeHandleValueMap{{fleet.name, data("\xC3\xBC\x62\x65r")}},
                                       data("tag"));
      Event const reflected = watcher.await("reflectAttributeValues");
      CHECK(text(reflected.values.at(fleet.name)) == "\xC3\xBC\x62\x65r");
      CHECK(reflected.tag == "tag");
      std::string big(300000, '\0');
      for (std::size_t i = 0; i < big.size(); ++i) {
         big[i] = static_cast<char>(static_cast<unsigned char>(i * 7));
      }
      // Qualified: the C++ library has a std::data for a string that is not const.
      owner.rti->sendInteraction(fleet.hail, ParameterHandleValueMap{{fleet.said, tests::data(big)}},
                                 VariableLengthData());
      CHECK(text(watcher.await("receiveInteraction").parameters.at(fleet.said)) == big);

      // Logical times travel in both directions.
      owner.rti->enableTimeRegulation(HLAfloat64Interval(1.0));
      CHECK(owner.await("timeRegulationEnabled").time == HLAfloat64Time(0.0).toString());
      owner.rti->timeAdvanceRequest(HLAfloat64Time(2.5));
      CHECK(owner.await("timeAdvanceGrant").time == HLAfloat64Time(2.5).toString());
      HLAfloat64Time now;
      owner.rti->queryLogicalTime(now);
      CHECK(now.getTime() == 2.5);

      CHECK_THROWS_AS(watcher.rti->destroyFederationExecution(L"Network"), FederatesCurrentlyJoined);
      owner.rti->resignFederationExecution(DELETE_OBJECTS);
      CHECK(watcher.await("removeObjectInstance").object == car);
      watcher.rti->resignFederationExecution(NO_ACTION);
      watcher.rti->destroyFederationExecution(L"Network");
      owner.rti->disconnect();
      watcher.rti->disconnect();
      CHECK_FALSE(microrti::isConnected(*owner.rti));
      CHECK(owner.events.named("connectionLost").empty());
   }
}

TEST_CASE("two federates through the server, over TCP")
{
   if (serverMissing()) {
      return;
   }
   exchangeThrough("tcp", HLA_EVOKED);
   exchangeThrough("tcp", HLA_IMMEDIATE);
}

TEST_CASE("two federates through the server, over WebSocket")
{
   if (serverMissing()) {
      return;
   }
   exchangeThrough("ws", HLA_EVOKED);
}

TEST_CASE("two federates through the server, over TLS")
{
   if (serverMissing()) {
      return;
   }
   exchangeThrough("tls", HLA_IMMEDIATE);
}

TEST_CASE("two federates through the server, over secure WebSocket")
{
   if (serverMissing()) {
      return;
   }
   exchangeThrough("wss", HLA_EVOKED);
}

TEST_CASE("an RTI that cannot be reached is a failure of the connection")
{
   Events events;
   std::unique_ptr<RTIambassador> const rti = makeAmbassador();
   std::wstring const nobody = L"tcp://127.0.0.1:" + std::to_wstring(closedPort());
   CHECK_THROWS_AS(rti->connect(events, HLA_EVOKED,
                                RtiConfiguration::createConfiguration().withRtiAddress(nobody).withAdditionalSettings(
                                   L"FED_TIMEOUT_CONNECT=2")),
                   ConnectionFailed);
   CHECK_FALSE(microrti::isConnected(*rti));
   CHECK_THROWS_AS(rti->createFederationExecution(L"Nowhere", fom("Fleet.xml")), NotConnected);
   // The ambassador is as good as new.
   rti->connect(events, HLA_EVOKED, embedded());
   CHECK(microrti::isConnected(*rti));
}

TEST_CASE("a password over the network")
{
   if (serverMissing()) {
      return;
   }
   Server const server({"tcp"}, {"--authorization=true", "--password-env=MICRORTI_TEST_PASSWORD"},
                       {{"MICRORTI_TEST_PASSWORD", "s\xC3\xA9same"}});
   Events events;
   std::unique_ptr<RTIambassador> const rti = makeAmbassador();
   RtiConfiguration const configuration =
      RtiConfiguration::createConfiguration().withRtiAddress(server.address("tcp"));
   CHECK_THROWS_AS(rti->connect(events, HLA_EVOKED, configuration), Unauthorized);
   CHECK_THROWS_AS(rti->connect(events, HLA_EVOKED, configuration, HLAplainTextPassword(L"guess")), Unauthorized);
   rti->connect(events, HLA_EVOKED, configuration, HLAplainTextPassword(L"s\u00e9same"));
   rti->createFederationExecution(L"Guarded", fom("Fleet.xml"));
   rti->destroyFederationExecution(L"Guarded");
   rti->disconnect();
}

TEST_CASE("the federate is told when the RTI goes away")
{
   if (serverMissing()) {
      return;
   }
   for (CallbackModel const model : BOTH_MODELS) {
      CAPTURE(model);
      Server server({"tcp"});
      Federate federate(makeAmbassador(), model);
      connect(federate, server.address("tcp"), IMPATIENT);
      federate.rti->createFederationExecution(L"Doomed", fom("Fleet.xml"));
      federate.rti->joinFederationExecution(L"test", L"Doomed");
      server.kill();
      CHECK_FALSE(federate.await("connectionLost").text.empty());
      CHECK_FALSE(microrti::isConnected(*federate.rti));
      HLAfloat64Time time;
      CHECK_THROWS_AS(federate.rti->queryLogicalTime(time), NotConnected);
      CHECK(federate.events.named("connectionLost").size() == 1);
      // The same ambassador reaches another server.
      Server const next({"tcp"});
      connect(federate, next.address("tcp"));
      federate.rti->createFederationExecution(L"Doomed", fom("Fleet.xml"));
      federate.rti->joinFederationExecution(L"test", L"Doomed");
   }
}

TEST_CASE("a service that meets the lost connection leaves the ambassador not connected")
{
   if (serverMissing()) {
      return;
   }
   Server server({"tcp"});
   Federate federate(makeAmbassador(), HLA_EVOKED);
   connect(federate, server.address("tcp"), IMPATIENT);
   federate.rti->createFederationExecution(L"Doomed", fom("Fleet.xml"));
   federate.rti->joinFederationExecution(L"test", L"Doomed");
   server.kill();
   // No evocation: the services themselves meet the fault, sooner or later.
   auto const deadline = std::chrono::steady_clock::now() + PATIENCE;
   bool refused = false;
   while (!refused && std::chrono::steady_clock::now() < deadline) {
      try {
         federate.rti->getObjectClassHandle(L"Vehicle");
         std::this_thread::sleep_for(std::chrono::milliseconds(20));
      } catch (NotConnected const&) {
         refused = true;
      }
   }
   CHECK(refused);
   CHECK_FALSE(microrti::isConnected(*federate.rti));
   // Connection Lost is delivered once, by the next evocation.
   CHECK(federate.events.named("connectionLost").empty());
   federate.rti->evokeMultipleCallbacks(0.0, 5.0);
   federate.rti->evokeMultipleCallbacks(0.0, 0.1);
   CHECK(federate.events.named("connectionLost").size() == 1);
}

TEST_CASE("the destructor of an ambassador ends its session with the server at once")
{
   if (serverMissing()) {
      return;
   }
   Server const server({"tcp"});
   Federate stays(makeAmbassador(), HLA_EVOKED);
   connect(stays, server.address("tcp"));
   stays.rti->createFederationExecution(L"Leaving", fom("Fleet.xml"));
   stays.rti->joinFederationExecution(L"stays", L"test", L"Leaving");
   Fleet const fleet(*stays.rti);
   stays.rti->subscribeObjectClassAttributes(fleet.vehicle, AttributeHandleSet{fleet.name});
   ObjectInstanceHandle car;
   {
      Federate goes(makeAmbassador(), HLA_IMMEDIATE);
      connect(goes, server.address("tcp"));
      goes.rti->joinFederationExecution(L"goes", L"test", L"Leaving");
      goes.rti->setAutomaticResignDirective(DELETE_OBJECTS);
      goes.rti->publishObjectClassAttributes(fleet.vehicle, AttributeHandleSet{fleet.name});
      car = goes.rti->registerObjectInstance(fleet.vehicle);
      CHECK(stays.await("discoverObjectInstance").object == car);
   }
   // Were the session only silent, the RTI would keep it for minutes.
   CHECK(stays.await("removeObjectInstance").object == car);
}
