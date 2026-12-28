// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// Whole federations on an RTI inside the process, clause by clause, in both callback models.

#include <algorithm>
#include <atomic>
#include <limits>

#include <MicroRTI/Ambassador.h>
#include <MicroRTI/EmbeddedRti.h>
#include <RTI/time/HLAfloat64TimeFactory.h>
#include <RTI/time/HLAinteger64TimeFactory.h>

#include "core/federate.h"

using namespace tests;

namespace
{
   std::wstring const FEDERATION = L"Fleet federation";

   // An RTI with one federation execution of foms/Fleet.xml.
   struct Stage
   {
      microrti::EmbeddedRti const embedded;

      explicit Stage(std::wstring const& time = L"")
      {
         Events events;
         std::unique_ptr<RTIambassador> const rti = embedded.createRTIambassador();
         rti->connect(events, HLA_EVOKED);
         rti->createFederationExecution(FEDERATION, fom("Fleet.xml"), time);
      }

      std::unique_ptr<Federate> connected(CallbackModel model) const
      {
         std::unique_ptr<Federate> federate(new Federate(embedded.createRTIambassador(), model));
         federate->rti->connect(federate->events, model);
         return federate;
      }

      std::unique_ptr<Federate> joined(std::wstring const& name, CallbackModel model) const
      {
         std::unique_ptr<Federate> federate = connected(model);
         federate->handle = federate->rti->joinFederationExecution(name, L"test", FEDERATION);
         return federate;
      }
   };

   VariableLengthData const NO_TAG;

   std::wstring at(double time)
   {
      return HLAfloat64Time(time).toString();
   }

   template <class Function>
   void inBothModels(Function test)
   {
      for (CallbackModel const model : BOTH_MODELS) {
         CAPTURE(model);
         test(model);
      }
   }
}

// ---- Clause 4: federation management ----

TEST_CASE("federation executions are created, listed, joined and destroyed")
{
   Stage const stage;
   std::unique_ptr<Federate> const first = stage.joined(L"first", HLA_EVOKED);
   std::unique_ptr<Federate> const second = stage.joined(L"second", HLA_EVOKED);
   std::unique_ptr<Federate> const outsider = stage.connected(HLA_EVOKED);
   CHECK_THROWS_AS(first->rti->createFederationExecution(FEDERATION, fom("Fleet.xml")),
                   FederationExecutionAlreadyExists);
   CHECK_THROWS_AS(first->rti->joinFederationExecution(L"again", L"test", FEDERATION),
                   FederateAlreadyExecutionMember);
   CHECK_THROWS_AS(first->rti->destroyFederationExecution(L"Nowhere"), FederationExecutionDoesNotExist);
   CHECK_THROWS_AS(outsider->rti->joinFederationExecution(L"first", L"test", FEDERATION), FederateNameAlreadyInUse);

   outsider->rti->createFederationExecution(L"Integers", fom("Fleet.xml"), L"HLAinteger64Time");
   outsider->rti->listFederationExecutions();
   FederationExecutionInformationVector executions = outsider->await("reportFederationExecutions").executions;
   std::sort(executions.begin(), executions.end(),
             [](FederationExecutionInformation const& a, FederationExecutionInformation const& b) {
                return a.federationExecutionName < b.federationExecutionName;
             });
   REQUIRE(executions.size() == 2);
   CHECK(executions[0].federationExecutionName == FEDERATION);
   CHECK(executions[0].logicalTimeImplementationName == L"HLAfloat64Time");
   CHECK(executions[1].federationExecutionName == L"Integers");
   CHECK(executions[1].logicalTimeImplementationName == L"HLAinteger64Time");

   outsider->rti->listFederationExecutionMembers(FEDERATION);
   Event const report = outsider->await("reportFederationExecutionMembers");
   CHECK(report.text == FEDERATION);
   REQUIRE(report.members.size() == 2);
   CHECK(report.members[0].federateName == L"first");
   CHECK(report.members[0].federateType == L"test");
   CHECK(report.members[1].federateName == L"second");
   outsider->rti->listFederationExecutionMembers(L"Nowhere");
   CHECK(outsider->await("reportFederationExecutionDoesNotExist").text == L"Nowhere");

   CHECK(first->handle != second->handle);
   CHECK(second->rti->getFederateName(first->handle) == L"first");
   CHECK(first->rti->getFederateHandle(L"second") == second->handle);
   first->rti->resignFederationExecution(NO_ACTION);
   CHECK_THROWS_AS(second->rti->getFederateHandle(L"first"), NameNotFound);
}

