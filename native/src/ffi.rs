//! The functions of `include/microrti_core.h`, which documents them.
//!
//! The only file with `unsafe` code. Each function first turns its pointers into values of its own, then
//! calls the client inside [`guard`], which catches a panic and writes a failure as `name\ndetails`.
//!
//! What every function relies on, and the C++ side guarantees:
//!
//! * an [`Input`] with a non-null `data` points to `length` readable octets for the duration of the call;
//! * an output pointer is null or valid for a write, and a [`Buffer`] is zero-initialized or was filled by
//!   this library and not released since;
//! * the functions and the context given to [`mrti_connect_receiver`] may be used from any thread until the release
//!   function is called, and the release function calls nothing of this library.
//!
//! A thread that has called `exit` can no longer use the client itself once its thread-local data is
//! gone (see [`crate::ending`]): another thread then does the work of the call, while this one waits. Not on
//! Windows, where that thread would not begin: the client does without that data as far as it can.
//!
//! Windows ends the other threads of a process before it destroys the static objects of its DLLs. From then on
//! every function returns at once (see `threads_are_gone`).
#![allow(unsafe_code)]
#![allow(clippy::missing_safety_doc)]

use std::any::Any;
use std::ffi::c_void;
#[cfg(windows)]
use std::ffi::{c_char, c_int};
use std::mem::ManuallyDrop;
use std::panic::{AssertUnwindSafe, catch_unwind};
#[cfg(windows)]
use std::sync::OnceLock;
use std::sync::{Arc, Mutex, PoisonError};
use std::thread;
use std::time::Duration;

use microrti_client::embedded::{EmbeddedRti, FomUrlPolicy, RtiConfig};
use microrti_client::proto;
use microrti_client::{
    CallbackModel, Credentials, ExceptionKind, FomModule, HLA_VERSION, ResignAction, RtiConfiguration,
    RtiError, RtiResult,
};
use prost::Message;
use prost::bytes::buf::UninitSlice;
use prost::bytes::{Buf, BufMut, Bytes};

use crate::ambassador::{AMBASSADORS, Ambassador, Script, Source};
use crate::embedded::{self, EMBEDDED, is_shared, shared};
use crate::ending::{delivering, hold_back, thread_data_is_gone, threads_stand_still};
use crate::link::end_connections;
use crate::pieces::{LENT_FROM, Pieces};
use crate::registry::in_child;
use crate::values::{self, Received, Sent};
use crate::waiting::Wait;

/// `MRTI_ABI_VERSION` of the header this file implements.
pub const ABI_VERSION: u32 = 4;

const OK: i32 = 0;
const FAILED: i32 = 1;

/// `mrti_bytes`: octets lent by the caller, or nothing when `data` is null.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Input {
    data: *const u8,
    length: usize,
}

impl Input {
    fn lend(bytes: Option<&[u8]>) -> Self {
        match bytes {
            Some(bytes) => Input { data: bytes.as_ptr(), length: bytes.len() },
            None => Input { data: std::ptr::null(), length: 0 },
        }
    }

    /// The octets.
    ///
    /// # Safety
    /// See the documentation of the module; the slice must not outlive the call.
    unsafe fn optional<'a>(self) -> Option<&'a [u8]> {
        if self.data.is_null() {
            None
        } else if self.length == 0 {
            Some(&[])
        } else {
            // SAFETY: not null, and the caller lends `length` readable octets.
            Some(unsafe { std::slice::from_raw_parts(self.data, self.length) })
        }
    }
}

/// `mrti_buffer`: octets owned by this library in the hands of the caller.
#[repr(C)]
pub struct Buffer {
    data: *mut u8,
    length: usize,
    capacity: usize,
}

impl Buffer {
    /// Empties the buffer and releases what it held.
    fn clear(&mut self) {
        let (data, length, capacity) = (self.data, self.length, self.capacity);
        *self = Buffer { data: std::ptr::null_mut(), length: 0, capacity: 0 };
        if !data.is_null() {
            // SAFETY: a non-null buffer was filled by `fill`, from a vector of these length and capacity,
            // and was not released since: it was emptied above.
            drop(unsafe { Vec::from_raw_parts(data, length, capacity) });
        }
    }

    fn fill(&mut self, content: Vec<u8>) {
        self.clear();
        let mut content = ManuallyDrop::new(content);
        *self = Buffer { data: content.as_mut_ptr(), length: content.len(), capacity: content.capacity() };
    }
}

/// Fills a buffer of the caller.
///
/// # Safety
/// See the documentation of the module.
unsafe fn fill(buffer: *mut Buffer, content: Vec<u8>) {
    // SAFETY: null or valid, exclusively lent for the duration of the call.
    if let Some(buffer) = unsafe { buffer.as_mut() } {
        buffer.fill(content);
    }
}

/// Writes a number of the caller.
///
/// # Safety
/// See the documentation of the module.
unsafe fn put<T>(target: *mut T, value: T) {
    if !target.is_null() {
        // SAFETY: not null, and valid for a write.
        unsafe { target.write(value) };
    }
}

fn panic_text(payload: Box<dyn Any + Send>) -> String {
    let text = match payload.downcast_ref::<&'static str>() {
        Some(text) => (*text).to_owned(),
        None => payload.downcast_ref::<String>().cloned().unwrap_or_else(|| "unknown panic".to_owned()),
    };
    // A payload whose destructor panics is rare and never ours: leak it instead of running it.
    std::mem::forget(payload);
    format!("the core of MicroRTI for C++ panicked: {text}")
}

/// Work another thread does while the one it belongs to waits.
struct Lent<F>(F);

// SAFETY: only made by `aside`, which returns once the work is over: the pointers in it stay valid that
// long, and the thread they were lent to does not use them meanwhile.
unsafe impl<F> Send for Lent<F> {}

impl<F: FnOnce() -> RtiResult<()>> Lent<F> {
    fn run(self) -> RtiResult<()> {
        (self.0)()
    }
}

