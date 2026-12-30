// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include "core/ambassador.h"

#include <exception>

#include <RTI/FederateAmbassador.h>
#include <RTI/RtiConfiguration.h>
#include <RTI/libfedtime/LogicalTimeFactoryFactory.h>

#include "core/codec.h"
#include "core/conveyed_region.h"
#include "core/delivery.h"
#include "core/enums.h"
#include "core/federate_gate.h"
#include "core/fom_modules.h"
#include "core/process_end.h"
#include "foundation/text.h"

namespace microrti
{
   namespace internal
   {
      using namespace rti1516_2025;

      namespace
      {
         wchar_t const INTEGER64_TIME[] = L"HLAinteger64Time";
         wchar_t const FLOAT64_TIME[] = L"HLAfloat64Time";

         // Within a callback of this very ambassador: whatever ends the connection waits for no callback then, and
         // the thread stays in the federate ambassador.
         bool deliversOn(std::int64_t id)
         {
            CoreBuffer failure;
            std::int32_t within = 0;
            std::int32_t const outcome = mrti_within_callback(id, &within, failure.out());
#ifdef _WIN32
            // Refused when the other threads of the process are gone (see threadsAreGone): the service that asks
            // goes no further, and takes no mutex.
            check(outcome, failure);
#endif
            return outcome == MRTI_OK && within != 0;
         }

         mrti_bytes lendOrNothing(bool given, Writer const& message)
         {
            return given ? lend(message.content()) : notGiven();
         }

         // The encoded form of a time or an interval, none when it cannot be encoded: no octets are no time of any
         // implementation. The RTI refuses them with InvalidLogicalTime or InvalidLookahead, or with an exception
         // that has precedence over these (1.6) and depends on a state only the RTI knows.
         template <class T>
         VariableLengthData encodedOrNothing(T const& value)
         {
            try {
               return value.encode();
            } catch (...) {
               return VariableLengthData();
            }
         }

         template <class T>
         void decodeInto(T& value, Octets octets, wchar_t const* what)
         {
            try {
               value.decode(octets.data, octets.size);
            } catch (Exception const& error) {
               throw RTIinternalError(std::wstring(what) + L" of the RTI that " + value.implementationName() +
                                      L" cannot decode: " + error.what());
            }
         }

         [[noreturn]] void refuseTime(std::wstring const& given, std::wstring const& joined)
         {
            throw RTIinternalError(L"the argument is of " + given +
                                   L", the logical times of the federation execution of " + joined);
         }
      }

      // ---- Life ----

      Ambassador::~Ambassador()
      {
#ifdef _WIN32
         if (threadsAreGone()) {
            return;
         }
#endif
         GateLeave const outside(!deliversOn(_id));
         mrti_ambassador_free(_id);
      }

      void Ambassador::close()
      {
#ifdef _WIN32
         if (threadsAreGone()) {
            return;
         }
#endif
         bool const within = withinCallback();
         GateLeave const outside(!within);
         CoreBuffer failure;
         check(mrti_close(_id, failure.out()), failure);
      }

      // ---- State ----

      std::int32_t Ambassador::state() const
      {
         CoreBuffer failure;
         std::int32_t state = 0;
         check(mrti_state(_id, &state, failure.out()), failure);
         return state;
      }

      bool Ambassador::isConnected() const
      {
         return state() != 0;
      }

      bool Ambassador::withinCallback() const
      {
         return deliversOn(_id);
      }

      void Ambassador::refuseWithinCallback(wchar_t const* service) const
      {
         if (withinCallback()) {
            throw CallNotAllowedFromWithinCallback(std::wstring(service) +
                                                   L" cannot be invoked from within a callback");
         }
      }

      void Ambassador::requireConnected() const
      {
         if (!isConnected()) {
            throw NotConnected(L"not connected to an RTI");
         }
      }

      bool Ambassador::isJoined() const
      {
         return state() == 2;
      }

      void Ambassador::requireJoined() const
      {
         std::int32_t const now = state();
         if (now == 0) {
            throw NotConnected(L"not connected to an RTI");
         }
         if (now != 2) {
            throw FederateNotExecutionMember(L"not joined to a federation execution");
         }
      }

      void Ambassador::refuseEnumerator(long value, ExceptionId refusal) const
      {
         requireJoined();
         raise(refusal, L"the argument has the value " + std::to_wstring(value) + L", which is no enumerator");
      }

