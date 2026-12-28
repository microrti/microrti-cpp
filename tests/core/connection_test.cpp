// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The services written by hand on the scripted link: Connect, Disconnect, Join and Resign Federation Execution,
// the logical times and the decoding of handles.

#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include <MicroRTI/EmbeddedRti.h>
#include <RTI/NullFederateAmbassador.h>
#include <RTI/RtiConfiguration.h>
#include <RTI/auth/HLAplainTextPassword.h>
#include <RTI/time/HLAfloat64Interval.h>
#include <RTI/time/HLAfloat64Time.h>

#include "core/conveyed_region.h"
#include "core/mock.h"
#include "core/samples.h"
#include "doctest.h"
#include "foundation/exception_names.h"

#if defined(__has_feature)
#if __has_feature(undefined_behavior_sanitizer) || __has_feature(address_sanitizer)
#define MICRORTI_UNDEFINED_BEHAVIOR_CHECKED
#endif
#endif
#ifdef __SANITIZE_ADDRESS__
#define MICRORTI_UNDEFINED_BEHAVIOR_CHECKED
#endif

using namespace tests;
using microrti::internal::toUtf8;

namespace
{
   std::string raisedBy(std::function<void()> const& call)
   {
      try {
         call();
      } catch (Exception const& exception) {
         return toUtf8(exception.name());
      }
      return "nothing";
   }

   std::vector<std::string> const& exceptionNames()
   {
      static std::vector<std::string> const names = {
#define NAME_OF(Name) #Name,
         MICRORTI_EXCEPTIONS(NAME_OF)
#undef NAME_OF
      };
      return names;
   }

   // The exceptions a service documents are raised as they are, any other as RTIinternalError. `prepared` gives
   // an ambassador ready for the call; its next request is answered with the exception.
   void checkExceptions(std::set<std::string> const& documented, std::function<void(Mock&)> const& prepare,
                        std::function<void(Mock&)> const& call)
   {
      for (std::string const& name : exceptionNames()) {
         CAPTURE(name);
         Mock mock;
         prepare(mock);
         mock.replyException(name, "why");
         CHECK(raisedBy([&] { call(mock); }) == (documented.count(name) != 0 ? name : "RTIinternalError"));
      }
   }

   std::string joinResult(std::string const& timeName)
   {
      return onTheWire(1, onTheWire(1, onTheWire(1, "federate")) + onTheWire(2, timeName));
   }
}

TEST_CASE("the four forms of Connect")
{
   NullFederateAmbassador federate;
   RtiConfiguration const configuration = RtiConfiguration::createConfiguration()
                                             .withConfigurationName(L"name")
                                             .withRtiAddress(L"address")
                                             .withAdditionalSettings(L"settings \u00E9");
   HLAplainTextPassword const credentials(L"secret");
   std::string const configurationText =
      "{configurationName: \"name\", rtiAddress: \"address\", additionalSettings: \"settings \xC3\xA9\"}";
   std::string const credentialsText =
      "{type: \"HLAplainTextPassword\", data: " + say(credentials.getData()) + "}";
   std::map<std::string, std::string> const model = {{"callbackModel", "EVOKED"}};

   struct Form
   {
      std::function<ConfigurationResult(RTIambassador&)> connect;
      std::string request;
      std::map<std::string, std::string> fields;
   };
   std::vector<Form> const forms = {
      {[&](RTIambassador& rti) { return rti.connect(federate, HLA_EVOKED); }, "ConnectRequest", {}},
      {[&](RTIambassador& rti) { return rti.connect(federate, HLA_EVOKED, configuration); },
       "ConnectWithConfigurationRequest", {{"rtiConfiguration", configurationText}}},
      {[&](RTIambassador& rti) { return rti.connect(federate, HLA_EVOKED, credentials); },
       "ConnectWithCredentialsRequest", {{"credentials", credentialsText}}},
      {[&](RTIambassador& rti) { return rti.connect(federate, HLA_EVOKED, configuration, credentials); },
       "ConnectWithConfigurationAndCredentialsRequest",
       {{"rtiConfiguration", configurationText}, {"credentials", credentialsText}}}};
   for (Form const& form : forms) {
      CAPTURE(form.request);
      Mock mock;
      std::string const response = form.request.substr(0, form.request.size() - 7) + "Response";
      mock.reply(response, onTheWire(1, onTheWire(1, 1ULL) + onTheWire(2, 1ULL) + onTheWire(3, 2ULL) +
                                           onTheWire(4, "applied \xC3\xA9")));
      ConfigurationResult const result = form.connect(mock.rti());
      CHECK(result.configurationUsed);
      CHECK(result.addressUsed);
      CHECK(result.additionalSettingsResult == SETTINGS_APPLIED);
      CHECK(result.message == L"applied \u00E9");
      std::vector<Mock::Request> const requests = mock.requests();
      REQUIRE(requests.size() == 1);
      CHECK(requests[0].type == form.request);
      std::map<std::string, std::string> const sent =
         Schema::get().showFields(requests[0].type, requests[0].content);
      CHECK(sent == form.fields);
      CHECK(raisedBy([&] { form.connect(mock.rti()); }) == "AlreadyConnected");
      CHECK_NOTHROW(mock.rti().disconnect());
   }
}

