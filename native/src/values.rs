//! The services and callbacks a federate uses most, without a message in between: those that carry values, and the
//! advance of time.
//!
//! The client takes and gives messages as structures whose octets are [`Bytes`]. What the C++ side sends is put in
//! such a structure from its slices, and what the RTI sends is read from it where it is: nothing is serialized
//! inside the process.

use microrti_client::proto::call_request::CallRequest as Service;
use microrti_client::proto::call_response::CallResponse as Answer;
use microrti_client::proto::callback_request::CallbackRequest as Callback;
use microrti_client::proto::{
    AttributeHandle, AttributeHandleValue, AttributeHandleValueMap, CallRequest, CallResponse,
    CallbackRequest, ConveyedRegionSet, FlushQueueRequestRequest, InteractionClassHandle, LogicalTime,
    NextMessageRequestAvailableRequest, NextMessageRequestRequest, ObjectInstanceHandle, ParameterHandle,
    ParameterHandleValue, ParameterHandleValueMap, RegionHandleSet, SendInteractionRequest,
    SendInteractionWithRegionsAndTimeRequest, SendInteractionWithRegionsRequest,
    SendInteractionWithTimeRequest, TimeAdvanceRequestAvailableRequest, TimeAdvanceRequestRequest,
    UpdateAttributeValuesRequest, UpdateAttributeValuesWithTimeRequest,
};
use microrti_client::{RtiError, RtiResult};
use prost::bytes::Bytes;

use crate::pieces::LENT_FROM;

// The numbers of alternatives of `CallRequest`.
const UPDATE_ATTRIBUTE_VALUES: i32 = 62;
const UPDATE_ATTRIBUTE_VALUES_WITH_TIME: i32 = 63;
const SEND_INTERACTION: i32 = 64;
const SEND_INTERACTION_WITH_TIME: i32 = 65;
const TIME_ADVANCE_REQUEST: i32 = 93;
const TIME_ADVANCE_REQUEST_AVAILABLE: i32 = 94;
const NEXT_MESSAGE_REQUEST: i32 = 95;
const NEXT_MESSAGE_REQUEST_AVAILABLE: i32 = 96;
const FLUSH_QUEUE_REQUEST: i32 = 97;
const SEND_INTERACTION_WITH_REGIONS: i32 = 121;
const SEND_INTERACTION_WITH_REGIONS_AND_TIME: i32 = 122;

// The numbers of alternatives of `CallbackRequest`.
const REFLECT_ATTRIBUTE_VALUES: i32 = 31;
const REFLECT_ATTRIBUTE_VALUES_WITH_TIME: i32 = 32;
const RECEIVE_INTERACTION: i32 = 33;
const RECEIVE_INTERACTION_WITH_TIME: i32 = 34;
const TIME_ADVANCE_GRANT: i32 = 61;

/// What a service sends, as far as it has it. The values are pairs of a handle and its value.
pub struct Sent<'a, V> {
    /// The object instance or the interaction class.
    pub subject: &'a [u8],
    pub values: V,
    pub tag: &'a [u8],
    pub time: &'a [u8],
    pub regions: RegionHandleSet,
}

/// The octets of a request, which outlive the call: the small ones side by side in one allocation, each large
/// value in one of its own, as aligned as the allocator makes it.
struct Copies {
    small: Bytes,
}

