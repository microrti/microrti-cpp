//! One RTI ambassador of the Rust client.
//!
//! The ambassador of the client keeps everything that has state. The services the C++ side encodes itself
//! go through it as raw calls, and the callbacks reach the C++ side as the messages the RTI sent.

use std::sync::atomic::{AtomicBool, AtomicU64, Ordering};
use std::sync::{Arc, Mutex, PoisonError, Weak};
use std::time::Duration;

use crate::embedded::{SHARED_SCHEME, is_embedded, reach_shared};
use crate::ending::{delivering, process_is_ending, thread_data_is_gone, threads_stand_still};
use crate::ffi::loader_calls;
use crate::link::NetworkLink;
use crate::registry::Registry;
use crate::waiting::{Awaited, Callbacks, Connection, Taken, Turn, Wait};
use microrti_client::embedded::EmbeddedRti;
use microrti_client::proto::{
    CallRequest, CallResponse, CallbackRequest, DisconnectRequest, call_request, call_response,
};
use microrti_client::testing::MockLink;
use microrti_client::{
    CallbackModel, ConfigurationResult, Credentials, ExceptionKind, FederateInternalError, FomModule,
    LinkError, LinkFactory, RawJoinResult, ResignAction, RtiAmbassador, RtiConfiguration, RtiError, RtiLink,
    RtiResult, global_connectors,
};

/// The RTI ambassadors the C++ side holds.
pub static AMBASSADORS: Registry<Ambassador> = Registry::new("RTI ambassador");

/// Where the links of an ambassador come from.
pub enum Source {
    /// The process-wide connectors, chosen by the scheme of the RTI address.
    Global,
    /// One RTI inside the process, whatever the RTI address.
    Embedded(EmbeddedRti),
    /// A scripted link, for the tests of the C++ side.
    Mock(Script),
}

/// A link that serves one connection, until it is given another one.
#[derive(Clone)]
pub struct Script(Arc<Mutex<Arc<MockLink>>>);

impl Script {
    /// A script with its first link.
    pub fn new() -> Self {
        Script(Arc::new(Mutex::new(MockLink::new())))
    }

    fn link(&self) -> Arc<MockLink> {
        Arc::clone(&self.0.lock().unwrap_or_else(PoisonError::into_inner))
    }

    fn renew(&self) {
        *self.0.lock().unwrap_or_else(PoisonError::into_inner) = MockLink::new();
    }
}

/// The link of the last Connect, which belongs to the client: gone when the client let go of it.
#[derive(Default)]
struct Opened {
    link: Mutex<Option<Weak<dyn RtiLink>>>,
    /// The link leads to an RTI outside the process.
    network: AtomicBool,
}

impl Opened {
    fn set(&self, link: &Arc<dyn RtiLink>, network: bool) {
        *self.link.lock().unwrap_or_else(PoisonError::into_inner) = Some(Arc::downgrade(link));
        self.network.store(network, Ordering::SeqCst);
    }

    fn link(&self) -> Option<Arc<dyn RtiLink>> {
        self.link.lock().unwrap_or_else(PoisonError::into_inner).as_ref()?.upgrade()
    }
}

/// Opens the link of a Connect.
struct Connector {
    source: Source,
    opened: Arc<Opened>,
}

impl LinkFactory for Connector {
    fn open(&self, configuration: &RtiConfiguration) -> Result<Arc<dyn RtiLink>, LinkError> {
        self.open_selected(configuration).map(|(link, _)| link)
    }

    /// Through the process-wide connectors the scheme of the RTI address may choose the link: the result
    /// of Connect then tells that the address was used (4.2).
    fn open_selected(&self, configuration: &RtiConfiguration) -> Result<(Arc<dyn RtiLink>, bool), LinkError> {
        let mut network = false;
        let (link, chosen) = match &self.source {
            Source::Embedded(embedded) => embedded.open_selected(configuration)?,
            Source::Mock(script) => (script.link() as Arc<dyn RtiLink>, false),
            Source::Global => {
                network = leads_to_network(configuration);
                let (link, chosen) = global_connectors().open_selected(configuration)?;
                (if network { NetworkLink::new(link)? } else { link }, chosen)
            }
        };
        self.opened.set(&link, network);
        Ok((link, chosen))
    }
}