/// Runs `body` on another thread and waits for it: this one has lost its thread-local data.
fn aside(body: impl FnOnce() -> RtiResult<()>) -> thread::Result<RtiResult<()>> {
    if delivering() {
        // `exit` was called by a callback, which will never return: what waits for its end would too.
        return Ok(Err(RtiError::new(
            ExceptionKind::CallNotAllowedFromWithinCallback,
            "the process is ending within a callback",
        )));
    }
    if in_child() {
        // The work would wait for threads that only the parent has.
        return Ok(Err(RtiError::internal("a process made by fork has none of the threads of the library")));
    }
    let body = Lent(body);
    thread::scope(|scope| match thread::Builder::new().spawn_scoped(scope, move || body.run()) {
        Ok(thread) => thread.join(),
        Err(error) => Ok(Err(RtiError::internal(format!("the process is ending: {error}")))),
    })
}

#[cfg(windows)]
#[link(name = "ntdll", kind = "raw-dylib")]
unsafe extern "system" {
    /// Reads a flag of the process: not zero once Windows has ended the other threads and tells the DLLs that the
    /// process is over.
    safe fn RtlDllShutdownInProgress() -> u8;
}

/// True once Windows has ended the other threads of the process, wherever they were: it destroys the static
/// objects of the DLLs after that, those of a DLL of the federate too.
///
/// What such a thread held is never given back, be it a lock of the core, of the client or of the RTI inside the
/// process. Nothing is taken any more then, nobody is waited for, and what is left ends with the process.
#[cfg(windows)]
fn threads_are_gone() -> bool {
    RtlDllShutdownInProgress() != 0
}

#[cfg(windows)]
#[link(name = "kernel32", kind = "raw-dylib")]
unsafe extern "system" {
    fn GetModuleHandleW(name: *const u16) -> *mut c_void;
    fn GetModuleHandleExW(flags: u32, name: *const u16, module: *mut *mut c_void) -> i32;
    fn GetProcAddress(
        module: *mut c_void,
        name: *const c_char,
    ) -> Option<unsafe extern "system" fn() -> isize>;
}

/// `RtlIsThreadWithinLoaderCallout`, found by [`mrti_stay`] once the core is sure to stay. In no header and no
/// documentation: a Windows without it is one where the loader cannot be asked.
#[cfg(windows)]
static WITHIN_LOADER_CALLOUT: OnceLock<extern "system" fn() -> u8> = OnceLock::new();

/// True when the loader of Windows is calling the functions of the DLLs on this thread, for one that is loaded or
/// unloaded or for a thread that ends. It holds its lock then: no thread begins or ends.
///
/// Always false when the core may be unloaded. Whoever is told so leaves threads of the core behind, and to wait
/// for ever is better than a thread whose code is gone.
pub fn loader_calls() -> bool {
    #[cfg(windows)]
    if let Some(within) = WITHIN_LOADER_CALLOUT.get() {
        return within() != 0;
    }
    false
}

/// Keeps the core loaded until the end of the process, and finds how to ask the loader if that is done.
#[cfg(windows)]
fn stay_loaded() {
    const PIN: u32 = 1;
    const FROM_ADDRESS: u32 = 4;
    let here: extern "C" fn() = end_connections_at_exit;
    let mut module = std::ptr::null_mut();
    // SAFETY: with FROM_ADDRESS the name is any address in the module, and `module` is valid for a write.
    let stays = unsafe { GetModuleHandleExW(PIN | FROM_ADDRESS, here as *const u16, &raw mut module) } != 0;
    if !stays {
        return;
    }
    let ntdll: Vec<u16> = "ntdll.dll\0".encode_utf16().collect();
    // SAFETY: the two names end with a zero. Every process has this DLL, and a null module is only not found.
    let found = unsafe {
        GetProcAddress(GetModuleHandleW(ntdll.as_ptr()), c"RtlIsThreadWithinLoaderCallout".as_ptr())
    };
    if let Some(function) = found {
        // SAFETY: this is the type of that function: no argument, and a BOOLEAN.
        let function = unsafe {
            std::mem::transmute::<unsafe extern "system" fn() -> isize, extern "system" fn() -> u8>(function)
        };
        let _ = WITHIN_LOADER_CALLOUT.set(function);
    }
}

/// Runs the body of a function where the client can run; a panic is the error of the result.
fn run(body: impl FnOnce() -> RtiResult<()>) -> thread::Result<RtiResult<()>> {
    if thread_data_is_gone() && !threads_stand_still() {
        aside(body)
    } else {
        catch_unwind(AssertUnwindSafe(body))
    }
}

/// Runs the body of a function; an error or a panic becomes the failure of the caller.
///
/// # Safety
/// See the documentation of the module.
unsafe fn guard(failure: *mut Buffer, body: impl FnOnce() -> RtiResult<()>) -> i32 {
    #[cfg(windows)]
    if threads_are_gone() {
        let name = ExceptionKind::RTIinternalError.name();
        let text = format!("{name}\nthe process is over: Windows has ended its other threads");
        // SAFETY: promised by the caller of this function.
        unsafe { fill(failure, text.into_bytes()) };
        return FAILED;
    }
    let result = run(body);
    hold_back();
    let (name, details) = match result {
        Ok(Ok(())) => return OK,
        Ok(Err(error)) => (error.kind.name().to_owned(), error.message),
        Err(payload) => (ExceptionKind::RTIinternalError.name().to_owned(), panic_text(payload)),
    };
    // SAFETY: promised by the caller of this function.
    unsafe { fill(failure, format!("{name}\n{details}").into_bytes()) };
    FAILED
}

/// The end of a call as every function has it, for the test of the end of the process.
#[cfg(test)]
pub fn guarded() -> i32 {
    // SAFETY: a null failure is not written.
    unsafe { guard(std::ptr::null_mut(), || Ok(())) }
}

/// Runs a function without a failure to report.
fn quietly(body: impl FnOnce()) {
    if let Err(payload) = catch_unwind(AssertUnwindSafe(body)) {
        std::mem::forget(payload);
    }
}