impl Copies {
    fn of<'a>(all: impl Iterator<Item = &'a [u8]> + Clone) -> Self {
        let small = all.filter(|octets| octets.len() < LENT_FROM);
        let mut together = Vec::with_capacity(small.clone().map(<[u8]>::len).sum());
        small.for_each(|octets| together.extend_from_slice(octets));
        Copies { small: together.into() }
    }

    /// The copy of the next octets, which come in the order they were given in.
    fn next(&mut self, octets: &[u8]) -> Bytes {
        if octets.is_empty() {
            Bytes::new()
        } else if octets.len() < LENT_FROM {
            self.small.split_to(octets.len())
        } else {
            Bytes::copy_from_slice(octets)
        }
    }

    fn attributes<'a>(
        &mut self,
        values: impl Iterator<Item = (&'a [u8], &'a [u8])>,
    ) -> AttributeHandleValueMap {
        let pair = |(handle, value)| AttributeHandleValue {
            attribute_handle: Some(AttributeHandle { data: self.next(handle) }),
            value: self.next(value),
        };
        AttributeHandleValueMap { attribute_handle_value: values.map(pair).collect() }
    }

    fn parameters<'a>(
        &mut self,
        values: impl Iterator<Item = (&'a [u8], &'a [u8])>,
    ) -> ParameterHandleValueMap {
        let pair = |(handle, value)| ParameterHandleValue {
            parameter_handle: Some(ParameterHandle { data: self.next(handle) }),
            value: self.next(value),
        };
        ParameterHandleValueMap { parameter_handle_value: values.map(pair).collect() }
    }
}

/// The request of a service, by its number.
pub fn request<'a, V>(service: i32, sent: Sent<'a, V>) -> RtiResult<CallRequest>
where
    V: Iterator<Item = (&'a [u8], &'a [u8])> + Clone,
{
    let request = advance(service, sent.time).or_else(|| with_values(service, sent));
    let missing = || RtiError::internal(format!("the service {service} takes a message"));
    Ok(CallRequest { call_request: Some(request.ok_or_else(missing)?) })
}

/// The request of a service that asks for an advance of time.
fn advance(service: i32, time: &[u8]) -> Option<Service> {
    let time = || Some(LogicalTime { data: Bytes::copy_from_slice(time) });
    Some(match service {
        TIME_ADVANCE_REQUEST => {
            Service::TimeAdvanceRequestRequest(TimeAdvanceRequestRequest { time: time() })
        }
        TIME_ADVANCE_REQUEST_AVAILABLE => {
            Service::TimeAdvanceRequestAvailableRequest(TimeAdvanceRequestAvailableRequest { time: time() })
        }
        NEXT_MESSAGE_REQUEST => {
            Service::NextMessageRequestRequest(NextMessageRequestRequest { time: time() })
        }
        NEXT_MESSAGE_REQUEST_AVAILABLE => {
            Service::NextMessageRequestAvailableRequest(NextMessageRequestAvailableRequest { time: time() })
        }
        FLUSH_QUEUE_REQUEST => Service::FlushQueueRequestRequest(FlushQueueRequestRequest { time: time() }),
        _ => return None,
    })
}