      // ---- Connect and Disconnect (4.2, 4.3) ----

      ConfigurationResult Ambassador::connect(FederateAmbassador& federateAmbassador, CallbackModel callbackModel)
      {
         static ExceptionId const raised[] = {ExceptionId::Unauthorized, ExceptionId::ConnectionFailed,
            ExceptionId::UnsupportedCallbackModel, ExceptionId::AlreadyConnected,
            ExceptionId::CallNotAllowedFromWithinCallback, ExceptionId::RTIinternalError};
         return connect(federateAmbassador, callbackModel, nullptr, nullptr, raised);
      }

      ConfigurationResult Ambassador::connect(FederateAmbassador& federateAmbassador, CallbackModel callbackModel,
         RtiConfiguration const& configuration)
      {
         static ExceptionId const raised[] = {ExceptionId::Unauthorized, ExceptionId::ConnectionFailed,
            ExceptionId::UnsupportedCallbackModel, ExceptionId::AlreadyConnected,
            ExceptionId::CallNotAllowedFromWithinCallback, ExceptionId::RTIinternalError};
         return connect(federateAmbassador, callbackModel, &configuration, nullptr, raised);
      }

      namespace
      {
         ExceptionId const RAISED_WITH_CREDENTIALS[] = {ExceptionId::Unauthorized, ExceptionId::InvalidCredentials,
            ExceptionId::ConnectionFailed, ExceptionId::UnsupportedCallbackModel, ExceptionId::AlreadyConnected,
            ExceptionId::CallNotAllowedFromWithinCallback, ExceptionId::RTIinternalError};
      }

      ConfigurationResult Ambassador::connect(FederateAmbassador& federateAmbassador, CallbackModel callbackModel,
         Credentials const& credentials)
      {
         return connect(federateAmbassador, callbackModel, nullptr, &credentials, RAISED_WITH_CREDENTIALS);
      }

      ConfigurationResult Ambassador::connect(FederateAmbassador& federateAmbassador, CallbackModel callbackModel,
         RtiConfiguration const& configuration, Credentials const& credentials)
      {
         return connect(federateAmbassador, callbackModel, &configuration, &credentials, RAISED_WITH_CREDENTIALS);
      }

      ConfigurationResult Ambassador::connect(FederateAmbassador& federateAmbassador, CallbackModel callbackModel,
         RtiConfiguration const* configuration, Credentials const* credentials, RaisedList raised)
      {
         refuseWithinCallback(L"Connect");
         if (callbackModel != HLA_IMMEDIATE && callbackModel != HLA_EVOKED) {
            // 4.2.5: Already Connected is listed after Unsupported Callback Model, and has precedence (1.6).
            if (isConnected()) {
               throw AlreadyConnected(L"this RTI ambassador is already connected");
            }
            throw UnsupportedCallbackModel(L"the callback model has the value " +
                                           std::to_wstring(static_cast<long>(callbackModel)) +
                                           L", which is no enumerator");
         }
         Writer settings;
         if (configuration != nullptr) {
            settings.text(1, configuration->configurationName());
            settings.text(2, configuration->rtiAddress());
            settings.text(3, configuration->additionalSettings());
         }
         Writer identity;
         if (credentials != nullptr) {
            identity.text(1, credentials->getType());
            identity.octets(2, octetsOf(credentials->getData()));
         }
         CoreBuffer result;
         {
            // A connection that was lost ends here, after its callback in progress.
            GateLeave const outside;
            CoreBuffer failure;
            mrti_receiver const receiver = newReceiver(_id, federateAmbassador);
            std::int32_t const outcome =
               mrti_connect_receiver(_id, callbackModel == HLA_IMMEDIATE ? MRTI_IMMEDIATE : MRTI_EVOKED, &receiver,
                                     lendOrNothing(configuration != nullptr, settings),
                                     lendOrNothing(credentials != nullptr, identity), result.out(), failure.out());
            if (outcome != MRTI_OK) {
               raise(Failure::of(failure), raised);
            }
         }
         try {
            return readConfigurationResult(Reader(result.octets()));
         } catch (WireError const& error) {
            raiseMalformed(error);
         }
      }

