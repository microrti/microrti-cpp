// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The designators of FOM modules and MIMs of Create and Join Federation Execution (12.12.5). In the C++ API a
// designator is a string; on the Federate Protocol a module travels as its content, as a ZIP archive or as a
// URL the RTI reads (12.13.3.3 a). The string is taken as follows:
//
// - a path without a scheme, one letter before a colon being a drive (C:\foms\Chat.xml): a file of the machine
//   of the federate. The library reads it and sends its name and content, which every RTI accepts;
// - a `file:` URI: the same;
// - any other URI (`http:`, `https:`...): sent as it is, for the RTI to read on its own host.
//
// A file that starts as a ZIP archive is sent as a compressed module. The standard does not say whether a
// `file:` URI names a file of the federate or of the RTI when they are on different machines: the federate's
// is meant here.
#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "core/wire.h"

namespace microrti
{
   namespace internal
   {
      // One module, ready to be sent.
      struct FomModule
      {
         std::wstring name;
         std::string content;
         // Not empty for a module the RTI reads itself.
         std::wstring url;
      };

      // Raise CouldNotOpenFOM or ErrorReadingFOM for a file that cannot be read.
      FomModule readFomModule(std::wstring const& designator);
      std::vector<FomModule> readFomModules(std::vector<std::wstring> const& designators);
      // Raises CouldNotOpenMIM, ErrorReadingMIM, or DesignatorIsHLAstandardMIM for that very name.
      FomModule readMimModule(std::wstring const& designator);

      // A FomModule message, a FomModuleSet message, and the content of the latter alone.
      void writeFomModule(Writer& writer, int field, FomModule const& module);
      void writeFomModules(Writer& writer, int field, std::vector<FomModule> const& modules);
      void writeFomModuleSet(Writer& writer, std::vector<FomModule> const& modules);

      // About how many octets the message takes, to reserve them at once.
      std::size_t sizeOf(FomModule const& module);
      std::size_t sizeOf(std::vector<FomModule> const& modules);

      // The path a `file:` URI names, in UTF-8; false with the reason when it names none.
      bool pathOfFileUri(std::string const& uri, std::string& path, std::string& reason);
   }
}