TEST_CASE("the exceptions of Connect and Disconnect")
{
   NullFederateAmbassador federate;
   RtiConfiguration const configuration = RtiConfiguration::createConfiguration();
   HLAplainTextPassword const credentials(L"secret");
   std::set<std::string> documented = {"Unauthorized", "ConnectionFailed", "UnsupportedCallbackModel",
                                       "AlreadyConnected", "CallNotAllowedFromWithinCallback", "RTIinternalError"};
   auto const nothing = [](Mock&) {};
   checkExceptions(documented, nothing, [&](Mock& mock) { mock.rti().connect(federate, HLA_EVOKED); });
   checkExceptions(documented, nothing,
                   [&](Mock& mock) { mock.rti().connect(federate, HLA_IMMEDIATE, configuration); });
   documented.insert("InvalidCredentials");
   checkExceptions(documented, nothing,
                   [&](Mock& mock) { mock.rti().connect(federate, HLA_EVOKED, credentials); });
   checkExceptions(documented, nothing,
                   [&](Mock& mock) { mock.rti().connect(federate, HLA_EVOKED, configuration, credentials); });

   Mock mock;
#ifndef MICRORTI_UNDEFINED_BEHAVIOR_CHECKED
   // No program has a CallbackModel of another value without an undefined conversion; compilers let it through, and
   // the library does not take it for one of the two models.
   CallbackModel const none = static_cast<CallbackModel>(2);
   CHECK(raisedBy([&] { mock.rti().connect(federate, none); }) == "UnsupportedCallbackModel");
   mock.connect(federate);
   CHECK(raisedBy([&] { mock.rti().connect(federate, none); }) == "AlreadyConnected");
#else
   mock.connect(federate);
#endif
   mock.join();
   mock.replyException("FederateIsExecutionMember", "why");
   CHECK(raisedBy([&] { mock.rti().disconnect(); }) == "FederateIsExecutionMember");
   // Still joined, with its logical times.
   CHECK(mock.rti().getTimeFactory()->getName() == L"HLAinteger64Time");
   mock.rti().resignFederationExecution(NO_ACTION);
   CHECK(raisedBy([&] { mock.rti().disconnect(); }) == "nothing");
}

TEST_CASE("the forms of Join Federation Execution")
{
   NullFederateAmbassador federate;
   std::vector<std::wstring> const none;
   std::vector<std::wstring> const modules = sampleModules(3);
   std::map<std::string, std::string> const base = {{"federateType", "\"type \xC3\xA9\""},
                                                    {"federationName", "\"federation\""}};
   struct Form
   {
      std::function<FederateHandle(RTIambassador&)> join;
      std::string request;
      bool named;
      bool withModules;
   };
   std::vector<Form> const forms = {
      {[&](RTIambassador& rti) { return rti.joinFederationExecution(L"type \u00E9", L"federation", none); },
       "JoinFederationExecutionRequest", false, false},
      {[&](RTIambassador& rti) { return rti.joinFederationExecution(L"type \u00E9", L"federation", modules); },
       "JoinFederationExecutionWithModulesRequest", false, true},
      {[&](RTIambassador& rti) {
          return rti.joinFederationExecution(L"me", L"type \u00E9", L"federation", none);
       },
       "JoinFederationExecutionWithNameRequest", true, false},
      {[&](RTIambassador& rti) {
          return rti.joinFederationExecution(L"me", L"type \u00E9", L"federation", modules);
       },
       "JoinFederationExecutionWithNameAndModulesRequest", true, true}};
   for (Form const& form : forms) {
      CAPTURE(form.request);
      Mock mock;
      mock.connect(federate);
      mock.requests();
      std::string const response = form.request.substr(0, form.request.size() - 7) + "Response";
      mock.reply(response, joinResult("HLAinteger64Time"));
      FederateHandle const joined = form.join(mock.rti());
      CHECK(say(joined) == "{data: " + hex("federate") + "}");
      std::vector<Mock::Request> const requests = mock.requests();
      REQUIRE(requests.size() == 1);
      CHECK(requests[0].type == form.request);
      std::map<std::string, std::string> expected = base;
      if (form.named) {
         expected["federateName"] = "\"me\"";
      }
      if (form.withModules) {
         expected["additionalFomModules"] = inMessage(modules).text;
      }
      CHECK(Schema::get().showFields(requests[0].type, requests[0].content) == expected);
      mock.replyException("FederateAlreadyExecutionMember", "why");
      CHECK(raisedBy([&] { form.join(mock.rti()); }) == "FederateAlreadyExecutionMember");
      CHECK(mock.rti().getTimeFactory()->getName() == L"HLAinteger64Time");
   }
}