TEST_CASE("a synchronization point is registered, announced and achieved")
{
   inBothModels([](CallbackModel model) {
      Stage const stage;
      std::unique_ptr<Federate> const first = stage.joined(L"first", model);
      std::unique_ptr<Federate> const second = stage.joined(L"second", model);
      CHECK_THROWS_AS(first->rti->synchronizationPointAchieved(L"ReadyToRun"),
                      SynchronizationPointLabelNotAnnounced);
      first->rti->registerFederationSynchronizationPoint(L"ReadyToRun", data("go?"));
      CHECK(first->await("synchronizationPointRegistrationSucceeded").text == L"ReadyToRun");
      for (Federate* const federate : {first.get(), second.get()}) {
         Event const announced = federate->await("announceSynchronizationPoint");
         CHECK(announced.text == L"ReadyToRun");
         CHECK(announced.tag == "go?");
      }
      second->rti->registerFederationSynchronizationPoint(L"ReadyToRun", NO_TAG);
      CHECK(second->await("synchronizationPointRegistrationFailed").reason ==
            SYNCHRONIZATION_POINT_LABEL_NOT_UNIQUE);
      first->rti->synchronizationPointAchieved(L"ReadyToRun");
      second->rti->synchronizationPointAchieved(L"ReadyToRun", false);
      for (Federate* const federate : {first.get(), second.get()}) {
         Event const synchronized = federate->await("federationSynchronized");
         CHECK(synchronized.text == L"ReadyToRun");
         CHECK(synchronized.federates == FederateHandleSet{second->handle});
      }
      // A point for a set of federates is announced to that set only.
      first->rti->registerFederationSynchronizationPoint(L"OnlyFirst", NO_TAG, FederateHandleSet{first->handle});
      CHECK(first->await("announceSynchronizationPoint").text == L"OnlyFirst");
      first->rti->synchronizationPointAchieved(L"OnlyFirst");
      CHECK(first->await("federationSynchronized").text == L"OnlyFirst");
      second->pump();
      CHECK(second->events.named("announceSynchronizationPoint").size() == 1);
   });
}

TEST_CASE("a federation is saved and restored")
{
   inBothModels([](CallbackModel model) {
      Stage const stage;
      std::unique_ptr<Federate> const first = stage.joined(L"first", model);
      std::unique_ptr<Federate> const second = stage.joined(L"second", model);
      std::vector<Federate*> const both{first.get(), second.get()};
      Fleet const fleet(*first->rti);
      first->rti->publishObjectClassAttributes(fleet.vehicle, AttributeHandleSet{fleet.name});
      ObjectInstanceHandle const kept = first->rti->registerObjectInstance(fleet.vehicle);
      std::wstring const name = first->rti->getObjectInstanceName(kept);
      CHECK_THROWS_AS(first->rti->federateSaveBegun(), SaveNotInitiated);
      first->rti->requestFederationSave(L"snapshot");
      for (Federate* const federate : both) {
         Event const initiated = federate->await("initiateFederateSave");
         CHECK(initiated.text == L"snapshot");
         CHECK(initiated.time.empty());
      }
      CHECK_THROWS_AS(first->rti->registerObjectInstance(fleet.vehicle), SaveInProgress);
      CHECK_THROWS_AS(first->rti->enableCallbacks(), SaveInProgress);
      first->rti->federateSaveBegun();
      first->rti->queryFederationSaveStatus();
      std::map<FederateHandle, SaveStatus> status;
      for (auto const& pair : first->await("federationSaveStatusResponse").saveStatus) {
         status[pair.first] = pair.second;
      }
      CHECK(status.size() == 2);
      CHECK(status.at(first->handle) == FEDERATE_SAVING);
      CHECK(status.at(second->handle) == FEDERATE_INSTRUCTED_TO_SAVE);
      first->rti->federateSaveComplete();
      second->rti->federateSaveBegun();
      second->rti->federateSaveComplete();
      for (Federate* const federate : both) {
         federate->await("federationSaved");
      }

      // The state changes after the save, then goes back.
      first->rti->deleteObjectInstance(kept, NO_TAG);
      CHECK_THROWS_AS(first->rti->getObjectInstanceName(kept), ObjectInstanceNotKnown);
      second->rti->requestFederationRestore(L"no such save");
      CHECK(second->await("requestFederationRestoreFailed").text == L"no such save");
      second->rti->requestFederationRestore(L"snapshot");
      CHECK(second->await("requestFederationRestoreSucceeded").text == L"snapshot");
      for (Federate* const federate : both) {
         federate->await("federationRestoreBegun");
         Event const initiated = federate->await("initiateFederateRestore");
         CHECK(initiated.text == L"snapshot");
         CHECK(initiated.secondText == (federate == first.get() ? L"first" : L"second"));
         CHECK(initiated.federate == federate->handle);
      }
      CHECK_THROWS_AS(first->rti->registerObjectInstance(fleet.vehicle), RestoreInProgress);
      second->rti->queryFederationRestoreStatus();
      FederateHandleSet before;
      for (FederateRestoreStatus const& entry : second->await("federationRestoreStatusResponse").restoreStatus) {
         before.insert(entry.preRestoreHandle);
         CHECK(entry.status == FEDERATE_RESTORING);
      }
      CHECK(before == FederateHandleSet{first->handle, second->handle});
      first->rti->federateRestoreComplete();
      second->rti->federateRestoreComplete();
      for (Federate* const federate : both) {
         federate->await("federationRestored");
      }
      CHECK(first->rti->getObjectInstanceName(kept) == name);
      first->rti->enableCallbacks();
   });
}

TEST_CASE("a save that fails tells why")
{
   Stage const stage;
   std::unique_ptr<Federate> const only = stage.joined(L"only", HLA_EVOKED);
   only->rti->requestFederationSave(L"doomed");
   only->await("initiateFederateSave");
   only->rti->federateSaveBegun();
   only->rti->federateSaveNotComplete();
   CHECK(only->await("federationNotSaved").reason == FEDERATE_REPORTED_FAILURE_DURING_SAVE);
}