/// True when no RTI inside the process has the scheme of the RTI address. The one every federate can reach is
/// created when it is asked for.
fn leads_to_network(configuration: &RtiConfiguration) -> bool {
    let scheme = scheme(configuration.rti_address());
    if scheme.as_deref() == Some(SHARED_SCHEME) {
        reach_shared();
    }
    !scheme.as_deref().is_some_and(is_embedded)
}

/// The scheme of an RTI address in lower case: the text before the first colon, when it has the form of a
/// scheme.
fn scheme(address: &str) -> Option<String> {
    let (scheme, _) = address.split_once(':')?;
    let mut chars = scheme.chars();
    let valid = chars.next().is_some_and(|first| first.is_ascii_alphabetic())
        && chars.all(|c| c.is_ascii_alphanumeric() || matches!(c, '+' | '-' | '.'));
    valid.then(|| scheme.to_ascii_lowercase())
}

/// The receiver of the callbacks of one connection. The fields are dropped in this order: the end of the
/// connection is told when the receiver of the C++ side is gone.
struct Receiver<F> {
    deliver: F,
    callbacks: Arc<Callbacks>,
    end: SetWhenDropped,
}

struct SetWhenDropped(Arc<Connection>);

impl Drop for SetWhenDropped {
    fn drop(&mut self) {
        self.0.over.set();
    }
}

impl<F: Fn(&CallbackRequest, Option<&str>) -> Option<String>> Receiver<F> {
    /// `rti` stays for the whole callback, whoever lets go of the ambassador meanwhile: the last owner waits
    /// for the callback in progress, unless it is that callback.
    fn deliver(&self, rti: Option<RtiAmbassador>, request: &CallbackRequest) -> Option<String> {
        let time = rti.as_ref().and_then(RtiAmbassador::callback_time_implementation_name);
        let disable = || {
            // Who gave the order knows already whether it can be done.
            let _ = rti.as_ref().map(RtiAmbassador::disable_callbacks);
        };
        let close = || {
            let _ = rti.as_ref().map(RtiAmbassador::close);
        };
        let callback = || (self.deliver)(request, time.as_deref());
        self.callbacks.deliver(&self.end.0, callback, disable, close).flatten()
    }
}

/// Why Connect is refused on a thread that must not wait for another one to begin or end.
const STANDSTILL: &str =
    "no thread can begin or end while Windows loads or unloads a DLL, or ends the calling thread";

fn released() -> RtiError {
    RtiError::internal("the RTI ambassador was released during Connect")
}

/// An RTI ambassador as the C++ side sees it.
///
/// What waits for the callback in progress goes through [`Wait`]. When that would close a circle, the
/// callback in progress gets an order in place of the wait.
pub struct Ambassador {
    rti: RtiAmbassador,
    mock: Option<Script>,
    /// The RTI address chooses the RTI.
    by_address: bool,
    opened: Arc<Opened>,
    /// The connections made so far and the one of a Connect in progress, without those that are over.
    connections: Mutex<Vec<Arc<Connection>>>,
    /// How many connections were begun.
    begun: AtomicU64,
    callbacks: Arc<Callbacks>,
    /// Taken for Connect, Disconnect and Close: the client may otherwise leave a new connection without its
    /// receiver.
    turn: Arc<Turn>,
    /// The client may have a thread for the callbacks of the last connection, whose end its next Connect waits
    /// for. Changed by who has the turn, or once `ended` is set.
    has_thread: AtomicBool,
    /// Set by [`Ambassador::end`].
    ended: AtomicBool,
}

impl Ambassador {
    /// A new ambassador, not connected.
    pub fn new(source: Source) -> Self {
        let mock = match &source {
            Source::Mock(script) => Some(script.clone()),
            _ => None,
        };
        let by_address = matches!(source, Source::Global);
        let opened = Arc::<Opened>::default();
        Ambassador {
            rti: RtiAmbassador::with_connector(Connector { source, opened: Arc::clone(&opened) }),
            mock,
            by_address,
            opened,
            connections: Mutex::default(),
            begun: AtomicU64::new(0),
            callbacks: Arc::default(),
            turn: Arc::default(),
            has_thread: AtomicBool::new(false),
            ended: AtomicBool::new(false),
        }
    }

    /// The scripted link of an ambassador made for the tests.
    pub fn mock(&self) -> RtiResult<Arc<MockLink>> {
        self.mock
            .as_ref()
            .map(Script::link)
            .ok_or_else(|| RtiError::internal("this RTI ambassador has no scripted link"))
    }

