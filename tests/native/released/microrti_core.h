/*
 * Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
 *
 * The C interface between the C++ library and its core written in Rust. Internal: federates use the
 * headers RTI/... and MicroRTI/..., never this one.
 *
 * What crosses is a number, a UTF-8 string or a serialized Federate Protocol message (Annex D of IEEE Std
 * 1516.1-2025). An RTI ambassador or an embedded RTI is a number that is never reused, never an address:
 * an unknown or released number is a failure, not a crash.
 *
 * The messages of the services and of the callbacks cross in pieces: `request` points to `pieces` of them, and
 * the message is their octets one after the other. A large value is a piece of its own, which neither side has
 * to copy to put the message together. A message in one piece is as good as any other. In those the core gives,
 * a value is never cut, and one of 4096 octets or more is a piece of its own, at any address.
 *
 * What a federate uses most crosses without a message: the services and the callbacks that carry values, and the
 * advance of time. A structure points to the octets where they are, and whoever is called copies what it keeps.
 *
 * Every function that returns int32_t returns MRTI_OK, or MRTI_FAILED with the failure in its last
 * argument: the name of a standard exception, a line feed, the details. A panic of the core is such a
 * failure (RTIinternalError). No C++ exception may leave a function given to the core.
 *
 * Threads
 *
 * Any thread may call any function, several at a time, also on one ambassador. An ambassador delivers one
 * callback at a time, in both callback models. The thread that delivers it may call every function, on this
 * ambassador too; the six services 12.8 forbids there (mrti_connect_receiver, mrti_disconnect, mrti_join, mrti_resign
 * and the two evoke functions) fail with CallNotAllowedFromWithinCallback.
 *
 * The end of a connection, and of the context given to mrti_connect_receiver
 *
 * mrti_disconnect when it succeeds, mrti_close and mrti_ambassador_free end the connection:
 *
 * - Called by a thread that is not delivering a callback of this ambassador, they wait for the callback in
 *   progress. When they return, no callback is in progress, none will begin, and the release function has
 *   returned: whatever the callbacks use may be destroyed. The caller must not hold a lock the callback in
 *   progress waits for.
 * - Called by the callback itself (mrti_close and mrti_ambassador_free), they return at once. The connection
 *   is over and no other callback will begin, but the context is still in use: the release function is
 *   called by the same thread once this callback has returned (with MRTI_EVOKED, before the evoke function
 *   returns).
 * - A mrti_connect_receiver in progress on another thread is not interrupted. mrti_disconnect and mrti_close wait for
 *   it. mrti_ambassador_free does not: the Connect then fails, whatever the RTI answered, and releases its
 *   context as it does then.
 *
 * Another thread inside a function of an ambassador that is closed or freed is not in danger: a service
 * fails with NotConnected, an evoke function returns.
 *
 * Callbacks that wait for each other
 *
 * A callback in progress may end the connection of another ambassador, and waits there for the callback in
 * progress. When that one is itself waiting for the first, directly or through others, all would wait for
 * ever. The call that would close such a circle does not wait, whatever the number of callbacks in it; every
 * other call of the circle waits as described above, and returns once the callback it waits for has. A thread
 * that delivers no callback always waits. A circle through a callback that began after the call that waits for
 * it, as when an ambassador has connected again meanwhile, is only taken for one after half a second.
 *
 * - mrti_disconnect (when the RTI accepts it), mrti_close and mrti_ambassador_free then return with the
 *   connection over and no other callback to come, but the callback in progress still uses its context: the
 *   release function is called once that callback has returned, as when a callback ends its own connection.
 *   What the callback uses must live until then.
 * - mrti_disable_callbacks returns with the callback in progress still running; no other one begins until
 *   mrti_enable_callbacks.
 * - The evoke functions evoke nothing, and mrti_connect_receiver after a lost connection fails with RTIinternalError.
 *
 * Only waits inside the core are seen: not a lock of the caller, nor a thread it joins.
 *
 * A mrti_connect_receiver that fails releases its context before it returns. A connection that is lost keeps its
 * context, to deliver Connection Lost, until the next mrti_connect_receiver that succeeds or one of the three
 * functions above. The release function must not call a function that takes an ambassador: the core may be
 * holding a lock of that ambassador.
 *
 * The end of the process
 *
 * mrti_end_connections is for the very end, after the destructors of the static objects of the program. It
 * closes the connections still open to RTIs on the network, all at once: such an RTI would otherwise keep
 * the federate joined for minutes, for it to come back (12.13), and resigns it now, with its automatic
 * resign directive. It waits for the RTIs no longer than `limit`, and for no callback: a callback may have
 * called `exit`. The federates of these connections get no callback from then on, Connection Lost included. A
 * call of another thread that ends meanwhile keeps its thread for up to twice `limit`: it would report a
 * failure to a program that is over. Without such a connection the function does nothing: an RTI inside the
 * process ends with it. The core does not call it by itself, and nothing calls it when a signal, `abort` or
 * `_Exit` ends the process.
 *
 * Nothing has to be released before the process ends: `exit` neither blocks nor crashes in the core. But
 * the callbacks of the MRTI_IMMEDIATE model go on while `exit` destroys the static objects of the program:
 * end the connection before what its callbacks use is destroyed. The destructor of a static object may do
 * so, and may call every function. Once `exit` has destroyed the thread-local data of its thread, another
 * thread does the work while the caller waits, and delivers the callbacks it evokes.
 *
 * While Windows destroys the thread_local objects of C++ of a thread, or constructs or destroys the static
 * objects of a DLL that is loaded or unloaded, no other thread of the process begins or ends. Called there,
 * mrti_disconnect, mrti_close and mrti_ambassador_free tell the RTI that the connection is over and wait for the
 * callback in progress to return to the core, but not for the threads of the connection to end.
 * mrti_ambassador_free calls the release function before it returns, and another thread does the rest later;
 * after the two others the release function is called when the ambassador is connected or freed.
 * mrti_embedded_free leaves the end of the RTI to another thread. mrti_connect_receiver fails with RTIinternalError
 * on a thread that is ending. A callback in progress that itself needs the loader of Windows, to load a DLL or to
 * wait for the end of a thread, waits for ever there, and so does the function that waits for it.
 *
 * The core sees all this once mrti_stay has kept it loaded, on a Windows that lets it ask. Otherwise it sees only
 * the end of a thread it has served before: elsewhere the functions above may wait for ever.
 *
 * Windows ends the other threads of a process before it destroys the static objects of its DLLs. From then on
 * nothing takes a lock or waits: mrti_ambassador_free, mrti_embedded_free, mrti_close and mrti_end_connections do
 * nothing, and what they would have released ends with the process; the other functions that can fail do so with
 * RTIinternalError.
 *
 * If a callback calls `exit`, that callback never returns and nothing can wait for it: on its thread
 * mrti_ambassador_free then returns at once, the functions that can fail do so with
 * CallNotAllowedFromWithinCallback, and the release function may never be called.
 *
 * A process made by `fork` has none of the threads of the core. There mrti_ambassador_free forgets an
 * ambassador of the parent, whose connection goes on, and its release function is not called; the functions
 * that connect, disconnect, close, join and resign refuse it with RTIinternalError; mrti_end_connections does
 * nothing. Nothing else may be called there.
 *
 * The library that holds the core must stay loaded until the process ends: the core has threads of its own.
 * macOS never unloads it; link it with `-z nodelete` on Linux. On Windows the core is a DLL, which mrti_stay keeps
 * loaded, and the library that uses it may go: once every ambassador it made is freed, nothing of the core leads
 * there any more.
 */