TEST_CASE("a save at a logical time is initiated with it")
{
   Stage const stage;
   std::unique_ptr<Federate> const only = stage.joined(L"only", HLA_EVOKED);
   only->rti->enableTimeRegulation(HLAfloat64Interval(1.0));
   only->await("timeRegulationEnabled");
   only->rti->enableTimeConstrained();
   only->await("timeConstrainedEnabled");
   only->rti->requestFederationSave(L"timed", HLAfloat64Time(4.0));
   only->rti->timeAdvanceRequest(HLAfloat64Time(5.0));
   Event const initiated = only->await("initiateFederateSave");
   CHECK(initiated.text == L"timed");
   CHECK(initiated.time == at(4.0));
}

// ---- Clauses 5 and 6: declaration and object management ----

TEST_CASE("an object instance is registered, discovered, updated and deleted")
{
   inBothModels([](CallbackModel model) {
      Stage const stage;
      std::unique_ptr<Federate> const owner = stage.joined(L"owner", model);
      std::unique_ptr<Federate> const watcher = stage.joined(L"watcher", model);
      Fleet const fleet(*owner->rti);
      CHECK_THROWS_AS(owner->rti->registerObjectInstance(fleet.vehicle), ObjectClassNotPublished);
      CHECK_THROWS_AS(owner->rti->getObjectClassHandle(L"Spaceship"), NameNotFound);
      owner->rti->publishObjectClassAttributes(fleet.truck, AttributeHandleSet{fleet.name, fleet.position});
      watcher->rti->subscribeObjectClassAttributes(fleet.vehicle, AttributeHandleSet{fleet.name});
      CHECK_THROWS_AS(owner->rti->registerObjectInstance(fleet.truck, L"truck-1"), ObjectInstanceNameNotReserved);
      owner->rti->reserveObjectInstanceName(L"truck-1");
      CHECK(owner->await("objectInstanceNameReservationSucceeded").text == L"truck-1");
      watcher->rti->reserveObjectInstanceName(L"truck-1");
      CHECK(watcher->await("objectInstanceNameReservationFailed").text == L"truck-1");
      ObjectInstanceHandle const truck = owner->rti->registerObjectInstance(fleet.truck, L"truck-1");

      // The watcher subscribed to the superclass: it discovers the instance as a Vehicle.
      Event const discovered = watcher->await("discoverObjectInstance");
      CHECK(discovered.object == truck);
      CHECK(discovered.objectClass == fleet.vehicle);
      CHECK(discovered.text == L"truck-1");
      CHECK(discovered.federate == owner->handle);
      CHECK(watcher->rti->getObjectInstanceHandle(L"truck-1") == truck);
      CHECK(watcher->rti->getKnownObjectClassHandle(truck) == fleet.vehicle);
      CHECK(owner->rti->getKnownObjectClassHandle(truck) == fleet.truck);

      owner->rti->updateAttributeValues(
         truck, AttributeHandleValueMap{{fleet.name, data("Big Red")}, {fleet.position, data("here")}},
         data("first"));
      Event const reflected = watcher->await("reflectAttributeValues");
      CHECK(reflected.object == truck);
      CHECK(reflected.values.size() == 1);
      CHECK(text(reflected.values.at(fleet.name)) == "Big Red");
      CHECK(reflected.tag == "first");
      CHECK(reflected.transportation == watcher->rti->getTransportationTypeHandle(L"HLAreliable"));
      CHECK(reflected.federate == owner->handle);
      CHECK_FALSE(reflected.hasRegions);
      CHECK(reflected.time.empty());

      CHECK_THROWS_AS(
         watcher->rti->updateAttributeValues(truck, AttributeHandleValueMap{{fleet.name, data("Mine")}}, NO_TAG),
         AttributeNotOwned);
      // Octets the RTI never gave are a handle all the same, of no attribute.
      AttributeHandle const unknown = owner->rti->decodeAttributeHandle(data("\xFF\xFF\xFF\x01"));
      CHECK_THROWS_AS(
         owner->rti->updateAttributeValues(truck, AttributeHandleValueMap{{unknown, data("?")}}, NO_TAG),
         AttributeNotDefined);

      watcher->rti->requestAttributeValueUpdate(truck, AttributeHandleSet{fleet.name}, data("please"));
      Event const provide = owner->await("provideAttributeValueUpdate");
      CHECK(provide.object == truck);
      CHECK(provide.attributes == AttributeHandleSet{fleet.name});
      CHECK(provide.tag == "please");

      owner->rti->deleteObjectInstance(truck, data("bye"));
      Event const removed = watcher->await("removeObjectInstance");
      CHECK(removed.object == truck);
      CHECK(removed.tag == "bye");
      CHECK(removed.federate == owner->handle);
   });
}

// ---- Clause 7: ownership management ----