/// Stores a new object under a number; without a place for the number, nobody could release it.
///
/// # Safety
/// See the documentation of the module.
unsafe fn put_number(target: *mut i64, insert: impl FnOnce() -> RtiResult<i64>) -> RtiResult<()> {
    if target.is_null() {
        return Err(RtiError::internal("the place for the number is missing"));
    }
    let number = insert()?;
    // SAFETY: promised by the caller of this function.
    unsafe { put(target, number) };
    Ok(())
}

fn required<'a>(value: Option<&'a [u8]>, what: &str) -> RtiResult<&'a [u8]> {
    value.ok_or_else(|| RtiError::internal(format!("{what} is missing")))
}

fn text<'a>(value: Option<&'a [u8]>, what: &str) -> RtiResult<&'a str> {
    std::str::from_utf8(required(value, what)?)
        .map_err(|error| RtiError::internal(format!("{what} is not UTF-8: {error}")))
}

fn optional_text<'a>(value: Option<&'a [u8]>, what: &str) -> RtiResult<Option<&'a str>> {
    if value.is_none() { Ok(None) } else { text(value, what).map(Some) }
}

fn decode<M: Message + Default>(bytes: impl Buf, what: &str) -> RtiResult<M> {
    M::decode(bytes).map_err(|error| RtiError::internal(format!("malformed {what}: {error}")))
}

/// Takes over a message given in pieces: each is copied once.
///
/// # Safety
/// See the documentation of the module; `pieces` is null or points to `count` pieces.
unsafe fn received(pieces: *const Input, count: usize, what: &str) -> RtiResult<Pieces> {
    // SAFETY: promised by the caller.
    let pieces = if pieces.is_null() { &[] } else { unsafe { std::slice::from_raw_parts(pieces, count) } };
    // SAFETY: promised by the caller.
    let owned = |piece: &Input| unsafe { required(piece.optional(), what) }.map(Bytes::copy_from_slice);
    let (first, others) =
        pieces.split_first().ok_or_else(|| RtiError::internal(format!("{what} is missing")))?;
    Ok(Pieces::new(owned(first)?, others.iter().map(owned).collect::<RtiResult<_>>()?))
}

/// A message written in pieces: large values stay where they are.
#[derive(Default)]
struct Written {
    octets: Vec<u8>,
    /// The values left out, each with the number of octets before it in `octets`.
    values: Vec<(usize, Bytes)>,
}

impl Written {
    fn message(message: &impl Message) -> RtiResult<Self> {
        // Enough for a message without a value left out: a growing vector would copy it.
        let capacity = message.encoded_len().min(2 * LENT_FROM);
        let mut written = Written { octets: Vec::with_capacity(capacity), values: Vec::new() };
        message
            .encode(&mut written)
            .map_err(|error| RtiError::internal(format!("a message that cannot be written: {error}")))?;
        Ok(written)
    }

    /// Calls `with` with the pieces, which last as long as that.
    fn lend<T>(&self, with: impl FnOnce(&[Input]) -> T) -> T {
        if self.values.is_empty() {
            return with(&[Input::lend(Some(&self.octets))]);
        }
        let mut pieces = Vec::with_capacity(2 * self.values.len() + 1);
        let mut from = 0;
        for (at, value) in &self.values {
            pieces.push(Input::lend(Some(&self.octets[from..*at])));
            pieces.push(Input::lend(Some(value)));
            from = *at;
        }
        pieces.push(Input::lend(Some(&self.octets[from..])));
        with(&pieces)
    }
}

// SAFETY: the octets written through `chunk_mut` and `advance_mut` are those of the vector, which keeps the
// promises of the trait; a value left out is not in them.
unsafe impl BufMut for Written {
    fn remaining_mut(&self) -> usize {
        self.octets.remaining_mut()
    }

    unsafe fn advance_mut(&mut self, count: usize) {
        // SAFETY: promised by the caller.
        unsafe { self.octets.advance_mut(count) };
    }

    fn chunk_mut(&mut self) -> &mut UninitSlice {
        self.octets.chunk_mut()
    }

    fn put<T: Buf>(&mut self, mut value: T) {
        let size = value.remaining();
        if size < LENT_FROM {
            self.octets.put(value);
        } else {
            // Shares the octets of a `Bytes`, which every value of a message is.
            self.values.push((self.octets.len(), value.copy_to_bytes(size)));
        }
    }

    fn put_slice(&mut self, octets: &[u8]) {
        self.octets.extend_from_slice(octets);
    }
}

/// A duration given in seconds: nothing for a negative number or one that is no number, without end for
/// one too long to be represented.
fn seconds(value: f64) -> Duration {
    if value.is_nan() || value <= 0.0 {
        Duration::ZERO
    } else {
        Duration::try_from_secs_f64(value).unwrap_or(Duration::MAX)
    }
}

/// Messages one after the other, each after its length on four octets, big endian.
fn framed(messages: impl Iterator<Item = Vec<u8>>) -> Vec<u8> {
    let mut bytes = Vec::new();
    for message in messages {
        bytes.extend_from_slice(&u32::try_from(message.len()).unwrap_or(u32::MAX).to_be_bytes());
        bytes.extend_from_slice(&message);
    }
    bytes
}

fn count(value: usize) -> i64 {
    i64::try_from(value).unwrap_or(i64::MAX)
}

// ---- The library ----

/// `mrti_abi_version`
#[unsafe(no_mangle)]
pub extern "C" fn mrti_abi_version() -> u32 {
    ABI_VERSION
}

/// `mrti_buffer_free`
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mrti_buffer_free(buffer: *mut Buffer) {
    // SAFETY: null or valid, exclusively lent for the duration of the call.
    if let Some(buffer) = unsafe { buffer.as_mut() } {
        buffer.clear();
    }
}

/// `mrti_buffer_set`
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mrti_buffer_set(buffer: *mut Buffer, content: Input) {
    // SAFETY: promised by the caller.
    unsafe { fill(buffer, content.optional().unwrap_or_default().to_vec()) };
}

/// `mrti_core_version`
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mrti_core_version(version: *mut Buffer, failure: *mut Buffer) -> i32 {
    // SAFETY: promised by the caller.
    unsafe {
        guard(failure, || {
            fill(version, env!("CARGO_PKG_VERSION").into());
            Ok(())
        })
    }
}

