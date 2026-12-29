//! Who waits for whom.
//!
//! Ending a connection waits for the callback in progress, and that callback may itself be waiting for
//! another one: two callbacks that each end the connection of the other would wait for each other for ever,
//! and so would three in a circle. A thread that others may wait for, because it delivers a callback or has
//! the [`Turn`] of an ambassador, therefore says what it waits for ([`Wait`]), and the wait that would close
//! a circle is refused.
//!
//! The end of a connection also waits for the thread that releases its receiver, which needs no place here: the
//! receiver is an object of the C++ side, whose release may not call an ambassador (see `microrti_core.h`). The
//! federate ambassador is only lent, and never destroyed by the core.
//!
//! What the refused thread wanted is then done by the callback it could not wait for, once that callback has
//! returned to the core: the [`Orders`].
//!
//! To refuse has a price: the federate ambassador of the callback in progress must live on, which its owner
//! cannot expect without a circle. What is said here must therefore be true: a thread names the very callback
//! it waits for, and says nothing when it does not wait. Two waits take place inside the client, which does
//! not tell when they are over ([`Awaited::Any`]): a circle through one of them is looked at twice.

use std::cell::Cell;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{Arc, Condvar, Mutex, MutexGuard, PoisonError};
use std::time::{Duration, Instant};

use crate::ending::{Delivery, Over, delivering, this_thread};

/// How long a circle that may be none has to last before it is taken for one: far longer than a thread that is
/// done takes to run again and say so, also on a loaded machine. Longer in the tests, which measure it.
const DOUBT: Duration = Duration::from_millis(if cfg!(test) { 3000 } else { 500 });
/// And how often it has to be seen: when the whole process was suspended meanwhile, no thread has run.
const LOOKS: u32 = 50;

fn lock<T>(mutex: &Mutex<T>) -> MutexGuard<'_, T> {
    mutex.lock().unwrap_or_else(PoisonError::into_inner)
}

/// One connection, seen from its callbacks.
pub struct Connection {
    /// The connections of an ambassador are numbered in the order in which they are made.
    number: u64,
    /// Set when no other callback may reach the C++ side. Only changed under the lock of [`Callbacks`].
    muted: AtomicBool,
    /// Set once Connect has succeeded: who ends the connection then waits for `over`. Before, the thread
    /// inside Connect does so.
    pub made: AtomicBool,
    /// Set when the receiver of the C++ side is gone.
    pub over: Over,
}

impl Connection {
    /// The connection with this number.
    pub fn new(number: u64) -> Self {
        Connection {
            number,
            muted: AtomicBool::new(false),
            made: AtomicBool::new(false),
            over: Over::default(),
        }
    }
}

/// What a callback in progress does for others before it returns to the client.
#[derive(Clone, Copy, Default)]
struct Orders {
    /// Disable Callbacks (10.60).
    disable: bool,
    /// End the connection.
    close: bool,
}

/// A callback in progress.
struct InProgress {
    /// The callbacks of an ambassador are numbered in the order in which they begin.
    number: u64,
    /// The number of its connection.
    connection: u64,
    /// The thread that delivers it, by [`this_thread`].
    thread: usize,
    /// How often the callbacks had been opened when it began.
    opened: u64,
    orders: Orders,
}

#[derive(Default)]
struct Progress {
    /// How many callbacks have begun.
    begun: u64,
    now: Option<InProgress>,
    /// How often the client was made to enable the callbacks, which Connect and the end of a connection do too.
    opened: u64,
    /// How many of these are not done yet.
    opening: usize,
}

/// The callbacks of one RTI ambassador: one at a time, whatever the number of its connections.
///
/// The lock is held while the client enables or disables the callbacks, and never while a callback runs.
#[derive(Default)]
pub struct Callbacks {
    progress: Mutex<Progress>,
    returned: Condvar,
}

