// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include <doctest.h>

#include <RTI/RTI1516.h>

using namespace rti1516_2025;

TEST_CASE("range bounds")
{
   RangeBounds bounds(2, 7);
   CHECK(bounds.getLowerBound() == 2);
   CHECK(bounds.getUpperBound() == 7);
   bounds.setLowerBound(3);
   bounds.setUpperBound(9);
   RangeBounds const copy(bounds);
   CHECK(copy.getLowerBound() == 3);
   CHECK(copy.getUpperBound() == 9);
}

TEST_CASE("an RTI configuration is built by steps")
{
   RtiConfiguration const empty = RtiConfiguration::createConfiguration();
   CHECK(empty.configurationName().empty());
   CHECK(empty.rtiAddress().empty());
   CHECK(empty.additionalSettings().empty());
   RtiConfiguration const full = RtiConfiguration::createConfiguration()
                                    .withConfigurationName(L"lab")
                                    .withRtiAddress(L"embedded:")
                                    .withAdditionalSettings(L"A=1");
   CHECK(full.configurationName() == L"lab");
   CHECK(full.rtiAddress() == L"embedded:");
   CHECK(full.additionalSettings() == L"A=1");
}
