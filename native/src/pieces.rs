//! Messages in pieces.
//!
//! A large value takes longer to copy than all the rest of a call. It crosses the C interface as a piece of
//! its own, so that neither side copies it to put the message together: the message is the pieces one after
//! the other.

use prost::bytes::{Buf, Bytes};

/// From this size on a value is a piece of its own; it costs less to copy a smaller one than to hand it on.
/// The C++ side has the same number, `LENT_FROM` in `src/core/wire.h`, but nothing depends on that.
pub const LENT_FROM: usize = 4096;

/// A message received in pieces. The values decoded from it share the octets of their piece: a value that is a
/// piece of its own is alone in its allocation, and as aligned as the allocator makes it.
pub struct Pieces {
    current: Bytes,
    next: std::vec::IntoIter<Bytes>,
    remaining: usize,
}

impl Pieces {
    /// The message that is `first` followed by `others`.
    pub fn new(first: Bytes, others: Vec<Bytes>) -> Self {
        let remaining = others.iter().fold(first.len(), |sum, piece| sum + piece.len());
        let mut pieces = Pieces { current: first, next: others.into_iter(), remaining };
        pieces.settle();
        pieces
    }

    /// Leaves behind the pieces that are used up.
    fn settle(&mut self) {
        while self.current.is_empty() {
            let Some(next) = self.next.next() else { return };
            self.current = next;
        }
    }
}

impl Buf for Pieces {
    fn remaining(&self) -> usize {
        self.remaining
    }

    fn chunk(&self) -> &[u8] {
        &self.current
    }

    fn advance(&mut self, count: usize) {
        let mut count = count.min(self.remaining);
        self.remaining -= count;
        while count > 0 {
            let here = count.min(self.current.len());
            self.current.advance(here);
            count -= here;
            self.settle();
        }
    }

    fn copy_to_bytes(&mut self, count: usize) -> Bytes {
        if count > self.current.len() {
            // A value in several pieces, which only a caller that is not our C++ side makes.
            let mut octets = Vec::with_capacity(count.min(self.remaining));
            while octets.len() < count && self.remaining > 0 {
                let here = self.current.len().min(count - octets.len());
                octets.extend_from_slice(&self.current[..here]);
                self.advance(here);
            }
            return octets.into();
        }
        let octets = self.current.split_to(count);
        self.remaining -= count;
        self.settle();
        octets
    }
}

#[cfg(test)]
mod tests {
    use microrti_client::proto::{
        CallRequest, InteractionClassHandle, ParameterHandle, ParameterHandleValue, ParameterHandleValueMap,
        SendInteractionRequest, call_request,
    };
    use prost::Message;

    use super::*;

    fn request(size: usize) -> CallRequest {
        let pair = |n: u8, size: usize| ParameterHandleValue {
            parameter_handle: Some(ParameterHandle { data: vec![0, 0, 0, n].into() }),
            value: vec![n; size].into(),
        };
        let map = ParameterHandleValueMap {
            parameter_handle_value: vec![pair(1, size), pair(2, 3), pair(3, size)],
        };
        CallRequest {
            call_request: Some(call_request::CallRequest::SendInteractionRequest(SendInteractionRequest {
                interaction_class: Some(InteractionClassHandle { data: vec![0, 0, 0, 9].into() }),
                parameter_values: Some(map),
                user_supplied_tag: vec![7; 5].into(),
            })),
        }
    }

    fn values(request: CallRequest) -> Vec<Bytes> {
        match request.call_request {
            Some(call_request::CallRequest::SendInteractionRequest(request)) => {
                let map = request.parameter_values.unwrap_or_default();
                map.parameter_handle_value.into_iter().map(|pair| pair.value).collect()
            }
            other => panic!("{other:?}"),
        }
    }

    #[test]
    fn a_message_is_the_same_wherever_it_is_cut() {
        let request = request(20);
        // First the field 5000, which no message has.
        let octets = Bytes::from([b"\xc2\xb8\x02\x06passed", &request.encode_to_vec()[..]].concat());
        for first in 0..=octets.len() {
            for second in first..=octets.len() {
                let others = vec![octets.slice(first..second), Bytes::new(), octets.slice(second..)];
                let pieces = Pieces::new(octets.slice(..first), others);
                assert_eq!(pieces.remaining(), octets.len());
                assert_eq!(CallRequest::decode(pieces).unwrap(), request, "cut at {first} and {second}");
            }
        }
    }

    #[test]
    fn a_truncated_message_in_pieces_is_an_error() {
        let octets = Bytes::from(request(20).encode_to_vec());
        for end in 1..octets.len() {
            let half = end / 2;
            let pieces = Pieces::new(octets.slice(..half), vec![octets.slice(half..end)]);
            assert!(CallRequest::decode(pieces).is_err(), "{end} octets of {}", octets.len());
        }
    }

    #[test]
    fn a_value_that_is_a_piece_of_its_own_is_not_copied() {
        let size = 1000;
        let octets = request(size).encode_to_vec();
        let at = octets.windows(size).position(|window| window.iter().all(|octet| *octet == 1)).unwrap();
        let value = Bytes::copy_from_slice(&octets[at..at + size]);
        let place = value.as_ptr();
        let rest = Bytes::copy_from_slice(&octets[at + size..]);
        let pieces = Pieces::new(Bytes::copy_from_slice(&octets[..at]), vec![value, rest]);
        let decoded = values(CallRequest::decode(pieces).unwrap());
        assert_eq!(decoded[0].as_ptr(), place);
        assert_eq!(decoded, values(request(size)));
    }
}