impl Callbacks {
    /// Runs `callback` as a callback of this connection, unless the connection is muted, then carries out the
    /// orders given meanwhile.
    pub fn deliver<T>(
        &self,
        connection: &Connection,
        callback: impl FnOnce() -> T,
        disable: impl FnOnce(),
        close: impl FnOnce(),
    ) -> Option<T> {
        {
            let mut progress = lock(&self.progress);
            if connection.muted.load(Ordering::SeqCst) {
                return None;
            }
            progress.begun += 1;
            progress.now = Some(InProgress {
                number: progress.begun,
                connection: connection.number,
                thread: this_thread(),
                opened: progress.opened,
                orders: Orders::default(),
            });
        }
        let result = {
            let _delivery = Delivery::begin();
            callback()
        };
        let mut progress = lock(&self.progress);
        let orders = progress.now.as_ref().map(|now| now.orders).unwrap_or_default();
        if orders.close {
            // Nobody takes that back, and it may take a while.
            drop(progress);
            close();
            progress = lock(&self.progress);
        } else if orders.disable {
            // Under the lock: an Enable Callbacks that is not seen here comes after this.
            disable();
        }
        progress.now = None;
        drop(progress);
        self.returned.notify_all();
        Some(result)
    }

    /// True when the calling thread is delivering a callback of this ambassador.
    pub fn delivers_here(&self) -> bool {
        lock(&self.progress).now.as_ref().is_some_and(|now| now.thread == this_thread())
    }

    /// No callback of these connections reaches the C++ side any more, except the one in progress, whose
    /// number is returned.
    pub fn mute(&self, connections: &[Arc<Connection>]) -> Option<u64> {
        let progress = lock(&self.progress);
        connections.iter().for_each(|connection| connection.muted.store(true, Ordering::SeqCst));
        progress.now.as_ref().map(|now| now.number)
    }

    /// Has the callback in progress end the connection; returns false when there is none.
    pub fn order_close(&self) -> bool {
        lock(&self.progress).now.as_mut().map(|now| now.orders.close = true).is_some()
    }

    /// Has the callback in progress disable the callbacks once it has returned, if `allowed`, which enables
    /// them. Returns its number; `None` when no callback is in progress.
    pub fn order_disable<E>(&self, allowed: impl FnOnce() -> Result<(), E>) -> Result<Option<u64>, E> {
        let mut progress = lock(&self.progress);
        if progress.now.is_none() {
            return Ok(None);
        }
        progress.opened += 1;
        allowed()?;
        let Some(now) = &mut progress.now else { return Ok(None) };
        now.orders.disable = true;
        Ok(Some(now.number))
    }

    /// Enables the callbacks with `enable`, whatever the callback in progress was ordered.
    pub fn enable<E>(&self, enable: impl FnOnce() -> Result<(), E>) -> Result<(), E> {
        let mut progress = lock(&self.progress);
        progress.opened += 1;
        enable()?;
        if let Some(now) = &mut progress.now {
            now.orders.disable = false;
        }
        Ok(())
    }

    /// Runs `open`, after which the callbacks may be enabled again.
    pub fn open<T>(&self, open: impl FnOnce() -> T) -> T {
        {
            let mut progress = lock(&self.progress);
            progress.opened += 1;
            progress.opening += 1;
        }
        let result = open();
        lock(&self.progress).opening -= 1;
        result
    }

    /// What a thread waits for that is about to evoke callbacks.
    pub fn evoked(self: &Arc<Self>) -> Awaited {
        let begun = lock(&self.progress).begun;
        Awaited::Any { of: Arc::clone(self), begun, closed: None }
    }

    /// What a thread waits for that is about to disable the callbacks.
    pub fn disabled(self: &Arc<Self>) -> Awaited {
        let progress = lock(&self.progress);
        let closed = (progress.opening == 0).then_some(progress.opened);
        Awaited::Any { of: Arc::clone(self), begun: progress.begun, closed }
    }