/// `mrti_hla_version`
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mrti_hla_version(version: *mut Buffer, failure: *mut Buffer) -> i32 {
    // SAFETY: promised by the caller.
    unsafe {
        guard(failure, || {
            fill(version, HLA_VERSION.into());
            Ok(())
        })
    }
}

/// `mrti_end_connections`
#[unsafe(no_mangle)]
pub extern "C" fn mrti_end_connections(limit: f64) {
    #[cfg(windows)]
    if threads_are_gone() {
        return;
    }
    quietly(|| end_connections(seconds(limit)));
}

/// The limit of the first [`mrti_stay`].
#[cfg(windows)]
static EXIT_LIMIT: OnceLock<f64> = OnceLock::new();

/// The `_crt_atexit` of the C runtime libraries that will call [`end_connections_at_exit`].
#[cfg(windows)]
static RUNTIMES: Mutex<Vec<usize>> = Mutex::new(Vec::new());

#[cfg(windows)]
extern "C" fn end_connections_at_exit() {
    if let Some(limit) = EXIT_LIMIT.get() {
        mrti_end_connections(*limit);
    }
}

/// `mrti_at_exit`
#[cfg(windows)]
pub type AtExit = unsafe extern "C" fn(function: extern "C" fn()) -> c_int;

/// `mrti_stay`
#[cfg(windows)]
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mrti_stay(limit: f64, at_exit: Option<AtExit>) -> i32 {
    stay_loaded();
    let _ = EXIT_LIMIT.set(limit);
    let Some(at_exit) = at_exit else { return 0 };
    let mut runtimes = RUNTIMES.lock().unwrap_or_else(PoisonError::into_inner);
    let runtime = at_exit as usize;
    if runtimes.contains(&runtime) {
        return 0;
    }
    // SAFETY: promised by the caller.
    let status = unsafe { at_exit(end_connections_at_exit) };
    if status == 0 {
        runtimes.push(runtime);
    }
    status
}

// ---- RTI ambassadors ----

/// `mrti_ambassador_new`
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mrti_ambassador_new(ambassador: *mut i64, failure: *mut Buffer) -> i32 {
    // SAFETY: promised by the caller.
    unsafe {
        guard(failure, || put_number(ambassador, || Ok(AMBASSADORS.insert(Ambassador::new(Source::Global)))))
    }
}

/// `mrti_ambassador_new_embedded`
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mrti_ambassador_new_embedded(
    embedded: i64,
    ambassador: *mut i64,
    failure: *mut Buffer,
) -> i32 {
    // SAFETY: promised by the caller.
    unsafe {
        guard(failure, || {
            put_number(ambassador, || {
                let source = Source::Embedded(EmbeddedRti::clone(&*EMBEDDED.get(embedded)?));
                Ok(AMBASSADORS.insert(Ambassador::new(source)))
            })
        })
    }
}

/// `mrti_ambassador_free`
#[unsafe(no_mangle)]
pub extern "C" fn mrti_ambassador_free(ambassador: i64) {
    #[cfg(windows)]
    if threads_are_gone() {
        return;
    }
    let Some(ambassador) = AMBASSADORS.remove(ambassador) else { return };
    if threads_stand_still() {
        // The other thread begins once Windows is done with this one, and the DLL of the caller may be gone then.
        // Without that thread nobody drops the ambassador: to drop it here would wait.
        let later = ManuallyDrop::new(Arc::clone(&ambassador));
        let _ = thread::Builder::new().spawn(move || ManuallyDrop::into_inner(later).end());
        if !ambassador.within_callback() {
            quietly(|| ambassador.end_callbacks());
        }
        return;
    }
    // `end` closes first: another thread inside a function of this ambassador shares it, and dropping it
    // here would neither end the connection nor wait for the callback in progress.
    if !thread_data_is_gone() {
        return quietly(|| {
            ambassador.end();
            drop(ambassador);
        });
    }
    let within = ambassador.within_callback();
    let callback = ambassador.callback_in_progress();
    if let Ok(thread) = thread::Builder::new().spawn(move || ambassador.end())
        && !within
        && let Some(_wait) = Wait::begin(callback)
    {
        // A callback that called `exit` never returns: nobody waits for it, here or in a circle.
        let _ = thread.join();
    }
}

/// `mrti_deliver`
pub type Deliver = unsafe extern "C" fn(
    context: *mut c_void,
    request: *const Input,
    pieces: usize,
    time_name: Input,
    failure: *mut Buffer,
);

/// `mrti_release`
pub type Release = unsafe extern "C" fn(context: *mut c_void);

/// `mrti_pair`: a handle and its value.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Pair {
    handle: Input,
    value: Input,
}

/// `mrti_message`: what a service or a callback carries, without a serialized message.
#[repr(C)]
pub struct Carried {
    subject: Input,
    values: *const Pair,
    count: usize,
    tag: Input,
    time: Input,
    regions: Input,
}

/// `mrti_received`: a callback without a serialized message.
#[repr(C)]
pub struct Callback {
    callback: i32,
    message: Carried,
    transportation: Input,
    producer: Input,
    sent_order: i32,
    received_order: i32,
    retraction: Input,
}

/// `mrti_receive`
pub type Receive = unsafe extern "C" fn(
    context: *mut c_void,
    received: *const Callback,
    time_name: Input,
    failure: *mut Buffer,
);

/// `mrti_receiver`: where the callbacks of a connection go.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Receiver {
    deliver: Option<Deliver>,
    receive: Option<Receive>,
    release: Option<Release>,
    context: *mut c_void,
}

/// Where the callbacks of a connection go. Dropping it releases the context, if that was not done before.
struct Sink {
    deliver: Option<Deliver>,
    receive: Option<Receive>,
    release: Mutex<Option<Release>>,
    context: *mut c_void,
}

// SAFETY: the caller of `mrti_connect_receiver` promises functions and a context that any thread may use.
unsafe impl Send for Sink {}
// SAFETY: as above; the client delivers one callback at a time.
unsafe impl Sync for Sink {}

