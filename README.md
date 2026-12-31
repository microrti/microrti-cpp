# MicroRTI for C++

A federate client for HLA 4 in C++: the standard C++ API of IEEE Std 1516.1-2025 (headers `RTI/...`,
namespace `rti1516_2025`), on top of the Rust client of [MicroRTI](https://github.com/microrti/microrti).
A federate written against the standard API only changes its library.

* **every service** of `RTIambassador` (clauses 4 to 10) and every callback of `FederateAmbassador`,
  generated from the Federate Protocol definition files of the standard, each service with exactly the
  exceptions its declaration documents;
* **the logical times** `HLAinteger64Time` and `HLAfloat64Time`, and **the encoding helpers** of
  `RTI/encoding/`: both are compared octet for octet with the Rust crates of MicroRTI; and **the logical time
  implementations of the federate**, a logical time library of its own in the place of this one (12.12.1.1);
* **any HLA 4 RTI** that speaks the Federate Protocol (12.13), over TCP, TLS, WebSocket or secure WebSocket;
* **an RTI inside the process** (the RTI address `embedded:`, or `microrti::EmbeddedRti`) for tests,
  demonstrations and simulation campaigns: federates talk to each other without any server;
* both **callback models**, `HLA_EVOKED` and `HLA_IMMEDIATE`;
* **the names of the standard**: the three libraries (`rti`, `fedtime`, `authorizer`) export every symbol the
  standard headers declare, under the file names of SISO-REF-080. A program linked to the libraries of
  another HLA 4 RTI, built with a compatible compiler, runs with these without being compiled again.

It needs C++14 and nothing but the C++ library: GCC 8, Clang, Xcode 16.4 or Visual Studio 2022, or newer, on
Linux, macOS and Windows, on x86-64 and ARM64.

## Status

Version 0.2.0, on top of the Rust crates 0.8.4 of MicroRTI. The
[releases](https://github.com/microrti/microrti-cpp/releases) have an archive for each of eight platforms, with the
headers, the libraries and a CMake package: a program built with them needs no Rust.

## A first federation

Two federates share a federation execution on the RTI inside the process; one sends an interaction, the
other receives it. The program is [`examples/hello/hello.cpp`](examples/hello/hello.cpp):

```sh
cmake -S . -B build
cmake --build build -j 4 --target hello
build/examples/hello                       # received: hello, federation
```

Its heart, with the standard API alone:

```cpp
RtiConfiguration const embedded = RtiConfiguration::createConfiguration().withRtiAddress(L"embedded:");
NullFederateAmbassador deaf;
Listener heard;   // a FederateAmbassador whose receiveInteraction prints the text
std::unique_ptr<RTIambassador> const speaker = RTIambassadorFactory().createRTIambassador();
std::unique_ptr<RTIambassador> const listener = RTIambassadorFactory().createRTIambassador();
speaker->connect(deaf, HLA_EVOKED, embedded);
listener->connect(heard, HLA_EVOKED, embedded);

speaker->createFederationExecution(L"Hello", L"Hello.xml");
speaker->joinFederationExecution(L"speaker", L"example", L"Hello");
listener->joinFederationExecution(L"listener", L"example", L"Hello");

InteractionClassHandle const greeting = speaker->getInteractionClassHandle(L"Greeting");
ParameterHandle const text = speaker->getParameterHandle(greeting, L"Text");
heard.text = text;
speaker->publishInteractionClass(greeting);
listener->subscribeInteractionClass(greeting);

std::string const said = "hello, federation";
ParameterHandleValueMap values;
values[text] = VariableLengthData(said.data(), said.size());
speaker->sendInteraction(greeting, values, VariableLengthData());

while (!heard.greeted) {
   listener->evokeCallback(1.0);   // HLA_EVOKED: the callbacks are delivered here, on this thread
}
```

[`examples/chat/chat.cpp`](examples/chat/chat.cpp) is a chat room on a federation execution; it encodes its
values with the encoding helpers and shares its room with the `chat` federates of MicroRTI in other
languages:

```sh
microrti --listen tcp://127.0.0.1:15164    # an RTI, in another terminal
build/examples/chat --name alice --rti tcp://127.0.0.1:15164
```

## In a CMake project

With an installed package (`cmake --install build --prefix <directory>`, and that directory in
`CMAKE_PREFIX_PATH`):

```cmake
find_package(MicroRTI REQUIRED)
add_executable(federate federate.cpp)
target_link_libraries(federate PRIVATE MicroRTI::rti MicroRTI::fedtime MicroRTI::authorizer)
```

CMake says which package it took (`Found MicroRTI`), and keeps it in the build directory: to change to another
one there, a newer version for instance, configure with `cmake --fresh` or an empty build directory.

Or with the sources, which need Rust (see [Building](#building)):

```cmake
include(FetchContent)
FetchContent_Declare(MicroRTI GIT_REPOSITORY https://github.com/microrti/microrti-cpp GIT_TAG main)
FetchContent_MakeAvailable(MicroRTI)
```

## Reaching an RTI

The RTI address of the `RtiConfiguration` given to Connect selects the RTI:

| RTI address | RTI |
| --- | --- |
| `tcp://host:port`, `host:port`, `host` | an HLA 4 RTI over the Federate Protocol on TCP |
| `tls://host:port` | the same over TLS 1.3 |
| `ws://host:port/path`, `wss://host:port/path` | the same over WebSocket and secure WebSocket |
| `embedded:` | the RTI inside this process, created the first time it is named (static libraries: [Limits](#limits)) |
| a scheme given to `EmbeddedRti::registerScheme` | that embedded RTI |

The additional settings of the configuration take the settings of the Federate Protocol (`FED_TIMEOUT_CONNECT`
and the others) and of TLS (`TLS_TRUST_ANCHORS`, a PEM file, and `TLS_SERVER_NAME`; without trust anchors TLS
encrypts and does not authenticate the RTI), one `NAME=value` per line; the `ConfigurationResult` tells what was
done with them. Connect without a configuration reaches the default address, `tcp://localhost:15164`.

`microrti::EmbeddedRti` ([`MicroRTI/EmbeddedRti.h`](include/MicroRTI/EmbeddedRti.h)) gives more control over an
RTI inside the process: a password, the period of its wall-clock work, an address scheme of its own, and which
FOM modules named by URL it reads.

```cpp
microrti::EmbeddedRti rti(microrti::EmbeddedRti::Settings().withPassword(L"open sesame"));
std::unique_ptr<RTIambassador> ambassador = rti.createRTIambassador();
ambassador->connect(federateAmbassador, HLA_IMMEDIATE, HLAplainTextPassword(L"open sesame"));
```

## What the standard leaves to the library

In short; every choice, with its clause, its reason and its test, is in
[`docs/CONFORMANCE.md`](docs/CONFORMANCE.md).

* **FOM module designators.** The strings given to Create and Join Federation Execution are file paths or URIs
  (12.12.5). A path or a `file:` URI names a file of the federate: the library reads it and sends its content,
  which every RTI accepts; a ZIP archive is sent as a compressed module. Any other URL (`http:`, `https:`) is sent
  as it is and read by the RTI, on its own host, if it reads URLs of that scheme. The standard does not say whose
  file a `file:` URI names when the federate and the RTI are on different machines; here it is the federate's.
* **Callback threads.** With `HLA_EVOKED`, callbacks run on the thread that invokes Evoke Callback or Evoke
  Multiple Callbacks. With `HLA_IMMEDIATE`, they run on a thread of the ambassador, one per connection. Callbacks of
  one federate never run concurrently, and a callback may invoke any service but the six of 12.8. A federate
  ambassador given to several RTI ambassadors is called by one of them at a time. Whatever a callback throws is
  reported to the RTI as `FederateInternalError` and does not stop the delivery. It is also one line on the standard
  error stream, or goes to the function given to `setCallbackFailureHandler` (`<MicroRTI/Ambassador.h>`).
* **The end of an ambassador.** Its destructor ends the connection, whatever the state of the federate: the RTI
  resigns a federate still joined with its Automatic Resign Directive (4.1.6). It waits for the callback in
  progress, so that the federate ambassador may be destroyed next; within a callback of the ambassador itself it does
  not wait, and nothing is delivered afterwards. The federate ambassador must live until then.
* **Exceptions.** Each service raises the exceptions its declaration documents. Another one that the RTI answers
  becomes an `RTIinternalError` that names it: `CouldNotCreateLogicalTimeFactory`, for one, is documented for the
  Create Federation Execution without a MIM only. An argument that is no enumerator raises the exception of the
  service for it (`InvalidResignAction`, `UnsupportedCallbackModel`...), or `RTIinternalError` where there is none.
* **Default arguments.** An empty logical time implementation name, update rate designator, MIM designator or set of
  additional FOM modules is not sent: the RTI applies its own default.
* **Logical times.** The federation execution names its logical time implementation (4.1.5), and the library takes
  the factory of that name from `LogicalTimeFactoryFactory`. Without one, Join resigns at once and raises
  `CouldNotCreateLogicalTimeFactory`. A time of another implementation is no time of the federation execution: a
  service that takes it raises `InvalidLogicalTime` or `InvalidLookahead`, unless an exception listed after these
  applies (1.6), and a query given such a time to fill raises `RTIinternalError`.
* **Conveyed regions** (9.1.7) are region handles the library makes from the ranges the Federate Protocol carries;
  they answer Get Dimension Handle Set and Get Range Bounds and nothing else.
* **Extensions** ([`MicroRTI/Ambassador.h`](include/MicroRTI/Ambassador.h)). `microrti::closeConnection` ends the
  connection without Disconnect, whatever the state of the federate, and `microrti::isConnected` tells whether there
  is one.

## Limits

* A process that ends by `std::exit`, or by returning from `main`, with a connected ambassador left ends its
  connections to the RTIs of the network once the static objects of the federate are destroyed, in two seconds at
  most; the RTI resigns the federate with its Automatic Resign Directive. A thread that is calling a service then is
  kept for up to four seconds, and so is an object destroyed later that waits for this thread. A signal, `abort`,
  `_Exit` or `quick_exit` tells the RTI nothing: it may keep the federate joined until the session times out, as for a
  connection that may come back (12.13). On Windows the same goes for a DLL of the federate that has another
  C runtime library than the program, its own (`/MT`) or the Debug one in a Release program: it must end its
  connections itself, before the end of `main`.
* With static libraries on macOS, an object at namespace scope whose constructor made no RTI ambassador is destroyed
  after that: too late for a Resign of its own.
* A child process made by `fork` has none of the threads of the library. It must not use the library, except to
  destroy the RTI ambassadors it has a copy of: that and its end by `exit` leave the connections of the parent alone.
* Windows ends the other threads of a process before it destroys the static objects of its DLLs, and what these
  threads held is never given back. An RTI ambassador in a static object of a DLL of the federate can still be
  destroyed then, which waits for nothing, but every service fails with `RTIinternalError`: a federate that wants its
  own Resign and its own Disconnect calls them before the end of `main`. The static objects of the program itself are
  destroyed before that.
* While Windows destroys the `thread_local` objects of a thread, no other thread of the process begins or ends. The
  destructor of an RTI ambassador, `microrti::closeConnection` and Disconnect wait there for the callback in progress
  as they do elsewhere, and the rest of the end of the connection comes after the end of the thread. Connect fails
  with `RTIinternalError`, except that a thread that never called the library before may connect to an RTI inside the
  process. A callback in progress that ends a connection itself, or joins a thread, would wait for the destructor
  that waits for it: end the connection before the end of the thread then.
* Callbacks in progress on several threads that end the connection of each other's ambassador, or disable each
  other's callbacks, do not wait for each other in a circle: the last to call returns while the callback of the
  other ambassador is still in progress. The federate ambassador of that one must live until its callback returns.
  Evoke Callback and Evoke Multiple Callbacks wait for a callback that another thread evoked, and are part of such
  circles: the one that would close a circle evokes nothing and returns `false` at once. A callback that polls another
  ambassador with them may therefore still be in progress after a callback of that ambassador has destroyed its own.
* A circle through a callback that began after the call that waits for it, as when an ambassador has connected again
  meanwhile, is only taken for one after half a second.
* Two threads that evoke callbacks of one ambassador at once take turns: the second waits for the first to return,
  even with a minimum time of zero.
* A service waits for the answer of the RTI without a time limit of its own.
* Where `unsigned long` has 64 bits, `RangeBounds` above 4294967295 do not fit the Federate Protocol: Set Range Bounds
  refuses them with `InvalidRangeBound`.
* Authorization is the RTI's: the library presents the `Credentials` of the federate. The authorization library holds
  the predefined `HLAauthorizer` of the standard, for programs that ask for it.
* The RTI library stays loaded until the end of the process, also after `dlclose` or `FreeLibrary`. On Windows, with
  the static libraries too, so does the core, `microrti_core.dll`. The files of these DLLs cannot be replaced
  meanwhile.
* On Linux and macOS, the program and the shared objects that are linked to the static libraries, plug-ins for example,
  have each a core of their own, also when they are of one version. `embedded:` is then another RTI in each, and a
  scheme given to `EmbeddedRti::registerScheme` is known only where it was given. Take the shared libraries for
  federates of several of them that meet in the RTI inside the process.
  * `microrti::closeConnection`, `microrti::isConnected` and the functions of `microrti::EmbeddedRti` are then for what
    was made in the same place. With what another place made they fail, or reach one of their own instead.
* With the shared libraries, the RTI library that was loaded first serves all those of the process that ask for one with
  this file name, on Linux, macOS and Windows. The archives for one platform have the same file names in every version.
  What was built with a newer version works with an older one as long as it uses nothing that came later.
* Two versions of the library in one process, in two plug-ins for example, work side by side on Linux and macOS. On
  Windows they do not always: the process has one `microrti_core.dll`, the first that was loaded, wherever the second
  plug-in and its own core are.
  * When that core is newer than the library of a plug-in, the plug-in gets an `RTIinternalError` that tells the two
    interfaces: when it makes its first object, or from Connect with a `microrti::EmbeddedRti` of 0.1.0 or 0.1.1.
  * When it is older, functions may be missing. Windows then does not load the plug-in (`LoadLibrary` fails with the
    error 127), nor start a program linked to such a core (0xC0000139). So it goes for this version with the core of
    0.1.0 or 0.1.1, until the end of the process.
* A shared object that is linked to the static libraries without the CMake target `MicroRTI::rti` has to hide the core:
  on Linux with the option `-Wl,--exclude-libs,libmicrorti_core.a`, on macOS with
  `-Wl,-load_hidden,<directory>/libmicrorti_core.a` in the place of that library. Without it, and with the packages of
  0.1.0 and 0.1.1, it shows the functions of the core. On Linux, linked to the program or loaded with `RTLD_GLOBAL`, it
  gives them to the next one that shows them too; on macOS, to a program that is linked to it and does not hide its
  own.
* On Windows a DLL of the federate may be unloaded with its RTI ambassadors still connected, in static objects: their
  destructors tell the RTI at once that the federate leaves, wait for the callback in progress, and leave the end of
  the threads to the core. To destroy the ambassadors before `FreeLibrary` avoids what is not covered:
  * An ambassador that the DLL never destroys goes on, and its callbacks then run code that is gone.
  * A callback in progress that itself needs the loader of Windows waits for `FreeLibrary`, which waits for it, for
    ever. It needs the loader to load a DLL, and to wait for the end of a thread: among others when it ends another
    connection made in the immediate model, by `microrti::closeConnection`, Disconnect or the destructor.
* On Windows no thread begins or ends either while the constructors and the destructors of the static objects of a DLL
  run, whether `LoadLibrary` loads it or the program is linked to it. Connect to an RTI of the network fails there with
  `RTIinternalError`. An RTI inside the process can be reached, but not a second time by an ambassador whose
  connection in the immediate model has just ended there: Connect fails in the same way.
* To know that a DLL is being unloaded or that a thread is ending, the library asks Windows with a function that the
  documentation of Windows does not mention. It was tried on Windows 11. On a Windows without it, `FreeLibrary` may
  wait for ever for a connected ambassador or for a `microrti::EmbeddedRti`, and so may the end of a thread that has
  a connected ambassador in a `thread_local` object and never called the library before.

## Speed

Over the network, a C++ federate is as fast as a Rust one. With the RTI inside the process, its round trips and time
steps take up to 1.27 times those of a Rust federate that makes a new value for each message, as a C++ federate does;
in the worst case, it delivers 0.73 times as many interactions or updates per second.

Two federates, MicroRTI for C++ 0.2.0 and the Rust client it is built on (0.8.4), Apple M1, medians of 9 runs.
Attributes have 16 octets. The ratio is the median of those of C++ to "Rust, new value" in each run, not the ratio of
the two columns. All the measures and the method are in [`docs/SPEED.md`](docs/SPEED.md).

| `HLA_IMMEDIATE` | C++ | C++ 0.1.0 | Rust, new value | ratio | lowest to highest | Rust, shared value |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Round trip, 16 octets (µs) | 17.2 | 19.0 | 11.7 | 1.22 | 0.73 to 1.62 | 15.3 |
| Round trip, 64 KiB (µs) | 18.0 | 19.9 | 17.2 | 1.04 | 0.92 to 1.07 | 10.4 |
| Round trip, 1 MB (µs) | 66.0 | 67.8 | 67.3 | 0.98 | 0.89 to 1.06 | 11.8 |
| Interactions, 16 octets (per s) | 289 000 | 210 000 | 266 000 | 1.07 | 0.74 to 1.30 | 295 000 |
| Interactions, 64 KiB (per s) | 139 000 | 115 000 | 155 000 | 0.90 | 0.84 to 1.05 | 324 000 |
| Round trip, 10 attributes (µs) | 20.2 | 24.7 | 17.3 | 1.15 | 0.84 to 1.38 | 15.9 |
| Round trip, 100 attributes (µs) | 84.3 | 115 | 81.1 | 1.04 | 0.99 to 1.12 | 74.7 |
| Time step with a message (µs) | 41.4 | 43.4 | 36.5 | 1.17 | 1.08 to 1.33 | |

| `HLA_EVOKED` | C++ | C++ 0.1.0 | Rust, new value | ratio | lowest to highest | Rust, shared value |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Round trip, 16 octets (µs) | 10.5 | 13.0 | 9.4 | 1.24 | 0.81 to 1.47 | 7.9 |
| Round trip, 64 KiB (µs) | 23.4 | 23.0 | 19.7 | 1.16 | 0.68 to 1.77 | 15.7 |
| Round trip, 1 MB (µs) | 85.7 | 71.0 | 67.5 | 1.27 | 0.65 to 1.46 | 17.6 |
| Interactions, 16 octets (per s) | 286 000 | 243 000 | 304 000 | 0.90 | 0.81 to 1.01 | 313 000 |
| Interactions, 64 KiB (per s) | 119 000 | 88 300 | 112 000 | 0.99 | 0.61 to 1.23 | 221 000 |
| Round trip, 10 attributes (µs) | 17.5 | 22.3 | 15.3 | 1.18 | 0.74 to 1.60 | 13.7 |
| Round trip, 100 attributes (µs) | 77.8 | 104 | 76.2 | 1.03 | 0.99 to 1.08 | 66.4 |
| Time step with a message (µs) | 21.7 | 24.0 | 17.7 | 1.22 | 1.11 to 1.30 | |

* **Large values are faster in Rust**, where the same buffer, or the one that was received, is sent again without a copy
  ("Rust, shared value"); the C++ interface has each value copied. With an answering federate written as comes naturally
  in each language, a round trip takes 1.4 times that of Rust (`HLA_IMMEDIATE`) and 1.5 times (`HLA_EVOKED`) with
  64 KiB, 2.9 and 2.8 times with 1 MB.
* **The runs differ much**: a program measured against itself gave medians from 0.94 to 1.17. A second series, made
  later in the same night, gave 1.27 again for the worst round trip or time step; the 0.73 above is from there, for
  interactions of 1 KiB with `HLA_IMMEDIATE`, where the first series had 0.98.
* **The ratios published with 0.1.0** were to "Rust, shared value" and do not compare with these. The column "C++ 0.1.0"
  does: it was measured in the same runs, on the Rust client 0.8.3 that version is built on.

## Building

A build needs CMake 3.19 or newer, a C++14 compiler and [Rust](https://rustup.rs/) 1.88 or newer: `cargo` compiles
the core (`native/`), on the crates of MicroRTI that `native/Cargo.toml` names.

```sh
cmake -S . -B build
cmake --build build -j 4
ctest --test-dir build --output-on-failure -j 4
cmake --install build --prefix <directory>
```

| Option of CMake | Effect |
| --- | --- |
| `BUILD_SHARED_LIBS=OFF` | static libraries |
| `MICRORTI_CORE_LIBRARY=<file>` | takes a core already built, and needs no Rust |
| `MICRORTI_BUILD_TESTS=OFF`, `MICRORTI_BUILD_EXAMPLES=OFF` | neither tests nor examples |
| `MICRORTI_WERROR=ON` | the warnings of the compiler are errors |
| `MICRORTI_COMPILER_MARKER=<marker>` | the compiler marker in the file names of the libraries |

The network tests need the `microrti` server of MicroRTI: the file named by the environment variable
`MICRORTI_BIN`, or the one of a checkout of the MicroRTI repository built next to this one. Without one, `ctest`
says that `test_core_network` is skipped. The names of the libraries, the archives of a version and what is tried
before one is published: [`docs/RELEASING.md`](docs/RELEASING.md).

Most of the services, the callbacks and the enumerations in `src/core/` are generated by `tools/gen_cpp.py` from
`proto/` and the C++ API; see [`AGENTS.md`](AGENTS.md).

## Licence

Apache-2.0, see [`LICENSE`](LICENSE). The C++ API in `include/RTI/` and the files of `proto/` are IEEE material,
reprinted with permission from IEEE 1516.1(TM)-2025 (see [`NOTICE`](NOTICE)).