#ifndef MICRORTI_CORE_H
#define MICRORTI_CORE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Changes when this file changes in a way that breaks a caller; mrti_abi_version returns it.
 *
 * A library may meet the core of another version: a process of Windows has one microrti_core.dll, the first that was
 * loaded, for all the DLLs that need one. The library compares the versions, but that of 0.1.0 and 0.1.1 does not
 * do it everywhere. So a function that was in a release stays, with its signature and its meaning. When one of
 * these has to change, a function with a new name takes over, and the old one does nothing but fail, with
 * RTIinternalError. tests/native/released/ has this file as the last release had it, for the tests to compare. */
#define MRTI_ABI_VERSION 4u

#define MRTI_OK 0
#define MRTI_FAILED 1

/* Octets or UTF-8 text lent for the duration of a call. A null `data` means "not given", which is not the
 * same as empty (a non-null `data` and a zero `length`). */
typedef struct mrti_bytes {
   const uint8_t* data;
   size_t length;
} mrti_bytes;

/* Octets or UTF-8 text owned by the core: zero-initialized by the caller, filled by the core, released with
 * mrti_buffer_free (which accepts a zero-initialized or already released one). */
typedef struct mrti_buffer {
   uint8_t* data;
   size_t length;
   size_t capacity;
} mrti_buffer;