    /// Another scripted link, for the next connection.
    pub fn renew_mock(&self) -> RtiResult<()> {
        self.mock()?;
        self.mock.iter().for_each(Script::renew);
        Ok(())
    }

    /// Connect (4.2). `deliver` receives each callback request, as the RTI sent it, and the name of the
    /// logical time implementation its times are in (none before the first Join of the connection), which
    /// the client fixes for each callback: the one of the Join the callback belongs to, also while a Join
    /// is returning and after a resignation. It returns what went wrong in the federate ambassador, if
    /// anything did. `let_go` is for [`Ambassador::end_callbacks`]: what `deliver` uses of the C++ side is given
    /// back then, and `deliver` not called again, although the client still has it.
    pub fn connect(
        &self,
        model: CallbackModel,
        deliver: impl Fn(&CallbackRequest, Option<&str>) -> Option<String> + Send + Sync + 'static,
        let_go: impl Fn() + Send + Sync + 'static,
        configuration: Option<&RtiConfiguration>,
        credentials: Option<&Credentials>,
    ) -> RtiResult<ConfigurationResult> {
        if self.within_callback() {
            // For the client to refuse (12.8).
            return self.rti.connect_raw(|_| Ok(()), model, configuration, credentials);
        }
        // Asked as the client does: to ask whether the ambassador is connected takes note of a loss, and a
        // Connect that succeeds after that would do away with its Connection Lost.
        let connected = || {
            self.rti.callback_model().map(|_| {
                RtiError::new(ExceptionKind::AlreadyConnected, "this RTI ambassador is already connected")
            })
        };
        let circle = || {
            connected().unwrap_or_else(|| {
                RtiError::internal("the callback in progress of the last connection waits for this one")
            })
        };
        if cfg!(windows) && thread_data_is_gone() {
            return Err(RtiError::internal("the calling thread is ending: no thread can begin meanwhile"));
        }
        // In a static object of a DLL that is loaded or unloaded, or at the end of a thread.
        let still = loader_calls();
        let _turn = if still {
            self.turn.take_if_free().ok_or_else(|| {
                RtiError::internal(format!("another thread connects or ends the connection: {STANDSTILL}"))
            })?
        } else {
            self.turn.take().ok_or_else(circle)?
        };
        // A connected ambassador refuses at once (4.2.5): there is nothing to wait for.
        connected().map_or(Ok(()), Err)?;
        if still {
            self.can_connect_now(configuration)?;
        }
        let number = self.begun.fetch_add(1, Ordering::SeqCst) + 1;
        let connection = Arc::new(Connection::new(number));
        let _ = connection.let_go.set(Box::new(let_go));
        self.add(&connection)?;
        let end = SetWhenDropped(Arc::clone(&connection));
        // For the callback in progress of a connection that was lost: the client waits for it whatever comes of
        // this Connect. Those of the new connection may begin before Connect has returned: nobody waits for them
        // here.
        let _wait = Wait::begin(Awaited::Earlier(Arc::clone(&self.callbacks), number)).ok_or_else(circle)?;
        let rti = self.rti.downgrade();
        let opened = Arc::clone(&self.opened);
        let receiver = Receiver { deliver, callbacks: Arc::clone(&self.callbacks), end };
        let federate = move |request: CallbackRequest| {
            if process_is_ending() && opened.network.load(Ordering::SeqCst) {
                return Ok(());
            }
            match receiver.deliver(rti.upgrade(), &request) {
                None => Ok(()),
                Some(failure) => Err(FederateInternalError::new(failure)),
            }
        };
        let result = self.rti.connect_raw(federate, model, configuration, credentials)?;
        self.has_thread.store(model == CallbackModel::Immediate, Ordering::SeqCst);
        connection.made.store(true, Ordering::SeqCst);
        // Either `end` waits for the connection, or its flag is seen here. In the same way, who ends the connection
        // without the turn either finds its link, or is seen here.
        let ended = self.ended.load(Ordering::SeqCst);
        if ended || connection.is_muted() {
            while !self.finish() && !self.leave() {}
            return Err(if ended {
                released()
            } else {
                RtiError::internal("another thread ended the connection during Connect")
            });
        }
        Ok(result)
    }