TEST_CASE("the ownership of an attribute is transferred")
{
   inBothModels([](CallbackModel model) {
      Stage const stage;
      std::unique_ptr<Federate> const owner = stage.joined(L"owner", model);
      std::unique_ptr<Federate> const taker = stage.joined(L"taker", model);
      Fleet const fleet(*owner->rti);
      AttributeHandleSet const attributes{fleet.name, fleet.position};
      AttributeHandleSet const wanted{fleet.name};
      for (Federate* const federate : {owner.get(), taker.get()}) {
         federate->rti->publishObjectClassAttributes(fleet.vehicle, attributes);
         federate->rti->subscribeObjectClassAttributes(fleet.vehicle, attributes);
      }
      ObjectInstanceHandle const car = owner->rti->registerObjectInstance(fleet.vehicle);
      taker->await("discoverObjectInstance");
      CHECK(owner->rti->isAttributeOwnedByFederate(car, fleet.name));
      CHECK_FALSE(taker->rti->isAttributeOwnedByFederate(car, fleet.name));
      CHECK_THROWS_AS(owner->rti->attributeOwnershipAcquisition(car, wanted, NO_TAG), FederateOwnsAttributes);

      taker->rti->attributeOwnershipAcquisition(car, wanted, data("mine now"));
      Event const asked = owner->await("requestAttributeOwnershipRelease");
      CHECK(asked.object == car);
      CHECK(asked.attributes == wanted);
      CHECK(asked.tag == "mine now");
      AttributeHandleSet divested;
      owner->rti->attributeOwnershipDivestitureIfWanted(car, attributes, data("yours"), divested);
      CHECK(divested == wanted);
      Event const notified = taker->await("attributeOwnershipAcquisitionNotification");
      CHECK(notified.object == car);
      CHECK(notified.attributes == wanted);
      CHECK(notified.tag == "yours");
      CHECK(taker->rti->isAttributeOwnedByFederate(car, fleet.name));
      CHECK_FALSE(owner->rti->isAttributeOwnedByFederate(car, fleet.name));

      // The new owner updates, the former one reflects.
      taker->rti->updateAttributeValues(car, AttributeHandleValueMap{{fleet.name, data("Taken")}}, NO_TAG);
      Event const reflected = owner->await("reflectAttributeValues");
      CHECK(text(reflected.values.at(fleet.name)) == "Taken");
      CHECK(reflected.federate == taker->handle);

      owner->rti->queryAttributeOwnership(car, attributes);
      CHECK(owner->await("informAttributeOwnership", [&](Event const& event) {
                    return event.attributes == wanted;
                 }).federate == taker->handle);
      CHECK(owner->await("informAttributeOwnership", [&](Event const& event) {
                    return event.attributes == AttributeHandleSet{fleet.position};
                 }).federate == owner->handle);
   });
}

// ---- Clause 8: time management ----

TEST_CASE("a time constrained federate follows a time regulating one")
{
   inBothModels([](CallbackModel model) {
      Stage const stage;
      std::unique_ptr<Federate> const regulating = stage.joined(L"regulating", model);
      std::unique_ptr<Federate> const constrained = stage.joined(L"constrained", model);
      Fleet const fleet(*regulating->rti);
      std::unique_ptr<LogicalTimeFactory> const times = regulating->rti->getTimeFactory();
      CHECK(times->getName() == L"HLAfloat64Time");
      std::unique_ptr<LogicalTime> const now = times->makeInitial();
      regulating->rti->queryLogicalTime(*now);
      CHECK(now->toString() == at(0.0));

      CHECK_THROWS_AS(regulating->rti->enableTimeRegulation(HLAfloat64Interval(-1.0)), InvalidLookahead);
      // An interval of the other implementation.
      CHECK_THROWS_AS(regulating->rti->enableTimeRegulation(HLAinteger64Interval(1)), InvalidLookahead);
      HLAfloat64Interval lookahead;
      CHECK_THROWS_AS(regulating->rti->queryLookahead(lookahead), TimeRegulationIsNotEnabled);
      regulating->rti->enableTimeRegulation(HLAfloat64Interval(1.0));
      CHECK(regulating->await("timeRegulationEnabled").time == at(0.0));
      CHECK_THROWS_AS(regulating->rti->enableTimeRegulation(HLAfloat64Interval(1.0)),
                      TimeRegulationAlreadyEnabled);
      regulating->rti->queryLookahead(lookahead);
      CHECK(lookahead.getInterval() == 1.0);
      constrained->rti->enableTimeConstrained();
      CHECK(constrained->await("timeConstrainedEnabled").time == at(0.0));
      HLAfloat64Time galt;
      CHECK(constrained->rti->queryGALT(galt));
      CHECK(galt.getTime() == 1.0);
      galt = HLAfloat64Time(77.0);
      CHECK_FALSE(regulating->rti->queryGALT(galt));
      CHECK(galt.getTime() == 77.0);

      regulating->rti->publishInteractionClass(fleet.tick);
      constrained->rti->subscribeInteractionClass(fleet.tick);
      ParameterHandleValueMap const five{{fleet.count, data("5")}};
      ParameterHandleValueMap const three{{fleet.count, data("3")}};
      CHECK_THROWS_AS(regulating->rti->sendInteraction(fleet.tick, five, NO_TAG, HLAfloat64Time(0.5)),
                      InvalidLogicalTime);
      CHECK_THROWS_AS(regulating->rti->sendInteraction(fleet.tick, five, NO_TAG, HLAinteger64Time(5)),
                      InvalidLogicalTime);
      MessageRetractionHandle const fifth =
         regulating->rti->sendInteraction(fleet.tick, five, data("t5"), HLAfloat64Time(5.0));
      CHECK(fifth.isValid());
      regulating->rti->sendInteraction(fleet.tick, three, data("t3"), HLAfloat64Time(3.0));
      MessageRetractionHandle const fourth =
         regulating->rti->sendInteraction(fleet.tick, three, data("t4"), HLAfloat64Time(4.0));
      regulating->rti->retract(fourth);

      // The constrained federate cannot pass the regulating one: no grant yet, and no interaction.
      constrained->rti->timeAdvanceRequest(HLAfloat64Time(10.0));
      CHECK_THROWS_AS(constrained->rti->timeAdvanceRequest(HLAfloat64Time(11.0)), InTimeAdvancingState);
      regulating->rti->timeAdvanceRequest(HLAfloat64Time(20.0));
      CHECK(regulating->await("timeAdvanceGrant").time == at(20.0));
      CHECK(constrained->await("timeAdvanceGrant").time == at(10.0));

      // Both interactions came before the grant, in the order of their times, whatever the order of sending.
      std::vector<Event> const all = constrained->events.all();
      std::vector<Event> const received = constrained->events.named("receiveInteraction");
      REQUIRE(received.size() == 2);
      CHECK(received[0].tag == "t3");
      CHECK(received[0].time == at(3.0));
      CHECK(received[1].tag == "t5");
      CHECK(received[1].time == at(5.0));
      CHECK(text(received[1].parameters.at(fleet.count)) == "5");
      CHECK(received[1].retraction == fifth);
      for (Event const& event : received) {
         CHECK(event.sentOrder == TIMESTAMP);
         CHECK(event.receivedOrder == TIMESTAMP);
         CHECK(event.retractable);
      }
      CHECK(all.back().name == "timeAdvanceGrant");

      CHECK_THROWS_AS(constrained->rti->timeAdvanceRequest(HLAfloat64Time(1.0)), LogicalTimeAlreadyPassed);
      regulating->rti->modifyLookahead(HLAfloat64Interval(2.0));
      regulating->rti->queryLookahead(lookahead);
      CHECK(lookahead.getInterval() == 2.0);
      regulating->rti->disableTimeRegulation();
      CHECK_THROWS_AS(regulating->rti->disableTimeRegulation(), TimeRegulationIsNotEnabled);
      constrained->rti->disableTimeConstrained();
   });
}

