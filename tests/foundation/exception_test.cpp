// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#include <doctest.h>

#include <sstream>
#include <string>

#include <RTI/Exception.h>
#include <RTI/encoding/EncodingExceptions.h>

#include "foundation/exception_names.h"

using namespace rti1516_2025;

TEST_CASE("every exception gives its name and its message")
{
   int count = 0;
#define CHECK_EXCEPTION(Name)                             \
   try {                                                  \
      throw Name(L"details");                             \
   } catch (Exception const& exception) {                 \
      CHECK(exception.name() == std::wstring(L## #Name)); \
      CHECK(exception.what() == L"details");              \
      ++count;                                            \
   }
   MICRORTI_EXCEPTIONS(CHECK_EXCEPTION)
   CHECK(count == 109);
   CHECK_EXCEPTION(EncoderException)
#undef CHECK_EXCEPTION
}

TEST_CASE("an exception is written with its name and its message")
{
   std::wostringstream stream;
   stream << NotConnected(L"no RTI");
   CHECK(stream.str() == L"NotConnected: no RTI");
}
