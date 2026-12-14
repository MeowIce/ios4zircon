use std::fs;
use std::io::{self, Cursor, Read};
use std::sync::atomic::{AtomicU64, Ordering};
use zircontool::usb_console::{
    copy_log, get_log_request, open_output, parse_packet, PacketError, Stage, StreamError,
    GET_LOG_REQUEST, LOG_PACKET_SIZE,
};

static NEXT_FILE: AtomicU64 = AtomicU64::new(0);

fn temp_log() -> std::path::PathBuf {
    std::env::temp_dir().join(format!(
        "zircontool-usb-log-{}-{}.txt",
        std::process::id(),
        NEXT_FILE.fetch_add(1, Ordering::Relaxed)
    ))
}

struct DisconnectAfterFirstRead(bool);

impl Read for DisconnectAfterFirstRead {
    fn read(&mut self, buf: &mut [u8]) -> io::Result<usize> {
        if self.0 {
            return Err(io::Error::new(io::ErrorKind::ConnectionReset, "USB reset"));
        }
        self.0 = true;
        buf[..5].copy_from_slice(b"first");
        Ok(5)
    }
}

#[test]
fn copies_all_bytes_without_text_conversion() {
    let input: Vec<u8> = (0..=u8::MAX).collect();
    let mut reader = Cursor::new(input.clone());
    let mut file = Vec::new();
    let mut screen = Vec::new();

    copy_log(&mut reader, &mut file, &mut screen).unwrap();

    assert_eq!(file, input);
    assert_eq!(screen, input);
}

#[test]
fn resumes_after_disconnect_and_appends_instead_of_truncating() {
    let path = temp_log();
    fs::write(&path, b"prior").unwrap();

    let mut file = open_output(&path).unwrap();
    let mut screen = Vec::new();
    let mut first = DisconnectAfterFirstRead(false);
    assert!(matches!(
        copy_log(&mut first, &mut file, &mut screen),
        Err(StreamError::Read(error)) if error.kind() == io::ErrorKind::ConnectionReset
    ));
    drop(file);

    let mut file = open_output(&path).unwrap();
    let mut second = Cursor::new(b"second".to_vec());
    copy_log(&mut second, &mut file, &mut screen).unwrap();
    drop(file);

    assert_eq!(fs::read(&path).unwrap(), b"priorfirstsecond");
    assert_eq!(screen, b"firstsecond");
    fs::remove_file(path).unwrap();
}

#[test]
fn clean_eof_terminates_capture() {
    let mut reader = Cursor::new(Vec::<u8>::new());
    let mut file = Vec::new();
    let mut screen = Vec::new();

    copy_log(&mut reader, &mut file, &mut screen).unwrap();

    assert!(file.is_empty());
    assert!(screen.is_empty());
}

#[test]
fn decodes_control_packet_and_log_sequence() {
    let wire = [
        0x78, 0x56, 0x34, 0x12, 3, 1, 2, 1, b'a', b'b', b'c',
    ];

    let packet = parse_packet(&wire).unwrap();

    assert_eq!(packet.sequence, 0x1234_5678);
    assert_eq!(packet.stage, Stage::Xnu);
    assert!(packet.dropped);
    assert_eq!(packet.data, b"abc");
}

#[test]
fn builds_vendor_control_request_for_full_sequence() {
    let request = get_log_request(0x1234_5678);

    assert_eq!(request.request_type, 0xc0);
    assert_eq!(request.request, GET_LOG_REQUEST);
    assert_eq!(request.value, 0x5678);
    assert_eq!(request.index, 0x1234);
    assert_eq!(request.length, LOG_PACKET_SIZE as u16);
}

#[test]
fn rejects_malformed_control_packet_lengths() {
    let too_many_bytes = [0, 0, 0, 0, 57, 0, 2, 1];
    assert_eq!(parse_packet(&too_many_bytes), Err(PacketError::InvalidLength));

    let truncated = [0, 0, 0, 0, 2, 0, 2, 1, b'a'];
    assert_eq!(parse_packet(&truncated), Err(PacketError::InvalidLength));
}
