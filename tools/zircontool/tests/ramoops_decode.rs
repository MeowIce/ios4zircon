use zircontool::ramoops::{decode, DecodeError};

/// A zone whose text wraps: `size` bytes of body with the next write at `start`.
fn synth(body: &[u8], start: u32) -> Vec<u8> {
    let mut v = Vec::new();
    v.extend_from_slice(b"DBGC");
    v.extend_from_slice(&start.to_le_bytes());
    v.extend_from_slice(&(body.len() as u32).to_le_bytes());
    v.extend_from_slice(body);
    v
}

#[test]
fn decodes_wrapped_console_in_write_order() {
    let buf = synth(b"one\0two\0", 4);
    assert_eq!(decode(&buf).unwrap(), "two\none");
}

#[test]
fn decodes_unwrapped_console() {
    let buf = synth(b"boot\0marker taken\0", 0);
    assert_eq!(decode(&buf).unwrap(), "boot\nmarker taken");
}

#[test]
fn rejects_missing_signature() {
    assert_eq!(decode(b"not a pstore zone").unwrap_err(), DecodeError::NoSignature);
}

#[test]
fn rejects_size_past_the_end() {
    let mut buf = synth(b"short", 0);
    buf[8..12].copy_from_slice(&999u32.to_le_bytes());
    assert_eq!(decode(&buf).unwrap_err(), DecodeError::Truncated);
}