    /// Waits until the callback with this number has returned and its orders are carried out.
    pub fn wait(&self, number: u64) {
        let mut progress = lock(&self.progress);
        while progress.now.as_ref().is_some_and(|now| now.number == number) {
            progress = self.returned.wait(progress).unwrap_or_else(PoisonError::into_inner);
        }
    }

    /// What `holder` makes of the callback in progress.
    fn now<T>(&self, holder: impl FnOnce(&InProgress) -> Option<T>) -> Option<T> {
        lock(&self.progress).now.as_ref().and_then(holder)
    }
}

thread_local! {
    /// How many turns the thread has. No destructor: see [`crate::ending`].
    static TURNS: Cell<u32> = const { Cell::new(0) };
}

/// What only one thread does at a time.
#[derive(Default)]
pub struct Turn {
    /// The thread that has the turn, by [`this_thread`]; zero for none.
    holder: Mutex<usize>,
    free: Condvar,
}

/// The turn of the calling thread, until this is dropped.
pub struct Taken(Arc<Turn>);

impl Turn {
    /// Waits for the turn; `None` when that would close a circle, or does once the thread that has the turn
    /// waits for a callback.
    pub fn take(self: &Arc<Self>) -> Option<Taken> {
        let mut wait: Option<Wait> = None;
        loop {
            {
                let mut holder = lock(&self.holder);
                while *holder != 0
                    && let Some(wait) = &wait
                {
                    if wait.refused.load(Ordering::SeqCst) {
                        return None;
                    }
                    holder = self.free.wait(holder).unwrap_or_else(PoisonError::into_inner);
                }
                if *holder == 0 {
                    *holder = this_thread();
                    break;
                }
            }
            wait = Some(Wait::begin(Awaited::Turn(Arc::clone(self)))?);
        }
        TURNS.set(TURNS.get() + 1);
        Some(Taken(Arc::clone(self)))
    }

    /// Wakes the threads that wait, one of which is refused.
    fn wake(&self) {
        // Whoever has seen that it was not refused is waiting once the lock is free.
        drop(lock(&self.holder));
        self.free.notify_all();
    }
}

impl Drop for Taken {
    fn drop(&mut self) {
        TURNS.set(TURNS.get() - 1);
        *lock(&self.0.holder) = 0;
        self.0.free.notify_all();
    }
}

/// What a thread waits for.
pub enum Awaited {
    /// The end of the callback with this number.
    Callback(Arc<Callbacks>, u64),
    /// The end of any callback of the connections made before the one with this number. No other one begins
    /// once it has been waited for.
    Earlier(Arc<Callbacks>, u64),
    /// The end of the callback in progress, whichever the client finds. After it the wait may be over, or go
    /// on for the next callback.
    Any {
        of: Arc<Callbacks>,
        /// How many callbacks had begun before the wait: without a doubt it is for one of these...
        begun: u64,
        /// ... or for any one, if the client was to disable the callbacks and they were opened no more than so
        /// often when it began: none begins after the client has done so.
        closed: Option<u64>,
    },
    /// The turn.
    Turn(Arc<Turn>),
}

impl Awaited {
    /// The thread this depends on now, if any, and whether there is a doubt.
    fn holder(&self) -> Option<(usize, bool)> {
        match self {
            Awaited::Callback(callbacks, number) => {
                callbacks.now(|now| (now.number == *number).then_some((now.thread, false)))
            }
            Awaited::Earlier(callbacks, connection) => {
                callbacks.now(|now| (now.connection < *connection).then_some((now.thread, false)))
            }
            Awaited::Any { of, begun, closed } => {
                of.now(|now| Some((now.thread, now.number > *begun && *closed != Some(now.opened))))
            }
            Awaited::Turn(turn) => {
                Some(*lock(&turn.holder)).filter(|holder| *holder != 0).map(|h| (h, false))
            }
        }
    }
}

struct Waiting {
    /// The waits are numbered in the order in which they begin, from one.
    number: u64,
    thread: usize,
    awaited: Awaited,
    refused: Arc<AtomicBool>,
}

