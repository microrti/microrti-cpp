// Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
// After winsock2.h, which it would otherwise replace by an older one.
#include <windows.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <signal.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include "core/system.h"

#include <array>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <stdexcept>

#ifndef _WIN32
extern char** environ;
#endif

namespace tests
{
   namespace
   {
#ifdef _WIN32
      std::wstring native(std::string const& utf8)
      {
         int const size = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
         std::wstring wide(static_cast<std::size_t>(size), L'\0');
         if (size != 0) {
            MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), &wide[0], size);
         }
         return wide;
      }

      std::string utf8(std::wstring const& wide)
      {
         int const length = static_cast<int>(wide.size());
         int const size = WideCharToMultiByte(CP_UTF8, 0, wide.data(), length, nullptr, 0, nullptr, nullptr);
         std::string text(static_cast<std::size_t>(size), '\0');
         if (size != 0) {
            WideCharToMultiByte(CP_UTF8, 0, wide.data(), length, &text[0], size, nullptr, nullptr);
         }
         return text;
      }

      typedef SOCKET Socket;

      void closeSocket(Socket socket)
      {
         closesocket(socket);
      }
#else
      std::string const& native(std::string const& utf8)
      {
         return utf8;
      }

      typedef int Socket;

      void closeSocket(Socket socket)
      {
         ::close(socket);
      }
#endif

      std::string environmentVariable(char const* name)
      {
#ifdef _WIN32
         std::wstring value(32768, L'\0');
         DWORD const size = GetEnvironmentVariableW(native(name).c_str(), &value[0], 32768);
         value.resize(size);
         return utf8(value);
#else
         char const* const value = std::getenv(name);
         return value == nullptr ? std::string() : value;
#endif
      }

      bool exists(std::string const& path)
      {
         return std::ifstream(native(path).c_str(), std::ios::binary).good();
      }

      void number(std::string& octets, std::uint32_t value, int size)
      {
         for (int i = 0; i < size; ++i) {
            octets += static_cast<char>(static_cast<unsigned char>(value >> (8 * i)));
         }
      }

      std::uint32_t crc32(std::string const& content)
      {
         std::uint32_t crc = 0xFFFFFFFF;
         for (char const c : content) {
            crc ^= static_cast<unsigned char>(c);
            for (int bit = 0; bit < 8; ++bit) {
               crc = (crc >> 1) ^ ((crc & 1) != 0 ? 0xEDB88320 : 0);
            }
         }
         return ~crc;
      }

      // A listening socket of the loopback interface on a free port.
      Socket listenOnLoopback(int& port)
      {
#ifdef _WIN32
         static bool const started = [] {
            WSADATA data;
            return WSAStartup(MAKEWORD(2, 2), &data) == 0;
         }();
         if (!started) {
            throw std::runtime_error("no sockets");
         }
#endif
         Socket const listener = ::socket(AF_INET, SOCK_STREAM, 0);
         sockaddr_in address = {};
         address.sin_family = AF_INET;
         address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
         socklen_t size = sizeof address;
         if (::bind(listener, reinterpret_cast<sockaddr*>(&address), sizeof address) != 0 ||
             ::listen(listener, 16) != 0 ||
             ::getsockname(listener, reinterpret_cast<sockaddr*>(&address), &size) != 0) {
            throw std::runtime_error("no port of the loopback interface");
         }
         port = ntohs(address.sin_port);
         return listener;
      }
   }

   // ---- Directory ----

#ifdef _WIN32
   Directory::Directory()
   {
      std::wstring temporary(MAX_PATH + 1, L'\0');
      temporary.resize(GetTempPathW(MAX_PATH + 1, &temporary[0]));
      static std::atomic<int> count(0);
      std::wstring const path = temporary + L"microrti-test-" + std::to_wstring(GetCurrentProcessId()) + L"-" +
                                std::to_wstring(++count);
      if (CreateDirectoryW(path.c_str(), nullptr) == 0) {
         throw std::runtime_error("cannot make a temporary directory");
      }
      _path = utf8(path);
   }

   Directory::~Directory()
   {
      for (std::string const& file : _files) {
         DeleteFileW(native(file).c_str());
      }
      RemoveDirectoryW(native(_path).c_str());
   }
#else
   Directory::Directory()
   {
      std::string temporary = environmentVariable("TMPDIR");
      if (temporary.empty()) {
         temporary = "/tmp";
      }
      std::string path = temporary + "/microrti-test-XXXXXX";
      if (::mkdtemp(&path[0]) == nullptr) {
         throw std::runtime_error("cannot make a temporary directory");
      }
      _path = path;
   }

   Directory::~Directory()
   {
      for (std::string const& file : _files) {
         ::unlink(file.c_str());
      }
      ::rmdir(_path.c_str());
   }
