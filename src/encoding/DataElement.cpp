// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include <RTI/encoding/DataElement.h>

#include <typeinfo>

#include "encoding/wire.h"

namespace rti1516_2025
{
   DataElement::~DataElement() = default;

   bool DataElement::isSameTypeAs(DataElement const& inData) const
   {
      return typeid(*this) == typeid(inData);
   }

   Integer64 DataElement::hash() const
   {
      return microrti::internal::hashOf(*this);
   }
}
