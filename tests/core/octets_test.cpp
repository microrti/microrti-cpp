// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// Whose octets are whose, on an RTI inside the process.

#include "core/octets.h"

using namespace tests;

namespace
{
   void toTheEmbedded(RTIambassador& rti, FederateAmbassador& federate, CallbackModel model)
   {
      rti.connect(federate, model, embedded());
   }
}

TEST_CASE("values of every size are of the federate until the service returns, and its copies after the callback")
{
   exchangeOctets(toTheEmbedded, HLA_EVOKED);
   exchangeOctets(toTheEmbedded, HLA_IMMEDIATE);
}

TEST_CASE("a callback with values that throws leaves the others as they are")
{
   throwWithOctets(toTheEmbedded, HLA_EVOKED);
   throwWithOctets(toTheEmbedded, HLA_IMMEDIATE);
}

TEST_CASE("values are sent back within the callback that brought them")
{
   sendOctetsBack(toTheEmbedded, HLA_EVOKED);
   sendOctetsBack(toTheEmbedded, HLA_IMMEDIATE);
}

TEST_CASE("a thousand attributes and a thousand parameters")
{
   exchangeManyValues(toTheEmbedded, HLA_EVOKED);
   exchangeManyValues(toTheEmbedded, HLA_IMMEDIATE);
}