/* Delivers one callback: `request` is the serialized CallbackRequest as the RTI sent it, in pieces lent until
 * this function returns, `time_name` the name of the logical time implementation of its times (null before the
 * first Join of the connection).
 * Leaves `failure` alone when the federate ambassador accepted the callback, else sets it with
 * mrti_buffer_set: the core reports it to the RTI as FederateInternalError. */
typedef void (*mrti_deliver)(void* context, mrti_bytes const* request, size_t pieces, mrti_bytes time_name,
                             mrti_buffer* failure);

/* An attribute or a parameter, by its handle, and its value. */
typedef struct mrti_pair {
   mrti_bytes handle;
   mrti_bytes value;
} mrti_pair;

/* What a service or a callback carries, without a message. Null octets are the same as none here. The advance of time
 * has no more than the time. */
typedef struct mrti_message {
   mrti_bytes subject;      /* the handle of the object instance or of the interaction class */
   mrti_pair const* values; /* `count` of them */
   size_t count;
   mrti_bytes tag;
   mrti_bytes time;    /* the encoded logical time, of the services and of the callbacks that have one */
   mrti_bytes regions; /* a serialized RegionHandleSet, of the services that have one; ConveyedRegionSet, received */
} mrti_message;

/* A callback without a message. A time or regions that are null are some the RTI did not send. */
typedef struct mrti_received {
   int32_t callback; /* the number of its alternative in CallbackRequest */
   mrti_message message;
   mrti_bytes transportation;
   mrti_bytes producer;
   int32_t sent_order; /* these three only with a time; the orders by their numbers of OrderType in datatypes.proto */
   int32_t received_order;
   mrti_bytes retraction;
} mrti_received;

/* Delivers one callback without a message: Reflect Attribute Values, Receive Interaction or Time Advance Grant.
 * Everything `received` points to is lent until this function returns; a value may be at any address. The rest is as
 * for mrti_deliver. */
typedef void (*mrti_receive)(void* context, mrti_received const* received, mrti_bytes time_name,
                             mrti_buffer* failure);

/* Called exactly once per context given to a function that connects, also when it fails, when the core will not use
 * the context any more: see "The end of a connection" above. May be null. */
typedef void (*mrti_release)(void* context);

/* Where the callbacks of a connection go. Without `receive` every callback goes to `deliver`, as a message. */
typedef struct mrti_receiver {
   mrti_deliver deliver;
   mrti_receive receive; /* may be null */
   mrti_release release; /* may be null */
   void* context;
} mrti_receiver;

/* Callback models of mrti_connect_receiver: the numbers of the enumeration CallbackModel of the C++ API. */
#define MRTI_IMMEDIATE 0
#define MRTI_EVOKED 1

/* ---- The library ---- */
uint32_t mrti_abi_version(void);
void mrti_buffer_free(mrti_buffer* buffer);
/* Replaces the content of the buffer by a copy of `content`. */
void mrti_buffer_set(mrti_buffer* buffer, mrti_bytes content);
int32_t mrti_core_version(mrti_buffer* version, mrti_buffer* failure);
int32_t mrti_hla_version(mrti_buffer* version, mrti_buffer* failure);
/* The last step of the process: see "The end of the process" above. `limit` in seconds. */
void mrti_end_connections(double limit);
#ifdef _WIN32
/* The type of _crt_atexit. */
typedef int (*mrti_at_exit)(void (*function)(void));
/* Keeps the core loaded until the end of the process, and registers with `at_exit`, the _crt_atexit of the
 * caller, a function that calls mrti_end_connections(limit), with the limit of the first call. That function is in
 * the core, and stays when the caller is unloaded. Returns what `at_exit` returns: zero when it is registered.
 *
 * To be called when the caller is initialized: the function runs after the destructors registered later. Each C
 * runtime library of the process (/MD, /MDd) has a list of its own, and the end of the process runs the one of the
 * program: every copy of the caller calls this. For a runtime whose list has the function already nothing is
 * registered, as a second one would run before the destructors registered between the two. A DLL with a runtime
 * of its own (/MT) gives a null `at_exit`, for nothing to be registered: FreeLibrary runs its list. */
