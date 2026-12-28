// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include "core/federate.h"

#include <stdexcept>

// The exceptions of the API are no std::exception: a test that ends with one tells its name.
REGISTER_EXCEPTION_TRANSLATOR(rti1516_2025::Exception const& exception)
{
   return tests::narrow(exception.name() + L": " + exception.what()).c_str();
}

namespace tests
{
   namespace
   {
      Event named(char const* name, std::wstring const& text = L"")
      {
         Event event;
         event.name = name;
         event.text = text;
         return event;
      }

      Event about(char const* name, ObjectInstanceHandle const& object, AttributeHandleSet const& attributes)
      {
         Event event = named(name);
         event.object = object;
         event.attributes = attributes;
         return event;
      }

      Event at(char const* name, LogicalTime const& time)
      {
         Event event = named(name);
         event.time = time.toString();
         return event;
      }

      Event message(char const* name, VariableLengthData const& tag, TransportationTypeHandle const& transportation,
                    FederateHandle const& producer, RegionHandleSet const* regions)
      {
         Event event = named(name);
         event.tag = text(tag);
         event.transportation = transportation;
         event.federate = producer;
         event.hasRegions = regions != nullptr;
         if (regions != nullptr) {
            event.regions = *regions;
         }
         return event;
      }

      void order(Event& event, LogicalTime const& time, OrderType sentOrder, OrderType receivedOrder,
                 MessageRetractionHandle const* retraction)
      {
         event.time = time.toString();
         event.sentOrder = sentOrder;
         event.receivedOrder = receivedOrder;
         event.retractable = retraction != nullptr;
         if (retraction != nullptr) {
            event.retraction = *retraction;
         }
      }
   }

   // ---- Events ----

   void Events::keep(Event event)
   {
      event.thread = std::this_thread::get_id();
      {
         std::lock_guard<std::mutex> const lock(_mutex);
         _kept.push_back(Kept{event, false});
      }
      _changed.notify_all();
      if (react) {
         react(event);
      }
   }

   std::vector<Event> Events::all() const
   {
      std::lock_guard<std::mutex> const lock(_mutex);
      std::vector<Event> events;
      for (Kept const& kept : _kept) {
         events.push_back(kept.event);
      }
      return events;
   }

   std::vector<Event> Events::named(std::string const& name) const
   {
      std::vector<Event> events;
      for (Event const& event : all()) {
         if (event.name == name) {
            events.push_back(event);
         }
      }
      return events;
   }

   bool Events::take(std::string const& name, std::function<bool(Event const&)> const& condition,
                     std::function<void()> const& evoke, Event& event)
   {
      auto const deadline = std::chrono::steady_clock::now() + PATIENCE;
      while (true) {
         {
            std::unique_lock<std::mutex> lock(_mutex);
            for (Kept& kept : _kept) {
               if (!kept.taken && kept.event.name == name && (!condition || condition(kept.event))) {
                  kept.taken = true;
                  event = kept.event;
                  return true;
               }
            }
            if (std::chrono::steady_clock::now() > deadline) {
               return false;
            }
            if (!evoke) {
               _changed.wait_for(lock, std::chrono::milliseconds(50));
            }
         }
         if (evoke) {
            evoke();
         }
      }
   }

   void Events::connectionLost(std::wstring const& fault)
   {
      keep(tests::named("connectionLost", fault));
   }

   void Events::reportFederationExecutions(FederationExecutionInformationVector const& report)
   {
      Event event = tests::named("reportFederationExecutions");
      event.executions = report;
      keep(event);
   }

   void Events::reportFederationExecutionMembers(std::wstring const& federation,
                                                 FederationExecutionMemberInformationVector const& report)
   {
      Event event = tests::named("reportFederationExecutionMembers", federation);
      event.members = report;
      keep(event);
   }

   void Events::reportFederationExecutionDoesNotExist(std::wstring const& federation)
   {
      keep(tests::named("reportFederationExecutionDoesNotExist", federation));
   }

   void Events::synchronizationPointRegistrationSucceeded(std::wstring const& label)
   {
      keep(tests::named("synchronizationPointRegistrationSucceeded", label));
   }

   void Events::synchronizationPointRegistrationFailed(std::wstring const& label,
                                                       SynchronizationPointFailureReason reason)
   {
      Event event = tests::named("synchronizationPointRegistrationFailed", label);
      event.reason = reason;
      keep(event);
   }

   void Events::announceSynchronizationPoint(std::wstring const& label, VariableLengthData const& tag)
   {
      Event event = tests::named("announceSynchronizationPoint", label);
      event.tag = tests::text(tag);
      keep(event);
   }