TEST_CASE("the exceptions of Join and Resign Federation Execution")
{
   NullFederateAmbassador federate;
   std::set<std::string> documented = {"CouldNotCreateLogicalTimeFactory", "FederationExecutionDoesNotExist",
                                       "InconsistentFOM", "InvalidFOM", "ErrorReadingFOM", "CouldNotOpenFOM",
                                       "SaveInProgress", "RestoreInProgress", "FederateAlreadyExecutionMember",
                                       "Unauthorized", "NotConnected", "CallNotAllowedFromWithinCallback",
                                       "RTIinternalError"};
   auto const connected = [&](Mock& mock) { mock.connect(federate); };
   checkExceptions(documented, connected,
                   [](Mock& mock) { mock.rti().joinFederationExecution(L"type", L"federation"); });
   documented.insert("FederateNameAlreadyInUse");
   checkExceptions(documented, connected,
                   [](Mock& mock) { mock.rti().joinFederationExecution(L"name", L"type", L"federation"); });
   checkExceptions({"InvalidResignAction", "OwnershipAcquisitionPending", "FederateOwnsAttributes",
                    "FederateNotExecutionMember", "NotConnected", "CallNotAllowedFromWithinCallback",
                    "RTIinternalError"},
                   [&](Mock& mock) {
                      mock.connect(federate);
                      mock.join();
                   },
                   [](Mock& mock) { mock.rti().resignFederationExecution(NO_ACTION); });

   Mock mock;
   std::vector<std::wstring> const missing = {L"/no/such/file.xml"};
   ResignAction const none = static_cast<ResignAction>(6);
   auto const& join = [&] { mock.rti().joinFederationExecution(L"type", L"federation", missing); };
   auto const& resign = [&] { mock.rti().resignFederationExecution(none); };
   CHECK(raisedBy(join) == "NotConnected");
   CHECK(raisedBy(resign) == "NotConnected");
   mock.connect(federate);
   CHECK(raisedBy(join) == "CouldNotOpenFOM");
   CHECK(raisedBy(resign) == "FederateNotExecutionMember");
   mock.join();
   CHECK(raisedBy(resign) == "InvalidResignAction");
}

TEST_CASE("every resign action is sent as itself")
{
   NullFederateAmbassador federate;
   for (Enumerator const& action : enumerators(ResignAction())) {
      CAPTURE(action.name);
      Mock mock;
      mock.connect(federate);
      mock.join();
      mock.rti().resignFederationExecution(static_cast<ResignAction>(action.value));
      std::vector<Mock::Request> const requests = mock.requests();
      REQUIRE(requests.size() == 1);
      CHECK(Schema::get().showFields(requests[0].type, requests[0].content) ==
            std::map<std::string, std::string>{{"resignAction", action.name}});
   }
}

TEST_CASE("a federation execution with logical times nobody knows is left again")
{
   // The last three make the logical time library throw (see time_library.cpp).
   std::map<std::string, std::wstring> const reasons = {
      {"NoSuchTime", L"has no factory"},
      {"ThrowsOfTheApi", L"failed: of the API"},
      {"ThrowsStandard", L"failed: standard"},
      {"ThrowsNumber", L"threw something that is no exception class"},
   };
   for (auto const& reason : reasons) {
      CAPTURE(reason.first);
      NullFederateAmbassador federate;
      Mock mock;
      mock.connect(federate);
      mock.requests();
      mock.reply("JoinFederationExecutionResponse", joinResult(reason.first));
      try {
         mock.rti().joinFederationExecution(L"type", L"federation");
         FAIL("joined");
      } catch (CouldNotCreateLogicalTimeFactory const& exception) {
         CHECK(toUtf8(exception.what()).find(reason.first) != std::string::npos);
         CHECK(exception.what().find(reason.second) != std::wstring::npos);
      }
      std::vector<Mock::Request> const requests = mock.requests();
      REQUIRE(requests.size() == 2);
      CHECK(requests[1].type == "ResignFederationExecutionRequest");
      CHECK(Schema::get().show(requests[1].type, requests[1].content) == "{resignAction: NO_ACTION}");
      CHECK(raisedBy([&] { mock.rti().getTimeFactory(); }) == "FederateNotExecutionMember");
      CHECK_NOTHROW(mock.join());
   }
}