int32_t mrti_stay(double limit, mrti_at_exit at_exit);
#endif

/* ---- RTI ambassadors ---- */
int32_t mrti_ambassador_new(int64_t* ambassador, mrti_buffer* failure);
int32_t mrti_ambassador_new_embedded(int64_t embedded, int64_t* ambassador, mrti_buffer* failure);
/* Ends the connection, if any, like mrti_close, and forgets the number; an unknown number is ignored. */
void mrti_ambassador_free(int64_t ambassador);
/* `configuration`: a serialized RtiConfiguration or null. `credentials`: a serialized Credentials or null.
 * `result`: a serialized ConfigurationResult. MRTI_EVOKED: the callbacks are delivered inside the two evoke
 * functions, on the calling thread. MRTI_IMMEDIATE: on a thread of the core, one at a time; the first may
 * begin before mrti_connect_receiver has returned. `receiver` itself is only read during the call. */
int32_t mrti_connect_receiver(int64_t ambassador, int32_t callback_model, mrti_receiver const* receiver,
                              mrti_bytes configuration, mrti_bytes credentials, mrti_buffer* result,
                              mrti_buffer* failure);
/* Connect in the interfaces 2 and 3, of the versions 0.1.0 and 0.1.1: always fails, and releases the context. */
int32_t mrti_connect(int64_t ambassador, int32_t callback_model, mrti_deliver deliver, mrti_release release,
                     void* context, mrti_bytes configuration, mrti_bytes credentials, mrti_buffer* result,
                     mrti_buffer* failure);
int32_t mrti_disconnect(int64_t ambassador, mrti_buffer* failure);
/* Ends the connection without Disconnect, whatever the state of the federate; the RTI sees it as lost, the
 * federate ambassador gets no Connection Lost. Does nothing without a connection. */
int32_t mrti_close(int64_t ambassador, mrti_buffer* failure);
/* `federate_name` and `modules` (a serialized FomModuleSet) may be null. `result`: a JoinResult. */
int32_t mrti_join(int64_t ambassador, mrti_bytes federate_name, mrti_bytes federate_type,
                  mrti_bytes federation_name, mrti_bytes modules, mrti_buffer* result, mrti_buffer* failure);
/* `action`: the number of ResignAction in datatypes.proto. */
int32_t mrti_resign(int64_t ambassador, int32_t action, mrti_buffer* failure);
/* `more`: 1 when callbacks are still pending. Times in seconds: a negative one, or one that is no number, is
 * zero; one too long to be represented, infinity too, has no end. */
int32_t mrti_evoke_callback(int64_t ambassador, double minimum, int32_t* more, mrti_buffer* failure);
int32_t mrti_evoke_multiple_callbacks(int64_t ambassador, double minimum, double maximum, int32_t* more,
                                      mrti_buffer* failure);
/* mrti_disable_callbacks waits for the callback in progress on another thread, like mrti_close, except in a
 * circle (see above). */
int32_t mrti_enable_callbacks(int64_t ambassador, mrti_buffer* failure);
int32_t mrti_disable_callbacks(int64_t ambassador, mrti_buffer* failure);
/* 0 not connected, 1 connected, 2 joined to a federation execution. */
int32_t mrti_state(int64_t ambassador, int32_t* state, mrti_buffer* failure);
/* 1 when the calling thread is delivering a callback of this ambassador (12.8). */
int32_t mrti_within_callback(int64_t ambassador, int32_t* within, mrti_buffer* failure);
/* Any service without a function of its own above: a serialized CallRequest, in pieces. An exception of the RTI
 * is not a failure: it is the alternative ExceptionData of the CallResponse. */
int32_t mrti_call(int64_t ambassador, mrti_bytes const* request, size_t pieces, mrti_buffer* response,
                  mrti_buffer* failure);