TEST_CASE("a flush queue request delivers everything, and its grant has two times")
{
   Stage const stage;
   std::unique_ptr<Federate> const regulating = stage.joined(L"regulating", HLA_EVOKED);
   std::unique_ptr<Federate> const constrained = stage.joined(L"constrained", HLA_EVOKED);
   Fleet const fleet(*regulating->rti);
   regulating->rti->enableTimeRegulation(HLAfloat64Interval(1.0));
   regulating->await("timeRegulationEnabled");
   constrained->rti->enableTimeConstrained();
   constrained->await("timeConstrainedEnabled");
   regulating->rti->publishInteractionClass(fleet.tick);
   constrained->rti->subscribeInteractionClass(fleet.tick);
   MessageRetractionHandle const sent = regulating->rti->sendInteraction(
      fleet.tick, ParameterHandleValueMap(), NO_TAG, HLAfloat64Time(8.0));
   constrained->rti->flushQueueRequest(HLAfloat64Time(9.0));
   Event const grant = constrained->await("flushQueueGrant");
   CHECK(grant.time == at(1.0));
   CHECK(grant.secondTime == at(8.0));
   CHECK(constrained->await("receiveInteraction").time == at(8.0));
   // Delivered before its time came: the sender may still take it back.
   regulating->rti->retract(sent);
   CHECK(constrained->await("requestRetraction").retraction == sent);
}

TEST_CASE("a federation execution with integer times")
{
   Stage const stage(L"HLAinteger64Time");
   std::unique_ptr<Federate> const only = stage.joined(L"only", HLA_EVOKED);
   std::unique_ptr<LogicalTimeFactory> const factory = only->rti->getTimeFactory();
   HLAinteger64TimeFactory* const integers = dynamic_cast<HLAinteger64TimeFactory*>(factory.get());
   REQUIRE(integers != nullptr);
   CHECK_THROWS_AS(only->rti->enableTimeRegulation(HLAfloat64Interval(1.0)), InvalidLookahead);
   only->rti->enableTimeRegulation(*integers->makeLogicalTimeInterval(2));
   CHECK(only->await("timeRegulationEnabled").time == HLAinteger64Time(0).toString());
   std::int64_t const far = std::numeric_limits<std::int64_t>::max() / 2 + 1;
   only->rti->timeAdvanceRequest(HLAinteger64Time(far));
   CHECK(only->await("timeAdvanceGrant").time == HLAinteger64Time(far).toString());
   HLAinteger64Time now;
   only->rti->queryLogicalTime(now);
   CHECK(now.getTime() == far);
   HLAinteger64Interval lookahead;
   only->rti->queryLookahead(lookahead);
   CHECK(lookahead.getInterval() == 2);
}

// ---- Clause 9: data distribution management ----