#endif

   std::string Directory::write(std::string const& name, std::string const& content)
   {
      std::string const path = _path + "/" + name;
      std::ofstream file(native(path).c_str(), std::ios::binary);
      file << content;
      file.close();
      if (!file) {
         throw std::runtime_error("cannot write " + path);
      }
      _files.push_back(path);
      return path;
   }

   std::string contentOf(std::string const& path)
   {
      std::ifstream const file(native(path).c_str(), std::ios::binary);
      if (!file) {
         throw std::runtime_error("cannot read " + path);
      }
      std::ostringstream content;
      content << file.rdbuf();
      return content.str();
   }

   std::string zipOf(std::string const& name, std::string const& content)
   {
      std::uint32_t const size = static_cast<std::uint32_t>(content.size());
      // What the local header and the entry of the central directory have in common: the version that reads it,
      // no flag, no compression, the time and date of 1980-01-01, the checksum and the sizes.
      std::string common;
      number(common, 10, 2);
      number(common, 0, 2);
      number(common, 0, 2);
      number(common, 0, 2);
      number(common, 0x21, 2);
      number(common, crc32(content), 4);
      number(common, size, 4);
      number(common, size, 4);
      number(common, static_cast<std::uint32_t>(name.size()), 2);
      number(common, 0, 2);
      std::string archive = std::string("PK\3\4") + common + name + content;
      std::uint32_t const start = static_cast<std::uint32_t>(archive.size());
      std::string entry("PK\1\2");
      number(entry, 10, 2);
      entry += common;
      // No comment, the first disk, no attributes, the local header at the start.
      number(entry, 0, 2);
      number(entry, 0, 2);
      number(entry, 0, 2);
      number(entry, 0, 4);
      number(entry, 0, 4);
      entry += name;
      archive += entry + "PK\5\6";
      number(archive, 0, 4);
      number(archive, 1, 2);
      number(archive, 1, 2);
      number(archive, static_cast<std::uint32_t>(entry.size()), 4);
      number(archive, start, 4);
      number(archive, 0, 2);
      return archive;
   }

   // ---- Programs ----

#ifdef _WIN32
   bool run(std::vector<std::string> const& command, std::chrono::seconds patience, int& status)
   {
      std::string line;
      for (std::string const& argument : command) {
         line += (line.empty() ? "\"" : " \"") + argument + "\"";
      }
      STARTUPINFOW startup = {};
      startup.cb = sizeof startup;
      PROCESS_INFORMATION process = {};
      std::wstring text = native(line);
      if (CreateProcessW(native(command[0]).c_str(), &text[0], nullptr, nullptr, TRUE, 0, nullptr, nullptr, &startup,
                         &process) == 0) {
         throw std::runtime_error("cannot start " + command[0]);
      }
      CloseHandle(process.hThread);
      bool const ended = WaitForSingleObject(process.hProcess, static_cast<DWORD>(patience.count() * 1000)) ==
                         WAIT_OBJECT_0;
      if (!ended) {
         TerminateProcess(process.hProcess, 1);
         WaitForSingleObject(process.hProcess, INFINITE);
      }
      DWORD code = 0;
      GetExitCodeProcess(process.hProcess, &code);
      CloseHandle(process.hProcess);
      status = static_cast<int>(code);
      return ended;
   }
#else
   bool run(std::vector<std::string> const& command, std::chrono::seconds patience, int& status)
   {
      std::vector<char*> argv;
      for (std::string const& argument : command) {
         argv.push_back(const_cast<char*>(argument.c_str()));
      }
      argv.push_back(nullptr);
      pid_t process = -1;
      if (posix_spawn(&process, argv[0], nullptr, nullptr, argv.data(), environ) != 0) {
         throw std::runtime_error("cannot start " + command[0]);
      }
      auto const limit = std::chrono::steady_clock::now() + patience;
      int result = 0;
      while (::waitpid(process, &result, WNOHANG) == 0) {
         if (std::chrono::steady_clock::now() > limit) {
            ::kill(process, SIGKILL);
            ::waitpid(process, &result, 0);
            return false;
         }
         std::this_thread::sleep_for(std::chrono::milliseconds(5));
      }
      status = WIFEXITED(result) ? WEXITSTATUS(result) : -1;
      return true;
   }
