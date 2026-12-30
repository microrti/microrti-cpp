// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The RTI ambassador. The core keeps the state of the connection; this class keeps the number of the
// ambassador in the core and the name of the logical time implementation of the latest Join.
//
// Written by hand in ambassador.cpp: what has a state (Connect, Disconnect, Join and Resign Federation
// Execution, Evoke, Enable and Disable Callbacks), the logical times and the decoding of handles. Every other
// service is generated in services.cpp: it writes a request and exchanges it.
//
// Destruction ends the connection. It is allowed inside a callback of the ambassador itself, so nothing here
// may touch `this` once a function of the core that delivers callbacks has returned.
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <RTI/RTIambassador.h>
#include <RTI/RangeBounds.h>
#include <RTI/time/LogicalTime.h>
#include <RTI/time/LogicalTimeFactory.h>
#include <RTI/time/LogicalTimeInterval.h>

#include "core/enums.h"
#include "core/failure.h"
#include "core/wire.h"

namespace microrti
{
   namespace internal
   {
      using namespace rti1516_2025;

      // The response message of a service, with the octets it reads from.
      class Response
      {
      public:
         Response(CoreBuffer octets, Reader message) : _octets(std::move(octets)), _message(message) {}

         // What `read` makes of the message. A message that cannot be read is an RTIinternalError.
         template <class Read>
         auto read(Read read) const -> decltype(read(Reader()))
         {
            try {
               return read(_message);
            } catch (WireError const& error) {
               raiseMalformed(error);
            }
         }

      private:
         CoreBuffer _octets;
         Reader _message;
      };

      class Ambassador final : public RTIambassador
      {
      public:
         // Takes over a number of the core.
         explicit Ambassador(std::int64_t id) : _id(id) {}
         ~Ambassador() override;
         Ambassador(Ambassador const&) = delete;
         Ambassador& operator=(Ambassador const&) = delete;

         // Extensions of the library (see MicroRTI/Ambassador.h).
         void close();
         bool isConnected() const;

         ConfigurationResult connect(FederateAmbassador& federateAmbassador,
            CallbackModel callbackModel) override;
         ConfigurationResult connect(FederateAmbassador& federateAmbassador,
            CallbackModel callbackModel,
            RtiConfiguration const& configuration) override;
         ConfigurationResult connect(FederateAmbassador& federateAmbassador,
            CallbackModel callbackModel, Credentials const& credentials) override;
         ConfigurationResult connect(FederateAmbassador& federateAmbassador,
            CallbackModel callbackModel, RtiConfiguration const& configuration,
            Credentials const& credentials) override;
         void disconnect() override;

         FederateHandle joinFederationExecution(std::wstring const& federateType,
            std::wstring const& federationName, std::vector<std::wstring> const& additionalFomModules) override;
         FederateHandle joinFederationExecution(std::wstring const& federateName,
            std::wstring const& federateType, std::wstring const& federationName,
            std::vector<std::wstring> const& additionalFomModules) override;
         void resignFederationExecution(ResignAction resignAction) override;

         bool evokeCallback(double approximateMinimumTimeInSeconds) override;
         bool evokeMultipleCallbacks(double approximateMinimumTimeInSeconds,
            double approximateMaximumTimeInSeconds) override;
         void enableCallbacks() override;
         void disableCallbacks() override;

         std::unique_ptr<LogicalTimeFactory> getTimeFactory() const override;

         FederateHandle decodeFederateHandle(
            VariableLengthData const& encodedValue) const override;
         ObjectClassHandle decodeObjectClassHandle(
            VariableLengthData const& encodedValue) const override;
         InteractionClassHandle decodeInteractionClassHandle(
            VariableLengthData const& encodedValue) const override;
         ObjectInstanceHandle decodeObjectInstanceHandle(
            VariableLengthData const& encodedValue) const override;
         AttributeHandle decodeAttributeHandle(
            VariableLengthData const& encodedValue) const override;
         ParameterHandle decodeParameterHandle(
            VariableLengthData const& encodedValue) const override;
         DimensionHandle decodeDimensionHandle(
            VariableLengthData const& encodedValue) const override;
         MessageRetractionHandle decodeMessageRetractionHandle(
            VariableLengthData const& encodedValue) const override;
         RegionHandle decodeRegionHandle(
            VariableLengthData const& encodedValue) const override;

#include "core/service_declarations.inc"