impl Sink {
    fn new(receiver: &Receiver) -> Sink {
        Sink {
            deliver: receiver.deliver,
            receive: receiver.receive,
            release: Mutex::new(receiver.release),
            context: receiver.context,
        }
    }

    fn deliver(&self, request: &proto::CallbackRequest, time: Option<&str>) -> Option<String> {
        let time = Input::lend(time.map(str::as_bytes));
        if let Some(receive) = self.receive
            && let Some(received) = Received::of(request)
        {
            return self.receive(receive, &received, time);
        }
        let deliver = self.deliver?;
        let request = match Written::message(request) {
            Ok(request) => request,
            Err(error) => return Some(error.message),
        };
        self.call(|context, failure| {
            // SAFETY: the context is not released before the last callback has returned (see `let_go`); the
            // octets and the buffer outlive the call.
            request.lend(|pieces| unsafe { deliver(context, pieces.as_ptr(), pieces.len(), time, failure) });
        })
    }

    /// Delivers a callback whose octets stay where they are.
    fn receive(&self, receive: Receive, received: &Received, time_name: Input) -> Option<String> {
        const FEW: usize = 8;
        let none = Pair { handle: Input::lend(None), value: Input::lend(None) };
        let (mut few, mut many) = ([none; FEW], Vec::new());
        let count = received.values.len();
        let pairs = if count <= FEW {
            &mut few[..count]
        } else {
            many.resize(count, none);
            &mut many[..]
        };
        let mut places = pairs.iter_mut();
        received.values.for_each(|handle, value| {
            if let Some(place) = places.next() {
                *place = Pair { handle: Input::lend(handle), value: Input::lend(Some(value)) };
            }
        });
        // Few callbacks convey regions, and theirs are few: they stay a message.
        let regions = received.regions.map(Message::encode_to_vec);
        let callback = Callback {
            callback: received.callback,
            message: Carried {
                subject: Input::lend(received.subject),
                values: pairs.as_ptr(),
                count,
                tag: Input::lend(Some(received.tag)),
                time: Input::lend(received.timed.time),
                regions: Input::lend(regions.as_deref()),
            },
            transportation: Input::lend(received.transportation),
            producer: Input::lend(received.producer),
            sent_order: received.timed.sent_order,
            received_order: received.timed.received_order,
            retraction: Input::lend(received.timed.retraction),
        };
        self.call(|context, failure| {
            // SAFETY: as in `deliver`; the pairs outlive the call as well.
            unsafe { receive(context, &raw const callback, time_name, failure) };
        })
    }

    /// Calls the C++ side with the context and the place for a failure, which it returns.
    fn call(&self, callback: impl FnOnce(*mut c_void, *mut Buffer)) -> Option<String> {
        // The callback may call `exit`: this thread must have asked before.
        let _ = thread_data_is_gone();
        let mut failure = Buffer { data: std::ptr::null_mut(), length: 0, capacity: 0 };
        callback(self.context, &raw mut failure);
        if failure.data.is_null() {
            return None;
        }
        // SAFETY: filled by `mrti_buffer_set`, so valid for its length until `clear`.
        let text = unsafe { std::slice::from_raw_parts(failure.data, failure.length) };
        let text = String::from_utf8_lossy(text).into_owned();
        failure.clear();
        Some(text)
    }
}

impl Sink {
    /// Releases the context. For when no callback is in progress nor can begin.
    fn let_go(&self) {
        let release = self.release.lock().unwrap_or_else(PoisonError::into_inner).take();
        if let Some(release) = release {
            // SAFETY: called once, when nothing can deliver any more.
            unsafe { release(self.context) };
        }
    }
}

impl Drop for Sink {
    fn drop(&mut self) {
        self.let_go();
    }
}

fn configuration(bytes: Option<&[u8]>) -> RtiResult<Option<RtiConfiguration>> {
    let Some(bytes) = bytes else { return Ok(None) };
    let wire: proto::RtiConfiguration = decode(bytes, "RTI configuration")?;
    Ok(Some(
        RtiConfiguration::new()
            .with_configuration_name(wire.configuration_name)
            .with_rti_address(wire.rti_address)
            .with_additional_settings(wire.additional_settings),
    ))
}