struct Waits {
    begun: u64,
    all: Vec<Waiting>,
}

/// The waits of the threads others may wait for. The last one of a thread is what keeps it now: the others are
/// around it, such as the Evoke Callback whose callback waits in its turn.
///
/// With this lock held, a thread takes the ones of [`Callbacks`] and [`Turn`], never the other way round.
static WAITS: Mutex<Waits> = Mutex::new(Waits { begun: 0, all: Vec::new() });
/// Notified when a wait ends.
static ENDED: Condvar = Condvar::new();

/// The calling thread waits for something, until this is dropped.
pub struct Wait {
    /// Zero for a thread nobody waits for.
    number: u64,
    /// Set when this wait has become part of a circle.
    refused: Arc<AtomicBool>,
}

impl Wait {
    /// Begins to wait; `None` when what is awaited depends on the calling thread, directly or through others.
    /// The thread that closes a circle is the last one to begin, so that it finds the waits of all the others
    /// here.
    ///
    /// A circle that comes back to the turn of the calling thread, not to its callback, is the affair of the
    /// thread that waits for this turn: whatever that one wants to end waits for it in its callback. That thread
    /// gives up. So a thread that delivers no callback is never refused.
    pub fn begin(awaited: Awaited) -> Option<Self> {
        let refused = Arc::<AtomicBool>::default();
        if !delivering() && TURNS.get() == 0 {
            return Some(Wait { number: 0, refused });
        }
        let thread = this_thread();
        let mut waits = lock(&WAITS);
        let mut doubted = (Vec::new(), Instant::now(), 0);
        while let Some(circle) = circle(&waits.all, thread, &awaited) {
            if circle.doubt {
                if doubted.0 != circle.waits {
                    doubted = (circle.waits.clone(), Instant::now(), 0);
                }
                doubted.2 += 1;
                if doubted.1.elapsed() < DOUBT || doubted.2 < LOOKS {
                    // A callback that returns tells nobody here.
                    let again = Duration::from_millis(2);
                    waits = ENDED.wait_timeout(waits, again).unwrap_or_else(PoisonError::into_inner).0;
                    continue;
                }
            }
            if let Some(last) = circle.waits.last()
                && let Some(waiting) = waits.all.iter().find(|waiting| waiting.number == *last)
                && let Awaited::Turn(turn) = &waiting.awaited
            {
                // The rest of the circle goes on to wait.
                waiting.refused.store(true, Ordering::SeqCst);
                turn.wake();
                break;
            }
            return None;
        }
        waits.begun += 1;
        let number = waits.begun;
        waits.all.push(Waiting { number, thread, awaited, refused: Arc::clone(&refused) });
        Some(Wait { number, refused })
    }
}

impl Drop for Wait {
    fn drop(&mut self) {
        if self.number != 0 {
            let mut waits = lock(&WAITS);
            let ended = waits.all.iter().position(|waiting| waiting.number == self.number);
            let ended = ended.map(|index| waits.all.remove(index));
            drop(waits);
            ENDED.notify_all();
            drop(ended);
        }
    }
}

/// A circle that a wait would close.
struct Circle {
    /// The numbers of the other waits: the last one is for what the calling thread has.
    waits: Vec<u64>,
    /// One of them may be over.
    doubt: bool,
}

/// The circle that `thread` closes by waiting for `awaited`, if any.
fn circle(waits: &[Waiting], thread: usize, awaited: &Awaited) -> Option<Circle> {
    let mut found = Circle { waits: Vec::new(), doubt: false };
    let (mut waiting, mut awaited) = (thread, awaited);
    // One step per wait at most: a longer walk goes round a circle that is not this one.
    for _ in 0..=waits.len() {
        let (holder, doubt) = awaited.holder()?;
        if holder == waiting {
            // The thread is inside the callback it evoked, or has just got its turn: it waits for nothing.
            return None;
        }
        found.doubt |= doubt;
        if holder == thread {
            return Some(found);
        }
        let next = waits.iter().rev().find(|wait| wait.thread == holder)?;
        if next.refused.load(Ordering::SeqCst) {
            // About to end.
            return None;
        }
        found.waits.push(next.number);
        (waiting, awaited) = (holder, &next.awaited);
    }
    None
}