/// The request of a service that sends values.
fn with_values<'a, V>(service: i32, sent: Sent<'a, V>) -> Option<Service>
where
    V: Iterator<Item = (&'a [u8], &'a [u8])> + Clone,
{
    let values = sent.values.clone().flat_map(|(handle, value)| [handle, value]);
    let mut copies = Copies::of([sent.subject].into_iter().chain(values).chain([sent.tag, sent.time]));
    // The fields take their octets in the order of `Copies::of`.
    Some(match service {
        UPDATE_ATTRIBUTE_VALUES => Service::UpdateAttributeValuesRequest(UpdateAttributeValuesRequest {
            object_instance: Some(ObjectInstanceHandle { data: copies.next(sent.subject) }),
            attribute_values: Some(copies.attributes(sent.values)),
            user_supplied_tag: copies.next(sent.tag),
        }),
        UPDATE_ATTRIBUTE_VALUES_WITH_TIME => {
            Service::UpdateAttributeValuesWithTimeRequest(UpdateAttributeValuesWithTimeRequest {
                object_instance: Some(ObjectInstanceHandle { data: copies.next(sent.subject) }),
                attribute_values: Some(copies.attributes(sent.values)),
                user_supplied_tag: copies.next(sent.tag),
                time: Some(LogicalTime { data: copies.next(sent.time) }),
            })
        }
        SEND_INTERACTION => Service::SendInteractionRequest(SendInteractionRequest {
            interaction_class: Some(InteractionClassHandle { data: copies.next(sent.subject) }),
            parameter_values: Some(copies.parameters(sent.values)),
            user_supplied_tag: copies.next(sent.tag),
        }),
        SEND_INTERACTION_WITH_TIME => {
            Service::SendInteractionWithTimeRequest(SendInteractionWithTimeRequest {
                interaction_class: Some(InteractionClassHandle { data: copies.next(sent.subject) }),
                parameter_values: Some(copies.parameters(sent.values)),
                user_supplied_tag: copies.next(sent.tag),
                time: Some(LogicalTime { data: copies.next(sent.time) }),
            })
        }
        SEND_INTERACTION_WITH_REGIONS => {
            Service::SendInteractionWithRegionsRequest(SendInteractionWithRegionsRequest {
                interaction_class: Some(InteractionClassHandle { data: copies.next(sent.subject) }),
                parameter_values: Some(copies.parameters(sent.values)),
                regions: Some(sent.regions),
                user_supplied_tag: copies.next(sent.tag),
            })
        }
        SEND_INTERACTION_WITH_REGIONS_AND_TIME => {
            Service::SendInteractionWithRegionsAndTimeRequest(SendInteractionWithRegionsAndTimeRequest {
                interaction_class: Some(InteractionClassHandle { data: copies.next(sent.subject) }),
                parameter_values: Some(copies.parameters(sent.values)),
                regions: Some(sent.regions),
                user_supplied_tag: copies.next(sent.tag),
                time: Some(LogicalTime { data: copies.next(sent.time) }),
            })
        }
        _ => return None,
    })
}

/// Whether the answer to one of these services says no more than that the RTI has done it. That to a service with
/// a logical time says whether the message can be retracted.
pub fn is_done(service: i32, answer: &CallResponse) -> bool {
    matches!(
        (service, &answer.call_response),
        (UPDATE_ATTRIBUTE_VALUES, Some(Answer::UpdateAttributeValuesResponse(_)))
            | (SEND_INTERACTION, Some(Answer::SendInteractionResponse(_)))
            | (TIME_ADVANCE_REQUEST, Some(Answer::TimeAdvanceRequestResponse(_)))
            | (TIME_ADVANCE_REQUEST_AVAILABLE, Some(Answer::TimeAdvanceRequestAvailableResponse(_)))
            | (NEXT_MESSAGE_REQUEST, Some(Answer::NextMessageRequestResponse(_)))
            | (NEXT_MESSAGE_REQUEST_AVAILABLE, Some(Answer::NextMessageRequestAvailableResponse(_)))
            | (FLUSH_QUEUE_REQUEST, Some(Answer::FlushQueueRequestResponse(_)))
            | (SEND_INTERACTION_WITH_REGIONS, Some(Answer::SendInteractionWithRegionsResponse(_)))
    )
}

/// One of these callbacks, read where it is. What is absent is `None`.
pub struct Received<'a> {
    /// The number of the callback.
    pub callback: i32,
    /// The object instance or the interaction class.
    pub subject: Option<&'a [u8]>,
    pub values: Values<'a>,
    pub tag: &'a [u8],
    pub transportation: Option<&'a [u8]>,
    pub producer: Option<&'a [u8]>,
    pub regions: Option<&'a ConveyedRegionSet>,
    pub timed: Timed<'a>,
}

/// What a callback with a logical time has besides.
#[derive(Default)]
pub struct Timed<'a> {
    pub time: Option<&'a [u8]>,
    pub sent_order: i32,
    pub received_order: i32,
    pub retraction: Option<&'a [u8]>,
}