/* The same exchange without a message, for Update Attribute Values (6.10), Send Interaction (6.12) and Send
 * Interaction With Regions (9.12), with and without time, and for the five services that ask for an advance of time
 * (8.8 to 8.12). `service` is the number of its alternative in CallRequest. Nothing refers to the octets of `message`
 * once the function has returned.
 * `response` stays empty when the RTI has done what it was asked and has no more to say; anything else, an exception
 * or a retraction handle, is the CallResponse, as mrti_call gives it. */
int32_t mrti_send(int64_t ambassador, int32_t service, mrti_message const* message, mrti_buffer* response,
                  mrti_buffer* failure);

/* ---- RTIs inside the process ---- */
/* `password` may be null; `tick_period` in seconds, 0 or less for the default. */
int32_t mrti_embedded_new(mrti_bytes password, double tick_period, int64_t* embedded, mrti_buffer* failure);
/* The one every federate of the process reaches with the RTI address `embedded:`, unless another one was
 * registered for that scheme; never released. */
int32_t mrti_embedded_shared(int64_t* embedded, mrti_buffer* failure);
/* Forgets the number; an unknown number is ignored. The RTI ends once no ambassador made from it, no
 * connection and no address scheme uses it: unregister its schemes before, afterwards nobody can. */
void mrti_embedded_free(int64_t embedded);
/* Makes the address scheme (in any case) reach this RTI, process-wide, instead of what it reached before.
 * The form of the scheme is not checked. */
int32_t mrti_embedded_register(int64_t embedded, mrti_bytes scheme, mrti_buffer* failure);
/* `removed`: 0 when the scheme did not lead to this RTI. */
int32_t mrti_embedded_unregister(int64_t embedded, mrti_bytes scheme, int32_t* removed, mrti_buffer* failure);
/* FOM modules named by URL: read without restriction, refused, or read under one directory. */
#define MRTI_FOM_URLS_UNRESTRICTED 0
#define MRTI_FOM_URLS_REFUSED 1
#define MRTI_FOM_URLS_DIRECTORY 2
int32_t mrti_embedded_set_fom_url_policy(int64_t embedded, int32_t kind, mrti_bytes directory,
                                         mrti_buffer* failure);
int32_t mrti_embedded_fom_url_policy(int64_t embedded, int32_t* kind, mrti_buffer* directory,
                                     mrti_buffer* failure);
int32_t mrti_embedded_set_fom_url_timeout(int64_t embedded, double seconds, mrti_buffer* failure);
int32_t mrti_embedded_fom_url_timeout(int64_t embedded, double* seconds, mrti_buffer* failure);

/* ---- For the tests of the C++ side: an ambassador on a scripted link, where the test plays the RTI ---- */
/* The link serves one connection. A request without a scripted answer gets a plausible one. */
int32_t mrti_mock_new(int64_t* ambassador, mrti_buffer* failure);
/* Another link, for the next connection, which the functions below act on from then on. */
int32_t mrti_mock_renew(int64_t ambassador, mrti_buffer* failure);
int32_t mrti_mock_push_reply(int64_t ambassador, mrti_bytes call_response, mrti_buffer* failure);
int32_t mrti_mock_push_exception(int64_t ambassador, mrti_bytes name, mrti_bytes details,
                                 mrti_buffer* failure);
/* The next request gets no answer: its call waits for the end of the connection. */
int32_t mrti_mock_push_no_reply(int64_t ambassador, mrti_buffer* failure);
int32_t mrti_mock_push_callback(int64_t ambassador, mrti_bytes callback_request, mrti_buffer* failure);
int32_t mrti_mock_lose_connection(int64_t ambassador, mrti_bytes fault, mrti_buffer* failure);
/* The requests received since the last time: each a serialized CallRequest after its length on four octets,
 * big endian. */
int32_t mrti_mock_take_requests(int64_t ambassador, mrti_buffer* requests, mrti_buffer* failure);
/* Every callback response so far, laid out in the same way (CallbackResponse). */
int32_t mrti_mock_callback_responses(int64_t ambassador, mrti_buffer* responses, mrti_buffer* failure);
/* How many numbers are in use, for the tests of release. */
int64_t mrti_live_ambassadors(void);
int64_t mrti_live_embedded(void);

#ifdef __cplusplus
}
#endif

#endif