    /// Whether a Connect that no other thread can begin or end for waits for none. An RTI inside the process has
    /// the threads it needs, or needs them only later.
    fn can_connect_now(&self, configuration: Option<&RtiConfiguration>) -> RtiResult<()> {
        if self.by_address && leads_to_network(configuration.unwrap_or(&RtiConfiguration::default())) {
            return Err(RtiError::internal(format!("cannot connect to an RTI of the network: {STANDSTILL}")));
        }
        if self.has_thread.load(Ordering::SeqCst) {
            return Err(RtiError::internal(format!(
                "the last connection still has its thread: {STANDSTILL}"
            )));
        }
        Ok(())
    }

    /// Adds the connection of a Connect in progress, which [`Ambassador::end`] either finds or prevents.
    fn add(&self, connection: &Arc<Connection>) -> RtiResult<()> {
        let mut connections = self.connections.lock().unwrap_or_else(PoisonError::into_inner);
        if self.ended.load(Ordering::SeqCst) {
            return Err(released());
        }
        connections.push(Arc::clone(connection));
        Ok(())
    }

    /// [`Ambassador::close`] for good: a Connect in progress on another thread will fail.
    pub fn end(&self) {
        self.ended.store(true, Ordering::SeqCst);
        if self.within_callback() {
            return self.rti.close();
        }
        while !self.finish() && !self.leave() {}
    }

    /// The part of [`Ambassador::end`] that waits for no thread to end, for a thread that has another one do the
    /// rest later. Afterwards the C++ side may be unloaded: nothing of it is running, called or kept any more,
    /// except for a callback in progress that waits for this thread. The RTI is told at once.
    pub fn end_callbacks(&self) {
        self.ended.store(true, Ordering::SeqCst);
        if self.silence() {
            for connection in self.connections() {
                if let Some(let_go) = connection.let_go.get() {
                    let_go();
                }
            }
        }
        self.cut();
    }

    /// Disconnect (4.3). Afterwards the receiver of the callbacks is gone.
    pub fn disconnect(&self) -> RtiResult<()> {
        if self.within_callback() {
            // For the client to refuse (12.8).
            return self.rti.disconnect();
        }
        if threads_stand_still() {
            self.ask_to_disconnect()?;
            self.close_now();
            return Ok(());
        }
        let turn = self.turn.take();
        self.ask_to_disconnect()?;
        self.close_in(turn);
        Ok(())
    }

    /// Ends the connection without Disconnect, whatever the state of the federate. Afterwards the receiver
    /// of the callbacks is gone, except when a callback of this ambassador calls, or one the callback in
    /// progress waits for: then it goes once the callback in progress has returned.
    pub fn close(&self) {
        if self.within_callback() {
            return self.rti.close();
        }
        if threads_stand_still() {
            return self.close_now();
        }
        self.close_in(self.turn.take());
    }

    /// [`Ambassador::close`] for a thread that must not wait for another one to begin or end. The client would wait
    /// for the end of its own: it does so at its next Connect or when it is released, on another thread. Without
    /// the turn: who has it may be waiting for such a thread. A Connect in progress there will fail.
    fn close_now(&self) {
        self.silence();
        self.cut();
    }

    fn close_in(&self, mut turn: Option<Taken>) {
        loop {
            if turn.is_some() && self.finish() {
                return;
            }
            // In a circle. The callback in progress may wait for this turn.
            drop(turn);
            if self.leave() {
                return;
            }
            turn = self.turn.take();
        }
    }

    /// Ends the connection and waits for its receiver to go; returns false when that would close a circle, with
    /// no more than the callbacks stopped. No connection is made meanwhile: the caller has the turn, or has
    /// set `ended`.
    fn finish(&self) -> bool {
        let (connections, callback) = self.mute();
        // The last one: no other can begin.
        let _wait = match callback.map(|it| Wait::begin(Awaited::Callback(Arc::clone(&self.callbacks), it))) {
            Some(None) => return false,
            wait => wait,
        };
        self.rti.close();
        self.has_thread.store(false, Ordering::SeqCst);
        // The client lets go of the receiver, but the thread that was delivering the last callback may be
        // the one that drops it, a moment after the client tells that the connection has ended.
        for connection in connections.iter().filter(|connection| connection.made.load(Ordering::SeqCst)) {
            connection.over.wait();
        }
        true
    }

