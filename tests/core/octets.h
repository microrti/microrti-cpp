// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// Whose octets are whose: what a federate may do with the values it sends and with those it receives.
#pragma once

#include <functional>

#include "core/federates.h"

namespace tests
{
   // Connects an ambassador to the RTI of the test.
   typedef std::function<void(RTIambassador&, FederateAmbassador&, CallbackModel)> Connect;

   // In each of these one federate sends another attributes and parameters, with and without a logical time. It lends
   // its octets to the library, and changes them as soon as the service has returned. The other reads them within the
   // callback, and keeps copies.

   // Values and tags of every size, at addresses good and bad for other types; the copies outlive the federation.
   void exchangeOctets(Connect const& connect, CallbackModel model);
   // Every other callback throws: the next ones come nonetheless, and the copies stay.
   void throwWithOctets(Connect const& connect, CallbackModel model);
   // The receiver sends what it gets back within the callback, without a copy of its own.
   void sendOctetsBack(Connect const& connect, CallbackModel model);
   // An update of 1000 attributes, and an interaction with 1000 parameters.
   void exchangeManyValues(Connect const& connect, CallbackModel model);
}
