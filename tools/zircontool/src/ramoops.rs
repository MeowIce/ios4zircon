//! The pstore partition's console zone, as the loader and Android leave it.
//!
//! Layout (same as Android's `ramoops` and as `mtkloader/mtkdbg.h` writes it): a 4-byte signature `DBGC`, a
//! little-endian `u32 start` (offset of the next write, i.e. the oldest byte), a `u32 size` (bytes of text that
//! follow), then the text. Android's console zone uses `\0` as the line separator.

#[derive(Debug, PartialEq, Eq)]
pub enum DecodeError {
    NoSignature,
    Truncated,
}

pub const SIGNATURE: &[u8; 4] = b"DBGC";
const HEADER: usize = 12;

/// The console text of a pstore image, in write order (oldest first), with `\0` turned into `\n`.
pub fn decode(buf: &[u8]) -> Result<String, DecodeError> {
    let at = buf
        .windows(4)
        .position(|w| w == SIGNATURE)
        .ok_or(DecodeError::NoSignature)?;
    let hdr = buf.get(at..at + HEADER).ok_or(DecodeError::Truncated)?;
    let start = u32::from_le_bytes(hdr[4..8].try_into().unwrap()) as usize;
    let size = u32::from_le_bytes(hdr[8..12].try_into().unwrap()) as usize;
    let body = buf
        .get(at + HEADER..at + HEADER + size)
        .ok_or(DecodeError::Truncated)?;
    if body.is_empty() {
        return Ok(String::new());
    }
    let start = start % body.len();
    let (old, fresh) = body.split_at(start);
    let mut out = Vec::with_capacity(body.len());
    out.extend_from_slice(fresh);
    out.extend_from_slice(old);
    Ok(out
        .into_iter()
        .map(|b| if b == 0 { '\n' } else { b as char })
        .collect::<String>()
        .trim_end_matches('\n')
        .to_string())
}