      void Ambassador::disconnect()
      {
         static ExceptionId const raised[] = {ExceptionId::FederateIsExecutionMember,
            ExceptionId::CallNotAllowedFromWithinCallback, ExceptionId::RTIinternalError};
         refuseWithinCallback(L"Disconnect");
         GateLeave const outside;
         CoreBuffer failure;
         check(mrti_disconnect(_id, failure.out()), failure, raised);
      }

      // ---- Join and Resign (4.11, 4.12) ----

      FederateHandle Ambassador::joinFederationExecution(std::wstring const& federateType,
         std::wstring const& federationName, std::vector<std::wstring> const& additionalFomModules)
      {
         static ExceptionId const raised[] = {ExceptionId::CouldNotCreateLogicalTimeFactory,
            ExceptionId::FederationExecutionDoesNotExist, ExceptionId::InconsistentFOM, ExceptionId::InvalidFOM,
            ExceptionId::ErrorReadingFOM, ExceptionId::CouldNotOpenFOM, ExceptionId::SaveInProgress,
            ExceptionId::RestoreInProgress, ExceptionId::FederateAlreadyExecutionMember, ExceptionId::Unauthorized,
            ExceptionId::NotConnected, ExceptionId::CallNotAllowedFromWithinCallback,
            ExceptionId::RTIinternalError};
         return join(nullptr, federateType, federationName, additionalFomModules, raised);
      }

      FederateHandle Ambassador::joinFederationExecution(std::wstring const& federateName,
         std::wstring const& federateType, std::wstring const& federationName,
         std::vector<std::wstring> const& additionalFomModules)
      {
         static ExceptionId const raised[] = {ExceptionId::CouldNotCreateLogicalTimeFactory,
            ExceptionId::FederateNameAlreadyInUse, ExceptionId::FederationExecutionDoesNotExist,
            ExceptionId::InconsistentFOM, ExceptionId::InvalidFOM, ExceptionId::ErrorReadingFOM,
            ExceptionId::CouldNotOpenFOM, ExceptionId::SaveInProgress, ExceptionId::RestoreInProgress,
            ExceptionId::FederateAlreadyExecutionMember, ExceptionId::Unauthorized, ExceptionId::NotConnected,
            ExceptionId::CallNotAllowedFromWithinCallback, ExceptionId::RTIinternalError};
         return join(&federateName, federateType, federationName, additionalFomModules, raised);
      }

      namespace
      {
         // Why the federation library has no factory of this name; empty when it has one.
         std::wstring whyNoTimeFactory(std::wstring const& name)
         {
            std::wstring const none =
               L"the federation execution uses the logical time implementation " + name + L", for which ";
            try {
               if (LogicalTimeFactoryFactory::makeLogicalTimeFactory(name)) {
                  return std::wstring();
               }
               return none + L"the logical time library has no factory";
            } catch (Exception const& error) {
               return none + L"the logical time library failed: " + error.what();
            } catch (std::exception const& error) {
               return none + L"the logical time library failed: " + fromUtf8(error.what());
            } catch (...) {
               // The library may be the federation's own. The join has to be undone whatever it throws.
               return none + L"the logical time library threw something that is no exception class";
            }
         }
      }

      FederateHandle Ambassador::join(std::wstring const* federateName, std::wstring const& federateType,
         std::wstring const& federationName, std::vector<std::wstring> const& additionalFomModules,
         RaisedList raised)
      {
         // Refused before a file is read (12.8).
         refuseWithinCallback(L"Join Federation Execution");
         bool const withModules = !additionalFomModules.empty();
         Writer modules(0);
         if (withModules) {
            requireConnected();
            std::vector<FomModule> const contents = readFomModules(additionalFomModules);
            modules = Writer(sizeOf(contents));
            writeFomModuleSet(modules, contents);
         }
         std::lock_guard<std::mutex> const joining(_joining);
         if (!isJoined()) {
            std::lock_guard<std::mutex> const lock(_mutex);
            _timeName.clear();
         }
         std::string const name = federateName == nullptr ? std::string() : toUtf8(*federateName);
         CoreBuffer result;
         CoreBuffer failure;
         std::int32_t const outcome = mrti_join(_id, federateName == nullptr ? notGiven() : lend(name),
                                                lend(toUtf8(federateType)), lend(toUtf8(federationName)),
                                                lendOrNothing(withModules, modules), result.out(), failure.out());
         if (outcome != MRTI_OK) {
            raise(Failure::of(failure), raised);
         }
         FederateHandle federate;
         std::wstring implementation;
         try {
            Reader reader(result.octets());
            while (int const field = reader.next()) {
               if (field == 1) {
                  federate = readHandle<FederateHandle>(reader.message());
               } else if (field == 2) {
                  implementation = reader.text();
               } else {
                  reader.skip();
               }
            }
         } catch (WireError const& error) {
            raiseMalformed(error);
         }
         if (implementation.empty()) {
            // No RTI should send it (12.13.3.3 b); it can only be the default of 4.5.1 d.
            implementation = FLOAT64_TIME;
         }
         std::wstring const reason = whyNoTimeFactory(implementation);
         if (!reason.empty()) {
            // The RTI considers the federate joined, but this library cannot serve it: undo the join.
            CoreBuffer ignored;
            mrti_resign(_id, numberOf(NO_ACTION), ignored.out());
            throw CouldNotCreateLogicalTimeFactory(reason);
         }
         {
            std::lock_guard<std::mutex> const lock(_mutex);
            _timeName = implementation;
         }
         return federate;
      }

