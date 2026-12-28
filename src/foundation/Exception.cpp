// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include <RTI/Exception.h>
#include <RTI/encoding/EncodingExceptions.h>

#include <ostream>

#include "foundation/exception_names.h"

namespace rti1516_2025
{
   Exception::Exception() = default;
   Exception::Exception(Exception const&) = default;
   Exception& Exception::operator=(Exception const&) = default;
   Exception::~Exception() noexcept = default;

   std::wostream& operator<<(std::wostream& stream, Exception const& exception)
   {
      return stream << exception.name() << L": " << exception.what();
   }

#define DEFINE_EXCEPTION(Name)                                                   \
   Name::Name(std::wstring const& message) noexcept : _msg(message) {}           \
   std::wstring Name::what() const noexcept { return _msg; }                     \
   std::wstring Name::name() const noexcept { return std::wstring(L## #Name); }

   MICRORTI_EXCEPTIONS(DEFINE_EXCEPTION)
   DEFINE_EXCEPTION(EncoderException)
#undef DEFINE_EXCEPTION
}
