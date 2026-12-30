//! The core of MicroRTI for C++: the MicroRTI federate client and its embedded RTI behind the C interface
//! of `include/microrti_core.h`.
//!
//! What crosses the boundary is a number, a UTF-8 string or a serialized Federate Protocol message (Annex D
//! of IEEE Std 1516.1-2025), and the octets themselves for the services and the callbacks that carry values.
//!
//! * The RTI ambassador of the Rust client keeps the state of the connection: Connect, Disconnect, Join and
//!   Resign Federation Execution, Evoke Callback, Evoke Multiple Callbacks, Enable and Disable Callbacks go
//!   through its typed methods ([`ambassador`]).
//! * Every other service is a `CallRequest` the C++ side has encoded: it goes through the raw call of the
//!   ambassador, which handles the connection as for a typed service.
//! * Callbacks reach the C++ side as the `CallbackRequest` messages the RTI sent, not decoded.
//! * An ambassador or an embedded RTI is a number of a [`registry`], never an address.
//! * Who waits for the callback in progress, and what is done when that would never end, is in [`waiting`].
//! * What happens when the process ends is in [`ending`] and [`link`].
//! * Large values cross without a copy, as [`pieces`] of a message.
//! * The services and the callbacks with [`values`], which a federate uses most, cross without a message.
//! * [`ffi`] is the only file with `unsafe` code: it turns the pointers of a call into slices and back.

mod ambassador;
mod embedded;
mod ending;
pub mod ffi;
mod link;
mod pieces;
mod registry;
mod values;
mod waiting;