/// The pairs of a handle and its value.
pub enum Values<'a> {
    Attributes(&'a [AttributeHandleValue]),
    Parameters(&'a [ParameterHandleValue]),
}

/// The octets of a handle or of a time, which are messages with one field.
macro_rules! data {
    ($message:expr) => {
        $message.as_ref().map(|message| &message.data[..])
    };
}

impl<'a> Values<'a> {
    fn attributes(values: &'a Option<AttributeHandleValueMap>) -> Self {
        Values::Attributes(values.as_ref().map_or(&[], |map| &map.attribute_handle_value))
    }

    fn parameters(values: &'a Option<ParameterHandleValueMap>) -> Self {
        Values::Parameters(values.as_ref().map_or(&[], |map| &map.parameter_handle_value))
    }

    pub fn len(&self) -> usize {
        match self {
            Values::Attributes(values) => values.len(),
            Values::Parameters(values) => values.len(),
        }
    }

    /// Calls `with` with each pair in turn.
    pub fn for_each(&self, mut with: impl FnMut(Option<&'a [u8]>, &'a [u8])) {
        match self {
            Values::Attributes(values) => {
                values.iter().for_each(|pair| with(data!(pair.attribute_handle), &pair.value));
            }
            Values::Parameters(values) => {
                values.iter().for_each(|pair| with(data!(pair.parameter_handle), &pair.value));
            }
        }
    }
}

/// The parts that the messages of the callbacks with values all have, and then those of `timed`.
macro_rules! received {
    ($callback:expr, $message:ident, $subject:ident, $values:expr, $timed:expr) => {
        Received {
            callback: $callback,
            subject: data!($message.$subject),
            values: $values,
            tag: &$message.user_supplied_tag,
            transportation: data!($message.transportation_type),
            producer: data!($message.producing_federate),
            regions: $message.optional_sent_regions.as_ref(),
            timed: $timed,
        }
    };
}

macro_rules! timed {
    ($message:ident) => {
        Timed {
            time: data!($message.time),
            sent_order: $message.sent_order_type,
            received_order: $message.received_order_type,
            retraction: data!($message.optional_retraction),
        }
    };
}

impl<'a> Received<'a> {
    /// The callback, if it is one of these.
    pub fn of(request: &'a CallbackRequest) -> Option<Self> {
        Some(match request.callback_request.as_ref()? {
            Callback::ReflectAttributeValues(it) => {
                let values = Values::attributes(&it.attribute_values);
                received!(REFLECT_ATTRIBUTE_VALUES, it, object_instance, values, Timed::default())
            }
            Callback::ReflectAttributeValuesWithTime(it) => {
                let values = Values::attributes(&it.attribute_values);
                received!(REFLECT_ATTRIBUTE_VALUES_WITH_TIME, it, object_instance, values, timed!(it))
            }
            Callback::ReceiveInteraction(it) => {
                let values = Values::parameters(&it.parameter_values);
                received!(RECEIVE_INTERACTION, it, interaction_class, values, Timed::default())
            }
            Callback::ReceiveInteractionWithTime(it) => {
                let values = Values::parameters(&it.parameter_values);
                received!(RECEIVE_INTERACTION_WITH_TIME, it, interaction_class, values, timed!(it))
            }
            Callback::TimeAdvanceGrant(it) => Received {
                callback: TIME_ADVANCE_GRANT,
                subject: None,
                values: Values::Parameters(&[]),
                tag: &[],
                transportation: None,
                producer: None,
                regions: None,
                timed: Timed { time: data!(it.time), ..Timed::default() },
            },
            _ => return None,
        })
    }
}

#[cfg(test)]
mod tests {
    use prost::Message;

    use super::*;

    const LARGE: usize = LENT_FROM;
    const SERVICES: &[i32] = &[
        UPDATE_ATTRIBUTE_VALUES,
        UPDATE_ATTRIBUTE_VALUES_WITH_TIME,
        SEND_INTERACTION,
        SEND_INTERACTION_WITH_TIME,
        TIME_ADVANCE_REQUEST,
        TIME_ADVANCE_REQUEST_AVAILABLE,
        NEXT_MESSAGE_REQUEST,
        NEXT_MESSAGE_REQUEST_AVAILABLE,
        FLUSH_QUEUE_REQUEST,
        SEND_INTERACTION_WITH_REGIONS,
        SEND_INTERACTION_WITH_REGIONS_AND_TIME,
    ];

    fn sent<'a>(
        subject: &'a [u8],
        values: &'a [(Vec<u8>, Vec<u8>)],
        tag: &'a [u8],
    ) -> Sent<'a, impl Iterator<Item = (&'a [u8], &'a [u8])> + Clone> {
        let values = values.iter().map(|(handle, value)| (&handle[..], &value[..]));
        Sent { subject, values, tag, time: b"time", regions: RegionHandleSet::default() }
    }

    /// The number of the field a message with one alternative begins with.
    fn number(message: &impl Message) -> i32 {
        let octets = message.encode_to_vec();
        let mut key = 0;
        for (place, octet) in octets.iter().enumerate() {
            key |= i32::from(octet & 0x7f) << (7 * place);
            if octet & 0x80 == 0 {
                break;
            }
        }
        key >> 3
    }

    #[test]
    fn the_numbers_are_those_of_the_messages() {
        for &service in SERVICES {
            assert_eq!(number(&request(service, sent(b"c", &[], b"")).unwrap()), service);
        }
        for callback in [
            Callback::ReflectAttributeValues(Default::default()),
            Callback::ReflectAttributeValuesWithTime(Default::default()),
            Callback::ReceiveInteraction(Default::default()),
            Callback::ReceiveInteractionWithTime(Default::default()),
            Callback::TimeAdvanceGrant(Default::default()),
        ] {
            let message = CallbackRequest { callback_request: Some(callback) };
            assert_eq!(Received::of(&message).unwrap().callback, number(&message));
        }
    }

    #[test]
    fn another_service_is_refused() {
        for service in (-1..200).filter(|service| !SERVICES.contains(service)) {
            assert!(request(service, sent(b"c", &[], b"")).is_err(), "{service}");
        }
    }

    #[test]
    fn every_octet_is_in_its_place_whatever_the_sizes() {
        let sizes = [0, 1, 7, LARGE - 1, LARGE, LARGE + 1];
        for first in sizes {
            for second in sizes {
                for tag in sizes {
                    let values = [(b"one".to_vec(), vec![1; first]), (b"three".to_vec(), vec![2; second])];
                    let tag = vec![3; tag];
                    let made = request(SEND_INTERACTION_WITH_TIME, sent(b"class", &values, &tag)).unwrap();
                    let Some(Service::SendInteractionWithTimeRequest(made)) = made.call_request else {
                        panic!()
                    };
                    assert_eq!(made.interaction_class.unwrap().data, &b"class"[..]);
                    assert_eq!(made.user_supplied_tag, tag);
                    assert_eq!(made.time.unwrap().data, &b"time"[..]);
                    let pairs = made.parameter_values.unwrap().parameter_handle_value;
                    assert_eq!(pairs.len(), 2);
                    for (pair, (handle, value)) in pairs.iter().zip(&values) {
                        assert_eq!(pair.parameter_handle.as_ref().unwrap().data, handle);
                        assert_eq!(pair.value, value);
                    }
                }
            }
        }
    }

    #[test]
    fn a_large_value_is_alone_in_its_allocation() {
        let values = [(b"one".to_vec(), vec![1; LARGE])];
        let made = request(SEND_INTERACTION, sent(b"class", &values, b"tag")).unwrap();
        let Some(Service::SendInteractionRequest(made)) = made.call_request else { panic!() };
        let mut pairs = made.parameter_values.unwrap().parameter_handle_value;
        let value = pairs.pop().unwrap().value;
        // Alone, and the only owner: its octets can be had back.
        assert_eq!(value.try_into_mut().map(|octets| octets.len()), Ok(LARGE));
    }
}