    /// Ends the connection now and leaves the rest to the callback in progress; returns false when there is
    /// none any more, with no more than the callbacks stopped. The caller may drop this ambassador then: that
    /// callback holds the one of the client, which is the one to wait for it.
    fn leave(&self) -> bool {
        self.mute();
        let left = self.callbacks.order_close();
        if left {
            self.cut();
        }
        left
    }

    /// Closes the link behind the back of the client, which waits for nothing then.
    fn cut(&self) {
        if let Some(link) = self.opened.link() {
            link.close();
        }
        // The client notices: services fail with NotConnected from here on.
        let _ = self.rti.is_connected();
    }

    /// Stops the callbacks and waits for the one in progress: until it has returned from the C++ side to
    /// [`Callbacks::deliver`]. Returns false in a circle, where that one goes on.
    fn silence(&self) -> bool {
        let (_, callback) = self.mute();
        let Some(number) = callback else { return true };
        let wait = Wait::begin(Awaited::Callback(Arc::clone(&self.callbacks), number));
        if wait.is_some() {
            self.callbacks.wait(number);
        }
        wait.is_some()
    }

    /// Stops the callbacks of the connections, which are about to end. Returns the connections, and the number
    /// of the callback in progress. First of all: once a [`Wait`] has begun, the callback in progress may see
    /// a circle, return, and make room for another.
    fn mute(&self) -> (Vec<Arc<Connection>>, Option<u64>) {
        let connections = self.connections();
        let callback = self.callbacks.mute(&connections);
        (connections, callback)
    }

    /// The exchange of Disconnect. A connection that is gone needs none.
    fn ask_to_disconnect(&self) -> RtiResult<()> {
        let Some(link) = self.opened.link() else { return Ok(()) };
        let request = call_request::CallRequest::DisconnectRequest(DisconnectRequest {});
        match link.call(CallRequest { call_request: Some(request) }) {
            Ok(CallResponse { call_response: Some(call_response::CallResponse::DisconnectResponse(_)) })
            | Err(LinkError::Lost(_) | LinkError::Closed) => Ok(()),
            Ok(CallResponse { call_response: Some(call_response::CallResponse::ExceptionData(refusal)) }) => {
                Err(RtiError::from_exception_data(&refusal))
            }
            Ok(_) => Err(RtiError::internal("unexpected response to Disconnect")),
            Err(error) => Err(RtiError::internal(error.to_string())),
        }
    }

    /// The connections whose receiver is still there, the one of a Connect in progress too.
    fn connections(&self) -> Vec<Arc<Connection>> {
        let mut connections = self.connections.lock().unwrap_or_else(PoisonError::into_inner);
        connections.retain(|connection| !connection.over.is_over());
        connections.clone()
    }

    /// The callback in progress, for a thread that waits until another one has ended this ambassador.
    pub fn callback_in_progress(&self) -> Awaited {
        self.callbacks.any()
    }

    /// True when the calling thread is delivering a callback of this ambassador: the six services of 12.8
    /// are refused there. Also right on a thread whose thread-local data is gone.
    pub fn within_callback(&self) -> bool {
        self.callbacks.delivers_here()
    }

    /// Join Federation Execution (4.11), with the optional federate name and FOM modules. The federation
    /// execution may use any logical time implementation: the C++ side decodes the times, and resigns when
    /// it has no factory for them.
    pub fn join(
        &self,
        federate_name: Option<&str>,
        federate_type: &str,
        federation_name: &str,
        modules: Option<&[FomModule]>,
    ) -> RtiResult<RawJoinResult> {
        self.rti.join_raw(federate_name, federate_type, federation_name, modules)
    }

    /// Resign Federation Execution (4.12).
    pub fn resign(&self, action: ResignAction) -> RtiResult<()> {
        self.rti.resign_federation_execution(action)
    }

    /// Evoke Callback (10.57) without `maximum`, Evoke Multiple Callbacks (10.58) with it. Evokes nothing
    /// when another thread is delivering a callback that waits for the calling one.
    pub fn evoke(&self, minimum: Duration, maximum: Option<Duration>) -> RtiResult<bool> {
        // Before the model is asked: the client answers at once when another thread connects in the immediate model
        // after that, and the callbacks of that connection are then doubted.
        let awaited = self.callback_in_progress();
        let _wait = if self.within_callback() {
            // For the client to refuse (12.8).
            None
        } else if self.rti.callback_model() == Some(CallbackModel::Immediate) {
            // Nothing to evoke and nothing to wait for, as the client would answer.
            return Ok(false);
        } else {
            match Wait::begin(awaited) {
                None => return Ok(false),
                wait => wait,
            }
        };
        match maximum {
            None => self.rti.evoke_callback(minimum),
            Some(maximum) => self.rti.evoke_multiple_callbacks(minimum, maximum),
        }
    }