#[cfg(test)]
mod tests {
    use std::sync::mpsc;
    use std::thread;

    use super::*;

    const NOTHING: fn() = || {};

    /// A callback in progress on a thread of its own, until it is told to return.
    struct Running {
        callbacks: Arc<Callbacks>,
        /// Work for the callback to do.
        work: Option<mpsc::Sender<Box<dyn FnOnce() + Send>>>,
        thread: Option<thread::JoinHandle<()>>,
    }

    impl Running {
        fn begin(callbacks: &Arc<Callbacks>, connection: u64) -> Self {
            let (work, received) = mpsc::channel::<Box<dyn FnOnce() + Send>>();
            let (begun, begins) = mpsc::channel();
            let delivering = Arc::clone(callbacks);
            let thread = thread::spawn(move || {
                let callback = || {
                    begun.send(()).unwrap();
                    received.iter().for_each(|work| work());
                };
                delivering.deliver(&Connection::new(connection), callback, NOTHING, NOTHING);
            });
            begins.recv().unwrap();
            Running { callbacks: Arc::clone(callbacks), work: Some(work), thread: Some(thread) }
        }

        fn new() -> Self {
            Self::begin(&Arc::default(), 1)
        }

        /// Runs `body` inside the callback and returns what it returns.
        fn inside<T: Send + 'static>(&self, body: impl FnOnce() -> T + Send + 'static) -> T {
            let (result, results) = mpsc::channel();
            self.work.as_ref().unwrap().send(Box::new(move || result.send(body()).unwrap())).unwrap();
            results.recv().unwrap()
        }

        /// The callback begins to wait for the one of another ambassador; true when it may.
        fn waits_for(&self, other: &Running) -> bool {
            let awaited = other.this_one();
            // The wait lasts until the end of the test.
            self.inside(move || Wait::begin(awaited).map(std::mem::forget).is_some())
        }

        fn this_one(&self) -> Awaited {
            Awaited::Callback(Arc::clone(&self.callbacks), lock(&self.callbacks.progress).begun)
        }

