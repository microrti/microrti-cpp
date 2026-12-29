//! The objects the C++ side refers to by number.
//!
//! A process made by `fork` has a copy of them, but none of the threads behind them: to end one would wait for
//! these for ever. It leaves them alone.

use std::collections::BTreeMap;
use std::process;
use std::sync::atomic::{AtomicU32, Ordering};
use std::sync::{Arc, Mutex, PoisonError};

use microrti_client::RtiError;

/// Objects named by a number that is never reused. The lock is held only to look a number up: never while
/// an object is used or dropped.
pub struct Registry<T> {
    what: &'static str,
    inner: Mutex<(u64, BTreeMap<u64, Entry<T>>)>,
}

/// The process that made an object last; zero before.
static MADE_BY: AtomicU32 = AtomicU32::new(0);

/// True in a process made by `fork` that has made no object of its own.
pub fn in_child() -> bool {
    let made_by = MADE_BY.load(Ordering::SeqCst);
    made_by != 0 && made_by != process::id()
}

struct Entry<T> {
    value: Arc<T>,
    /// The process that made it.
    process: u32,
}

impl<T> Registry<T> {
    /// An empty registry of things called `what` in error messages.
    pub const fn new(what: &'static str) -> Self {
        Registry { what, inner: Mutex::new((0, BTreeMap::new())) }
    }

    /// Adds an object and returns its number, positive.
    pub fn insert(&self, value: T) -> i64 {
        let process = process::id();
        MADE_BY.store(process, Ordering::SeqCst);
        let mut inner = self.inner.lock().unwrap_or_else(PoisonError::into_inner);
        inner.0 += 1;
        let id = inner.0;
        inner.1.insert(id, Entry { value: Arc::new(value), process });
        i64::try_from(id).unwrap_or(i64::MAX)
    }

    /// The object with this number; `RTIinternalError` for a number that was never given or was released.
    pub fn get(&self, id: i64) -> Result<Arc<T>, RtiError> {
        self.look_up(id, |entry| Ok(Arc::clone(&entry.value)))
    }

    /// The object with this number, for what waits for its threads. Refused in a process made by `fork` after
    /// the object. [`Registry::get`] does not ask, which takes a system call.
    pub fn get_own(&self, id: i64) -> Result<Arc<T>, RtiError> {
        self.look_up(id, |entry| {
            if entry.process == process::id() {
                Ok(Arc::clone(&entry.value))
            } else {
                Err(RtiError::internal(format!("{} {id} belongs to the parent of this process", self.what)))
            }
        })
    }

    fn look_up(
        &self,
        id: i64,
        found: impl FnOnce(&Entry<T>) -> Result<Arc<T>, RtiError>,
    ) -> Result<Arc<T>, RtiError> {
        // With musl, `exit` leaves the thread-local data alone, whose end tells `ffi` elsewhere that the process is
        // ending: a service that a destructor calls would wait for threads that only the parent has. Before the
        // lock, which one of these may have held during `fork`.
        if cfg!(target_env = "musl") && in_child() {
            return Err(RtiError::internal("a process made by fork has none of the threads of the library"));
        }
        let inner = self.inner.lock().unwrap_or_else(PoisonError::into_inner);
        u64::try_from(id).ok().and_then(|id| inner.1.get(&id)).map_or_else(
            || Err(RtiError::internal(format!("{} {id} does not exist or was released", self.what))),
            found,
        )
    }

    /// Forgets a number. The object is returned for the caller to drop outside the lock; an object of the
    /// parent of this process is never dropped, and is not returned.
    pub fn remove(&self, id: i64) -> Option<Arc<T>> {
        if in_child() {
            // Before the lock, which a thread of the parent may have held during `fork`.
            return None;
        }
        let id = u64::try_from(id).ok()?;
        let entry = self.inner.lock().unwrap_or_else(PoisonError::into_inner).1.remove(&id)?;
        if entry.process == process::id() {
            Some(entry.value)
        } else {
            std::mem::forget(entry.value);
            None
        }
    }

    /// How many objects there are.
    pub fn len(&self) -> usize {
        self.inner.lock().unwrap_or_else(PoisonError::into_inner).1.len()
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn what_the_parent_of_the_process_made_is_left_alone() {
        let registry = Registry::new("thing");
        let (own, copy) = (registry.insert(1), registry.insert(2));
        let kept = registry.get(copy).unwrap();
        // As a process made by `fork` sees it.
        registry.inner.lock().unwrap().1.get_mut(&copy.unsigned_abs()).unwrap().process += 1;
        assert_eq!(*registry.get_own(own).unwrap(), 1);
        let refused = registry.get_own(copy).unwrap_err();
        assert_eq!(refused.message, "thing 2 belongs to the parent of this process");
        assert_eq!(registry.remove(copy), None);
        assert_eq!(Arc::strong_count(&kept), 2, "forgotten, not dropped");
        assert_eq!(registry.remove(own).as_deref(), Some(&1));
        assert_eq!(registry.len(), 0);
        assert_eq!(registry.get_own(own).unwrap_err().message, "thing 1 does not exist or was released");
    }
}
