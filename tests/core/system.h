// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
//
// What the tests need of the system around the library: files, the server in a process of its own, sockets.
// Nothing here uses the library.
#pragma once

#include <atomic>
#include <chrono>
#include <map>
#include <string>
#include <thread>
#include <vector>

namespace tests
{
   // A new directory, removed at the end with the files written through it. Its path is UTF-8, without a
   // separator at the end.
   class Directory
   {
   public:
      Directory();
      ~Directory();
      Directory(Directory const&) = delete;
      Directory& operator=(Directory const&) = delete;

      std::string const& path() const
      {
         return _path;
      }
      // Writes a file of the directory and returns its path.
      std::string write(std::string const& name, std::string const& content);

   private:
      std::string _path;
      std::vector<std::string> _files;
   };

   std::string contentOf(std::string const& path);

   // A ZIP archive of one file, not compressed.
   std::string zipOf(std::string const& name, std::string const& content);

   // Runs a program with its arguments and waits for its end; false when it has not ended in time: it is killed then.
   bool run(std::vector<std::string> const& command, std::chrono::seconds patience, int& status);

   // The `microrti` server: the file named by the environment variable MICRORTI_BIN, or the one built in a
   // checkout of the MicroRTI repository next to this one.
   class Server
   {
   public:
      // Empty when there is none; the tests of the network are then skipped.
      static std::string binary();

      // Starts it on a free port for each of the transports (tcp, ws, tls, wss), and returns once it listens.
      Server(std::vector<std::string> const& transports, std::vector<std::string> const& options = {},
             std::map<std::string, std::string> const& environment = {});
      ~Server();
      Server(Server const&) = delete;
      Server& operator=(Server const&) = delete;

      // The RTI address of a transport.
      std::wstring address(std::string const& transport) const;
      // Ends the process at once, as a crash would.
      void kill();

   private:
      void start(std::vector<std::string> const& arguments, std::map<std::string, std::string> const& environment);
      // One more line of its output, waited for; false at the end.
      bool readLine(std::string& line);

      std::map<std::string, std::string> _addresses;
      std::string _read;
#ifdef _WIN32
      void* _process = nullptr;
      void* _job = nullptr;
      void* _output = nullptr;
#else
      int _process = -1;
      int _output = -1;
#endif
   };

   // Serves files over HTTP on a free port of the loopback interface; any other path is 404.
   class HttpServer
   {
   public:
      explicit HttpServer(std::map<std::string, std::string> const& files);
      ~HttpServer();
      HttpServer(HttpServer const&) = delete;
      HttpServer& operator=(HttpServer const&) = delete;

      std::string url(std::string const& path) const;
      int requests() const
      {
         return _requests;
      }

   private:
      void serve();

      std::map<std::string, std::string> const _files;
      std::atomic<bool> _stopping;
      std::atomic<int> _requests;
      std::intptr_t _listener;
      int _port;
      std::thread _thread;
   };

   // A port of the loopback interface where nothing listens.
   int closedPort();
}