    /// Enable Callbacks (10.59).
    pub fn enable_callbacks(&self) -> RtiResult<()> {
        self.callbacks.enable(|| self.rti.enable_callbacks())
    }

    /// Disable Callbacks (10.60). Waits for the callback in progress on another thread, unless that one
    /// waits for the calling one: it then disables the callbacks itself, before another can begin.
    pub fn disable_callbacks(&self) -> RtiResult<()> {
        if self.within_callback() || !delivering() {
            return self.rti.disable_callbacks();
        }
        loop {
            let awaited = self.callback_in_progress();
            // The callback in progress does it in every case: the end of the wait is then seen here, not in the
            // client. Refused during a save or a restore like Disable Callbacks, but without waiting. No
            // callback can begin before the one in progress has returned, enabled or not.
            if let Some(callback) = self.callbacks.order_disable(|| self.rti.enable_callbacks())? {
                let awaited = Awaited::Callback(Arc::clone(&self.callbacks), callback);
                if let Some(_wait) = Wait::begin(awaited) {
                    self.callbacks.wait(callback);
                }
                return Ok(());
            }
            // The client waits only for a callback that begins right now, and not at all when it refuses.
            if let Some(_wait) = Wait::begin(awaited) {
                return self.rti.disable_callbacks();
            }
        }
    }

    /// 0 when not connected, 1 when connected, 2 when joined to a federation execution. Also notices a
    /// fault of the connection.
    pub fn state(&self) -> i32 {
        if self.rti.is_joined() {
            2
        } else if self.rti.is_connected() {
            1
        } else {
            0
        }
    }

    /// Exchanges one service the C++ side encoded. An exception of the RTI is a successful exchange: it
    /// comes back as the `ExceptionData` alternative of the response. The services whose outcome the
    /// ambassador of the client must know are refused: they have functions of their own.
    pub fn call(&self, request: CallRequest) -> RtiResult<CallResponse> {
        self.rti.call_raw(request)
    }
}

#[cfg(test)]
mod tests {
    use std::fmt::{self, Write as _};
    use std::sync::mpsc;
    use std::thread;

    use microrti_client::proto::{InitiateFederateSave, callback_request};

    use super::*;
    use crate::ending::this_thread;
    use crate::waiting::{doubt, waits};

    const NOTHING: fn() = || {};

    fn scripted() -> Ambassador {
        Ambassador::new(Source::Mock(Script::new()))
    }

    /// Where something is written that stops until the other end of the channel is dropped.
    struct Stopped {
        reached: mpsc::Sender<()>,
        go_on: mpsc::Receiver<()>,
    }

    impl fmt::Write for Stopped {
        fn write_str(&mut self, _: &str) -> fmt::Result {
            let _ = self.reached.send(());
            let _ = self.go_on.recv();
            Ok(())
        }
    }

    #[test]
    fn a_disable_that_the_client_refuses_closes_no_circle() {
        let saving = scripted();
        saving.connect(CallbackModel::Evoked, |_, _| None, NOTHING, None, None).unwrap();
        saving.join(None, "one", "Saved", None).unwrap();
        let save = InitiateFederateSave { label: "label".to_owned() };
        saving.mock().unwrap().push_callback(callback_request::CallbackRequest::InitiateFederateSave(save));
        saving.evoke(Duration::from_secs(60), None).unwrap();
        let polling = Arc::<Callbacks>::default();
        thread::scope(|scope| {
            // The client writes with its state locked: it cannot answer meanwhile.
            let (reached, writing) = mpsc::channel();
            let (answer, go_on) = mpsc::channel();
            let rti = &saving.rti;
            scope.spawn(move || write!(Stopped { reached, go_on }, "{rti:?}"));
            writing.recv().unwrap();

            let (begun, begins) = mpsc::channel();
            let (disabling, asked) = (&saving, &polling);
            let refused = scope.spawn(move || {
                let callback = || {
                    begun.send(this_thread()).unwrap();
                    disabling.disable_callbacks()
                };
                asked.deliver(&Connection::new(1), callback, NOTHING, NOTHING)
            });
            let thread = begins.recv().unwrap();
            while !waits(thread) {
                thread::yield_now();
            }

            // A callback begins right now, and waits for the one that asks.
            let callback = || {
                assert_eq!(doubt(&polling.any()), Some(true));
                drop(answer);
                assert!(Wait::begin(polling.any()).is_some());
            };
            saving.callbacks.deliver(&Connection::new(2), callback, NOTHING, NOTHING).unwrap();
            let refusal = refused.join().unwrap().unwrap().unwrap_err();
            assert_eq!(refusal.kind, ExceptionKind::SaveInProgress);
        });
    }