TEST_CASE("regions filter interactions, and are conveyed")
{
   inBothModels([](CallbackModel model) {
      Stage const stage;
      std::unique_ptr<Federate> const sender = stage.joined(L"sender", model);
      std::unique_ptr<Federate> const receiver = stage.joined(L"receiver", model);
      Fleet const sending(*sender->rti);
      Fleet const receiving(*receiver->rti);
      RTIambassador& rti = *receiver->rti;
      RegionHandle const near = receiving.region(10, 20);
      CHECK(rti.getRangeBounds(near, receiving.sector).getLowerBound() == 10);
      CHECK(rti.getRangeBounds(near, receiving.sector).getUpperBound() == 20);
      CHECK(rti.getDimensionHandleSet(near) == DimensionHandleSet{receiving.sector});
      CHECK(rti.getDimensionUpperBound(receiving.sector) == 100);
      rti.setConveyRegionDesignatorSetsSwitch(true);
      CHECK(rti.getConveyRegionDesignatorSetsSwitch());
      rti.subscribeInteractionClassWithRegions(receiving.hail, RegionHandleSet{near});
      sender->rti->publishInteractionClass(sending.hail);
      RegionHandle const far = sending.region(50, 60);
      RegionHandle const inside = sending.region(15, 16);
      auto const send = [&](char const* tag, RegionHandle const& region) {
         sender->rti->sendInteractionWithRegions(sending.hail, ParameterHandleValueMap(), RegionHandleSet{region},
                                                 data(tag));
      };
      send("far", far);
      send("inside", inside);
      // Only the interaction sent in a region that overlaps arrived, although the other was sent first.
      Event const received = receiver->await("receiveInteraction");
      CHECK(received.tag == "inside");
      // The region it was sent in is conveyed: a handle of its own, whose bounds the receiver reads.
      REQUIRE(received.hasRegions);
      REQUIRE(received.regions.size() == 1);
      RegionHandle const copy = *received.regions.begin();
      CHECK(copy != inside);
      CHECK(rti.getDimensionHandleSet(copy) == DimensionHandleSet{receiving.sector});
      CHECK(rti.getRangeBounds(copy, receiving.sector).getLowerBound() == 15);
      CHECK(rti.getRangeBounds(copy, receiving.sector).getUpperBound() == 16);
      CHECK_THROWS_AS(rti.deleteRegion(copy), InvalidRegion);
      CHECK_THROWS_AS(rti.getRangeBounds(copy, rti.decodeDimensionHandle(data("\x7F\x7F\x7F\x7F"))),
                      RegionDoesNotContainSpecifiedDimension);

      // The receiver moves its region: now the far interactions arrive.
      rti.setRangeBounds(near, receiving.sector, RangeBounds(55, 56));
      rti.commitRegionModifications(RegionHandleSet{near});
      send("inside again", inside);
      send("far again", far);
      CHECK(receiver->await("receiveInteraction").tag == "far again");

      CHECK_THROWS_AS(rti.setRangeBounds(near, receiving.sector, RangeBounds(0, 1000)), InvalidRangeBound);
      CHECK_THROWS_AS(sender->rti->setRangeBounds(near, sending.sector, RangeBounds(1, 2)),
                      RegionNotCreatedByThisFederate);
      if (sizeof(unsigned long) > 4) {
         // Bounds the protocol cannot carry are refused last, and change nothing.
         unsigned long const huge = std::numeric_limits<unsigned long>::max();
         CHECK_THROWS_AS(rti.setRangeBounds(near, receiving.sector, RangeBounds(0, huge)), InvalidRangeBound);
         CHECK_THROWS_AS(sender->rti->setRangeBounds(near, sending.sector, RangeBounds(0, huge)),
                         RegionNotCreatedByThisFederate);
         CHECK_THROWS_AS(rti.setRangeBounds(copy, receiving.sector, RangeBounds(0, huge)), InvalidRegion);
         rti.commitRegionModifications(RegionHandleSet{near});
         CHECK(rti.getRangeBounds(near, receiving.sector).getLowerBound() == 55);
      }
      CHECK_THROWS_AS(rti.deleteRegion(near), RegionInUseForUpdateOrSubscription);
      sender->rti->deleteRegion(inside);
      CHECK_THROWS_AS(sender->rti->deleteRegion(inside), InvalidRegion);

      // During a save a conveyed region is no more readable than one of the federate (10.26, 10.27).
      rti.requestFederationSave(L"during");
      receiver->await("initiateFederateSave");
      CHECK_THROWS_AS(rti.getRangeBounds(near, receiving.sector), SaveInProgress);
      CHECK_THROWS_AS(rti.getRangeBounds(copy, receiving.sector), SaveInProgress);
      CHECK_THROWS_AS(rti.getDimensionHandleSet(copy), SaveInProgress);
   });
}

TEST_CASE("regions of object instances filter their updates")
{
   Stage const stage;
   std::unique_ptr<Federate> const owner = stage.joined(L"owner", HLA_EVOKED);
   std::unique_ptr<Federate> const watcher = stage.joined(L"watcher", HLA_EVOKED);
   Fleet const owning(*owner->rti);
   Fleet const watching(*watcher->rti);
   RegionHandle const here = owning.region(10, 20);
   RegionHandle const there = watching.region(15, 30);
   AttributeHandleSet const names{owning.name};
   owner->rti->publishObjectClassAttributes(owning.vehicle, names);
   watcher->rti->subscribeObjectClassAttributesWithRegions(
      watching.vehicle, AttributeHandleSetRegionHandleSetPairVector{{names, RegionHandleSet{there}}});
   ObjectInstanceHandle const car = owner->rti->registerObjectInstanceWithRegions(
      owning.vehicle, AttributeHandleSetRegionHandleSetPairVector{{names, RegionHandleSet{here}}});
   CHECK(watcher->await("discoverObjectInstance").object == car);
   owner->rti->updateAttributeValues(car, AttributeHandleValueMap{{owning.name, data("in range")}}, NO_TAG);
   CHECK(text(watcher->await("reflectAttributeValues").values.at(owning.name)) == "in range");
   owner->rti->setRangeBounds(here, owning.sector, RangeBounds(80, 90));
   owner->rti->commitRegionModifications(RegionHandleSet{here});
   owner->rti->updateAttributeValues(car, AttributeHandleValueMap{{owning.name, data("away")}}, NO_TAG);
   owner->rti->setRangeBounds(here, owning.sector, RangeBounds(20, 25));
   owner->rti->commitRegionModifications(RegionHandleSet{here});
   owner->rti->updateAttributeValues(car, AttributeHandleValueMap{{owning.name, data("back")}}, NO_TAG);
   CHECK(text(watcher->await("reflectAttributeValues").values.at(owning.name)) == "back");
   CHECK(owner->rti->getAvailableDimensionsForObjectClass(owning.vehicle) == DimensionHandleSet{owning.sector});
   CHECK(owner->rti->getAvailableDimensionsForInteractionClass(owning.tick).empty());
}