TEST_CASE("the time factory is that of the federation execution")
{
   NullFederateAmbassador federate;
   Mock mock;
   CHECK(raisedBy([&] { mock.rti().getTimeFactory(); }) == "NotConnected");
   mock.connect(federate);
   CHECK(raisedBy([&] { mock.rti().getTimeFactory(); }) == "FederateNotExecutionMember");
   for (std::wstring const& name : {std::wstring(L"HLAinteger64Time"), std::wstring(L"HLAfloat64Time")}) {
      mock.join(name);
      CHECK(mock.rti().getTimeFactory()->getName() == name);
      mock.rti().resignFederationExecution(NO_ACTION);
   }
   // Not a name an RTI may send, and then the default of 4.5.1 d.
   mock.join(L"");
   CHECK(mock.rti().getTimeFactory()->getName() == L"HLAfloat64Time");
}

TEST_CASE("a time or an interval of another implementation is not sent for one of this")
{
   NullFederateAmbassador federate;
   Mock mock;
   mock.connect(federate);
   mock.join(L"HLAinteger64Time");
   // The RTI is asked all the same, with a time that is none: it may have a better reason to refuse.
   mock.rti().timeAdvanceRequest(HLAfloat64Time(1.0));
   mock.rti().enableTimeRegulation(HLAfloat64Interval(1.0));
   mock.rti().timeAdvanceRequest(HLAinteger64Time(1));
   std::vector<Mock::Request> const requests = mock.requests();
   REQUIRE(requests.size() == 3);
   CHECK(Schema::get().show(requests[0].type, requests[0].content) == "{time: {data: #}}");
   CHECK(Schema::get().show(requests[1].type, requests[1].content) == "{lookahead: {data: #}}");
   CHECK(Schema::get().show(requests[2].type, requests[2].content) == "{time: {data: #0000000000000001}}");

   // Nor is a time of the RTI put into one of another implementation.
   HLAfloat64Time time(3.0);
   HLAfloat64Interval interval(3.0);
   std::string const answer = onTheWire(1, onTheWire(1, std::string("\0\0\0\0\0\0\0\x05", 8)));
   mock.reply("QueryLogicalTimeResponse", answer);
   CHECK(raisedBy([&] { mock.rti().queryLogicalTime(time); }) == "RTIinternalError");
   mock.reply("QueryLookaheadResponse", answer);
   CHECK(raisedBy([&] { mock.rti().queryLookahead(interval); }) == "RTIinternalError");
   mock.reply("QueryGALTResponse", onTheWire(1, onTheWire(1, 1ULL) + onTheWire(2, onTheWire(1, "12345678"))));
   CHECK(raisedBy([&] { mock.rti().queryGALT(time); }) == "RTIinternalError");
   CHECK(time == HLAfloat64Time(3.0));
   CHECK(interval == HLAfloat64Interval(3.0));
}

namespace
{
   template <class H>
   void checkDecode(H (RTIambassador::*decode)(VariableLengthData const&) const)
   {
      NullFederateAmbassador federate;
      Mock mock;
      H const handle = sample<H>(1);
      VariableLengthData const octets = handle.encode();
      CHECK(raisedBy([&] { (mock.rti().*decode)(octets); }) == "NotConnected");
      mock.connect(federate);
      CHECK(raisedBy([&] { (mock.rti().*decode)(VariableLengthData()); }) == "FederateNotExecutionMember");
      mock.join();
      CHECK((mock.rti().*decode)(octets) == handle);
      CHECK(raisedBy([&] { (mock.rti().*decode)(VariableLengthData()); }) == "CouldNotDecode");
   }
}

TEST_CASE("handles are decoded for a joined federate")
{
   checkDecode(&RTIambassador::decodeFederateHandle);
   checkDecode(&RTIambassador::decodeObjectClassHandle);
   checkDecode(&RTIambassador::decodeInteractionClassHandle);
   checkDecode(&RTIambassador::decodeObjectInstanceHandle);
   checkDecode(&RTIambassador::decodeAttributeHandle);
   checkDecode(&RTIambassador::decodeParameterHandle);
   checkDecode(&RTIambassador::decodeDimensionHandle);
   checkDecode(&RTIambassador::decodeMessageRetractionHandle);
   checkDecode(&RTIambassador::decodeRegionHandle);
}

