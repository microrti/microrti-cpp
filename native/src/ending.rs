//! How things end: the receiver of the callbacks of a connection, and the process.
//!
//! C++ destroys its static objects after the thread-local data of the thread that called `exit`. The client
//! asks the standard library of Rust which thread it is on, and that panics once this data is gone. A
//! static RTI ambassador is an ordinary way to write a federate, so its last calls must work: `ffi` has
//! another thread carry them out when [`thread_data_is_gone`].

use std::cell::Cell;
use std::sync::{Condvar, Mutex, PoisonError};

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
}