// ---- Clause 11: management object model ----

TEST_CASE("the management object model tells the federates of the federation execution")
{
   Stage const stage;
   std::unique_ptr<Federate> const manager = stage.joined(L"manager", HLA_EVOKED);
   ObjectClassHandle const federateClass = manager->rti->getObjectClassHandle(L"HLAmanager.HLAfederate");
   AttributeHandle const name = manager->rti->getAttributeHandle(federateClass, L"HLAfederateName");
   manager->rti->subscribeObjectClassAttributes(federateClass, AttributeHandleSet{name});
   std::unique_ptr<Federate> const other = stage.joined(L"other", HLA_EVOKED);
   manager->rti->requestAttributeValueUpdate(federateClass, AttributeHandleSet{name}, NO_TAG);
   auto const isNamed = [&](std::string const& expected) {
      return [=](Event const& event) {
         auto const value = event.values.find(name);
         // An HLAunicodeString: the number of characters on four octets, then two octets for each.
         std::string const octets = value == event.values.end() ? std::string() : text(value->second);
         std::string characters;
         for (std::size_t i = 5; i < octets.size(); i += 2) {
            characters += octets[i];
         }
         return characters == expected;
      };
   };
   ObjectInstanceHandle const seen = manager->await("reflectAttributeValues", isNamed("other")).object;
   manager->await("reflectAttributeValues", isNamed("manager"));
   other->rti->resignFederationExecution(NO_ACTION);
   manager->await("removeObjectInstance", [&](Event const& event) { return event.object == seen; });
}

// ---- 12.8: threads ----

TEST_CASE("many threads use one ambassador while its callbacks arrive")
{
   inBothModels([](CallbackModel model) {
      Stage const stage;
      std::unique_ptr<Federate> const sender = stage.joined(L"sender", model);
      std::unique_ptr<Federate> const receiver = stage.joined(L"receiver", model);
      Fleet const fleet(*sender->rti);
      sender->rti->publishInteractionClass(fleet.hail);
      receiver->rti->subscribeInteractionClass(fleet.hail);
      int const threads = 4;
      int const each = 200;
      std::atomic<int> wrong(0);
      std::vector<std::thread> senders;
      for (int thread = 0; thread < threads; ++thread) {
         senders.emplace_back([&, thread] {
            for (int i = 0; i < each; ++i) {
               std::string const tag = std::to_string(thread) + ":" + std::to_string(i);
               ParameterHandleValueMap const values{{fleet.said, data(tag)}};
               sender->rti->sendInteraction(fleet.hail, values, data(tag));
               // The answers of the services do not mix either.
               if (sender->rti->getInteractionClassName(fleet.hail) != L"HLAinteractionRoot.Hail" ||
                   receiver->rti->getFederateHandle(L"sender") != sender->handle) {
                  ++wrong;
               }
            }
         });
      }
      std::map<int, int> next;
      for (int i = 0; i < threads * each; ++i) {
         Event const received = receiver->await("receiveInteraction");
         std::size_t const colon = received.tag.find(':');
         int const thread = std::stoi(received.tag.substr(0, colon));
         // In the order in which each thread sent them, each with its own value.
         if (std::stoi(received.tag.substr(colon + 1)) != next[thread]++ ||
             text(received.parameters.at(fleet.said)) != received.tag) {
            ++wrong;
         }
      }
      for (std::thread& thread : senders) {
         thread.join();
      }
      CHECK(wrong == 0);
      if (model == HLA_IMMEDIATE) {
         // One thread delivers the callbacks, and it is not this one.
         std::vector<Event> const all = receiver->events.named("receiveInteraction");
         CHECK(all.front().thread == all.back().thread);
         CHECK(all.front().thread != std::this_thread::get_id());
      }
   });
}

