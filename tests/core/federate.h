// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// A federate of the tests of the public API: an RTI ambassador, and a federate ambassador that keeps every
// callback for the test to ask for.
#pragma once

#include <condition_variable>
#include <functional>
#include <initializer_list>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <RTI/time/HLAfloat64Interval.h>
#include <RTI/time/HLAfloat64Time.h>
#include <RTI/time/HLAinteger64Interval.h>
#include <RTI/time/HLAinteger64Time.h>

#include "core/federates.h"

namespace tests
{
   // One callback: its name as in the API, and of its arguments those it has.
   struct Event
   {
      std::string name;
      std::wstring text;
      std::wstring secondText;
      ObjectInstanceHandle object;
      ObjectClassHandle objectClass;
      InteractionClassHandle interaction;
      AttributeHandleSet attributes;
      AttributeHandleValueMap values;
      ParameterHandleValueMap parameters;
      std::string tag;
      TransportationTypeHandle transportation;
      FederateHandle federate;
      FederateHandleSet federates;
      // Whether regions, a time and a retraction handle were given at all.
      bool hasRegions = false;
      RegionHandleSet regions;
      std::wstring time;
      std::wstring secondTime;
      OrderType sentOrder = RECEIVE;
      OrderType receivedOrder = RECEIVE;
      bool retractable = false;
      MessageRetractionHandle retraction;
      // The number of an enumerator.
      int reason = -1;
      FederationExecutionInformationVector executions;
      FederationExecutionMemberInformationVector members;
      FederateHandleSaveStatusPairVector saveStatus;
      FederateRestoreStatusVector restoreStatus;
      std::thread::id thread;
   };

   class Events : public NullFederateAmbassador
   {
   public:
      // Called within the callback, after the event was kept.
      std::function<void(Event const&)> react;

      std::vector<Event> all() const;
      std::vector<Event> named(std::string const& name) const;
      // Waits for an event that was not taken yet, and takes it. False after the patience of the tests.
      bool take(std::string const& name, std::function<bool(Event const&)> const& condition,
                std::function<void()> const& evoke, Event& event);