    #[test]
    fn the_receiver_is_let_go_of_at_once_after_its_last_callback() {
        let ambassador = scripted();
        let mock = ambassador.mock().unwrap();
        let (begun, begins) = mpsc::channel();
        let (events, happened) = mpsc::channel();
        let released = events.clone();
        let deliver = move |_: &CallbackRequest, _: Option<&str>| {
            begun.send(()).unwrap();
            // A thread that is slow to come back from the C++ side, once the federate ambassador is done.
            thread::sleep(Duration::from_millis(300));
            events.send("returned").unwrap();
            None
        };
        let let_go = move || released.send("let go").unwrap();
        ambassador.connect(CallbackModel::Immediate, deliver, let_go, None, None).unwrap();
        let save = || {
            let save = InitiateFederateSave { label: "label".to_owned() };
            mock.push_callback(callback_request::CallbackRequest::InitiateFederateSave(save));
        };
        save();
        begins.recv().unwrap();
        // The second one would come right after the first.
        save();
        ambassador.end_callbacks();
        assert_eq!(happened.try_iter().collect::<Vec<_>>(), ["returned", "let go"]);
        assert!(mock.is_closed(), "the RTI is told at once");
        // What is left is for another thread.
        thread::scope(|scope| scope.spawn(|| ambassador.end()).join().unwrap());
        assert_eq!(happened.try_iter().count(), 0);
    }

    #[test]
    fn a_connection_ended_without_the_turn_during_connect_is_not_made() {
        let ambassador = scripted();
        let (asked, asks) = mpsc::channel();
        let (answer, answers) = mpsc::channel::<()>();
        let answers = Mutex::new(answers);
        ambassador.mock().unwrap().set_responder(move |_| {
            let _ = asked.send(());
            let _ = answers.lock().unwrap().recv();
            None
        });
        thread::scope(|scope| {
            let connect = || ambassador.connect(CallbackModel::Immediate, |_, _| None, NOTHING, None, None);
            let connecting = scope.spawn(connect);
            asks.recv().unwrap();
            // Connect has the turn, and will not give it back before the RTI answers.
            ambassador.close_now();
            drop(answer);
            let refusal = connecting.join().unwrap().unwrap_err();
            assert_eq!(refusal.kind, ExceptionKind::RTIinternalError);
            assert_eq!(ambassador.state(), 0);
            assert!(ambassador.connections().is_empty());
            // It can connect again.
            ambassador.renew_mock().unwrap();
            connect().unwrap();
            assert_eq!(ambassador.state(), 1);
        });
    }

    #[test]
    fn a_connect_refused_because_the_ambassador_has_ended_waits_for_nothing() {
        let (ended, polling) = (scripted(), Arc::<Callbacks>::default());
        ended.end();
        thread::scope(|scope| {
            // What tells the Connect that the ambassador has ended comes after this.
            let connections = ended.connections.lock().unwrap();
            let (begun, begins) = mpsc::channel();
            let (ended, asked) = (&ended, &polling);
            let refused = scope.spawn(move || {
                let callback = || {
                    begun.send(this_thread()).unwrap();
                    ended.connect(CallbackModel::Evoked, |_, _| None, NOTHING, None, None)
                };
                asked.deliver(&Connection::new(1), callback, NOTHING, NOTHING)
            });
            let thread = begins.recv().unwrap();
            while ended.begun.load(Ordering::SeqCst) == 0 {
                thread::yield_now();
            }
            thread::sleep(Duration::from_millis(50));
            assert!(!waits(thread));
            drop(connections);
            assert!(refused.join().unwrap().unwrap().is_err());
        });
    }
}