TEST_CASE("a thread that asks for the times of the federation during a Join is given these or none")
{
   Stage const stage(L"HLAinteger64Time");
   std::unique_ptr<Federate> const only = stage.connected(HLA_EVOKED);
   std::atomic<bool> stop(false);
   std::atomic<int> right(0);
   std::atomic<int> wrong(0);
   std::thread asking([&] {
      while (!stop) {
         try {
            if (only->rti->getTimeFactory()->getName() == L"HLAinteger64Time") {
               ++right;
            } else {
               ++wrong;
            }
         } catch (FederateNotExecutionMember const&) {
         } catch (rti1516_2025::Exception const&) {
            ++wrong;
         }
      }
   });
   // A time of the other implementation has the same size: filled by mistake, it would have a value.
   std::atomic<int> refused(0);
   std::thread filling([&] {
      while (!stop) {
         try {
            HLAfloat64Time time;
            only->rti->queryLogicalTime(time);
            ++wrong;
         } catch (FederateNotExecutionMember const&) {
         } catch (RTIinternalError const&) {
            ++refused;
         }
      }
   });
   // Sent by mistake, an interval of the other implementation would be a lookahead.
   std::atomic<int> invalid(0);
   std::thread sending([&] {
      while (!stop) {
         try {
            only->rti->enableTimeRegulation(HLAfloat64Interval(1.0));
            ++wrong;
         } catch (FederateNotExecutionMember const&) {
         } catch (InvalidLookahead const&) {
            ++invalid;
         } catch (TimeRegulationAlreadyEnabled const&) {
            ++wrong;
         } catch (RequestForTimeRegulationPending const&) {
            ++wrong;
         }
      }
   });
   // Long enough for the threads to have asked in the middle of some of them.
   for (int join = 0; join < 300 || right == 0 || refused == 0 || invalid == 0; ++join) {
      only->rti->joinFederationExecution(L"test", FEDERATION);
      only->rti->resignFederationExecution(NO_ACTION);
   }
   stop = true;
   asking.join();
   filling.join();
   sending.join();
   CHECK(wrong.load() == 0);
}

TEST_CASE("a thread that finds the federate joined has its times at once, before Join returns to another")
{
   Stage const stage(L"HLAinteger64Time");
   std::unique_ptr<Federate> const only = stage.connected(HLA_EVOKED);
   only->rti->createFederationExecution(L"Floats", fom("Fleet.xml"), L"HLAfloat64Time");
   VariableLengthData const octets = data("any");
   std::string wrong;
   for (int round = 0; round < 300 && wrong.empty(); ++round) {
      // Each federation execution has not the times of the one before.
      bool const floats = round % 2 != 0;
      std::thread waiting([&] {
         while (true) {
            try {
               // Answered without the RTI: nothing is quicker to notice the membership.
               only->rti->decodeFederateHandle(octets);
               break;
            } catch (FederateNotExecutionMember const&) {
            }
         }
         try {
            std::unique_ptr<LogicalTimeFactory> const factory = only->rti->getTimeFactory();
            only->rti->queryLogicalTime(*factory->makeInitial());
            if (factory->getName() != (floats ? L"HLAfloat64Time" : L"HLAinteger64Time")) {
               wrong = narrow(factory->getName());
            }
         } catch (rti1516_2025::Exception const& exception) {
            wrong = narrow(exception.name() + L": " + exception.what());
         }
      });
      only->rti->joinFederationExecution(L"test", floats ? L"Floats" : FEDERATION);
      waiting.join();
      only->rti->resignFederationExecution(NO_ACTION);
   }
   CHECK(wrong == "");
}

TEST_CASE("of two threads that join at once one does, and the federate has the times of the federation")
{
   Stage const stage(L"HLAinteger64Time");
   std::unique_ptr<Federate> const only = stage.connected(HLA_EVOKED);
   int wrong = 0;
   for (int round = 0; round < 200; ++round) {
      std::atomic<int> joined(0);
      std::atomic<int> refused(0);
      auto const join = [&] {
         try {
            only->rti->joinFederationExecution(L"test", FEDERATION);
            ++joined;
         } catch (FederateAlreadyExecutionMember const&) {
            ++refused;
         }
      };
      std::thread other(join);
      join();
      other.join();
      if (joined != 1 || refused != 1 || only->rti->getTimeFactory()->getName() != L"HLAinteger64Time") {
         ++wrong;
      }
      only->rti->resignFederationExecution(NO_ACTION);
   }
   CHECK(wrong == 0);
}

TEST_CASE("a federate answers within its callbacks")
{
   inBothModels([](CallbackModel model) {
      Stage const stage;
      std::unique_ptr<Federate> const owner = stage.joined(L"owner", model);
      std::unique_ptr<Federate> const watcher = stage.joined(L"watcher", model);
      Fleet const fleet(*owner->rti);
      owner->rti->publishObjectClassAttributes(fleet.vehicle, AttributeHandleSet{fleet.name});
      // Asked for a value, the owner updates it at once; discovering an instance, the watcher asks for it.
      owner->events.react = [&](Event const& event) {
         if (event.name == "provideAttributeValueUpdate") {
            owner->rti->updateAttributeValues(event.object, AttributeHandleValueMap{{fleet.name, data("asked")}},
                                              NO_TAG);
         }
      };
      watcher->events.react = [&](Event const& event) {
         if (event.name == "discoverObjectInstance") {
            watcher->rti->requestAttributeValueUpdate(event.object, AttributeHandleSet{fleet.name}, NO_TAG);
         }
      };
      watcher->rti->subscribeObjectClassAttributes(fleet.vehicle, AttributeHandleSet{fleet.name});
      ObjectInstanceHandle const car = owner->rti->registerObjectInstance(fleet.vehicle);
      if (model == HLA_EVOKED) {
         watcher->await("discoverObjectInstance");
      }
      CHECK(owner->await("provideAttributeValueUpdate").object == car);
      CHECK(text(watcher->await("reflectAttributeValues").values.at(fleet.name)) == "asked");
      owner->rti->resignFederationExecution(DELETE_OBJECTS);
      watcher->rti->resignFederationExecution(NO_ACTION);
      // No callback refers to this function's variables any more.
      owner->rti->disconnect();
      watcher->rti->disconnect();
   });
}