      void Ambassador::resignFederationExecution(ResignAction resignAction)
      {
         static ExceptionId const raised[] = {ExceptionId::InvalidResignAction,
            ExceptionId::OwnershipAcquisitionPending, ExceptionId::FederateOwnsAttributes,
            ExceptionId::FederateNotExecutionMember, ExceptionId::NotConnected,
            ExceptionId::CallNotAllowedFromWithinCallback, ExceptionId::RTIinternalError};
         refuseWithinCallback(L"Resign Federation Execution");
         // 4.12.5: whether attributes are owned or an acquisition is pending (b, c) depends on the action; an
         // action that is none only yields to the state of the federate.
         int const action = checkedNumber(resignAction, ExceptionId::InvalidResignAction);
         CoreBuffer failure;
         check(mrti_resign(_id, action, failure.out()), failure, raised);
      }

      // ---- Callback delivery (10.57 to 10.60) ----

      // The ambassador may end inside a callback of either service: from the call of the core on, only locals.

      bool Ambassador::evokeCallback(double approximateMinimumTimeInSeconds)
      {
         static ExceptionId const raised[] = {ExceptionId::CallNotAllowedFromWithinCallback,
            ExceptionId::RTIinternalError};
         refuseWithinCallback(L"Evoke Callback");
         GateLeave const outside;
         CoreBuffer failure;
         std::int32_t more = 0;
         check(mrti_evoke_callback(_id, approximateMinimumTimeInSeconds, &more, failure.out()), failure, raised);
         return more != 0;
      }

      bool Ambassador::evokeMultipleCallbacks(double approximateMinimumTimeInSeconds,
         double approximateMaximumTimeInSeconds)
      {
         static ExceptionId const raised[] = {ExceptionId::CallNotAllowedFromWithinCallback,
            ExceptionId::RTIinternalError};
         refuseWithinCallback(L"Evoke Multiple Callbacks");
         GateLeave const outside;
         CoreBuffer failure;
         std::int32_t more = 0;
         check(mrti_evoke_multiple_callbacks(_id, approximateMinimumTimeInSeconds, approximateMaximumTimeInSeconds,
                                             &more, failure.out()),
               failure, raised);
         return more != 0;
      }

      void Ambassador::enableCallbacks()
      {
         static ExceptionId const raised[] = {ExceptionId::SaveInProgress, ExceptionId::RestoreInProgress,
            ExceptionId::RTIinternalError};
         CoreBuffer failure;
         check(mrti_enable_callbacks(_id, failure.out()), failure, raised);
      }

      void Ambassador::disableCallbacks()
      {
         static ExceptionId const raised[] = {ExceptionId::SaveInProgress, ExceptionId::RestoreInProgress,
            ExceptionId::RTIinternalError};
         // Waits for the callback in progress on another thread; there is none within a callback of its own.
         GateLeave const outside(!withinCallback());
         CoreBuffer failure;
         check(mrti_disable_callbacks(_id, failure.out()), failure, raised);
      }

      // ---- The exchange of the generated services ----