#endif

   // ---- Server ----

   std::string Server::binary()
   {
#ifdef _WIN32
      std::string const extension = ".exe";
#else
      std::string const extension;
#endif
      std::string const given = environmentVariable("MICRORTI_BIN");
      if (!given.empty()) {
         // Given without its extension, as a shell takes it. A file that is not there fails when it is started.
         return !exists(given) && exists(given + extension) ? given + extension : given;
      }
      for (char const* const profile : {"release", "debug"}) {
         std::string const path =
            std::string(MICRORTI_SOURCE_DIR) + "/../microrti/target/" + profile + "/microrti" + extension;
         if (exists(path)) {
            return path;
         }
      }
      return std::string();
   }

   Server::Server(std::vector<std::string> const& transports, std::vector<std::string> const& options,
                  std::map<std::string, std::string> const& environment)
   {
      std::vector<std::string> arguments{binary(), "--log-level", "warn"};
      for (std::string const& transport : transports) {
         arguments.push_back("--listen");
         arguments.push_back(transport + "://127.0.0.1:0");
         if ((transport == "tls" || transport == "wss") && arguments[3] != "--tls-self-signed") {
            arguments.insert(arguments.begin() + 3, "--tls-self-signed");
         }
      }
      arguments.insert(arguments.end(), options.begin(), options.end());
      start(arguments, environment);
      std::string const prefix = "listening on ";
      std::string line;
      while (_addresses.size() < transports.size()) {
         if (!readLine(line)) {
            kill();
            throw std::runtime_error("the server ended before it listened");
         }
         if (line.compare(0, prefix.size(), prefix) == 0) {
            std::string const address = line.substr(prefix.size());
            _addresses[address.substr(0, address.find("://"))] = address;
         }
      }
   }

   std::wstring Server::address(std::string const& transport) const
   {
      std::string const& address = _addresses.at(transport);
      return std::wstring(address.begin(), address.end());
   }

   bool Server::readLine(std::string& line)
   {
      std::size_t end;
      while ((end = _read.find('\n')) == std::string::npos) {
         char block[512];
#ifdef _WIN32
         DWORD count = 0;
         if (ReadFile(_output, block, sizeof block, &count, nullptr) == 0 || count == 0) {
            return false;
         }
#else
         ssize_t const count = ::read(_output, block, sizeof block);
         if (count <= 0) {
            return false;
         }
#endif
         _read.append(block, static_cast<std::size_t>(count));
      }
      line = _read.substr(0, end);
      _read.erase(0, end + 1);
      if (!line.empty() && line.back() == '\r') {
         line.pop_back();
      }
      return true;
   }

   Server::~Server()
   {
      kill();
#ifdef _WIN32
      if (_output != nullptr) {
         CloseHandle(_output);
      }
      if (_job != nullptr) {
         CloseHandle(_job);
      }
#else
      if (_output != -1) {
         ::close(_output);
      }
#endif
   }

#ifdef _WIN32
   void Server::start(std::vector<std::string> const& arguments,
                      std::map<std::string, std::string> const& environment)
   {
      std::string line;
      for (std::string const& argument : arguments) {
         line += (line.empty() ? "\"" : " \"") + argument + "\"";
      }
      SECURITY_ATTRIBUTES inherited = {sizeof inherited, nullptr, TRUE};
      HANDLE writing = nullptr;
      if (CreatePipe(&_output, &writing, &inherited, 0) == 0) {
         throw std::runtime_error("no pipe");
      }
      SetHandleInformation(_output, HANDLE_FLAG_INHERIT, 0);
      // The server ends with this process, however it ends.
      _job = CreateJobObjectW(nullptr, nullptr);
      JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits = {};
      limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
      SetInformationJobObject(_job, JobObjectExtendedLimitInformation, &limits, sizeof limits);
      for (auto const& variable : environment) {
         SetEnvironmentVariableW(native(variable.first).c_str(), native(variable.second).c_str());
      }
      STARTUPINFOW startup = {};
      startup.cb = sizeof startup;
      startup.dwFlags = STARTF_USESTDHANDLES;
      startup.hStdOutput = writing;
      startup.hStdError = GetStdHandle(STD_ERROR_HANDLE);
      PROCESS_INFORMATION process = {};
      std::wstring command = native(line);
      BOOL const started = CreateProcessW(native(arguments[0]).c_str(), &command[0], nullptr, nullptr, TRUE, 0,
                                          nullptr, nullptr, &startup, &process);
      for (auto const& variable : environment) {
         SetEnvironmentVariableW(native(variable.first).c_str(), nullptr);
      }
      CloseHandle(writing);
      if (started == 0) {
         throw std::runtime_error("cannot start " + arguments[0]);
      }
      AssignProcessToJobObject(_job, process.hProcess);
      CloseHandle(process.hThread);
      _process = process.hProcess;
   }

   void Server::kill()
   {
      if (_process != nullptr) {
         TerminateProcess(_process, 1);
         WaitForSingleObject(_process, INFINITE);
         CloseHandle(_process);
         _process = nullptr;
      }
   }
