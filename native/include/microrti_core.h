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
 * Every function that returns int32_t returns MRTI_OK, or MRTI_FAILED with the failure in its last
 * argument: the name of a standard exception, a line feed, the details. A panic of the core is such a
 * failure (RTIinternalError). No C++ exception may leave a function given to the core.
 */
#ifndef MICRORTI_CORE_H
#define MICRORTI_CORE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Changes when this file changes in a way that breaks a caller; mrti_abi_version returns it. */
#define MRTI_ABI_VERSION 1u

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

/* Delivers one callback: `request` is the serialized CallbackRequest as the RTI sent it, `time_name` the
 * name of the logical time implementation of its times (null before the first Join of the connection).
 * Leaves `failure` alone when the federate ambassador accepted the callback, else sets it with
 * mrti_buffer_set: the core reports it to the RTI as FederateInternalError. */
typedef void (*mrti_deliver)(void* context, mrti_bytes request, mrti_bytes time_name, mrti_buffer* failure);

/* Called exactly once per context given to mrti_connect, also when it fails, when the core will not use
 * the context any more. */
typedef void (*mrti_release)(void* context);

/* Callback models of mrti_connect: the numbers of the enumeration CallbackModel of the C++ API. */
#define MRTI_IMMEDIATE 0
#define MRTI_EVOKED 1

/* ---- The library ---- */
uint32_t mrti_abi_version(void);
void mrti_buffer_free(mrti_buffer* buffer);
/* Replaces the content of the buffer by a copy of `content`. */
void mrti_buffer_set(mrti_buffer* buffer, mrti_bytes content);
int32_t mrti_core_version(mrti_buffer* version, mrti_buffer* failure);
int32_t mrti_hla_version(mrti_buffer* version, mrti_buffer* failure);

/* ---- RTI ambassadors ---- */
int32_t mrti_ambassador_new(int64_t* ambassador, mrti_buffer* failure);
int32_t mrti_ambassador_new_embedded(int64_t embedded, int64_t* ambassador, mrti_buffer* failure);
/* Ends the connection, if any, and forgets the number; an unknown number is ignored. */
void mrti_ambassador_free(int64_t ambassador);
/* `configuration`: a serialized RtiConfiguration or null. `credentials`: a serialized Credentials or null.
 * `result`: a serialized ConfigurationResult. MRTI_EVOKED: the callbacks are delivered inside the two evoke
 * functions, on the calling thread. MRTI_IMMEDIATE: on a thread of the core, one at a time. */
int32_t mrti_connect(int64_t ambassador, int32_t callback_model, mrti_deliver deliver, mrti_release release,
                     void* context, mrti_bytes configuration, mrti_bytes credentials, mrti_buffer* result,
                     mrti_buffer* failure);
int32_t mrti_disconnect(int64_t ambassador, mrti_buffer* failure);
/* Ends the connection without Disconnect, whatever the state of the federate. */
int32_t mrti_close(int64_t ambassador, mrti_buffer* failure);
/* `federate_name` and `modules` (a serialized FomModuleSet) may be null. `result`: a JoinResult. */
int32_t mrti_join(int64_t ambassador, mrti_bytes federate_name, mrti_bytes federate_type,
                  mrti_bytes federation_name, mrti_bytes modules, mrti_buffer* result, mrti_buffer* failure);
/* `action`: the number of ResignAction in datatypes.proto. */
int32_t mrti_resign(int64_t ambassador, int32_t action, mrti_buffer* failure);
/* `more`: 1 when callbacks are still pending. Times in seconds. */
int32_t mrti_evoke_callback(int64_t ambassador, double minimum, int32_t* more, mrti_buffer* failure);
int32_t mrti_evoke_multiple_callbacks(int64_t ambassador, double minimum, double maximum, int32_t* more,
                                      mrti_buffer* failure);
int32_t mrti_enable_callbacks(int64_t ambassador, mrti_buffer* failure);
int32_t mrti_disable_callbacks(int64_t ambassador, mrti_buffer* failure);
/* 0 not connected, 1 connected, 2 joined to a federation execution. */
int32_t mrti_state(int64_t ambassador, int32_t* state, mrti_buffer* failure);
/* 1 when the calling thread is delivering a callback of this ambassador (12.8). */
int32_t mrti_within_callback(int64_t ambassador, int32_t* within, mrti_buffer* failure);
/* Any service without a function of its own above. An exception of the RTI is not a failure: it is the
 * alternative ExceptionData of the CallResponse. */
int32_t mrti_call(int64_t ambassador, mrti_bytes request, mrti_buffer* response, mrti_buffer* failure);

/* ---- RTIs inside the process ---- */
/* `password` may be null; `tick_period` in seconds, 0 or less for the default. */
int32_t mrti_embedded_new(mrti_bytes password, double tick_period, int64_t* embedded, mrti_buffer* failure);
/* The one every federate of the process reaches with the RTI address `embedded:`; never released. */
int32_t mrti_embedded_shared(int64_t* embedded, mrti_buffer* failure);
void mrti_embedded_free(int64_t embedded);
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
int32_t mrti_mock_new(int64_t* ambassador, mrti_buffer* failure);
int32_t mrti_mock_push_reply(int64_t ambassador, mrti_bytes call_response, mrti_buffer* failure);
int32_t mrti_mock_push_exception(int64_t ambassador, mrti_bytes name, mrti_bytes details,
                                 mrti_buffer* failure);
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
