//! How things end: the receiver of the callbacks of a connection, and the process.
//!
//! C++ destroys its static objects after the thread-local data of the thread that called `exit`. The client
//! asks the standard library of Rust which thread it is on, and that panics once this data is gone. A
//! static RTI ambassador is an ordinary way to write a federate, so its last calls must work: `ffi` has
//! another thread carry them out when [`thread_data_is_gone`].
//!
//! The very last step of the process is [`crate::link::end_connections`]. From then on the other threads must
//! not see their connections end, only the process: [`hold_back`] keeps them.

use std::cell::Cell;
use std::sync::{Condvar, Mutex, OnceLock, PoisonError};
use std::thread;
use std::time::{Duration, Instant};

struct Sentinel;

impl Drop for Sentinel {
    fn drop(&mut self) {
        // Nothing to do: a type with a destructor is what makes `ALIVE` tell that its thread is ending.
    }
}

thread_local! {
    static ALIVE: Sentinel = const { Sentinel };
    /// How many callbacks the thread is delivering, one inside the other. No destructor: this one can be
    /// read until the thread is no more.
    static DELIVERING: Cell<u32> = const { Cell::new(0) };
}

/// True once the thread-local data of this thread was destroyed: the process is ending, this thread called
/// `exit`. Every thread that enters the core asks, which is what makes the answer right later.
pub fn thread_data_is_gone() -> bool {
    ALIVE.try_with(|_| ()).is_err()
}

/// A number no other living thread has, zero excepted.
pub fn this_thread() -> usize {
    DELIVERING.with(|cell| std::ptr::from_ref(cell).addr())
}

/// True while this thread is delivering a callback of some RTI ambassador.
pub fn delivering() -> bool {
    DELIVERING.get() > 0
}

/// Marks this thread as delivering a callback until it is dropped.
pub struct Delivery(());

impl Delivery {
    pub fn begin() -> Self {
        DELIVERING.set(DELIVERING.get() + 1);
        Delivery(())
    }
}

impl Drop for Delivery {
    fn drop(&mut self) {
        DELIVERING.set(DELIVERING.get() - 1);
    }
}

/// The thread that ends the process, and until when the others are held back.
static PROCESS_END: OnceLock<(usize, Instant)> = OnceLock::new();

/// Tells that the calling thread is ending the process, which takes no longer than `limit`.
pub fn process_ends(limit: Duration) {
    // Twice the time: a thread let go when the process is about to end would report a failure after all.
    let until = Instant::now() + limit.saturating_mul(2).min(Duration::from_secs(60));
    let _ = PROCESS_END.set((this_thread(), until));
}

/// True once [`process_ends`] was called.
pub fn process_is_ending() -> bool {
    PROCESS_END.get().is_some()
}

/// Keeps the calling thread while another one ends the process. Its call may have failed because the
/// connections were closed; an exception nobody expects at that moment would end the process with an error
/// in place of the status given to `exit`. Not for ever: a static object may be destroyed after all this,
/// and its destructor may wait for the calling thread.
pub fn hold_back() {
    if let Some(&(thread, until)) = PROCESS_END.get()
        && thread != this_thread()
    {
        thread::sleep(until.saturating_duration_since(Instant::now()));
    }
}

/// Tells when something is over.
#[derive(Default)]
pub struct Over {
    over: Mutex<bool>,
    changed: Condvar,
}

impl Over {
    pub fn is_over(&self) -> bool {
        *self.over.lock().unwrap_or_else(PoisonError::into_inner)
    }

    pub fn set(&self) {
        *self.over.lock().unwrap_or_else(PoisonError::into_inner) = true;
        self.changed.notify_all();
    }

    pub fn wait(&self) {
        let mut over = self.over.lock().unwrap_or_else(PoisonError::into_inner);
        while !*over {
            over = self.changed.wait(over).unwrap_or_else(PoisonError::into_inner);
        }
    }
    /// Waits no longer than until `deadline`.
    pub fn wait_until(&self, deadline: Instant) {
        let mut over = self.over.lock().unwrap_or_else(PoisonError::into_inner);
        while !*over {
            let left = deadline.saturating_duration_since(Instant::now());
            if left.is_zero() {
                return;
            }
            over = self.changed.wait_timeout(over, left).unwrap_or_else(PoisonError::into_inner).0;
        }
    }
}