        fn end(&mut self) {
            self.work = None;
            self.thread.take().unwrap().join().unwrap();
        }
    }

    /// No wait is left of a callback that has returned.
    fn forget_waits(of: &[&Running]) {
        let threads: Vec<_> = of.iter().map(|one| one.inside(this_thread)).collect();
        lock(&WAITS).all.retain(|waiting| !threads.contains(&waiting.thread));
    }

    #[test]
    fn the_wait_that_closes_a_circle_is_refused_whatever_its_length() {
        let (a, b, c) = (Running::new(), Running::new(), Running::new());
        assert!(a.waits_for(&b));
        assert!(b.waits_for(&c));
        assert!(!c.waits_for(&a));
        assert!(!c.waits_for(&b));
        // Who is in no callback waits for all of them.
        assert!(Wait::begin(a.this_one()).is_some());
        forget_waits(&[&a, &b]);
        assert!(c.waits_for(&a));
        forget_waits(&[&c]);
    }

    #[test]
    fn a_wait_is_for_the_callbacks_it_names() {
        let ambassador = Arc::<Callbacks>::default();
        let mut first = Running::begin(&ambassador, 1);
        let (for_the_first, for_earlier) = (first.this_one(), Awaited::Earlier(Arc::clone(&ambassador), 2));
        assert_eq!(for_the_first.holder(), Some((first.inside(this_thread), false)));
        assert_eq!(for_earlier.holder(), Some((first.inside(this_thread), false)));
        first.end();
        assert_eq!(for_the_first.holder(), None);
        // The next one is of another connection.
        let _second = Running::begin(&ambassador, 2);
        assert_eq!(for_the_first.holder(), None);
        assert_eq!(for_earlier.holder(), None);
    }

    #[test]
    fn a_callback_that_begins_after_a_wait_is_doubted_unless_nothing_let_it() {
        let ambassador = Arc::<Callbacks>::default();
        let evoked = ambassador.evoked();
        let disabled = ambassador.disabled();
        let mut first = Running::begin(&ambassador, 1);
        let thread = first.inside(this_thread);
        assert_eq!(evoked.holder(), Some((thread, true)));
        assert_eq!(disabled.holder(), Some((thread, false)));
        // What is waited for now began before.
        assert_eq!(ambassador.evoked().holder(), Some((thread, false)));
        // Enabled too late for this one.
        ambassador.enable(|| Ok::<_, ()>(())).unwrap();
        assert_eq!(disabled.holder(), Some((thread, false)));
        first.end();
        assert_eq!(disabled.holder(), None);

        let mut second = Running::begin(&ambassador, 1);
        assert_eq!(disabled.holder(), Some((second.inside(this_thread), true)));
        second.end();
        // Whoever began to open the callbacks before the wait may do so after it.
        let disabled = ambassador.open(|| ambassador.disabled());
        let third = Running::begin(&ambassador, 1);
        assert_eq!(disabled.holder(), Some((third.inside(this_thread), true)));
    }

    #[test]
    fn a_circle_through_a_new_connection_is_seen_once_it_has_lasted() {
        let (ambassador, other) = (Arc::<Callbacks>::default(), Running::new());
        let any = ambassador.evoked();
        let wait = other.inside(move || Wait::begin(any).unwrap());
        // Begun after the wait: the client may have ended it, or go on with this callback.
        let mut next = Running::begin(&ambassador, 1);
        let start = Instant::now();
        assert!(!next.waits_for(&other));
        assert!(start.elapsed() >= DOUBT);
        next.end();

        // The client had ended it.
        let next = Running::begin(&ambassador, 2);
        let ends = thread::spawn(move || {
            thread::sleep(Duration::from_millis(50));
            drop(wait);
        });
        assert!(next.waits_for(&other));
        ends.join().unwrap();
        forget_waits(&[&next]);
    }

    #[test]
    fn a_thread_inside_the_callback_it_evokes_waits_for_nothing() {
        let (outer, waiting) = (Running::new(), Running::new());
        let evoked = Arc::<Callbacks>::default();
        assert!(waiting.waits_for(&outer));
        let (this_one, awaited) = (evoked.evoked(), waiting.this_one());
        outer.inside(move || {
            let _evoke = Wait::begin(this_one).unwrap();
            let callback = || {
                // Another thread can wait for this one, and this one not for a thread that waits for it.
                assert!(Wait::begin(awaited).is_none());
            };
            evoked.deliver(&Connection::new(1), callback, NOTHING, NOTHING).unwrap();
        });
        forget_waits(&[&waiting]);
    }

    #[test]
    fn the_turn_depends_on_what_its_holder_waits_for() {
        let (turn, a, b) = (Arc::<Turn>::default(), Running::new(), Running::new());
        let taken = turn.take().unwrap();
        // The callback of `a` waits for the turn of this thread, and the one of `b` for `a`: this thread waits
        // for nothing yet.
        let (asked, answer) = mpsc::channel();
        let wanted = Arc::clone(&turn);
        a.work
            .as_ref()
            .unwrap()
            .send(Box::new(move || asked.send(wanted.take().is_some()).unwrap()))
            .unwrap();
        while !lock(&WAITS).all.iter().any(|waiting| waiting.thread == a_thread(&a)) {
            thread::yield_now();
        }
        assert!(b.waits_for(&a));
        assert!(answer.try_recv().is_err());
        // It closes the circle, and it is `a` that gives up.
        let wait = Wait::begin(b.this_one()).unwrap();
        assert!(!answer.recv().unwrap());
        // The turn of a thread that waits for nobody else comes.
        drop(wait);
        let (asked, answer) = mpsc::channel();
        let wanted = Arc::clone(&turn);
        b.work
            .as_ref()
            .unwrap()
            .send(Box::new(move || asked.send(wanted.take().is_some()).unwrap()))
            .unwrap();
        thread::sleep(Duration::from_millis(20));
        assert!(answer.try_recv().is_err());
        drop(taken);
        assert!(answer.recv().unwrap());
        assert!(turn.take().is_some());
        forget_waits(&[&a, &b]);
    }

    #[test]
    fn a_muted_connection_has_no_callback_and_its_last_one_is_known() {
        let ambassador = Arc::<Callbacks>::default();
        let (old, new) = (Arc::new(Connection::new(1)), Arc::new(Connection::new(2)));
        assert_eq!(ambassador.mute(&[Arc::clone(&old)]), None);
        assert_eq!(ambassador.deliver(&old, || (), NOTHING, NOTHING), None);
        assert_eq!(lock(&ambassador.progress).begun, 0);
        let last = ambassador.deliver(&new, || ambassador.mute(&[Arc::clone(&new)]), NOTHING, NOTHING);
        assert_eq!(last, Some(Some(1)));
        assert_eq!(ambassador.deliver(&new, || (), NOTHING, NOTHING), None);
    }

    #[test]
    fn the_last_of_enable_and_disable_wins() {
        let ambassador = Arc::<Callbacks>::default();
        let connection = Connection::new(1);
        let done = Mutex::new(Vec::new());
        let allowed = || Ok::<_, ()>(());
        let ordered = || ambassador.order_disable(allowed).unwrap();
        let enable = || {
            let enable = || {
                lock(&done).push("enabled");
                Ok::<_, ()>(())
            };
            ambassador.enable(enable).unwrap();
        };
        assert_eq!(ordered(), None);

        // Enabled before the callback returns.
        let callback = || {
            assert_eq!(ordered(), Some(1));
            enable();
        };
        ambassador.deliver(&connection, callback, || lock(&done).push("disabled"), NOTHING);
        assert_eq!(*lock(&done), ["enabled"]);

        // Enabled while the callback in progress disables.
        lock(&done).clear();
        thread::scope(|scope| {
            let disable = || {
                scope.spawn(enable);
                thread::sleep(Duration::from_millis(50));
                lock(&done).push("disabled");
            };
            ambassador.deliver(&connection, || assert_eq!(ordered(), Some(2)), disable, NOTHING);
        });
        assert_eq!(*lock(&done), ["disabled", "enabled"]);

        // Refused: nothing is ordered.
        let refuse = || assert_eq!(ambassador.order_disable(|| Err("a save")), Err("a save"));
        ambassador.deliver(&connection, refuse, || panic!("not ordered"), NOTHING);
    }

    #[test]
    fn who_waits_for_a_callback_finds_its_orders_carried_out() {
        let ambassador = Arc::<Callbacks>::default();
        let (begun, begins) = mpsc::channel();
        let disabled = AtomicBool::new(false);
        let delivering = Arc::clone(&ambassador);
        thread::scope(|scope| {
            scope.spawn(|| {
                let callback = || {
                    begun.send(()).unwrap();
                    thread::sleep(Duration::from_millis(50));
                };
                let disable = || {
                    thread::sleep(Duration::from_millis(50));
                    disabled.store(true, Ordering::SeqCst);
                };
                delivering.deliver(&Connection::new(1), callback, disable, NOTHING);
            });
            begins.recv().unwrap();
            let callback = ambassador.order_disable(|| Ok::<_, ()>(())).unwrap().unwrap();
            ambassador.wait(callback);
            assert!(disabled.load(Ordering::SeqCst));
        });
        assert!(!ambassador.order_close());
    }

    fn a_thread(of: &Running) -> usize {
        lock(&of.callbacks.progress).now.as_ref().unwrap().thread
    }
}