      void connectionLost(std::wstring const& fault) override;
      void reportFederationExecutions(FederationExecutionInformationVector const& report) override;
      void reportFederationExecutionMembers(std::wstring const& federation,
                                            FederationExecutionMemberInformationVector const& report) override;
      void reportFederationExecutionDoesNotExist(std::wstring const& federation) override;
      void synchronizationPointRegistrationSucceeded(std::wstring const& label) override;
      void synchronizationPointRegistrationFailed(std::wstring const& label,
                                                  SynchronizationPointFailureReason reason) override;
      void announceSynchronizationPoint(std::wstring const& label, VariableLengthData const& tag) override;
      void federationSynchronized(std::wstring const& label, FederateHandleSet const& failed) override;
      void initiateFederateSave(std::wstring const& label) override;
      void initiateFederateSave(std::wstring const& label, LogicalTime const& time) override;
      void federationSaved() override;
      void federationNotSaved(SaveFailureReason reason) override;
      void federationSaveStatusResponse(FederateHandleSaveStatusPairVector const& response) override;
      void requestFederationRestoreSucceeded(std::wstring const& label) override;
      void requestFederationRestoreFailed(std::wstring const& label) override;
      void federationRestoreBegun() override;
      void initiateFederateRestore(std::wstring const& label, std::wstring const& federateName,
                                   FederateHandle const& postRestoreFederateHandle) override;
      void federationRestored() override;
      void federationRestoreStatusResponse(FederateRestoreStatusVector const& response) override;
      void objectInstanceNameReservationSucceeded(std::wstring const& name) override;
      void objectInstanceNameReservationFailed(std::wstring const& name) override;
      void discoverObjectInstance(ObjectInstanceHandle const& object, ObjectClassHandle const& objectClass,
                                  std::wstring const& name, FederateHandle const& producer) override;
      void reflectAttributeValues(ObjectInstanceHandle const& object, AttributeHandleValueMap const& values,
                                  VariableLengthData const& tag, TransportationTypeHandle const& transportation,
                                  FederateHandle const& producer, RegionHandleSet const* regions) override;
      void reflectAttributeValues(ObjectInstanceHandle const& object, AttributeHandleValueMap const& values,
                                  VariableLengthData const& tag, TransportationTypeHandle const& transportation,
                                  FederateHandle const& producer, RegionHandleSet const* regions,
                                  LogicalTime const& time, OrderType sentOrder, OrderType receivedOrder,
                                  MessageRetractionHandle const* retraction) override;
      void receiveInteraction(InteractionClassHandle const& interaction, ParameterHandleValueMap const& values,
                              VariableLengthData const& tag, TransportationTypeHandle const& transportation,
                              FederateHandle const& producer, RegionHandleSet const* regions) override;
      void receiveInteraction(InteractionClassHandle const& interaction, ParameterHandleValueMap const& values,
                              VariableLengthData const& tag, TransportationTypeHandle const& transportation,
                              FederateHandle const& producer, RegionHandleSet const* regions,
                              LogicalTime const& time, OrderType sentOrder, OrderType receivedOrder,
                              MessageRetractionHandle const* retraction) override;
      void removeObjectInstance(ObjectInstanceHandle const& object, VariableLengthData const& tag,
                                FederateHandle const& producer) override;
      void provideAttributeValueUpdate(ObjectInstanceHandle const& object, AttributeHandleSet const& attributes,
                                       VariableLengthData const& tag) override;
      void requestRetraction(MessageRetractionHandle const& retraction) override;
      void attributeOwnershipAcquisitionNotification(ObjectInstanceHandle const& object,
                                                     AttributeHandleSet const& attributes,
                                                     VariableLengthData const& tag) override;
      void requestAttributeOwnershipRelease(ObjectInstanceHandle const& object,
                                            AttributeHandleSet const& attributes,
                                            VariableLengthData const& tag) override;
      void informAttributeOwnership(ObjectInstanceHandle const& object, AttributeHandleSet const& attributes,
                                    FederateHandle const& owner) override;
      void attributeIsNotOwned(ObjectInstanceHandle const& object, AttributeHandleSet const& attributes) override;
      void timeRegulationEnabled(LogicalTime const& time) override;
      void timeConstrainedEnabled(LogicalTime const& time) override;
      void flushQueueGrant(LogicalTime const& time, LogicalTime const& optimisticTime) override;
      void timeAdvanceGrant(LogicalTime const& time) override;

   private:
      struct Kept
      {
         Event event;
         bool taken;
      };
      void keep(Event event);

      mutable std::mutex _mutex;
      std::condition_variable _changed;
      std::vector<Kept> _kept;
   };

   class Federate
   {
   public:
      // The events outlive the ambassador, whose destruction ends the callbacks.
      Events events;
      CallbackModel const model;
      std::unique_ptr<RTIambassador> const rti;
      FederateHandle handle;

      Federate(std::unique_ptr<RTIambassador> ambassador, CallbackModel callbackModel);
      ~Federate();

      Event await(std::string const& name);
      Event await(std::string const& name, std::function<bool(Event const&)> const& condition);
      // Delivers what waits, without waiting for more.
      void pump();
   };

   // The names and handles of foms/Fleet.xml.
   struct Fleet
   {
      explicit Fleet(RTIambassador& ambassador);

      ObjectClassHandle vehicle;
      ObjectClassHandle truck;
      AttributeHandle name;
      AttributeHandle position;
      InteractionClassHandle hail;
      ParameterHandle said;
      InteractionClassHandle tick;
      ParameterHandle count;
      DimensionHandle sector;

      // A committed region of the sectors [lower, upper).
      RegionHandle region(unsigned long lower, unsigned long upper) const;

   private:
      RTIambassador& _rti;
   };

   std::vector<CallbackModel> const BOTH_MODELS{HLA_EVOKED, HLA_IMMEDIATE};
}
