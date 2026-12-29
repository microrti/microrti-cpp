// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// The end of a process with an RTI ambassador in a static object of a library of the federate. Windows destroys that
// object once it has ended the other threads of the process, whatever they held.
//
// `exit_library_program <scenario> <embedded or network> <immediate or evoked>` starts itself again as that process,
// and returns 0 when it ends in time, with its own status and with the ambassador destroyed. It returns 77, for
// ctest to say "skipped", when a server is needed and there is none (see Server::binary).

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>

#include "core/exit_library.h"
#include "core/system.h"

namespace
{
   // Far more than it takes, also on a loaded machine.
   constexpr std::chrono::seconds patience{60};

   int leave(std::string const& scenario, char const* address, char const* model, char const* report)
   {
      if (!exitLibraryKeep(scenario.c_str(), address, model, report)) {
         return 1;
      }
      if (scenario == "abrupt") {
         // The connections to the network are still open.
         std::_Exit(EXIT_LIBRARY_STATUS);
      }
      return EXIT_LIBRARY_STATUS;
   }

   int watch(std::string const& program, std::string const& scenario, std::string const& rti, std::string const& model)
   {
      std::string address = "embedded:";
      std::unique_ptr<tests::Server> server;
      if (rti == "network") {
         if (tests::Server::binary().empty()) {
            std::cerr << "skipped: no microrti server; set MICRORTI_BIN or build ../microrti" << std::endl;
            return 77;
         }
         server.reset(new tests::Server({"tcp"}));
         address.clear();
         for (wchar_t const letter : server->address("tcp")) {
            address += static_cast<char>(letter);
         }
      }
      tests::Directory directory;
      std::string const report = directory.write("report.txt", "the ambassador was not destroyed");
      int status = 0;
      if (!tests::run({program, scenario, address, model, report}, patience, status)) {
         std::cerr << "the process does not end" << std::endl;
         return 1;
      }
      std::string const result = tests::contentOf(report);
      if (status != EXIT_LIBRARY_STATUS || result != "right") {
         std::cerr << "the process ended with the status " << status << ": " << result << std::endl;
         return 1;
      }
      return 0;
   }
}

int main(int count, char** arguments)
{
   try {
      if (count == 5) {
         return leave(arguments[1], arguments[2], arguments[3], arguments[4]);
      }
      if (count == 4) {
         return watch(arguments[0], arguments[1], arguments[2], arguments[3]);
      }
      std::cerr << "usage: exit_library_program <scenario> <embedded|network> <immediate|evoked>" << std::endl;
   } catch (std::exception const& error) {
      std::cerr << error.what() << std::endl;
   }
   return 2;
}
