//! The links to RTIs outside the process, and their end with it.
//!
//! An RTI on the network keeps the session of a federate that vanished, for it to come back (12.13): the
//! federate stays joined for minutes, and holds back the time of the others if it was regulating. A process
//! that ends therefore closes the sessions still open: the RTI then resigns the federates at once, with
//! their automatic resign directive. An RTI inside the process ends with it.
//!
//! A process made by `fork` ends without touching the connections of its parent, which go on.

use std::sync::atomic::{AtomicBool, AtomicU32, Ordering};
use std::sync::{Arc, Mutex, OnceLock, PoisonError, Weak};
use std::time::{Duration, Instant};
use std::{process, thread};

use microrti_client::proto::{CallRequest, CallResponse, CallbackResponse};
use microrti_client::{ConfigurationUsage, LinkCallback, LinkError, LinkState, RtiLink};

use crate::ending::{Over, process_ends, process_is_ending};

/// A link of the client to an RTI on the network, which [`end_connections`] can close.
pub struct NetworkLink {
    link: Arc<dyn RtiLink>,
    closing: AtomicBool,
    /// Set once the link is closed: the RTI was told, or could not be.
    closed: Over,
    /// The process that opened it.
    process: u32,
}

/// The process that opened a link last; zero before.
static OPENED_BY: AtomicU32 = AtomicU32::new(0);
static OPEN: Mutex<Vec<Weak<NetworkLink>>> = Mutex::new(Vec::new());

/// What [`end_connections`] closed. The last owner of a link stops its threads, which a thread that has
/// called `exit` may not be able to do any more: this owner never goes.
static CLOSED: OnceLock<Vec<Arc<NetworkLink>>> = OnceLock::new();

impl NetworkLink {
    /// Takes over a link just opened.
    pub fn new(link: Arc<dyn RtiLink>) -> Result<Arc<Self>, LinkError> {
        let network = Arc::new(NetworkLink {
            link,
            closing: AtomicBool::new(false),
            closed: Over::default(),
            process: process::id(),
        });
        let mut open = OPEN.lock().unwrap_or_else(PoisonError::into_inner);
        if process_is_ending() {
            drop(open);
            network.close();
            return Err(LinkError::Unreachable("the process is ending".to_owned()));
        }
        open.retain(|link| link.strong_count() > 0);
        open.push(Arc::downgrade(&network));
        OPENED_BY.store(network.process, Ordering::SeqCst);
        Ok(network)
    }
}

impl RtiLink for NetworkLink {
    fn call(&self, request: CallRequest) -> Result<CallResponse, LinkError> {
        self.link.call(request)
    }

    fn call_timeout(
        &self,
        request: CallRequest,
        timeout: Duration,
    ) -> Result<Option<CallResponse>, LinkError> {
        self.link.call_timeout(request, timeout)
    }

    fn next_callback(&self, timeout: Option<Duration>) -> Result<Option<LinkCallback>, LinkError> {
        self.link.next_callback(timeout)
    }

    fn respond(&self, id: u64, response: CallbackResponse) -> Result<(), LinkError> {
        self.link.respond(id, response)
    }

    fn state(&self) -> LinkState {
        self.link.state()
    }

    fn close(&self) {
        if !self.closing.swap(true, Ordering::SeqCst) {
            self.link.close();
            self.closed.set();
        }
    }

    fn configuration_usage(&self) -> ConfigurationUsage {
        self.link.configuration_usage()
    }
}

/// The last step of the process: closes the connections to RTIs on the network, all at the same time, and
/// waits for that no longer than `limit`. Waits for no callback, and uses no thread-local data that `exit`
/// destroys: the calling thread may have called `exit` inside a callback.
///
/// Without such a connection this does nothing at all.
pub fn end_connections(limit: Duration) {
    end_connections_of(process::id(), limit);
}

fn end_connections_of(process: u32, limit: Duration) {
    // Before the lock, which a thread of the parent may have held during `fork`.
    if OPENED_BY.load(Ordering::SeqCst) != process {
        return;
    }
    let links = {
        let mut open = OPEN.lock().unwrap_or_else(PoisonError::into_inner);
        let links: Vec<_> =
            open.iter().filter_map(Weak::upgrade).filter(|link| link.process == process).collect();
        // The links of the parent are not for this process to drop.
        open.retain(|link| !links.iter().any(|closed| std::ptr::eq(link.as_ptr(), Arc::as_ptr(closed))));
        if links.is_empty() {
            return;
        }
        process_ends(limit);
        // Set only here, and only once: no link is added to the list from now on.
        CLOSED.get_or_init(|| links)
    };
    let deadline = Instant::now().checked_add(limit);
    let closing: Vec<_> = links
        .iter()
        .filter(|link| {
            let link = Arc::clone(link);
            thread::Builder::new().spawn(move || link.close()).is_ok()
        })
        .collect();
    for link in closing {
        match deadline {
            Some(deadline) => link.closed.wait_until(deadline),
            None => link.closed.wait(),
        }
    }
}

#[cfg(test)]
mod tests {
    use std::sync::atomic::AtomicUsize;

    use microrti_client::proto::{CallbackRequest, call_request};
    use microrti_client::testing::MockLink;
    use microrti_client::{CallbackModel, LinkFactory, RtiConfiguration, register_connector};

