// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// FreeLibrary on the DLL of a federate that keeps its RTI ambassador in a static object. Windows holds the lock of
// its loader meanwhile, and no thread can end. The program knows nothing of the RTI library.
//
// `unload_program <DLL> <copy of it> <scenario> <embedded, network or own> <immediate or evoked>` starts itself
// again as the process that loads and unloads, and returns 0 when that one ends in time, by the return of its main
// and with all as it should be. It returns 77, for ctest to say "skipped", when a server is needed and there is
// none.

#define NOMINMAX
#include <windows.h>

#include <atomic>
#include <chrono>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "core/system.h"
#include "core/unload_library.h"

namespace
{
   // Any other status is a crash, or something that is wrong.
   constexpr int STATUS = 7;
   // Far more than it takes, also on a loaded machine.
   constexpr std::chrono::seconds patience{90};

   void require(bool condition, char const* what)
   {
      if (!condition) {
         throw std::runtime_error(what);
      }
   }

   // The DLL of a federate, until it is unloaded.
   class Library
   {
   public:
      explicit Library(std::string const& path) : _module(LoadLibraryA(path.c_str()))
      {
         require(_module != nullptr, "the DLL cannot be loaded");
      }
      Library(Library const&) = delete;
      Library& operator=(Library const&) = delete;

      // The function of the DLL with this name and this type.
      template <class Function>
      Function find(char const* name) const
      {
         FARPROC const found = GetProcAddress(_module, name);
         require(found != nullptr, name);
         return reinterpret_cast<Function>(reinterpret_cast<void*>(found));
      }

      void keep(std::string const& address, std::string const& model, char const* federation) const
      {
         auto const function = find<decltype(&unloadKeep)>("unloadKeep");
         require(function(address.c_str(), model.c_str(), federation), "the DLL cannot join");
      }

      void left(std::string const& address, char const* federation) const
      {
         auto const function = find<decltype(&unloadLeft)>("unloadLeft");
         require(function(address.c_str(), federation), "the federate has not left");
      }

      void unload()
      {
         char const* const inside = reinterpret_cast<char const*>(find<decltype(&unloadKeep)>("unloadKeep"));
         require(FreeLibrary(_module) != 0, "FreeLibrary fails");
         HMODULE found = nullptr;
         require(GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                       GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, inside, &found) == 0,
                 "the DLL is still there");
      }

   private:
      HMODULE const _module;
   };

   // The process that loads and unloads.
   void federate(std::string const& path, std::string const& copy, std::string const& scenario,
                 std::string const& address, std::string const& model)
   {
      if (scenario == "unused") {
         Library(path).unload();
      } else if (scenario == "left") {
         Library library(path);
         library.left(address, "Other");
         library.unload();
      } else if (scenario == "two") {
         // They share the core. The second is still connected when the process ends.
         Library one(path);
         Library const other(copy);
         one.keep(address, model, "One");
         other.keep(address, model, "Other");
         one.unload();
         require(other.find<decltype(&unloadServed)>("unloadServed")(), "the other DLL is not served any more");
         other.left(address, "One");
         require(other.find<decltype(&unloadServed)>("unloadServed")(), "the other DLL is not served any more");
      } else {
         // Loaded again each time, by what a program does to replace a part of itself.
         for (int round = 0; round < 3; ++round) {
            static std::atomic<int> over;
            over = 0;
            Library library(path);
            library.keep(address, model, "One");
            if (scenario == "closed") {
               require(library.find<decltype(&unloadClose)>("unloadClose")(), "the connection cannot be closed");
            }
            if (scenario == "callback") {
               require(library.find<decltype(&unloadBusy)>("unloadBusy")(300, &over), "no callback comes");
            }
            library.unload();
            require(over == (scenario == "callback" ? 1 : 0), "the callback in progress was not waited for");
            if (address != "own") {
               Library again(path);
               again.left(address, "One");
               again.unload();
            }
         }
      }
   }

   // Runs that process.
   bool runs(std::vector<std::string> const& command)
   {
      int status = 0;
      if (!tests::run(command, patience, status)) {
         std::cerr << "the process does not end" << std::endl;
         return false;
      }
      if (status != STATUS) {
         std::cerr << "the process ended with the status " << status << std::endl;
      }
      return status == STATUS;
   }

   int watch(std::vector<std::string> command, std::string const& scenario, std::string const& rti,
             std::string const& model)
   {
      std::string address = rti == "embedded" ? "embedded:" : rti;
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
      command.insert(command.end(), {scenario, address, model, "started"});
      if (!runs(command)) {
         return 1;
      }
      if (scenario == "two" && rti == "network") {
         // The end of the process closed the connection of the DLL that was still loaded.
         command[3] = "left";
         return runs(command) ? 0 : 1;
      }
      return 0;
   }
}

int main(int count, char** arguments)
{
   std::vector<std::string> const given(arguments, arguments + count);
   try {
      if (count == 7) {
         // A crash is the status of the process, not a dialog.
         SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
         federate(given[1], given[2], given[3], given[4], given[5]);
         // The functions that `exit` calls come after this.
         return STATUS;
      }
      if (count == 6) {
         return watch({given[0], given[1], given[2]}, given[3], given[4], given[5]);
      }
      std::cerr << "usage: unload_program <DLL> <copy> <scenario> <embedded|network|own> <immediate|evoked>"
                << std::endl;
   } catch (std::exception const& error) {
      std::cerr << error.what() << std::endl;
   }
   return 2;
}