      private:
         ConfigurationResult connect(FederateAmbassador& federateAmbassador,
            CallbackModel callbackModel, RtiConfiguration const* configuration,
            Credentials const* credentials, RaisedList raised);
         FederateHandle join(std::wstring const* federateName, std::wstring const& federateType,
            std::wstring const& federationName, std::vector<std::wstring> const& additionalFomModules,
            RaisedList raised);

         // ---- State: that of the core ----

         // 0 not connected, 1 connected, 2 joined.
         std::int32_t state() const;
         bool isJoined() const;
         bool withinCallback() const;
         void refuseWithinCallback(wchar_t const* service) const;
         void requireConnected() const;
         void requireJoined() const;
         // What the RTI refuses during a save or a restore, for a service the library answers itself.
         void requireNoSaveNorRestore(RaisedList raised) const;

         // ---- The exchange of the generated services ----

         // Sends a CallRequest; the response is the alternative `field` of CallResponse. Raises the exceptions of
         // the list, any other as RTIinternalError.
         Response exchange(Writer const& request, int field, RaisedList raised) const;

         // The same for a service that sends values, by the number of its request: the core takes them where they
         // are. The response is empty when it would only say that the RTI has done it.
         Response send(int service, mrti_message const& message, int field, RaisedList raised) const;

         // The exchange of Set Range Bounds, whose request may stand for bounds the protocol cannot carry (see
         // writeRangeBounds): InvalidRangeBound then names the bounds of the federate.
         void exchangeRangeBounds(Writer const& request, int field, RaisedList raised,
            RangeBounds const& bounds) const;

         // ---- Logical times ----

         // The octets of a time for the RTI: none for a time that is none of the federation execution.
         VariableLengthData encoded(LogicalTime const& time) const;
         void writeTime(Writer& request, int field, LogicalTime const& time) const;
         void writeTime(Writer& request, int field, LogicalTimeInterval const& interval) const;
         void readTimeInto(Response const& response, LogicalTime& time) const;
         void readTimeInto(Response const& response, LogicalTimeInterval& interval) const;
         // False, and the time untouched, when the answer is that there is none.
         bool readTimeQueryInto(Response const& response, LogicalTime& time) const;
         // Raises RTIinternalError for a time given to a query, or an interval, that is not of the federation
         // execution.
         void requireTimeOfTheFederation(std::wstring const& implementationName) const;
         // The implementation of the federation execution joined; when not joined, that of the latest one or empty.
         std::wstring timeName() const;
         // The same, or NotConnected or FederateNotExecutionMember.
         std::wstring timeNameOfMember() const;
         std::wstring knownTimeName() const;

         // The number of an enumerator. Another value raises `refusal` once the federate is known to be joined.
         template <class E>
         int checkedNumber(E value, ExceptionId refusal) const
         {
            int const number = numberOf(value);
            if (number < 0) {
               refuseEnumerator(static_cast<long>(value), refusal);
            }
            return number;
         }
         [[noreturn]] void refuseEnumerator(long value, ExceptionId refusal) const;

         template <class H>
         H decodeHandle(VariableLengthData const& encodedValue) const;

         std::int64_t const _id;
         // Held by a Join while it lasts. A Join waits for the answer of the RTI alone, never for a callback, so
         // that any thread may wait for its end.
         mutable std::mutex _joining;
         mutable std::mutex _mutex;
         // The logical time implementation of the latest Join that returned; empty while another one lasts.
         std::wstring _timeName;
      };
   }
}
