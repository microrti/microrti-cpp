/* Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
 *
 * The header compiled as C, and every function it declares, used or at least linked. */
#include <microrti_core.h>

#include <string.h>

typedef void (*any_function)(void);

static const any_function every_function[] = {
   (any_function)mrti_abi_version,
   (any_function)mrti_buffer_free,
   (any_function)mrti_buffer_set,
   (any_function)mrti_core_version,
   (any_function)mrti_hla_version,
   (any_function)mrti_end_connections,
#ifdef _WIN32
   (any_function)mrti_stay,
#endif
   (any_function)mrti_ambassador_new,
   (any_function)mrti_ambassador_new_embedded,
   (any_function)mrti_ambassador_free,
   (any_function)mrti_connect_receiver,
   (any_function)mrti_connect,
   (any_function)mrti_disconnect,
   (any_function)mrti_close,
   (any_function)mrti_join,
   (any_function)mrti_resign,
   (any_function)mrti_evoke_callback,
   (any_function)mrti_evoke_multiple_callbacks,
   (any_function)mrti_enable_callbacks,
   (any_function)mrti_disable_callbacks,
   (any_function)mrti_state,
   (any_function)mrti_within_callback,
   (any_function)mrti_call,
   (any_function)mrti_send,
   (any_function)mrti_embedded_new,
   (any_function)mrti_embedded_shared,
   (any_function)mrti_embedded_free,
   (any_function)mrti_embedded_register,
   (any_function)mrti_embedded_unregister,
   (any_function)mrti_embedded_set_fom_url_policy,
   (any_function)mrti_embedded_fom_url_policy,
   (any_function)mrti_embedded_set_fom_url_timeout,
   (any_function)mrti_embedded_fom_url_timeout,
   (any_function)mrti_mock_new,
   (any_function)mrti_mock_push_reply,
   (any_function)mrti_mock_push_exception,
   (any_function)mrti_mock_push_no_reply,
   (any_function)mrti_mock_push_callback,
   (any_function)mrti_mock_lose_connection,
   (any_function)mrti_mock_take_requests,
   (any_function)mrti_mock_callback_responses,
   (any_function)mrti_live_ambassadors,
   (any_function)mrti_live_embedded,
};

struct counts {
   int delivered;
   int released;
};

static void deliver(void* context, mrti_bytes const* request, size_t pieces, mrti_bytes time_name,
                    mrti_buffer* failure)
{
   (void)time_name;
   (void)failure;
   if (pieces != 0 && request->length != 0) {
      ++((struct counts*)context)->delivered;
   }
}

static void release(void* context)
{
   ++((struct counts*)context)->released;
}

/* Connects, evokes one callback, disconnects. Returns 0, or 1 with what went wrong. */
int microrti_c_program(const char** problem)
{
   static const uint8_t federation_saved[] = {(12 << 3) | 2, 0};
   struct counts counts = {0, 0};
   mrti_bytes nothing = {NULL, 0};
   mrti_bytes callback;
   mrti_receiver receiver;
   mrti_buffer result = {NULL, 0, 0};
   mrti_buffer failure = {NULL, 0, 0};
   int64_t ambassador = 0;
   int32_t more = -1;
   size_t i;

   *problem = NULL;
   for (i = 0; i < sizeof every_function / sizeof every_function[0]; ++i) {
      if (every_function[i] == NULL) {
         *problem = "a function is missing";
      }
   }
   callback.data = federation_saved;
   callback.length = sizeof federation_saved;
   receiver.deliver = deliver;
   receiver.receive = NULL;
   receiver.release = release;
   receiver.context = &counts;
   if (mrti_mock_new(&ambassador, &failure) != MRTI_OK) {
      *problem = "mrti_mock_new";
   } else if (mrti_connect_receiver(ambassador, MRTI_EVOKED, &receiver, nothing, nothing, &result, &failure)
              != MRTI_OK) {
      *problem = "mrti_connect_receiver";
   } else if (mrti_mock_push_callback(ambassador, callback, &failure) != MRTI_OK) {
      *problem = "mrti_mock_push_callback";
   } else if (mrti_evoke_callback(ambassador, 0.0, &more, &failure) != MRTI_OK || more != 0
              || counts.delivered != 1) {
      *problem = "mrti_evoke_callback";
   } else if (mrti_disconnect(ambassador, &failure) != MRTI_OK || counts.released != 1) {
      *problem = "mrti_disconnect";
   }
   mrti_ambassador_free(ambassador);
   mrti_buffer_free(&result);
   mrti_buffer_free(&failure);
   return *problem == NULL ? 0 : 1;
}
