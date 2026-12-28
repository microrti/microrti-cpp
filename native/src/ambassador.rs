//! One RTI ambassador of the Rust client.
//!
//! The ambassador of the client keeps everything that has state. The services the C++ side encodes itself
//! go through it as raw calls, and the callbacks reach the C++ side as the messages the RTI sent.

use std::sync::atomic::{AtomicBool, AtomicUsize, Ordering};
use std::sync::{Arc, Mutex, PoisonError};
use std::time::Duration;

use microrti_client::embedded::EmbeddedRti;
use microrti_client::proto::{CallRequest, CallResponse, CallbackRequest};
use microrti_client::testing::MockLink;
use microrti_client::{
    CallbackModel, ConfigurationResult, Credentials, FederateInternalError, FomModule, LinkError,
    LinkFactory, RawJoinResult, ResignAction, RtiAmbassador, RtiConfiguration, RtiError, RtiLink, RtiResult,
    global_connectors,
};
use prost::Message;

use crate::embedded::{SHARED_SCHEME, reach_shared};
use crate::ending::{Delivery, Over, this_thread};
use crate::registry::Registry;

/// The RTI ambassadors the C++ side holds.
pub static AMBASSADORS: Registry<Ambassador> = Registry::new("RTI ambassador");

/// Where the links of an ambassador come from.
pub enum Source {
    /// The process-wide connectors, chosen by the scheme of the RTI address.
    Global,
    /// One RTI inside the process, whatever the RTI address.
    Embedded(EmbeddedRti),
    /// A scripted link, for the tests of the C++ side: it serves one connection.
    Mock(Arc<MockLink>),
}

/// Opens the link of a Connect.
struct Connector(Source);

impl LinkFactory for Connector {
    fn open(&self, configuration: &RtiConfiguration) -> Result<Arc<dyn RtiLink>, LinkError> {
        self.open_selected(configuration).map(|(link, _)| link)
    }

    /// Through the process-wide connectors the scheme of the RTI address may choose the link: the result
    /// of Connect then tells that the address was used (4.2).
    fn open_selected(&self, configuration: &RtiConfiguration) -> Result<(Arc<dyn RtiLink>, bool), LinkError> {
        match &self.0 {
            Source::Embedded(embedded) => embedded.open_selected(configuration),
            Source::Mock(link) => Ok((Arc::clone(link) as Arc<dyn RtiLink>, false)),
            Source::Global => {
                if scheme(configuration.rti_address()).as_deref() == Some(SHARED_SCHEME) {
                    reach_shared();
                }
                global_connectors().open_selected(configuration)
            }
        }
    }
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

/// The receiver of the callbacks of one connection. The fields are dropped in this order: `over` is set
/// when the receiver of the C++ side is gone.
struct Receiver<F> {
    deliver: F,
    /// The thread that is inside `deliver`, by [`this_thread`]; zero for none.
    busy: Arc<AtomicUsize>,
    _over: SetWhenDropped,
}

struct SetWhenDropped(Arc<Over>);

impl Drop for SetWhenDropped {
    fn drop(&mut self) {
        self.0.set();
    }
}

impl<F: Fn(&[u8], Option<&str>) -> Option<String>> Receiver<F> {
    fn deliver(&self, request: &[u8], time: Option<&str>) -> Option<String> {
        let _delivery = Delivery::begin();
        self.busy.store(this_thread(), Ordering::Relaxed);
        let failure = (self.deliver)(request, time);
        self.busy.store(0, Ordering::Relaxed);
        failure
    }
}

/// An RTI ambassador as the C++ side sees it.
pub struct Ambassador {
    rti: RtiAmbassador,
    mock: Option<Arc<MockLink>>,
    /// The thread that is delivering a callback of this ambassador; zero for none.
    busy: Arc<AtomicUsize>,
    /// The receivers of the connections made so far, without those that are gone.
    receivers: Mutex<Vec<Arc<Over>>>,
    /// Set by [`Ambassador::end`].
    ended: AtomicBool,
}

impl Ambassador {
    /// A new ambassador, not connected.
    pub fn new(source: Source) -> Self {
        let mock = match &source {
            Source::Mock(mock) => Some(Arc::clone(mock)),
            _ => None,
        };
        Ambassador {
            rti: RtiAmbassador::with_connector(Connector(source)),
            mock,
            busy: Arc::default(),
            receivers: Mutex::default(),
            ended: AtomicBool::new(false),
        }
    }

    /// The scripted link of an ambassador made for the tests.
    pub fn mock(&self) -> RtiResult<&MockLink> {
        self.mock.as_deref().ok_or_else(|| RtiError::internal("this RTI ambassador has no scripted link"))
    }