TEST_CASE("the services that read a conveyed region answer without the RTI")
{
   using namespace microrti::internal;
   NullFederateAmbassador federate;
   DimensionHandle const x = sample<DimensionHandle>(1);
   DimensionHandle const y = sample<DimensionHandle>(2);
   ConveyedRanges ranges;
   ranges[x] = RangeBounds(3, 9);
   RegionHandle const region = makeConveyedRegion(ranges);
   Mock mock;
   CHECK(raisedBy([&] { mock.rti().getDimensionHandleSet(region); }) == "NotConnected");
   mock.connect(federate);
   CHECK(raisedBy([&] { mock.rti().getRangeBounds(region, x); }) == "FederateNotExecutionMember");
   mock.join();
   CHECK(mock.rti().getDimensionHandleSet(region) == DimensionHandleSet{x});
   CHECK(mock.rti().getRangeBounds(region, x).getUpperBound() == 9);
   CHECK(raisedBy([&] { mock.rti().getRangeBounds(region, y); }) == "RegionDoesNotContainSpecifiedDimension");
   // The RTI only says whether a save or a restore is in progress.
   for (Mock::Request const& request : mock.requests()) {
      CHECK(request.type == "QueryLogicalTimeRequest");
   }
   for (std::string const& name : {std::string("SaveInProgress"), std::string("RestoreInProgress")}) {
      mock.replyException(name, "why");
      CHECK(raisedBy([&] { mock.rti().getDimensionHandleSet(region); }) == name);
      mock.replyException(name, "why");
      CHECK(raisedBy([&] { mock.rti().getRangeBounds(region, x); }) == name);
   }
   mock.requests();
   // It survives a trip through octets; octets that only begin like one do not.
   VariableLengthData const octets = region.encode();
   CHECK(mock.rti().decodeRegionHandle(octets) == region);
   CHECK(raisedBy([&] { mock.rti().decodeRegionHandle(VariableLengthData(octets.data(), octets.size() - 1)); }) ==
         "CouldNotDecode");
   // Any other service sends it as it is.
   mock.replyException("InvalidRegion", "whose");
   CHECK(raisedBy([&] { mock.rti().deleteRegion(region); }) == "InvalidRegion");
   REQUIRE(mock.requests().size() == 1);
}

TEST_CASE("range bounds the Federate Protocol cannot carry are invalid")
{
   if (sizeof(unsigned long) == 4) {
      return;
   }
   NullFederateAmbassador federate;
   Mock mock;
   mock.connect(federate);
   mock.join();
   RangeBounds const bounds(0, static_cast<unsigned long>(0x100000000ULL));
   auto const& set = [&] {
      mock.rti().setRangeBounds(sample<RegionHandle>(1), sample<DimensionHandle>(2), bounds);
   };
   // Refused by the RTI, and accepted by an RTI that does not look.
   for (bool const refuses : {true, false}) {
      CAPTURE(refuses);
      if (refuses) {
         mock.replyException("InvalidRangeBound", "4294967295 to 0");
      }
      try {
         set();
         FAIL("accepted");
      } catch (InvalidRangeBound const& exception) {
         CHECK(exception.what().find(L"[0, 4294967296)") != std::wstring::npos);
      }
   }
   // Any other exception has precedence.
   mock.replyException("RegionNotCreatedByThisFederate", "whose");
   CHECK(raisedBy(set) == "RegionNotCreatedByThisFederate");
}

TEST_CASE("an EmbeddedRti lets go of its number in the core once, whatever became of the object")
{
   std::int64_t const before = mrti_live_embedded();
   std::int64_t const ambassadors = mrti_live_ambassadors();
   {
      microrti::EmbeddedRti first;
      microrti::EmbeddedRti second;
      CHECK(mrti_live_embedded() == before + 2);
      microrti::EmbeddedRti moved(std::move(first));
      CHECK(mrti_live_embedded() == before + 2);
      moved = std::move(second);
      CHECK(mrti_live_embedded() == before + 1);
      microrti::EmbeddedRti& same = moved;
      moved = std::move(same);
      CHECK(mrti_live_embedded() == before + 1);
      std::unique_ptr<RTIambassador> const rti = moved.createRTIambassador();
      CHECK(mrti_live_ambassadors() == ambassadors + 1);
   }
   CHECK(mrti_live_embedded() == before);
   CHECK(mrti_live_ambassadors() == ambassadors);
}