      namespace
      {
         // The alternative `field` of a CallResponse, or the exception it holds.
         Response responseIn(CoreBuffer octets, int field, RaisedList raised)
         {
            try {
               Reader reader(octets.octets());
               bool found = false;
               Reader message;
               while (int const alternative = reader.next()) {
                  if (alternative == 1) {
                     // ExceptionData (12.13.3.3 i)
                     Failure failure;
                     Reader exception = reader.message();
                     while (int const part = exception.next()) {
                        if (part == 1) {
                           failure.name = toUtf8(exception.text());
                        } else if (part == 2) {
                           failure.details = exception.text();
                        } else {
                           exception.skip();
                        }
                     }
                     if (failure.name.empty()) {
                        failure.name = "RTIinternalError";
                     }
                     raise(failure, raised);
                  } else if (alternative == field) {
                     message = reader.message();
                     found = true;
                  } else {
                     reader.skip();
                  }
               }
               if (!found) {
                  throw WireError("the response of another service");
               }
               return Response(std::move(octets), message);
            } catch (WireError const& error) {
               raiseMalformed(error);
            }
         }
      }

      Response Ambassador::exchange(Writer const& request, int field, RaisedList raised) const
      {
         CoreBuffer octets;
         {
            CoreBuffer failure;
            std::vector<mrti_bytes> const pieces = request.pieces();
            mrti_bytes const whole = pieces.empty() ? lend(request.content()) : notGiven();
            check(mrti_call(_id, pieces.empty() ? &whole : pieces.data(), pieces.empty() ? 1 : pieces.size(),
                            octets.out(), failure.out()),
                  failure, raised);
         }
         return responseIn(std::move(octets), field, raised);
      }

      Response Ambassador::send(int service, mrti_message const& message, int field, RaisedList raised) const
      {
         CoreBuffer octets;
         {
            CoreBuffer failure;
            check(mrti_send(_id, service, &message, octets.out(), failure.out()), failure, raised);
         }
         if (octets.octets().data == nullptr) {
            return Response(std::move(octets), Reader());
         }
         return responseIn(std::move(octets), field, raised);
      }

      void Ambassador::exchangeRangeBounds(Writer const& request, int field, RaisedList raised,
         RangeBounds const& bounds) const
      {
         if (fitsTheProtocol(bounds)) {
            exchange(request, field, raised);
            return;
         }
         try {
            exchange(request, field, raised);
         } catch (InvalidRangeBound const&) {
            // The RTI speaks of the bounds it was sent, not of those of the federate.
         }
         throw InvalidRangeBound(describe(bounds) + L" exceeds what the Federate Protocol carries");
      }

      void Ambassador::requireNoSaveNorRestore(RaisedList raised) const
      {
         requireJoined();
         // Query Logical Time (8.18) raises exactly these exceptions and changes nothing; its answer is not read.
         // The service of the federate itself, given a region the RTI does not know, would be a failure in the
         // reports of the Management Object Model.
         Writer request;
         request.end(request.begin(101));
         exchange(request, 102, raised);
      }

      // ---- Logical times ----

      std::wstring Ambassador::knownTimeName() const
      {
         std::lock_guard<std::mutex> const lock(_mutex);
         return _timeName;
      }

      std::wstring Ambassador::timeName() const
      {
         std::wstring name = knownTimeName();
         if (name.empty()) {
            // In a callback, on another thread than the one whose Join is returning.
            name = timeNameOfCallback(_id);
         }
         if (name.empty() && isJoined()) {
            // The core has the answer of the RTI to a Join that has yet to look at it, on another thread.
            std::lock_guard<std::mutex> const joining(_joining);
            name = knownTimeName();
         }
         return name;
      }

      // Before a time is sent: the RTI would refuse the service for the same reason, which has precedence over what
      // it may say of the time (1.6). After an answer: the federate resigned on another thread.
      std::wstring Ambassador::timeNameOfMember() const
      {
         requireJoined();
         std::wstring const name = timeName();
         if (name.empty()) {
            throw FederateNotExecutionMember(L"the federate resigned, or its Join failed, on another thread");
         }
         return name;
      }

      namespace
      {
         // The octets of a time of another implementation may well be those of a time of this one, which the RTI
         // cannot see. An implementation of the federation's own (4.1.5) may name its classes as it likes: only
         // the two of the standard are known not to be its.
         bool isOf(std::wstring const& federation, std::wstring const& implementationName)
         {
            if (federation == implementationName) {
               return true;
            }
            bool const standard = federation == INTEGER64_TIME || federation == FLOAT64_TIME;
            return !standard && implementationName != INTEGER64_TIME && implementationName != FLOAT64_TIME;
         }
      }