   void Events::federationSynchronized(std::wstring const& label, FederateHandleSet const& failed)
   {
      Event event = tests::named("federationSynchronized", label);
      event.federates = failed;
      keep(event);
   }

   void Events::initiateFederateSave(std::wstring const& label)
   {
      keep(tests::named("initiateFederateSave", label));
   }

   void Events::initiateFederateSave(std::wstring const& label, LogicalTime const& time)
   {
      Event event = at("initiateFederateSave", time);
      event.text = label;
      keep(event);
   }

   void Events::federationSaved()
   {
      keep(tests::named("federationSaved"));
   }

   void Events::federationNotSaved(SaveFailureReason reason)
   {
      Event event = tests::named("federationNotSaved");
      event.reason = reason;
      keep(event);
   }

   void Events::federationSaveStatusResponse(FederateHandleSaveStatusPairVector const& response)
   {
      Event event = tests::named("federationSaveStatusResponse");
      event.saveStatus = response;
      keep(event);
   }

   void Events::requestFederationRestoreSucceeded(std::wstring const& label)
   {
      keep(tests::named("requestFederationRestoreSucceeded", label));
   }

   void Events::requestFederationRestoreFailed(std::wstring const& label)
   {
      keep(tests::named("requestFederationRestoreFailed", label));
   }

   void Events::federationRestoreBegun()
   {
      keep(tests::named("federationRestoreBegun"));
   }

   void Events::initiateFederateRestore(std::wstring const& label, std::wstring const& federateName,
                                        FederateHandle const& postRestoreFederateHandle)
   {
      Event event = tests::named("initiateFederateRestore", label);
      event.secondText = federateName;
      event.federate = postRestoreFederateHandle;
      keep(event);
   }

   void Events::federationRestored()
   {
      keep(tests::named("federationRestored"));
   }

   void Events::federationRestoreStatusResponse(FederateRestoreStatusVector const& response)
   {
      Event event = tests::named("federationRestoreStatusResponse");
      event.restoreStatus = response;
      keep(event);
   }

   void Events::objectInstanceNameReservationSucceeded(std::wstring const& name)
   {
      keep(tests::named("objectInstanceNameReservationSucceeded", name));
   }

   void Events::objectInstanceNameReservationFailed(std::wstring const& name)
   {
      keep(tests::named("objectInstanceNameReservationFailed", name));
   }

   void Events::discoverObjectInstance(ObjectInstanceHandle const& object, ObjectClassHandle const& objectClass,
                                       std::wstring const& name, FederateHandle const& producer)
   {
      Event event = tests::named("discoverObjectInstance", name);
      event.object = object;
      event.objectClass = objectClass;
      event.federate = producer;
      keep(event);
   }

   void Events::reflectAttributeValues(ObjectInstanceHandle const& object, AttributeHandleValueMap const& values,
                                       VariableLengthData const& tag,
                                       TransportationTypeHandle const& transportation,
                                       FederateHandle const& producer, RegionHandleSet const* regions)
   {
      Event event = message("reflectAttributeValues", tag, transportation, producer, regions);
      event.object = object;
      event.values = values;
      keep(event);
   }

   void Events::reflectAttributeValues(ObjectInstanceHandle const& object, AttributeHandleValueMap const& values,
                                       VariableLengthData const& tag,
                                       TransportationTypeHandle const& transportation,
                                       FederateHandle const& producer, RegionHandleSet const* regions,
                                       LogicalTime const& time, OrderType sentOrder, OrderType receivedOrder,
                                       MessageRetractionHandle const* retraction)
   {
      Event event = message("reflectAttributeValues", tag, transportation, producer, regions);
      event.object = object;
      event.values = values;
      order(event, time, sentOrder, receivedOrder, retraction);
      keep(event);
   }

   void Events::receiveInteraction(InteractionClassHandle const& interaction, ParameterHandleValueMap const& values,
                                   VariableLengthData const& tag, TransportationTypeHandle const& transportation,
                                   FederateHandle const& producer, RegionHandleSet const* regions)
   {
      Event event = message("receiveInteraction", tag, transportation, producer, regions);
      event.interaction = interaction;
      event.parameters = values;
      keep(event);
   }

   void Events::receiveInteraction(InteractionClassHandle const& interaction, ParameterHandleValueMap const& values,
                                   VariableLengthData const& tag, TransportationTypeHandle const& transportation,
                                   FederateHandle const& producer, RegionHandleSet const* regions,
                                   LogicalTime const& time, OrderType sentOrder, OrderType receivedOrder,
                                   MessageRetractionHandle const* retraction)
   {
      Event event = message("receiveInteraction", tag, transportation, producer, regions);
      event.interaction = interaction;
      event.parameters = values;
      order(event, time, sentOrder, receivedOrder, retraction);
      keep(event);
   }