    /// Connect (4.2). `deliver` receives each callback request, as the RTI sent it, and the name of the
    /// logical time implementation its times are in (none before the first Join of the connection), which
    /// the client fixes for each callback: the one of the Join the callback belongs to, also while a Join
    /// is returning and after a resignation. It returns what went wrong in the federate ambassador, if
    /// anything did.
    pub fn connect(
        &self,
        model: CallbackModel,
        deliver: impl Fn(&[u8], Option<&str>) -> Option<String> + Send + Sync + 'static,
        configuration: Option<&RtiConfiguration>,
        credentials: Option<&Credentials>,
    ) -> RtiResult<ConfigurationResult> {
        let rti = self.rti.downgrade();
        let over = Arc::new(Over::default());
        let receiver =
            Receiver { deliver, busy: Arc::clone(&self.busy), _over: SetWhenDropped(Arc::clone(&over)) };
        let federate = move |request: CallbackRequest| {
            let time = rti.upgrade().and_then(|rti| rti.callback_time_implementation_name());
            match receiver.deliver(&request.encode_to_vec(), time.as_deref()) {
                None => Ok(()),
                Some(failure) => Err(FederateInternalError::new(failure)),
            }
        };
        let result = self.rti.connect_raw(federate, model, configuration, credentials)?;
        {
            let mut receivers = self.receivers.lock().unwrap_or_else(PoisonError::into_inner);
            receivers.retain(|receiver| !receiver.is_over());
            receivers.push(over);
        }
        // Either `end` finds the receiver in the list, or its flag is seen here.
        if self.ended.load(Ordering::SeqCst) {
            self.close();
            return Err(RtiError::internal("the RTI ambassador was released during Connect"));
        }
        Ok(result)
    }

    /// [`Ambassador::close`] for good: a Connect in progress on another thread will fail.
    pub fn end(&self) {
        self.ended.store(true, Ordering::SeqCst);
        self.close();
    }

    /// Disconnect (4.3). Afterwards the receiver of the callbacks is gone.
    pub fn disconnect(&self) -> RtiResult<()> {
        let receivers = self.receivers();
        self.rti.disconnect()?;
        receivers.iter().for_each(|receiver| receiver.wait());
        Ok(())
    }

    /// Ends the connection without Disconnect, whatever the state of the federate. Afterwards the receiver
    /// of the callbacks is gone, except when a callback of this ambassador calls: then it goes once that
    /// callback has returned.
    pub fn close(&self) {
        let receivers = self.receivers();
        let within = self.rti.is_within_callback();
        self.rti.close();
        if !within {
            receivers.iter().for_each(|receiver| receiver.wait());
        }
    }

    /// The receivers of the connections made until now. The client lets go of the one of a connection it
    /// ends, but the thread that was delivering its last callback may be the one that drops it, a moment
    /// after the client tells that the connection has ended.
    fn receivers(&self) -> Vec<Arc<Over>> {
        self.receivers.lock().unwrap_or_else(PoisonError::into_inner).clone()
    }

    /// [`Ambassador::within_callback`] for a thread whose thread-local data is gone.
    pub fn delivering_here(&self) -> bool {
        self.busy.load(Ordering::Relaxed) == this_thread()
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

    /// Evoke Callback (10.57) without `maximum`, Evoke Multiple Callbacks (10.58) with it.
    pub fn evoke(&self, minimum: Duration, maximum: Option<Duration>) -> RtiResult<bool> {
        match maximum {
            None => self.rti.evoke_callback(minimum),
            Some(maximum) => self.rti.evoke_multiple_callbacks(minimum, maximum),
        }
    }

    /// Enable Callbacks (10.59).
    pub fn enable_callbacks(&self) -> RtiResult<()> {
        self.rti.enable_callbacks()
    }

    /// Disable Callbacks (10.60).
    pub fn disable_callbacks(&self) -> RtiResult<()> {
        self.rti.disable_callbacks()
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

    /// True when the calling thread is delivering a callback of this ambassador: the six services of 12.8
    /// are refused there.
    pub fn within_callback(&self) -> bool {
        self.rti.is_within_callback()
    }

    /// Exchanges one service the C++ side encoded. An exception of the RTI is a successful exchange: it
    /// comes back as the `ExceptionData` alternative of the response. The services whose outcome the
    /// ambassador of the client must know are refused: they have functions of their own.
    pub fn call(&self, request: CallRequest) -> RtiResult<CallResponse> {
        self.rti.call_raw(request)
    }
}
