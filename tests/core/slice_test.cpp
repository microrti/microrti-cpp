// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// Two federates on the RTI inside the process, through the standard API alone.

#include "core/federates.h"

using namespace tests;

namespace
{
   struct Received
   {
      InteractionClassHandle interactionClass;
      ParameterHandleValueMap values;
      std::string tag;
      FederateHandle producer;
   };

   class Listener : public NullFederateAmbassador
   {
   public:
      std::vector<Received> interactions;

      void receiveInteraction(InteractionClassHandle const& interactionClass,
                              ParameterHandleValueMap const& parameterValues,
                              VariableLengthData const& userSuppliedTag, TransportationTypeHandle const&,
                              FederateHandle const& producingFederate, RegionHandleSet const*) override
      {
         interactions.push_back(
            Received{interactionClass, parameterValues, text(userSuppliedTag), producingFederate});
      }
   };
}

TEST_CASE("two federates exchange an interaction on the embedded RTI")
{
   std::wstring const federation = uniqueName(L"slice");
   Listener alice;
   Listener bob;
   std::unique_ptr<RTIambassador> const first = makeAmbassador();
   std::unique_ptr<RTIambassador> const second = makeAmbassador();

   CHECK(first->connect(alice, HLA_EVOKED, embedded()).addressUsed);
   CHECK(second->connect(bob, HLA_EVOKED, embedded()).addressUsed);
   first->createFederationExecution(federation, fom("Fleet.xml"));
   CHECK_THROWS_AS(second->createFederationExecution(federation, fom("Fleet.xml")),
                   FederationExecutionAlreadyExists);
   FederateHandle const aliceHandle = first->joinFederationExecution(L"Alice", L"sender", federation);
   FederateHandle const bobHandle = second->joinFederationExecution(L"receiver", federation);
   CHECK(aliceHandle.isValid());
   CHECK(aliceHandle != bobHandle);

   InteractionClassHandle const hail = first->getInteractionClassHandle(L"Hail");
   CHECK(hail == second->getInteractionClassHandle(L"HLAinteractionRoot.Hail"));
   ParameterHandle const sender = first->getParameterHandle(hail, L"Sender");
   ParameterHandle const said = first->getParameterHandle(hail, L"Text");
   first->publishInteractionClass(hail);
   second->subscribeInteractionClass(hail);

   ParameterHandleValueMap values;
   values[sender] = data("Alice");
   values[said] = data(std::string("a\0b", 3));
   first->sendInteraction(hail, values, data("greeting"));
   REQUIRE(evokeUntil({second.get()}, [&] { return !bob.interactions.empty(); }));

   Received const& received = bob.interactions.front();
   CHECK(received.interactionClass == hail);
   CHECK(received.values.size() == 2);
   CHECK(text(received.values.at(sender)) == "Alice");
   CHECK(text(received.values.at(said)) == std::string("a\0b", 3));
   CHECK(received.tag == "greeting");
   CHECK(received.producer == aliceHandle);
   CHECK(alice.interactions.empty());

   CHECK_THROWS_AS(first->disconnect(), FederateIsExecutionMember);
   first->resignFederationExecution(NO_ACTION);
   CHECK_THROWS_AS(first->destroyFederationExecution(federation), FederatesCurrentlyJoined);
   second->resignFederationExecution(NO_ACTION);
   first->destroyFederationExecution(federation);
   CHECK_THROWS_AS(first->destroyFederationExecution(federation), FederationExecutionDoesNotExist);
   first->disconnect();
   second->disconnect();
   CHECK_THROWS_AS(first->getInteractionClassHandle(L"Hail"), NotConnected);
}