      void Ambassador::requireTimeOfTheFederation(std::wstring const& implementationName) const
      {
         std::wstring const name = timeNameOfMember();
         if (!isOf(name, implementationName)) {
            refuseTime(implementationName, name);
         }
      }

      VariableLengthData Ambassador::encoded(LogicalTime const& time) const
      {
         return isOf(timeNameOfMember(), time.implementationName()) ? encodedOrNothing(time) : VariableLengthData();
      }

      void Ambassador::writeTime(Writer& request, int field, LogicalTime const& time) const
      {
         VariableLengthData const octets = encoded(time);
         writeData(request, field, octetsOf(octets));
      }

      void Ambassador::writeTime(Writer& request, int field, LogicalTimeInterval const& interval) const
      {
         VariableLengthData const octets =
            isOf(timeNameOfMember(), interval.implementationName()) ? encodedOrNothing(interval)
                                                                     : VariableLengthData();
         writeData(request, field, octetsOf(octets));
      }

      void Ambassador::readTimeInto(Response const& response, LogicalTime& time) const
      {
         Octets const octets = response.read([](Reader r) { return readData(resultMessage(r)); });
         requireTimeOfTheFederation(time.implementationName());
         decodeInto(time, octets, L"a logical time");
      }

      void Ambassador::readTimeInto(Response const& response, LogicalTimeInterval& interval) const
      {
         Octets const octets = response.read([](Reader r) { return readData(resultMessage(r)); });
         requireTimeOfTheFederation(interval.implementationName());
         decodeInto(interval, octets, L"an interval");
      }

      bool Ambassador::readTimeQueryInto(Response const& response, LogicalTime& time) const
      {
         Octets octets;
         if (!response.read([&octets](Reader r) { return readTimeQuery(resultMessage(r), octets); })) {
            return false;
         }
         requireTimeOfTheFederation(time.implementationName());
         decodeInto(time, octets, L"a logical time");
         return true;
      }

      std::unique_ptr<LogicalTimeFactory> Ambassador::getTimeFactory() const
      {
         std::wstring const name = timeNameOfMember();
         std::unique_ptr<LogicalTimeFactory> factory(LogicalTimeFactoryFactory::makeLogicalTimeFactory(name));
         if (!factory) {
            // Join found one.
            throw RTIinternalError(L"the logical time library has no factory for " + name + L" any more");
         }
         return factory;
      }

      // ---- Decoding of handles (12.12.2) ----

      template <class H>
      H Ambassador::decodeHandle(VariableLengthData const& encodedValue) const
      {
         requireJoined();
         Octets const octets = octetsOf(encodedValue);
         if (octets.size == 0) {
            throw CouldNotDecode(L"no octets are no handle");
         }
         return makeHandle<H>(octets);
      }

#define MICRORTI_DECODE_HANDLE(Kind)                                                        \
   Kind Ambassador::decode##Kind(VariableLengthData const& encodedValue) const              \
   {                                                                                        \
      return decodeHandle<Kind>(encodedValue);                                              \
   }
      MICRORTI_DECODE_HANDLE(FederateHandle)
      MICRORTI_DECODE_HANDLE(ObjectClassHandle)
      MICRORTI_DECODE_HANDLE(InteractionClassHandle)
      MICRORTI_DECODE_HANDLE(ObjectInstanceHandle)
      MICRORTI_DECODE_HANDLE(AttributeHandle)
      MICRORTI_DECODE_HANDLE(ParameterHandle)
      MICRORTI_DECODE_HANDLE(DimensionHandle)
      MICRORTI_DECODE_HANDLE(MessageRetractionHandle)
#undef MICRORTI_DECODE_HANDLE

      RegionHandle Ambassador::decodeRegionHandle(VariableLengthData const& encodedValue) const
      {
         RegionHandle const region = decodeHandle<RegionHandle>(encodedValue);
         if (isConveyedRegion(octetsOf(region))) {
            // The library made its octets and reads them itself: they must be whole.
            conveyedRanges(octetsOf(region));
         }
         return region;
      }
   }
}
