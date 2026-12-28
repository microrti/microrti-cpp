// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// What the tests of the public API share. Nothing of the library but its public headers.
#pragma once

#include <chrono>
#include <codecvt>
#include <functional>
#include <locale>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

#include <RTI/NullFederateAmbassador.h>
#include <RTI/RTI1516.h>

#include "doctest.h"

namespace tests
{
   using namespace rti1516_2025;

   // How long a test waits for what must happen. Long: only a failing test waits that long.
   std::chrono::seconds const PATIENCE(30);

   // UTF-8 to and from the strings of the API: UTF-16 where a wchar_t has 16 bits (Windows), UTF-32 elsewhere.
   typedef std::conditional<sizeof(wchar_t) == 2, std::codecvt_utf8_utf16<wchar_t>,
                            std::codecvt_utf8<wchar_t>>::type Utf8;

   inline std::wstring wide(std::string const& utf8)
   {
      return std::wstring_convert<Utf8>().from_bytes(utf8);
   }

   inline std::string narrow(std::wstring const& wide)
   {
      return std::wstring_convert<Utf8>("(not Unicode)").to_bytes(wide);
   }

   // The path of a FOM module of tests/core/foms.
   inline std::wstring fom(std::string const& name)
   {
      return wide(std::string(MICRORTI_TEST_FOMS) + "/" + name);
   }

   // A name no other test of the process uses: the federations of the RTI `embedded:` are common to all.
   inline std::wstring uniqueName(std::wstring const& prefix)
   {
      static int count = 0;
      return prefix + L"-" + std::to_wstring(++count);
   }

   inline VariableLengthData data(std::string const& octets)
   {
      return VariableLengthData(octets.data(), octets.size());
   }

   inline std::string text(VariableLengthData const& octets)
   {
      return std::string(static_cast<char const*>(octets.data()), octets.size());
   }

   inline std::unique_ptr<RTIambassador> makeAmbassador()
   {
      return RTIambassadorFactory().createRTIambassador();
   }

   inline RtiConfiguration embedded()
   {
      return RtiConfiguration::createConfiguration().withRtiAddress(L"embedded:");
   }

   // Evokes the callbacks of these ambassadors in turn until the condition holds.
   inline bool evokeUntil(std::vector<RTIambassador*> const& ambassadors, std::function<bool()> const& condition)
   {
      auto const deadline = std::chrono::steady_clock::now() + PATIENCE;
      while (!condition()) {
         if (std::chrono::steady_clock::now() > deadline) {
            return false;
         }
         for (RTIambassador* const ambassador : ambassadors) {
            ambassador->evokeCallback(0.005);
         }
      }
      return true;
   }
}