fn credentials(bytes: Option<&[u8]>) -> RtiResult<Option<Credentials>> {
    let Some(bytes) = bytes else { return Ok(None) };
    let wire: proto::Credentials = decode(bytes, "credentials")?;
    Ok(Some(Credentials::new(wire.r#type, wire.data)))
}

/// `mrti_connect_receiver`
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mrti_connect_receiver(
    ambassador: i64,
    callback_model: i32,
    receiver: *const Receiver,
    configuration: Input,
    credentials: Input,
    result: *mut Buffer,
    failure: *mut Buffer,
) -> i32 {
    // Before anything can fail: the context is released in every case.
    // SAFETY: null or valid for the duration of the call.
    let sink = unsafe { receiver.as_ref() }.map(Sink::new);
    // SAFETY: promised by the caller.
    unsafe {
        guard(failure, move || {
            let sink = sink.map(Arc::new);
            let ambassador = AMBASSADORS.get_own(ambassador)?;
            let sink = sink
                .filter(|sink| sink.deliver.is_some())
                .ok_or_else(|| RtiError::internal("the receiver of the callbacks is missing"))?;
            let model = match callback_model {
                0 => CallbackModel::Immediate,
                1 => CallbackModel::Evoked,
                other => {
                    return Err(RtiError::new(
                        ExceptionKind::UnsupportedCallbackModel,
                        format!("unknown callback model {other}"),
                    ));
                }
            };
            let configuration = self::configuration(configuration.optional())?;
            let credentials = self::credentials(credentials.optional())?;
            let kept = Arc::downgrade(&sink);
            let connected = ambassador.connect(
                model,
                move |request, time| sink.deliver(request, time),
                move || {
                    if let Some(sink) = kept.upgrade() {
                        sink.let_go();
                    }
                },
                configuration.as_ref(),
                credentials.as_ref(),
            )?;
            let wire = proto::ConfigurationResult {
                configuration_used: connected.configuration_used,
                address_used: connected.address_used,
                additional_settings_result_code: connected.additional_settings_result_code.to_i32(),
                message: connected.message,
            };
            fill(result, wire.encode_to_vec());
            Ok(())
        })
    }
}

/// `mrti_connect`, for the C++ library of a version that has nothing else: it did not ask for the version of the
/// core before, and takes this failure like any other.
#[unsafe(no_mangle)]
#[allow(clippy::too_many_arguments)]
pub unsafe extern "C" fn mrti_connect(
    _ambassador: i64,
    _callback_model: i32,
    deliver: Option<Deliver>,
    release: Option<Release>,
    context: *mut c_void,
    _configuration: Input,
    _credentials: Input,
    _result: *mut Buffer,
    failure: *mut Buffer,
) -> i32 {
    // The context is released here as well.
    let sink = Sink::new(&Receiver { deliver, receive: None, release, context });
    // SAFETY: promised by the caller.
    unsafe {
        guard(failure, move || {
            drop(sink);
            Err(RtiError::internal(format!(
                "the core of the library is of another version: interface {ABI_VERSION} instead of 3 or 2"
            )))
        })
    }
}

/// `mrti_disconnect`
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mrti_disconnect(ambassador: i64, failure: *mut Buffer) -> i32 {
    // SAFETY: promised by the caller.
    unsafe { guard(failure, || AMBASSADORS.get_own(ambassador)?.disconnect()) }
}

/// `mrti_close`
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mrti_close(ambassador: i64, failure: *mut Buffer) -> i32 {
    #[cfg(windows)]
    if threads_are_gone() {
        // Nothing of the connection goes on.
        return OK;
    }
    // SAFETY: promised by the caller.
    unsafe {
        guard(failure, || {
            AMBASSADORS.get_own(ambassador)?.close();
            Ok(())
        })
    }
}

/// The module designator of the client for one of the Federate Protocol (12.13.3.3 a).
fn fom_module(wire: proto::FomModule) -> RtiResult<FomModule> {
    use proto::fom_module::FomModule as Wire;
    match wire.fom_module {
        Some(Wire::File(file)) => Ok(FomModule::content(file.name, file.content)),
        Some(Wire::CompressedModule(archive)) => Ok(FomModule::compressed(archive)),
        Some(Wire::Url(url)) => Ok(FomModule::url(url)),
        None => Err(RtiError::internal("FOM module without a known alternative")),
    }
}

/// `mrti_join`
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mrti_join(
    ambassador: i64,
    federate_name: Input,
    federate_type: Input,
    federation_name: Input,
    modules: Input,
    result: *mut Buffer,
    failure: *mut Buffer,
) -> i32 {
    // SAFETY: promised by the caller.
    unsafe {
        guard(failure, || {
            let ambassador = AMBASSADORS.get_own(ambassador)?;
            let federate_name = optional_text(federate_name.optional(), "the federate name")?;
            let federate_type = text(federate_type.optional(), "the federate type")?;
            let federation_name = text(federation_name.optional(), "the federation execution name")?;
            let modules = match modules.optional() {
                Some(bytes) => {
                    let wire: proto::FomModuleSet = decode(bytes, "set of FOM modules")?;
                    Some(wire.fom_module.into_iter().map(fom_module).collect::<RtiResult<Vec<_>>>()?)
                }
                None => None,
            };
            let joined =
                ambassador.join(federate_name, federate_type, federation_name, modules.as_deref())?;
            let wire = proto::JoinResult {
                federate_handle: Some(proto::FederateHandle { data: joined.federate_handle.encode() }),
                logical_time_implementation_name: joined.logical_time_implementation_name,
            };
            fill(result, wire.encode_to_vec());
            Ok(())
        })
    }
}

/// `mrti_resign`
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mrti_resign(ambassador: i64, action: i32, failure: *mut Buffer) -> i32 {
    // SAFETY: promised by the caller.
    unsafe {
        guard(failure, || {
            let action = ResignAction::try_from(action)?;
            AMBASSADORS.get_own(ambassador)?.resign(action)
        })
    }
}

/// `mrti_evoke_callback`
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mrti_evoke_callback(
    ambassador: i64,
    minimum: f64,
    more: *mut i32,
    failure: *mut Buffer,
) -> i32 {
    // SAFETY: promised by the caller.
    unsafe {
        guard(failure, || {
            put(more, i32::from(AMBASSADORS.get(ambassador)?.evoke(seconds(minimum), None)?));
            Ok(())
        })
    }
}

/// `mrti_evoke_multiple_callbacks`
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mrti_evoke_multiple_callbacks(
    ambassador: i64,
    minimum: f64,
    maximum: f64,
    more: *mut i32,
    failure: *mut Buffer,
) -> i32 {
    // SAFETY: promised by the caller.
    unsafe {
        guard(failure, || {
            let pending = AMBASSADORS.get(ambassador)?.evoke(seconds(minimum), Some(seconds(maximum)))?;
            put(more, i32::from(pending));
            Ok(())
        })
    }
}

/// `mrti_enable_callbacks`
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mrti_enable_callbacks(ambassador: i64, failure: *mut Buffer) -> i32 {
    // SAFETY: promised by the caller.
    unsafe { guard(failure, || AMBASSADORS.get(ambassador)?.enable_callbacks()) }
}

/// `mrti_disable_callbacks`
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mrti_disable_callbacks(ambassador: i64, failure: *mut Buffer) -> i32 {
    // SAFETY: promised by the caller.
    unsafe { guard(failure, || AMBASSADORS.get(ambassador)?.disable_callbacks()) }
}

/// `mrti_state`
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mrti_state(ambassador: i64, state: *mut i32, failure: *mut Buffer) -> i32 {
    // SAFETY: promised by the caller.
    unsafe {
        guard(failure, || {
            put(state, AMBASSADORS.get(ambassador)?.state());
            Ok(())
        })
    }
}

/// `mrti_within_callback`
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mrti_within_callback(
    ambassador: i64,
    within: *mut i32,
    failure: *mut Buffer,
) -> i32 {
    // SAFETY: promised by the caller.
    unsafe {
        guard(failure, || {
            put(within, i32::from(AMBASSADORS.get(ambassador)?.within_callback()));
            Ok(())
        })
    }
}

/// `mrti_call`
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mrti_call(
    ambassador: i64,
    request: *const Input,
    pieces: usize,
    response: *mut Buffer,
    failure: *mut Buffer,
) -> i32 {
    // SAFETY: promised by the caller.
    unsafe {
        guard(failure, || {
            let ambassador = AMBASSADORS.get(ambassador)?;
            let request = decode(received(request, pieces, "the call request")?, "call request")?;
            fill(response, ambassador.call(request)?.encode_to_vec());
            Ok(())
        })
    }
}

/// The pairs of a service.
///
/// # Safety
/// See the documentation of the module; `values` is null or points to `count` pairs, whose octets are lent like
/// every input.
unsafe fn pairs<'a>(values: *const Pair, count: usize) -> impl Iterator<Item = (&'a [u8], &'a [u8])> + Clone {
    // SAFETY: promised by the caller.
    let values = if values.is_null() { &[] } else { unsafe { std::slice::from_raw_parts(values, count) } };
    // SAFETY: promised by the caller.
    let octets = |input: Input| unsafe { input.optional() }.unwrap_or_default();
    values.iter().map(move |pair: &'a Pair| (octets(pair.handle), octets(pair.value)))
}

/// `mrti_send`
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mrti_send(
    ambassador: i64,
    service: i32,
    message: *const Carried,
    response: *mut Buffer,
    failure: *mut Buffer,
) -> i32 {
    // SAFETY: promised by the caller.
    unsafe {
        guard(failure, || {
            let ambassador = AMBASSADORS.get(ambassador)?;
            let message = message.as_ref().ok_or_else(|| RtiError::internal("the message is missing"))?;
            let sent = Sent {
                subject: message.subject.optional().unwrap_or_default(),
                values: pairs(message.values, message.count),
                tag: message.tag.optional().unwrap_or_default(),
                time: message.time.optional().unwrap_or_default(),
                regions: decode(message.regions.optional().unwrap_or_default(), "region handle set")?,
            };
            let answer = ambassador.call(values::request(service, sent)?)?;
            if !values::is_done(service, &answer) {
                fill(response, answer.encode_to_vec());
            }
            Ok(())
        })
    }
}

// ---- Embedded RTIs ----

/// `mrti_embedded_new`
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mrti_embedded_new(
    password: Input,
    tick_period: f64,
    embedded: *mut i64,
    failure: *mut Buffer,
) -> i32 {
    // SAFETY: promised by the caller.
    unsafe {
        guard(failure, || {
            put_number(embedded, || {
                let config = match optional_text(password.optional(), "the password")? {
                    Some(password) => RtiConfig::with_password(password),
                    None => RtiConfig::default(),
                };
                let rti = if tick_period.is_nan() || tick_period <= 0.0 {
                    EmbeddedRti::new(config)
                } else {
                    EmbeddedRti::with_tick_period(config, seconds(tick_period))
                };
                Ok(EMBEDDED.insert(rti))
            })
        })
    }
}

/// `mrti_embedded_shared`
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mrti_embedded_shared(embedded: *mut i64, failure: *mut Buffer) -> i32 {
    // SAFETY: promised by the caller.
    unsafe {
        guard(failure, || {
            put(embedded, shared());
            Ok(())
        })
    }
}

/// `mrti_embedded_free`
#[unsafe(no_mangle)]
pub extern "C" fn mrti_embedded_free(embedded: i64) {
    #[cfg(windows)]
    if threads_are_gone() {
        return;
    }
    // The process-wide RTI stays: federates reach it by its address at any time.
    if is_shared(embedded) {
        return;
    }
    let Some(rti) = EMBEDDED.remove(embedded) else { return };
    let still = threads_stand_still();
    if !still && !thread_data_is_gone() {
        return quietly(|| drop(rti));
    }
    // Without a thread to drop it the RTI stays: here that would wait for the end of its own thread.
    let rti = ManuallyDrop::new(rti);
    if let Ok(thread) = thread::Builder::new().spawn(move || drop(ManuallyDrop::into_inner(rti)))
        && !still
    {
        let _ = thread.join();
    }
}

/// `mrti_embedded_register`
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mrti_embedded_register(embedded: i64, scheme: Input, failure: *mut Buffer) -> i32 {
    // SAFETY: promised by the caller.
    unsafe {
        guard(failure, || {
            embedded::register(&*EMBEDDED.get(embedded)?, text(scheme.optional(), "the address scheme")?);
            Ok(())
        })
    }
}

/// `mrti_embedded_unregister`
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mrti_embedded_unregister(
    embedded: i64,
    scheme: Input,
    removed: *mut i32,
    failure: *mut Buffer,
) -> i32 {
    // SAFETY: promised by the caller.
    unsafe {
        guard(failure, || {
            let scheme = text(scheme.optional(), "the address scheme")?;
            put(removed, i32::from(embedded::unregister(&*EMBEDDED.get(embedded)?, scheme)));
            Ok(())
        })
    }
}

/// `mrti_embedded_set_fom_url_policy`
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mrti_embedded_set_fom_url_policy(
    embedded: i64,
    kind: i32,
    directory: Input,
    failure: *mut Buffer,
) -> i32 {
    // SAFETY: promised by the caller.
    unsafe {
        guard(failure, || {
            let rti = EMBEDDED.get(embedded)?;
            rti.set_fom_url_policy(match kind {
                0 => FomUrlPolicy::unrestricted(),
                1 => FomUrlPolicy::refused(),
                2 => {
                    let directory = text(directory.optional(), "the directory of the FOM modules")?;
                    FomUrlPolicy::directory(directory)
                        .map_err(|error| RtiError::internal(format!("{directory}: {error}")))?
                }
                other => return Err(RtiError::internal(format!("unknown FOM URL policy {other}"))),
            });
            Ok(())
        })
    }
}

/// `mrti_embedded_fom_url_policy`
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mrti_embedded_fom_url_policy(
    embedded: i64,
    kind: *mut i32,
    directory: *mut Buffer,
    failure: *mut Buffer,
) -> i32 {
    // SAFETY: promised by the caller.
    unsafe {
        guard(failure, || {
            let reader = EMBEDDED.get(embedded)?.fom_url_reader();
            let policy = reader.policy();
            match policy.directory_path() {
                Some(path) => {
                    put(kind, 2);
                    fill(directory, dunce::simplified(path).display().to_string().into_bytes());
                }
                None => put(kind, i32::from(policy.is_refused())),
            }
            Ok(())
        })
    }
}

/// `mrti_embedded_set_fom_url_timeout`
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mrti_embedded_set_fom_url_timeout(
    embedded: i64,
    timeout: f64,
    failure: *mut Buffer,
) -> i32 {
    // SAFETY: promised by the caller.
    unsafe {
        guard(failure, || {
            let rti = EMBEDDED.get(embedded)?;
            rti.set_fom_url_reader(rti.fom_url_reader().with_timeout(seconds(timeout)));
            Ok(())
        })
    }
}

/// `mrti_embedded_fom_url_timeout`
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mrti_embedded_fom_url_timeout(
    embedded: i64,
    timeout: *mut f64,
    failure: *mut Buffer,
) -> i32 {
    // SAFETY: promised by the caller.
    unsafe {
        guard(failure, || {
            put(timeout, EMBEDDED.get(embedded)?.fom_url_reader().timeout().as_secs_f64());
            Ok(())
        })
    }
}

// ---- For the tests of the C++ side: an RTI ambassador on a scripted link ----

/// `mrti_mock_new`
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mrti_mock_new(ambassador: *mut i64, failure: *mut Buffer) -> i32 {
    // SAFETY: promised by the caller.
    unsafe {
        guard(failure, || {
            put_number(ambassador, || Ok(AMBASSADORS.insert(Ambassador::new(Source::Mock(Script::new())))))
        })
    }
}

/// `mrti_mock_renew`
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mrti_mock_renew(ambassador: i64, failure: *mut Buffer) -> i32 {
    // SAFETY: promised by the caller.
    unsafe { guard(failure, || AMBASSADORS.get(ambassador)?.renew_mock()) }
}

/// `mrti_mock_push_reply`
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mrti_mock_push_reply(
    ambassador: i64,
    call_response: Input,
    failure: *mut Buffer,
) -> i32 {
    // SAFETY: promised by the caller.
    unsafe {
        guard(failure, || {
            let bytes = required(call_response.optional(), "the call response")?;
            AMBASSADORS.get(ambassador)?.mock()?.push_raw_reply(decode(bytes, "call response")?);
            Ok(())
        })
    }
}

/// `mrti_mock_push_exception`
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mrti_mock_push_exception(
    ambassador: i64,
    name: Input,
    details: Input,
    failure: *mut Buffer,
) -> i32 {
    // SAFETY: promised by the caller.
    unsafe {
        guard(failure, || {
            let name = text(name.optional(), "the exception name")?;
            let details = text(details.optional(), "the details")?;
            AMBASSADORS.get(ambassador)?.mock()?.push_exception(name, details);
            Ok(())
        })
    }
}

/// `mrti_mock_push_no_reply`
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mrti_mock_push_no_reply(ambassador: i64, failure: *mut Buffer) -> i32 {
    // SAFETY: promised by the caller.
    unsafe {
        guard(failure, || {
            AMBASSADORS.get(ambassador)?.mock()?.push_no_reply();
            Ok(())
        })
    }
}

/// `mrti_mock_push_callback`
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mrti_mock_push_callback(
    ambassador: i64,
    callback_request: Input,
    failure: *mut Buffer,
) -> i32 {
    // SAFETY: promised by the caller.
    unsafe {
        guard(failure, || {
            let bytes = required(callback_request.optional(), "the callback request")?;
            AMBASSADORS.get(ambassador)?.mock()?.push_raw_callback(decode(bytes, "callback request")?);
            Ok(())
        })
    }
}

/// `mrti_mock_lose_connection`
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mrti_mock_lose_connection(
    ambassador: i64,
    fault: Input,
    failure: *mut Buffer,
) -> i32 {
    // SAFETY: promised by the caller.
    unsafe {
        guard(failure, || {
            let fault = text(fault.optional(), "the fault description")?;
            AMBASSADORS.get(ambassador)?.mock()?.lose_connection(fault);
            Ok(())
        })
    }
}

/// `mrti_mock_take_requests`
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mrti_mock_take_requests(
    ambassador: i64,
    requests: *mut Buffer,
    failure: *mut Buffer,
) -> i32 {
    // SAFETY: promised by the caller.
    unsafe {
        guard(failure, || {
            let taken = AMBASSADORS.get(ambassador)?.mock()?.take_requests();
            let messages = taken
                .into_iter()
                .map(|request| proto::CallRequest { call_request: Some(request) }.encode_to_vec());
            fill(requests, framed(messages));
            Ok(())
        })
    }
}

/// `mrti_mock_callback_responses`
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mrti_mock_callback_responses(
    ambassador: i64,
    responses: *mut Buffer,
    failure: *mut Buffer,
) -> i32 {
    // SAFETY: promised by the caller.
    unsafe {
        guard(failure, || {
            let received = AMBASSADORS.get(ambassador)?.mock()?.callback_responses();
            let messages = received.into_iter().map(|(_, response)| {
                proto::CallbackResponse { callback_response: Some(response) }.encode_to_vec()
            });
            fill(responses, framed(messages));
            Ok(())
        })
    }
}

/// `mrti_live_ambassadors`
#[unsafe(no_mangle)]
pub extern "C" fn mrti_live_ambassadors() -> i64 {
    count(AMBASSADORS.len())
}

/// `mrti_live_embedded`
#[unsafe(no_mangle)]
pub extern "C" fn mrti_live_embedded() -> i64 {
    count(EMBEDDED.len())
}
