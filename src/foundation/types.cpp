// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The plain types of the API: DDM range bounds and the RTI configuration.

#include <string>

#include <RTI/RangeBounds.h>
#include <RTI/RtiConfiguration.h>

namespace rti1516_2025
{
   RangeBounds::RangeBounds() : _lowerBound(0), _upperBound(0) {}

   RangeBounds::RangeBounds(unsigned long lowerBound, unsigned long upperBound)
      : _lowerBound(lowerBound), _upperBound(upperBound)
   {
   }

   RangeBounds::~RangeBounds() noexcept = default;
   RangeBounds::RangeBounds(RangeBounds const&) = default;
   RangeBounds& RangeBounds::operator=(RangeBounds const&) = default;

   unsigned long RangeBounds::getLowerBound() const
   {
      return _lowerBound;
   }

   unsigned long RangeBounds::getUpperBound() const
   {
      return _upperBound;
   }

   void RangeBounds::setLowerBound(unsigned long lowerBound)
   {
      _lowerBound = lowerBound;
   }

   void RangeBounds::setUpperBound(unsigned long upperBound)
   {
      _upperBound = upperBound;
   }

   RtiConfiguration RtiConfiguration::createConfiguration()
   {
      return RtiConfiguration();
   }

   RtiConfiguration& RtiConfiguration::withConfigurationName(std::wstring const& configurationName)
   {
      _configurationName = configurationName;
      return *this;
   }

   RtiConfiguration& RtiConfiguration::withRtiAddress(std::wstring const& rtiAddress)
   {
      _rtiAddress = rtiAddress;
      return *this;
   }

   RtiConfiguration& RtiConfiguration::withAdditionalSettings(std::wstring const& additionalSettings)
   {
      _additionalSettings = additionalSettings;
      return *this;
   }

   std::wstring const& RtiConfiguration::configurationName() const
   {
      return _configurationName;
   }

   std::wstring const& RtiConfiguration::rtiAddress() const
   {
      return _rtiAddress;
   }

   std::wstring const& RtiConfiguration::additionalSettings() const
   {
      return _additionalSettings;
   }
}