   void Events::removeObjectInstance(ObjectInstanceHandle const& object, VariableLengthData const& tag,
                                     FederateHandle const& producer)
   {
      Event event = tests::named("removeObjectInstance");
      event.object = object;
      event.tag = tests::text(tag);
      event.federate = producer;
      keep(event);
   }

   void Events::provideAttributeValueUpdate(ObjectInstanceHandle const& object,
                                            AttributeHandleSet const& attributes, VariableLengthData const& tag)
   {
      Event event = about("provideAttributeValueUpdate", object, attributes);
      event.tag = tests::text(tag);
      keep(event);
   }

   void Events::requestRetraction(MessageRetractionHandle const& retraction)
   {
      Event event = tests::named("requestRetraction");
      event.retraction = retraction;
      keep(event);
   }

   void Events::attributeOwnershipAcquisitionNotification(ObjectInstanceHandle const& object,
                                                          AttributeHandleSet const& attributes,
                                                          VariableLengthData const& tag)
   {
      Event event = about("attributeOwnershipAcquisitionNotification", object, attributes);
      event.tag = tests::text(tag);
      keep(event);
   }

   void Events::requestAttributeOwnershipRelease(ObjectInstanceHandle const& object,
                                                 AttributeHandleSet const& attributes,
                                                 VariableLengthData const& tag)
   {
      Event event = about("requestAttributeOwnershipRelease", object, attributes);
      event.tag = tests::text(tag);
      keep(event);
   }

   void Events::informAttributeOwnership(ObjectInstanceHandle const& object, AttributeHandleSet const& attributes,
                                         FederateHandle const& owner)
   {
      Event event = about("informAttributeOwnership", object, attributes);
      event.federate = owner;
      keep(event);
   }

   void Events::attributeIsNotOwned(ObjectInstanceHandle const& object, AttributeHandleSet const& attributes)
   {
      keep(about("attributeIsNotOwned", object, attributes));
   }

   void Events::timeRegulationEnabled(LogicalTime const& time)
   {
      keep(at("timeRegulationEnabled", time));
   }

   void Events::timeConstrainedEnabled(LogicalTime const& time)
   {
      keep(at("timeConstrainedEnabled", time));
   }

   void Events::flushQueueGrant(LogicalTime const& time, LogicalTime const& optimisticTime)
   {
      Event event = at("flushQueueGrant", time);
      event.secondTime = optimisticTime.toString();
      keep(event);
   }

   void Events::timeAdvanceGrant(LogicalTime const& time)
   {
      keep(at("timeAdvanceGrant", time));
   }

   // ---- Federate ----

   Federate::Federate(std::unique_ptr<RTIambassador> ambassador, CallbackModel callbackModel)
      : model(callbackModel), rti(std::move(ambassador))
   {
   }

   Federate::~Federate() = default;

   Event Federate::await(std::string const& name)
   {
      return await(name, nullptr);
   }

   Event Federate::await(std::string const& name, std::function<bool(Event const&)> const& condition)
   {
      std::function<void()> evoke;
      if (model == HLA_EVOKED) {
         evoke = [this] { rti->evokeCallback(0.05); };
      }
      Event event;
      if (!events.take(name, condition, evoke, event)) {
         std::string seen;
         for (Event const& kept : events.all()) {
            seen += " " + kept.name;
         }
         throw std::runtime_error("no " + name + " arrived; so far:" + seen);
      }
      return event;
   }

   void Federate::pump()
   {
      if (model == HLA_EVOKED) {
         while (rti->evokeCallback(0.0)) {
         }
      }
   }

   // ---- Fleet ----

   Fleet::Fleet(RTIambassador& ambassador)
      : vehicle(ambassador.getObjectClassHandle(L"Vehicle")),
        truck(ambassador.getObjectClassHandle(L"Vehicle.Truck")),
        name(ambassador.getAttributeHandle(vehicle, L"Name")),
        position(ambassador.getAttributeHandle(vehicle, L"Position")),
        hail(ambassador.getInteractionClassHandle(L"Hail")),
        said(ambassador.getParameterHandle(hail, L"Text")),
        tick(ambassador.getInteractionClassHandle(L"Tick")),
        count(ambassador.getParameterHandle(tick, L"Count")),
        sector(ambassador.getDimensionHandle(L"Sector")), _rti(ambassador)
   {
   }

   RegionHandle Fleet::region(unsigned long lower, unsigned long upper) const
   {
      RegionHandle const region = _rti.createRegion(DimensionHandleSet{sector});
      _rti.setRangeBounds(region, sector, RangeBounds(lower, upper));
      _rti.commitRegionModifications(RegionHandleSet{region});
      return region;
   }
}