#else
   void Server::start(std::vector<std::string> const& arguments,
                      std::map<std::string, std::string> const& environment)
   {
      std::vector<char*> argv;
      for (std::string const& argument : arguments) {
         argv.push_back(const_cast<char*>(argument.c_str()));
      }
      argv.push_back(nullptr);
      std::vector<std::string> added;
      for (auto const& variable : environment) {
         added.push_back(variable.first + "=" + variable.second);
      }
      std::vector<char*> variables;
      for (std::string const& variable : added) {
         variables.push_back(const_cast<char*>(variable.c_str()));
      }
      for (char** variable = environ; *variable != nullptr; ++variable) {
         variables.push_back(*variable);
      }
      variables.push_back(nullptr);

      int ends[2];
      if (::pipe(ends) != 0) {
         throw std::runtime_error("no pipe");
      }
      // Another server started meanwhile must not keep this one's output open.
      ::fcntl(ends[0], F_SETFD, FD_CLOEXEC);
      ::fcntl(ends[1], F_SETFD, FD_CLOEXEC);
      _output = ends[0];
      posix_spawn_file_actions_t actions;
      posix_spawn_file_actions_init(&actions);
      posix_spawn_file_actions_adddup2(&actions, ends[1], STDOUT_FILENO);
      pid_t process = -1;
      int const error = posix_spawn(&process, argv[0], &actions, nullptr, argv.data(), variables.data());
      posix_spawn_file_actions_destroy(&actions);
      ::close(ends[1]);
      if (error != 0) {
         throw std::runtime_error("cannot start " + arguments[0]);
      }
      _process = process;
   }

   void Server::kill()
   {
      if (_process != -1) {
         ::kill(_process, SIGKILL);
         ::waitpid(_process, nullptr, 0);
         _process = -1;
      }
   }
#endif

   // ---- HttpServer ----

   HttpServer::HttpServer(std::map<std::string, std::string> const& files)
      : _files(files), _stopping(false), _requests(0), _listener(-1), _port(0)
   {
      _listener = static_cast<std::intptr_t>(listenOnLoopback(_port));
      _thread = std::thread([this] { serve(); });
   }

   HttpServer::~HttpServer()
   {
      _stopping = true;
      // Wakes the thread, which waits for a connection.
      Socket const socket = ::socket(AF_INET, SOCK_STREAM, 0);
      sockaddr_in address = {};
      address.sin_family = AF_INET;
      address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
      address.sin_port = htons(static_cast<unsigned short>(_port));
      ::connect(socket, reinterpret_cast<sockaddr*>(&address), sizeof address);
      _thread.join();
      closeSocket(socket);
      closeSocket(static_cast<Socket>(_listener));
   }

   std::string HttpServer::url(std::string const& path) const
   {
      return "http://127.0.0.1:" + std::to_string(_port) + path;
   }

   void HttpServer::serve()
   {
      while (true) {
         Socket const socket = ::accept(static_cast<Socket>(_listener), nullptr, nullptr);
         if (_stopping) {
            closeSocket(socket);
            return;
         }
         std::string request;
         char block[1024];
         while (request.find("\r\n\r\n") == std::string::npos) {
            auto const count = ::recv(socket, block, sizeof block, 0);
            if (count <= 0) {
               break;
            }
            request.append(block, static_cast<std::size_t>(count));
         }
         std::istringstream words(request);
         std::string method;
         std::string path;
         words >> method >> path;
         auto const file = _files.find(path);
         std::string const content = file == _files.end() ? "no such file" : file->second;
         std::string const answer = std::string("HTTP/1.1 ") + (file == _files.end() ? "404 Not Found" : "200 OK") +
                                    "\r\nContent-Length: " + std::to_string(content.size()) +
                                    "\r\nConnection: close\r\n\r\n" + content;
         ++_requests;
         std::size_t sent = 0;
         while (sent < answer.size()) {
            auto const count = ::send(socket, answer.data() + sent,
#ifdef _WIN32
                                      static_cast<int>(answer.size() - sent),
#else
                                      answer.size() - sent,
#endif
                                      0);
            if (count <= 0) {
               break;
            }
            sent += static_cast<std::size_t>(count);
         }
         closeSocket(socket);
      }
   }

   int closedPort()
   {
      int port = 0;
      closeSocket(listenOnLoopback(port));
      return port;
   }
}
