# Conformance: what MicroRTI for C++ claims, its limits, and its choices

No authority certifies an implementation of HLA 4 today, so this library is not certified, and it never
calls itself "HLA Conforming": IEEE 1516.1 clause 13 keeps that label for results certified by a
recognized authority. What it can do is say exactly what it claims and prove it. This page gathers:

* what the library claims, and where the proof of each claim is;
* the limits it declares, and what it adds to the standard API;
* the choices it made where the standard or its C++ API leave room: a point they do not settle, or settle
  twice in two different ways. Each choice gives its clause, the question, the answer, the reason and a test
  that fails if the behaviour changes;
* its known deviations from the text;
* the inconsistencies of the C++ API noticed on the way.

The library is the federate side of HLA 4: what a service does is decided by the RTI it connects to. With
MicroRTI, the choices of the RTI are on the [conformance page of MicroRTI](https://github.com/microrti/microrti/blob/main/docs/CONFORMANCE.md);
with another RTI, they are that RTI's. This page is about what happens in the library: the C++ API, the
conversion of its arguments and callbacks, the logical times, the encoding helpers, the threads and the life
of an ambassador.

The standard is cited by clause number and paraphrased: its text is licensed and is not reproduced here.
"1516.1" and "1516.2" are IEEE Std 1516.1-2025 and IEEE Std 1516.2-2025; a clause without a prefix is one of
1516.1, whose Annex C is the C++ API and 12.12 its mapping. A test is cited by the name of its `TEST_CASE` and
links to its file; [`tools/check_conformance.py`](../tools/check_conformance.py) checks that every test this page
cites exists.

## What the library claims

* **The C++ API of 1516.1** (Annex C, 12.12): the headers `RTI/` as the standard publishes them, without addition
  or change, and the definition of what they declare. Every method of `RTIambassador` sends the request of its
  service in the Federate Protocol (Annex D, 12.13.3.3), every callback hands each field of its message to its
  argument, and each method raises exactly the exceptions its declaration documents. Proof:
  [every method of the RTI ambassador is tested here or by hand](../tests/core/services_test.cpp),
  [every service sends its request and returns the answer](../tests/core/services_test.cpp),
  [every service raises the exceptions of its declaration, and any other as RTIinternalError](../tests/core/services_test.cpp),
  [every callback reaches its method with what it carries](../tests/core/callbacks_test.cpp).
* **The three libraries of 12.12.1.1**, the RTI library, the logical time library and the authorization library, under
  the file names of SISO-REF-080: they export what the headers declare and nothing else, and a federation may put its
  own logical time library in the place of this one. Proof: the tests `exports_*` and `package_*` of
  [`tests/package/`](../tests/package/CMakeLists.txt).
* **The standardized time types** (12.4): `HLAinteger64Time` and `HLAfloat64Time`, with their intervals and factories.
  Their octets and their arithmetic are those of the Rust client of MicroRTI. Proof:
  [the integer time answers like the Rust client](../tests/time/vectors_test.cpp),
  [the float time answers like the Rust client](../tests/time/vectors_test.cpp),
  [the standard factories are found by name, float being the default](../tests/time/common_test.cpp).
* **The encoding helpers** (12.12.4.2, 1516.2 4.14): the classes of `RTI/encoding/`, whose elements give the octets of
  the Rust crates of MicroRTI. Proof:
  [the C++ elements encode what the Rust crate encodes](../tests/encoding/rust_vectors_test.cpp).
* **Concurrency and reentrancy** (12.8): services may be invoked from any thread, also while callbacks are delivered;
  with `HLA_EVOKED` the callbacks run on the thread that evokes them; a callback may invoke every service but the six
  of 12.8, which raise `CallNotAllowedFromWithinCallback`. Proof:
  [many threads use one ambassador while its callbacks arrive](../tests/core/federation_test.cpp),
  [the six services 12.8 forbids within a callback, and one it allows](../tests/core/callbacks_test.cpp),
  [a federate answers within its callbacks](../tests/core/federation_test.cpp).
* **The Federate Protocol** (12.13) through the Rust client of MicroRTI, over TCP, TLS, WebSocket and secure WebSocket.
  Proof: [two federates through the server, over TCP](../tests/core/network_test.cpp),
  [two federates through the server, over TLS](../tests/core/network_test.cpp),
  [two federates through the server, over WebSocket](../tests/core/network_test.cpp),
  [two federates through the server, over secure WebSocket](../tests/core/network_test.cpp).

What is not established: no formal conformance test (clause 13) has been run. The library is tested against
MicroRTI, inside the process and as a server, next to federates written in Rust, Python and Java.

## Declared limits

| Area | Limit | Test |
| --- | --- | --- |
| Logical time (4.1.5) | Joining a federation execution of another time implementation takes the factory that `LogicalTimeFactoryFactory` gives for its name, and raises `CouldNotCreateLogicalTimeFactory`, the join undone, when there is none. MicroRTI itself creates only the two standardized ones and refuses another name at Create. | [a federation execution with logical times nobody knows is left again](../tests/core/connection_test.cpp) |
| Encoding (1516.2 4.14.10.5) | One decoded value has at most 65 536 array elements that take no octets, those of nested arrays and of the alternatives of extendable variant records together; more is an `EncoderException`. The bound is that of the Rust crates: it limits what a hostile count can claim. | [elements without octets decode on their count, up to 65536 in one value](../tests/encoding/arrays_test.cpp), [the elements without octets of one value count together](../tests/encoding/arrays_test.cpp) |
| Encoding (1516.2 4.14.10.2) | An `HLAvariantRecord` given only some of the variants of its datatype, where nothing says that there are others, is encoded as if there were none, and its octet boundary may be too small. This holds for an array when its prototype and all its elements leave out the same variant: no element tells that it is missing. | [a record given some of its variants is taken at its word where nothing says there are others](../tests/encoding/described_elements_test.cpp) |
| Encoding | The depth of nested elements is not limited: it comes from the type the federate builds, and the octets received cannot add to it. | not tested |
| `HLAother` (1516.2 4.14.8, 4.14.10.2) | The API has no way to name the alternative of the enumerators that are not listed, and the library adds none. | [a variant record refuses a discriminant it does not know, and the fields after it are not misread](../tests/encoding/variant_records_test.cpp) |
| Evoke Callback | Two threads that evoke the callbacks of one ambassador take turns, even with a minimum time of zero. | not tested |
| Two ambassadors | Where callbacks in progress end the connection of each other's ambassador, or disable each other's callbacks, in a circle, the last to call returns while the callback of the other ambassador is still in progress: the federate ambassador of that one must live until its callback returns. Evoke Callback and Evoke Multiple Callbacks wait for a callback that another thread evoked, and return `false` at once where that would close a circle. A circle through a callback that began after the call that waits for it is only taken for one after half a second. | [an evoke function and a Connect that would close a circle do not wait](../tests/native/circle_test.cpp), [a circle is seen when the ambassador in it has connected again meanwhile](../tests/native/circle_test.cpp), [callbacks that end each other's connection in a circle, or disable each other's callbacks, all return](../tests/core/circle_test.cpp), [the server vanishes, and each Connection Lost ends the connection of the next federate](../tests/core/circle_test.cpp) |
| Time limit | A service waits for the answer of the RTI without a time limit of its own. | not tested |
| End of the process | A process that ends by a signal, `abort`, `_Exit` or `quick_exit` with a connected ambassador does not tell the RTI, which over the network may keep the federate joined until the session times out (12.13). One that ends by `std::exit` or by returning from `main` ends its connections, in two seconds at most ([the scenarios](../tests/core/exit_program.cpp)); a thread that is calling a service then is kept for up to four, and so is an object destroyed later that waits for it. With static libraries on macOS, that comes before the destruction of the objects at namespace scope whose constructor made no RTI ambassador. | not tested |
| End of the process on Windows | Windows ends the other threads of a process before it destroys the static objects of its DLLs. In the destructor of such an object every service is an `RTIinternalError`; the destructor of an RTI ambassador and `closeConnection` return at once ([the scenarios](../tests/core/exit_library.cpp)). | not tested |
| End of a thread on Windows | While Windows destroys the `thread_local` objects of a thread, no other thread of the process begins or ends. The destructor of an RTI ambassador, `closeConnection`, Disconnect and Resign Federation Execution work there, but the threads of the connection end after that thread, and Connect is an `RTIinternalError` ([the scenarios `thread-local`](../tests/core/exit_program.cpp)). | not tested |
| Process made by `fork` | It has none of the threads of the library, and must not use the library except to destroy the RTI ambassadors it has a copy of; Connect, Disconnect, Join and Resign on one of these are an `RTIinternalError`. The connections of the parent go on ([the scenario `fork`](../tests/core/exit_program.cpp)). | not tested |
| Encoding (Annex C) | A reference that `get` of an array returned may be of an element that no longer exists after `decode` or `decodeFrom`: an element that lacks variants the others have is replaced by one that has them. | not tested |

## What the library adds to the standard API

The headers `RTI/` are untouched. The additions are in the namespace `microrti`, in the headers `MicroRTI/`; a federate
that uses only the standard API never meets them.

| Addition | What it does | Test |
| --- | --- | --- |
| `closeConnection`, `isConnected` ([`MicroRTI/Ambassador.h`](../include/MicroRTI/Ambassador.h)) | The end of the connection without Disconnect, whatever the state of the federate, also within a callback; whether there is a connection. | [closeConnection ends the connection of a joined federate, which the RTI resigns](../tests/core/embedded_test.cpp) |
| `setCallbackFailureHandler` ([`MicroRTI/Ambassador.h`](../include/MicroRTI/Ambassador.h)) | A function told of every exception that leaves a callback, in the place of a line on the standard error stream. | [the function told of the exceptions of callbacks may throw, replace itself and invoke services](../tests/core/callbacks_test.cpp) |
| `EmbeddedRti`, the address `embedded:` ([`MicroRTI/EmbeddedRti.h`](../include/MicroRTI/EmbeddedRti.h)) | An RTI inside the process, reached by its own ambassadors, by the RTI address `embedded:` or by an address scheme it registers. | [the address embedded: and EmbeddedRti::shared are the same RTI](../tests/core/embedded_test.cpp), [a registered address scheme reaches its RTI until it is removed](../tests/core/embedded_test.cpp) |
| `FomUrlPolicy` | Which FOM modules named by URL an embedded RTI reads, and its time limit. | [the policy and the time limit of the FOM modules an RTI reads by URL](../tests/core/embedded_test.cpp) |
| `MICRORTI_AUTHORIZER_PASSWORD` | The environment variable that holds the password of the predefined authorizer (see the choices on authorization). | [the matching password alone is authorized](../tests/time/authorization_test.cpp) |

## Choices where the standard leaves room

### Services and their arguments (Annex C, 12.12, 1.6)

| Clause | Question left open | Choice | Why | Test |
| --- | --- | --- | --- | --- |
| Annex C, 12.13.3.3 | An exception that the RTI reports and the declaration of the service does not document: the Federate Protocol carries any exception by its name. | `RTIinternalError`, whose message names the exception reported. | A federate catches what the declaration documents; the name stays readable. | [every service raises the exceptions of its declaration, and any other as RTIinternalError](../tests/core/services_test.cpp) |
| Annex C, 1.6 | An argument that is no enumerator of its type, which a conversion makes possible in C++. | The exception of the service for that argument (`InvalidResignAction`, `InvalidOrderType`...), or `RTIinternalError` where it documents none; `NotConnected` and `FederateNotExecutionMember` come first. Nothing is sent. | The Federate Protocol has no value for it; the order is that of 1.6. | [a value that is no enumerator](../tests/core/services_test.cpp) |
| 4.5, 4.11, 5.8 | A default argument left empty: the logical time implementation name, the update rate designator, the MIM designator, the additional FOM modules. | The message that has no such field is sent. | The RTI applies its own default. | [every service sends its request and returns the answer](../tests/core/services_test.cpp), [the forms of Join Federation Execution](../tests/core/connection_test.cpp) |
| 1.6, clause 8 | A logical time or an interval of another time implementation than the federation execution's. | Sent as no time at all: the RTI refuses it with `InvalidLogicalTime` or `InvalidLookahead`, or with an exception listed after these when one applies. A query given such a time to fill raises `RTIinternalError` and leaves it as it was. | By 1.6 the exception listed last wins, and only the RTI knows the states those exceptions describe; the octets of a time of the other implementation have the same length and would be read as a valid time. | [a time or an interval of another implementation is not sent for one of this](../tests/core/connection_test.cpp) |
| 4.1.5, 12.12.1.1 | Where the factory of the logical times of the federation execution comes from, the two standardized names included. | Always from `LogicalTimeFactoryFactory`. | The federation may have replaced the library that holds it. | [the time factory is that of the federation execution](../tests/core/connection_test.cpp) |
| 9.1.7, 12.13.3.3 | The Federate Protocol conveys the regions of a reflection or a received interaction as their ranges, not as handles. | The library makes a region handle that holds the ranges. It answers Get Dimension Handle Set and Get Range Bounds (10.26, 10.27) itself, also after encoding and decoding, once the RTI has said, asked with Query Logical Time (8.18), that neither a save nor a restore is in progress; every other service sends it as it is and the RTI refuses it. | The RTI knows no handle for such a region; 10.26 and 10.27 are the services 9.1.7 allows on it. | [the services that read a conveyed region answer without the RTI](../tests/core/connection_test.cpp), [regions filter interactions, and are conveyed](../tests/core/federation_test.cpp) |
| 10.28, 1.6 | A range bound is an `unsigned long`, 64 bits wide on Linux and macOS, and a 32-bit number in the Federate Protocol. | A bound above 2^32 - 1 is `InvalidRangeBound`, unless another exception of the service applies, which the RTI is asked. The message gives the bounds of the federate. | Every other exception of the service wins over `InvalidRangeBound`, and only the RTI knows whether one applies. | [range bounds the Federate Protocol cannot carry are invalid](../tests/core/connection_test.cpp) |

### FOM module designators (12.12.5, 12.13.3.3)

| Clause | Question left open | Choice | Why | Test |
| --- | --- | --- | --- | --- |
| 12.12.5 | Whose file a path or a `file:` URI names when the federate and the RTI are on different machines. | The federate's: the library reads it and sends its content, which every RTI accepts. | A URL the RTI should read can name it by another scheme. | [a path or a file URI names a file of the federate](../tests/core/fom_designator_test.cpp) |
| 12.12.5 | A `file:` URI with a fragment, a query, a malformed escape or, elsewhere than on Windows, another host. | `CouldNotOpenFOM` (`CouldNotOpenMIM`), which says why. | The file it would name is not the one meant. | [a file has any name, escaped in a URI](../tests/core/fom_designator_test.cpp) |
| 12.13.3.3 | A file of the federate that is a ZIP archive. | Sent as a compressed module. | The Federate Protocol has that form; the RTI opens it. | [a ZIP archive is sent as a compressed module](../tests/core/fom_designator_test.cpp) |
| 12.13.3.3 | Any other URL (`http:`, `https:`...). | Sent as it is: the RTI reads it on its own host, if it reads URLs of that scheme. | The federate may not reach what the RTI reaches, and the RTI decides what it reads. | [a URL is read by the RTI, whose policy decides](../tests/core/fom_designator_test.cpp) |
| 4.5.5, 4.11.5 | Which exception a file the library cannot use gives, and in which order. | `CouldNotOpenFOM` or `CouldNotOpenMIM` for a file that cannot be opened, the MIM before the modules; a file that is no module is sent and judged by the RTI; `NotConnected` comes before any file is read. | 4.5.5 lists the MIM exceptions after the module ones, and `NotConnected` after both. | [a module that cannot be read is reported](../tests/core/fom_designator_test.cpp), [services need a connection, then a federation execution](../tests/core/embedded_test.cpp) |
| 4.5 | The designator of the standard MIM given as the MIM of the federate. | `DesignatorIsHLAstandardMIM`, raised by the library: no file of that name is looked for. | 4.5 reserves the designator. | [a module that cannot be read is reported](../tests/core/fom_designator_test.cpp) |

### Callbacks and threads (12.8, 4.4, 10.57 to 10.60)

| Clause | Question left open | Choice | Why | Test |
| --- | --- | --- | --- | --- |
| 12.8 | On which thread the callbacks of the model `HLA_IMMEDIATE` run. | A thread of the ambassador, one per connection. | The callbacks of one federate never run at once. | [in the immediate model the callbacks come on a thread of the library](../tests/core/callbacks_test.cpp) |
| 12.8 | One federate ambassador given to several RTI ambassadors: no two of them may call it at once, but a callback may invoke services on the connection of another one, some of which wait for the callback in progress there. | Their callbacks take turns. While a callback ends or evokes another connection of the same federate ambassador, the callbacks of that connection may run in it. | Two threads never run in the object at once, and the library never waits in a circle there. | [a federate ambassador given to several connections is entered by one thread at a time](../tests/core/callbacks_test.cpp), [a callback ends another connection of the same federate ambassador while that one is waiting to enter](../tests/core/callbacks_test.cpp), [a callback evokes the callbacks of another connection of the same federate ambassador](../tests/core/callbacks_test.cpp) |
| 12.8, 12.13 | A callback that throws something else than `FederateInternalError`. | Whatever it throws is reported to the RTI as `FederateInternalError`, with its text when it has one, and is a line on the standard error stream; the next callbacks are delivered. | A failed callback must not stop the delivery nor reach the thread that evokes; its author must hear of it. | [what a callback throws is told to the RTI and stops nothing else](../tests/core/callbacks_test.cpp), [without a function of the federate, an exception of a callback is one line on the standard error stream](../tests/core/callbacks_test.cpp) |
| 10.57, 10.58 | Evoke without a connection: the services have no precondition. | It waits for its minimum time and returns `false`. | Nothing can be delivered. | [services need a connection, then a federation execution](../tests/core/embedded_test.cpp) |
| 10.57, 10.58 | A minimum time that is negative, infinite or no number. | Negative and NaN are zero; an infinite one waits for a callback. | The clauses give no exception for it. | [the times given to Evoke](../tests/native/ambassador_test.cpp) |
| 10.59, 10.60, 4.3 | Enable Callbacks, Disable Callbacks and Disconnect without a connection. | Accepted, without exception. | There is nothing to undo, and none of their exceptions describes the case. | [services need a connection, then a federation execution](../tests/core/embedded_test.cpp) |
| 10.60 | Disable Callbacks while a callback runs on another thread. | It returns once that callback has returned; no other callback begins after it. | A guard that returns while a callback still runs guards nothing. | [Disable Callbacks and Disconnect wait for the callback in progress](../tests/core/callbacks_test.cpp) |
| 4.4 | When Connection Lost is delivered, and what a service meets after the loss. | Once, like any callback: with `HLA_EVOKED` at the next evoke. Services raise `NotConnected`, within that callback too. | The callback models decide when callbacks run; a lost connection is no connection. | [Connection Lost](../tests/core/callbacks_test.cpp), [a service that meets the lost connection leaves the ambassador not connected](../tests/core/network_test.cpp) |
| 4.11 | Which logical times another thread is given while Join has not returned. | It waits for the Join and gets those of the federation execution; a callback of that moment knows them already. | The times of another implementation would be misread. | [a thread that asks for the times of the federation during a Join is given these or none](../tests/core/federation_test.cpp), [a callback knows the logical times of its Join before the Join has returned](../tests/core/callbacks_test.cpp) |

### The life of an ambassador (outside the standard)

| Clause | Question left open | Choice | Why | Test |
| --- | --- | --- | --- | --- |
| 4.1.6 | The destructor of an ambassador that is still connected, or whose federate is still joined. | It ends the connection: the RTI resigns the federate with its Automatic Resign Directive. | A destructor cannot raise an exception nor choose a resign action. | [the destructor of an ambassador lets the RTI resign its federate](../tests/core/embedded_test.cpp), [the destructor of an ambassador ends its session with the server at once](../tests/core/network_test.cpp) |
| silent | How long the federate ambassador must live. | Until the end of the connection returns: Disconnect, `closeConnection` and the destructor wait for the callback in progress. | The federate ambassador may then be destroyed next. | [the end of a connected ambassador waits for the callback in progress and lets go of the federate](../tests/core/callbacks_test.cpp) |
| silent | An ambassador destroyed within one of its own callbacks. | Accepted: the destructor does not wait, and nothing is delivered afterwards. | Waiting there would be waiting for itself. | [an ambassador may end inside its own callback](../tests/core/callbacks_test.cpp) |
| silent | An ambassador that ends while another of its threads waits for the RTI. | That thread is freed. | It would wait for ever. | [the end of an ambassador frees a thread that waits for the RTI](../tests/core/callbacks_test.cpp) |

### Logical times (12.3, 12.4, Annex C)

| Clause | Question left open | Choice | Why | Test |
| --- | --- | --- | --- | --- |
| Annex C | The exception for an operand of another time implementation: the headers of the abstract classes and those of the standardized types document two different ones. | The exception names the kind of the argument at fault: `InvalidLogicalTime` for a time, `InvalidLogicalTimeInterval` for an interval. The object keeps its value. | As in the Rust client. | [a time or an interval of another type is refused and changes nothing](../tests/time/common_test.cpp) |
| 12.4, Annex C | A sum that overflows or is not finite; the headers document `IllegalTimeArithmetic` for `setToDifference` only. | `IllegalTimeArithmetic` for every operation. The object keeps its value. | The value would not be a time. | [integer: a time that overflows is IllegalTimeArithmetic and stays as it was](../tests/time/integer64_test.cpp), [float: a time that is not finite is IllegalTimeArithmetic and stays as it was](../tests/time/float64_test.cpp) |
| 12.4.2 | `HLAfloat64Time`: 12.4.2 makes epsilon always change a time; what of another interval that rounding absorbs? | Any interval that is not zero moves the time, to its neighbour if need be. | One rule for every interval: a time plus a positive interval is always later. | [float: an interval that rounding would absorb moves a time to its neighbour](../tests/time/float64_test.cpp) |
| 12.4.2 | `HLAfloat64Interval`: an interval plus or minus an interval that rounding absorbs. | The rounded sum. The Java client differs here, because the comments of the Java API ask for a change. | The C++ API is silent. | [float: intervals add and subtract, rounded like any sum](../tests/time/float64_test.cpp) |
| Annex C | The sign of `setToDifference`. | That of `minuend - subtrahend`. | The names of the parameters. | [integer: the difference of two times has the sign of minuend - subtrahend](../tests/time/integer64_test.cpp), [float: the difference of two times has the sign of minuend - subtrahend](../tests/time/float64_test.cpp) |
| 12.4, Table 21 | Values outside the usual ones: NaN, infinities, negative zero, negative times. | A NaN is refused everywhere; infinities and negative values are accepted, the RTI judges them; `-0.0` equals `0.0` and keeps its sign in the octets. | A value is refused only when it is no value. | [float: a NaN is refused everywhere and changes nothing](../tests/time/float64_test.cpp), [float: negative zero keeps its sign and equals zero](../tests/time/float64_test.cpp) |
| Annex C | Octets after the value when decoding. | `VariableLengthData` holds exactly eight octets; a buffer with a size may be longer, and its first eight octets are read. | The data are one encoded value; a buffer is a place in memory. | [encoded data are eight octets, a buffer has at least eight](../tests/time/common_test.cpp) |
| 12.3 | The printable form. | The decimal number for the integers; the shortest decimal number that reads back as the value for the floats, whatever the locale. | Only a printable form is asked for. | [integer: the text is the decimal number](../tests/time/integer64_test.cpp), [float: the text is the shortest decimal number that reads back as the value](../tests/time/float64_test.cpp) |

### Encoding helpers (12.12.4.2, 1516.2 4.14)

The octets are those of the Rust crates of MicroRTI, whose choices are in the section on the encoding of data of the
[conformance page of MicroRTI](https://github.com/microrti/microrti/blob/main/docs/CONFORMANCE.md). The rows below are
what the C++ classes add.

| Clause | Question left open | Choice | Why | Test |
| --- | --- | --- | --- | --- |
| Annex C | Where the padding of `encodeInto` and `decodeFrom` counts from, in a buffer that already holds octets. | From the beginning of the element, not of the buffer: `encodeInto` appends exactly the octets of `encode`. Elements inside a record or an array are aligned by it. | The headers speak of appending and of an index; a `std::vector` has no alignment of its own. | [the C++ elements encode what the Rust crate encodes](../tests/encoding/rust_vectors_test.cpp) |
| 1516.2 4.14.10.2 | An enumerator that selects no alternative: the API has no method for it. | `setDiscriminant` with a discriminant that has no variant declares it: the record is then the discriminant alone, and `getVariant` fails. `HLAvariantRecord` decodes a discriminant that has a variant or was declared, and refuses any other with an `EncoderException`, unchanged. | Skipping an unknown alternative without its length would misread the fields after it. | [a discriminant declared without alternative is the variant record](../tests/encoding/variant_records_test.cpp), [a variant record refuses a discriminant it does not know, and the fields after it are not misread](../tests/encoding/variant_records_test.cpp) |
| 1516.2 4.14.10.2, Annex C | Where the elements of an array are placed when they do not all have every variant of their datatype: the octet boundary of an `HLAvariantRecord` depends on all of them, the array templates make their prototype with `T()`, which has none, and the `isSameTypeAs` of `HLAvariantRecordT` compares the class alone. | By what the prototype, the elements, those the array had before, and the parts of all of them say together. An element that gives a variant, or another part, another octet boundary than the others is refused with an `EncoderException`: when it is given, or when the array is encoded or decoded if it is of the caller and changed since then. So is one that holds a discriminant without the variant another has. An element the array makes to decode knows the variants of all; one of the caller keeps its own, and is refused a value it has no variant for. | The elements of an array are of one datatype: one description serves them all, and the octets are those of the datatype. | [one description serves every element of an array](../tests/encoding/described_elements_test.cpp), [a description serves the variants inside the elements](../tests/encoding/described_elements_test.cpp), [the octets are those of the datatype, or there are none](../tests/encoding/described_elements_test.cpp), [elements that describe different datatypes are refused](../tests/encoding/described_elements_test.cpp), [an element that holds a discriminant without the variant another has is refused](../tests/encoding/described_elements_test.cpp), [an array that was emptied keeps what its elements said](../tests/encoding/described_elements_test.cpp), [the array of a template places variant records as 4.14.10 has it](../tests/encoding/prototypes_test.cpp), [an element of the caller that gets another octet boundary after it was added](../tests/encoding/prototypes_test.cpp) |
| 1516.2 4.14.10.2, Annex C | `set`, `setElementPointer`, `setVariant` and `setVariantPointer` of a record, given a variant record that has fewer variants than the one it replaces. | It is placed by what both say, and keeps the variants it has: another discriminant is refused when decoding. One that contradicts the former is refused as an element of another datatype. | The datatype of the field does not change with its value. | [an element that replaces another in a record is placed by what both say](../tests/encoding/described_elements_test.cpp), [an element that replaces another is not given a value it does not have](../tests/encoding/described_elements_test.cpp), [a value goes into an element of the caller that describes more, or less](../tests/encoding/described_elements_test.cpp) |
| 1516.2 4.14.10.2 | An `HLAvariantRecord` without variants, or an array of them that nothing describes: nobody can tell its octet boundary. | `EncoderException` both ways, with a message that says to give a prototype, where its place depends on it: behind another field, in an array, among the variants of an `HLAvariantRecord`. Alone or as the first field it is encoded and decoded, the array without elements. A receiver makes the array with `HLAvariableArray(prototype)`. An `HLAextendableVariantRecord` without variants is accepted, and passes on what it receives. | The octets could be wrong and nothing would say so; the octet boundary of an extendable record is always 8. | [an array of variant records nothing has described](../tests/encoding/prototypes_test.cpp), [a variant record nobody describes has its place where no other octet comes before it](../tests/encoding/described_elements_test.cpp), [a variant record without variants has no place in a record](../tests/encoding/prototypes_test.cpp), [an array of extendable records nothing has described passes them on](../tests/encoding/prototypes_test.cpp) |
| 1516.2 4.14.10.2, Annex C | What the C++ API makes different from MicroRTI for Java, which follows the same rule. | A record that has nothing but discriminants declared by `setDiscriminant` counts as one without variants; in Java a discriminant associated with `null` is an explicit statement. `encodeInto` places an element from its own beginning, so it takes one that nothing describes whatever the buffer holds. What contradicts the prototype is refused; in Java the elements prevail over the factory. | `setDiscriminant` also selects, so it does not say that there are no variants; the prototype is given by the federate, and `isSameTypeAs` compares with it. | [a variant record nobody describes has its place where no other octet comes before it](../tests/encoding/described_elements_test.cpp), [an element of another datatype is refused, whether the prototype has variants or took them](../tests/encoding/prototypes_test.cpp) |
| 1516.2 4.14.10.3 | An alternative that an extendable record does not know. | Skipped by its length, kept, and passed on when the record is encoded again. | The record states the length of what it skips. | [the octets of an alternative that is not known are skipped, kept and passed on](../tests/encoding/variant_records_test.cpp) |
| Annex C | Whether `isSameTypeAs` compares the discriminants declared without a variant. | It does not. | `setDiscriminant` declares and selects: selecting would change the type. | [a declaration does not make another datatype](../tests/encoding/variant_records_test.cpp) |
| Annex C | `addVariant` for a discriminant that has a variant, `setVariant` for one that has none; which methods select. | Both are refused. Each method that names a discriminant selects it. | The headers call the discriminants unique, and describe the methods so. | [what is given to a variant record is checked](../tests/encoding/variant_records_test.cpp), [each way to name a discriminant selects it](../tests/encoding/variant_records_test.cpp) |
| Annex C | `set` of an element that was given by pointer. | The value is written into the element of the caller. An element the container owns is replaced by a copy. | The caller gave the pointer to read and write there. | [an element of the caller in a fixed array is read and written, and not deleted](../tests/encoding/arrays_test.cpp), [a field of the caller is read and written, and not deleted](../tests/encoding/fixed_record_test.cpp) |
| 1516.2 4.14.4, 4.14.5 | Text a string can hold and the datatype cannot: a character above 0x7F in `HLAASCIIstring`, half a surrogate pair in `HLAunicodeString`. | Refused when encoding and when decoding. | `set` documents no exception, and the text may be in the memory of the caller. | [a character that is not ASCII is refused both ways](../tests/encoding/strings_test.cpp), [half a surrogate pair is refused both ways](../tests/encoding/strings_test.cpp) |
| Annex C | `wchar_t` has 16 bits on Windows and 32 elsewhere. | The octets are the same: with 32 bits a character outside the first plane becomes two code units. `HLAunicodeChar` is one code unit, and refuses such a character. | The datatypes are defined in UTF-16. | [a wchar_t of 16 bits and one of 32 bits give the same octets](../tests/encoding/strings_test.cpp), [a character that takes two code units does not fit in HLAunicodeChar](../tests/encoding/simple_elements_test.cpp) |
| 1516.2 4.14.4 | A decoded `HLAboolean` other than 0 and 1; the payload of a NaN. | The boolean is refused; floats keep their bits. | A `bool` has no third value. | [booleans](../tests/encoding/simple_elements_test.cpp), [floats keep their bits](../tests/encoding/simple_elements_test.cpp) |
| Annex C | `HLAoctetPair`: which member of the `std::pair` is which octet. | `first` is the most significant octet. | Otherwise the big-endian and the little-endian pair would be the same. | [octets, bytes and octet pairs](../tests/encoding/simple_elements_test.cpp) |
| Annex C | Opaque data in the memory of the caller, given more octets than it holds. | Refused; the memory of the caller is never allocated again. | It is the caller's. | [opaque data in the memory of the caller](../tests/encoding/opaque_data_test.cpp) |
| Clause 11 | The helpers of logical times: what they hold without a value, and who decodes them. | As in the MIM, an element count and the octets of the time; no value is the empty array. The octets are decoded by the time given to `get`, which refuses what is no value of its type. | The encoded form does not say which time implementation made it. | [a time is a count and its encoded form](../tests/encoding/logical_times_test.cpp), [a time that is not defined is the empty array](../tests/encoding/logical_times_test.cpp), [the time says which octets are a value, and is left as it was by the others](../tests/encoding/real_times_test.cpp) |

### Authorization (12.5, 12.6)

The RTI judges the credentials a federate presents at Connect. The authorization library holds the predefined
authorizer for the programs that ask `AuthorizerFactoryFactory` for it.

| Clause | Question left open | Choice | Why | Test |
| --- | --- | --- | --- | --- |
| 12.6 | Where the password of the predefined `HLAauthorizer` comes from: the API has no parameter for it. | The environment variable `MICRORTI_AUTHORIZER_PASSWORD`, in UTF-8, read when the authorizer is made. | It is not in the program nor in its arguments. | [the matching password alone is authorized](../tests/time/authorization_test.cpp), [an authorizer keeps the password there was when it was made](../tests/time/authorization_test.cpp) |
| 12.6 | The variable is absent, empty or not UTF-8. | Nothing is authorized. | A missing setting must not open the door. | [without a password nothing is authorized](../tests/time/authorization_test.cpp) |
| 12.6 | `HLAplainTextPassword` made from octets that are no string. | Kept as they are; reading the password raises `CouldNotDecode`. | The credentials may be passed on to the RTI, which judges them. | [encoded password data are kept as they are and decoded on request](../tests/time/authorization_test.cpp) |

## Known deviations

| Clause | What the text asks | What the library does, and why | Test |
| --- | --- | --- | --- |
| 4.5.5, 4.11.5, 1.6 | An exception listed later wins: `FederationExecutionAlreadyExists` and `Unauthorized` over `CouldNotOpenFOM` in Create, `SaveInProgress`, `RestoreInProgress`, `FederateAlreadyExecutionMember` and `Unauthorized` over it in Join. | A module file of the federate that cannot be opened or read is reported before anything is sent, so ahead of those exceptions, which only the RTI can know. The file has to be read to be sent. `NotConnected` does come first. | [a module that cannot be read is reported](../tests/core/fom_designator_test.cpp), [services need a connection, then a federation execution](../tests/core/embedded_test.cpp) |

## Inconsistencies noticed in the C++ API

* `CouldNotCreateLogicalTimeFactory` is documented for the forms of `createFederationExecution`, and not for
  `createFederationExecutionWithMIM`, which takes the same argument. The library follows the declaration: there it is
  an `RTIinternalError` that names it
  ([a federation execution has the MIM of the federate](../tests/core/fom_designator_test.cpp)).
* An `HLAvariableArray` made from an `HLAvariableArray` calls the copy constructor, not the one that takes a prototype.
  An array of arrays is made with `static_cast<DataElement const&>(prototype)`; for the same reason
  `HLAvariableArrayT<HLAvariableArrayT<T>>` is an array of `T`, and is of no use
  ([a variable array made from a variable array is its copy, unless it is given as a DataElement](../tests/encoding/arrays_test.cpp)).
* The abstract classes `LogicalTime` and `LogicalTimeInterval` and the standardized types document different exceptions
  for the same operations (see the choices on logical times).
* The comment of `HLAinteger64Time` speaks of the numbers from 0 to 2^63 - 1, and of a signed encoding; the library
  takes negative ones too.

## How this page is kept true

* `tools/check_conformance.py`, a test of `ctest`, reads this page: every test it links must exist in the linked file,
  every row of the tables must cite one or say that it is not tested, and the other links must lead somewhere.
* A change that settles one of these points differently changes its test, and so this page.
* The [`README`](../README.md) says what the standard leaves to the library in short; the conformance page of MicroRTI
  says what the RTI does.