    use super::*;
    use crate::ambassador::{Ambassador, Source};
    use crate::ffi::guarded;

    /// A link whose close takes until the signal is set.
    struct Slow(Arc<Over>);

    impl RtiLink for Slow {
        fn call(&self, _: CallRequest) -> Result<CallResponse, LinkError> {
            Err(LinkError::Closed)
        }

        fn next_callback(&self, _: Option<Duration>) -> Result<Option<LinkCallback>, LinkError> {
            Err(LinkError::Closed)
        }

        fn respond(&self, _: u64, _: CallbackResponse) -> Result<(), LinkError> {
            Err(LinkError::Closed)
        }

        fn state(&self) -> LinkState {
            LinkState::Open
        }

        fn close(&self) {
            self.0.wait();
        }
    }

    /// Leads to a scripted link, which counts as one of the network: no embedded RTI has its scheme.
    struct Scripted(Arc<MockLink>);

    impl LinkFactory for Scripted {
        fn open(&self, _: &RtiConfiguration) -> Result<Arc<dyn RtiLink>, LinkError> {
            Ok(Arc::clone(&self.0) as Arc<dyn RtiLink>)
        }
    }

    /// A connected ambassador and the number of its callbacks.
    fn connected(address: &str) -> (Ambassador, Arc<AtomicUsize>) {
        let count = Arc::<AtomicUsize>::default();
        let counted = Arc::clone(&count);
        let deliver = move |_: &CallbackRequest, _: Option<&str>| {
            counted.fetch_add(1, Ordering::SeqCst);
            None
        };
        let ambassador = Ambassador::new(Source::Global);
        let configuration = RtiConfiguration::new().with_rti_address(address);
        ambassador.connect(CallbackModel::Immediate, deliver, || {}, Some(&configuration), None).unwrap();
        (ambassador, count)
    }

    fn list_federations(ambassador: &Ambassador) {
        let request = call_request::CallRequest::ListFederationExecutionsRequest(Default::default());
        ambassador.call(CallRequest { call_request: Some(request) }).unwrap();
    }

    /// Waits for what another thread does.
    fn eventually(condition: impl Fn() -> bool) -> bool {
        let deadline = Instant::now() + Duration::from_secs(60);
        while !condition() {
            if Instant::now() > deadline {
                return false;
            }
            thread::sleep(Duration::from_millis(1));
        }
        true
    }

    /// One test for all of it: a process ends only once.
    #[test]
    fn the_end_of_the_process_closes_the_links_to_the_network_and_nothing_else() {
        const LIMIT: Duration = Duration::from_millis(500);
        let (embedded, embedded_callbacks) = connected("embedded:");
        end_connections(Duration::from_secs(60));
        assert!(!process_is_ending(), "without a link to the network there is nothing to do");
        assert_eq!(embedded.state(), 1);

        let mock = MockLink::new();
        register_connector("scripted", Scripted(Arc::clone(&mock)));
        let (network, network_callbacks) = connected("scripted:");
        let (never, soon) = (Arc::new(Over::default()), Arc::new(Over::default()));
        let stuck = NetworkLink::new(Arc::new(Slow(never))).unwrap();
        let answering = NetworkLink::new(Arc::new(Slow(Arc::clone(&soon)))).unwrap();
        // A close that began before is waited for like the others.
        let closing = Arc::clone(&answering);
        let before = thread::spawn(move || closing.close());
        let opener = thread::spawn(move || {
            thread::sleep(Duration::from_millis(100));
            soon.set();
        });

        // A process made by `fork` ends: nothing of it is seen here.
        end_connections_of(process::id() + 1, Duration::from_secs(60));
        assert!(!process_is_ending(), "the links belong to another process");
        assert!(!mock.is_closed());

        // All are closed at the same time, for no longer than the limit.
        let start = Instant::now();
        end_connections(LIMIT);
        let lasted = start.elapsed();
        assert!(lasted >= LIMIT, "{lasted:?}");
        assert!(lasted < Duration::from_secs(30), "{lasted:?}");
        assert!(mock.is_closed());
        assert!(answering.closed.is_over());
        assert!(!stuck.closed.is_over());
        before.join().unwrap();
        opener.join().unwrap();

        // The thread that ends the process goes on, any other one is kept, whatever its call has become.
        let here = Instant::now();
        assert_eq!(guarded(), 0);
        assert!(here.elapsed() < LIMIT || start.elapsed() > 2 * LIMIT, "{:?}", here.elapsed());
        let kept = thread::spawn(move || (guarded(), start.elapsed())).join().unwrap();
        assert!(kept.1 >= 2 * LIMIT, "{kept:?}");

        // The federate is not told that its connection is lost.
        assert!(eventually(|| network.state() == 0));
        thread::sleep(Duration::from_millis(100));
        assert_eq!(network_callbacks.load(Ordering::SeqCst), 0);

        // The RTI inside the process still serves its federates.
        list_federations(&embedded);
        assert!(eventually(|| embedded_callbacks.load(Ordering::SeqCst) == 1));

        // A connection made after that would stay open.
        let closed = Arc::new(Over::default());
        closed.set();
        let late = NetworkLink::new(Arc::new(Slow(closed)));
        assert!(matches!(late, Err(LinkError::Unreachable(_))));
    }
}
