use nusb::transfer::{ControlIn, ControlType, Recipient};
use nusb::{Interface, MaybeFuture};
use std::fs::{File, OpenOptions};
use std::io::{self, Read, Write};
use std::path::Path;
use std::thread;
use std::time::Duration;

pub const USB_VENDOR_ID: u16 = 0xffff;
pub const USB_PRODUCT_ID: u16 = 0x6886;
pub const GET_LOG_REQUEST: u8 = 0x42;
pub const LOG_PACKET_SIZE: usize = 64;

const HEADER_SIZE: usize = 8;
const POLL_INTERVAL: Duration = Duration::from_millis(10);
const RECONNECT_DELAY: Duration = Duration::from_millis(500);
const TRANSFER_TIMEOUT: Duration = Duration::from_millis(250);

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Stage {
    Loader,
    Xnu,
}

#[derive(Debug, Eq, PartialEq)]
pub enum PacketError {
    HeaderTooShort,
    InvalidLength,
    UnsupportedVersion,
    UnknownStage,
}

#[derive(Debug, Eq, PartialEq)]
pub struct LogPacket<'a> {
    pub sequence: u32,
    pub dropped: bool,
    pub stage: Stage,
    pub data: &'a [u8],
}

pub struct LogRequest {
    pub request_type: u8,
    pub request: u8,
    pub value: u16,
    pub index: u16,
    pub length: u16,
}

pub fn get_log_request(sequence: u32) -> LogRequest {
    LogRequest {
        request_type: 0xc0,
        request: GET_LOG_REQUEST,
        value: sequence as u16,
        index: (sequence >> 16) as u16,
        length: LOG_PACKET_SIZE as u16,
    }
}

pub fn parse_packet(bytes: &[u8]) -> Result<LogPacket<'_>, PacketError> {
    if bytes.len() < HEADER_SIZE {
        return Err(PacketError::HeaderTooShort);
    }

    let length = bytes[4] as usize;
    if length > LOG_PACKET_SIZE - HEADER_SIZE || bytes.len() != HEADER_SIZE + length {
        return Err(PacketError::InvalidLength);
    }
    if bytes[7] != 1 {
        return Err(PacketError::UnsupportedVersion);
    }
    let stage = match bytes[6] {
        1 => Stage::Loader,
        2 => Stage::Xnu,
        _ => return Err(PacketError::UnknownStage),
    };

    Ok(LogPacket {
        sequence: u32::from_le_bytes(bytes[..4].try_into().unwrap()),
        dropped: bytes[5] & 1 != 0,
        stage,
        data: &bytes[HEADER_SIZE..],
    })
}

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
enum CursorUpdate {
    StageChanged(Stage),
    Reset(Stage),
    Gap(u32),
    Data,
}

#[derive(Default)]
struct LogCursor {
    stage: Option<Stage>,
    next_sequence: u32,
}

impl LogCursor {
    fn accept(&mut self, packet: &LogPacket<'_>) -> CursorUpdate {
        if self.stage != Some(packet.stage) {
            self.stage = Some(packet.stage);
            self.next_sequence = 0;
            return CursorUpdate::StageChanged(packet.stage);
        }

        let delta = packet.sequence.wrapping_sub(self.next_sequence);
        let update = if delta == 0 && !packet.dropped {
            CursorUpdate::Data
        } else if delta < 0x8000_0000 {
            CursorUpdate::Gap(delta)
        } else {
            CursorUpdate::Reset(packet.stage)
        };
        self.next_sequence = packet.sequence.wrapping_add(packet.data.len() as u32);
        update
    }
}


#[derive(Debug)]
pub enum StreamError {
    Read(io::Error),
    Write(io::Error),
}

pub fn open_output(path: &Path) -> io::Result<File> {
    OpenOptions::new().create(true).append(true).open(path)
}

pub fn copy_log<R: Read, F: Write, S: Write>(
    reader: &mut R,
    file: &mut F,
    screen: &mut S,
) -> Result<(), StreamError> {
    let mut buffer = [0; 4096];
    loop {
        let count = match reader.read(&mut buffer) {
            Ok(0) => return Ok(()),
            Ok(count) => count,
            Err(error)
                if matches!(
                    error.kind(),
                    io::ErrorKind::Interrupted
                        | io::ErrorKind::TimedOut
                        | io::ErrorKind::WouldBlock
                ) =>
            {
                continue;
            }
            Err(error) => return Err(StreamError::Read(error)),
        };
        file.write_all(&buffer[..count])
            .map_err(StreamError::Write)?;
        screen
            .write_all(&buffer[..count])
            .and_then(|()| screen.flush())
            .map_err(StreamError::Write)?;
    }
}

struct UsbLogReader<'a> {
    interface: &'a Interface,
    cursor: &'a mut LogCursor,
    response: Vec<u8>,
    data_start: usize,
    data_end: usize,
}

impl<'a> UsbLogReader<'a> {
    fn new(interface: &'a Interface, cursor: &'a mut LogCursor) -> Self {
        Self {
            interface,
            cursor,
            response: Vec::with_capacity(LOG_PACKET_SIZE),
            data_start: 0,
            data_end: 0,
        }
    }
}

impl Read for UsbLogReader<'_> {
    fn read(&mut self, output: &mut [u8]) -> io::Result<usize> {
        if output.is_empty() {
            return Ok(0);
        }

        loop {
            if self.data_start < self.data_end {
                let count = output.len().min(self.data_end - self.data_start);
                output[..count]
                    .copy_from_slice(&self.response[self.data_start..self.data_start + count]);
                self.data_start += count;
                return Ok(count);
            }

            let request = get_log_request(self.cursor.next_sequence);
            let response = self
                .interface
                .control_in(
                    ControlIn {
                        control_type: ControlType::Vendor,
                        recipient: Recipient::Device,
                        request: request.request,
                        value: request.value,
                        index: request.index,
                        length: request.length,
                    },
                    TRANSFER_TIMEOUT,
                )
                .wait()
                .map_err(|error| {
                    io::Error::new(io::ErrorKind::ConnectionReset, error.to_string())
                })?;
            let packet = parse_packet(&response)
                .map_err(|error| io::Error::new(io::ErrorKind::InvalidData, format!("{error:?}")))?;
            match self.cursor.accept(&packet) {
                CursorUpdate::StageChanged(stage) => {
                    eprintln!("zircontool: USB log stage {stage:?}");
                    continue;
                }
                CursorUpdate::Reset(stage) => {
                    eprintln!("zircontool: USB log stage {stage:?} restarted");
                }
                CursorUpdate::Gap(bytes) => {
                    eprintln!("zircontool: USB log dropped {bytes} bytes");
                }
                CursorUpdate::Data => {}
            }
            if packet.data.is_empty() {
                thread::sleep(POLL_INTERVAL);
                continue;
            }

            self.data_start = HEADER_SIZE;
            self.data_end = HEADER_SIZE + packet.data.len();
            self.response = response;
        }
    }
}

pub fn capture(output_path: &Path) -> io::Result<()> {
    let mut file = open_output(output_path)?;
    let stdout = io::stdout();
    let mut screen = stdout.lock();
    let mut cursor = LogCursor::default();
    let mut waiting = false;

    loop {
        let mut devices = nusb::list_devices()
            .wait()
            .map_err(|error| io::Error::new(io::ErrorKind::Other, error.to_string()))?;
        let Some(device_info) = devices.find(|device| {
            device.vendor_id() == USB_VENDOR_ID && device.product_id() == USB_PRODUCT_ID
        }) else {
            if !waiting {
                eprintln!("zircontool: waiting for USB boot console");
                waiting = true;
            }
            thread::sleep(RECONNECT_DELAY);
            continue;
        };

        let device = match device_info.open().wait() {
            Ok(device) => device,
            Err(error) => {
                eprintln!("zircontool: waiting for USB boot console: {error}");
                thread::sleep(RECONNECT_DELAY);
                continue;
            }
        };
        if device.active_configuration().is_err() {
            if let Err(error) = device.set_configuration(1).wait() {
                eprintln!("zircontool: cannot configure USB boot console: {error}");
                thread::sleep(RECONNECT_DELAY);
                continue;
            }
        }
        let interface = match device.claim_interface(0).wait() {
            Ok(interface) => interface,
            Err(error) => {
                eprintln!("zircontool: cannot open USB boot console: {error}");
                thread::sleep(RECONNECT_DELAY);
                continue;
            }
        };
        eprintln!("zircontool: USB boot console connected");
        waiting = true;

        let mut reader = UsbLogReader::new(&interface, &mut cursor);
        match copy_log(&mut reader, &mut file, &mut screen) {
            Ok(()) => eprintln!("zircontool: USB boot console closed; reconnecting"),
            Err(StreamError::Read(error)) if error.kind() == io::ErrorKind::InvalidData => {
                return Err(error);
            }
            Err(StreamError::Read(error)) => {
                eprintln!("zircontool: USB boot console disconnected ({error}); reconnecting")
            }
            Err(StreamError::Write(error)) => return Err(error),
        }
        thread::sleep(RECONNECT_DELAY);
    }
}

#[cfg(test)]
mod cursor_tests {
    use super::*;

    #[test]
    fn stage_change_resets_cursor_before_reading_new_stage() {
        let mut cursor = LogCursor::default();
        let packet = LogPacket {
            sequence: 100,
            dropped: false,
            stage: Stage::Xnu,
            data: b"x",
        };

        assert_eq!(
            cursor.accept(&packet),
            CursorUpdate::StageChanged(Stage::Xnu)
        );
        assert_eq!(cursor.next_sequence, 0);
    }

    #[test]
    fn cursor_reports_missing_bytes_and_advances() {
        let mut cursor = LogCursor {
            stage: Some(Stage::Xnu),
            next_sequence: 4,
        };
        let packet = LogPacket {
            sequence: 7,
            dropped: false,
            stage: Stage::Xnu,
            data: b"ab",
        };

        assert_eq!(cursor.accept(&packet), CursorUpdate::Gap(3));
        assert_eq!(cursor.next_sequence, 9);
    }

    #[test]
    fn cursor_recovers_when_stage_restarts() {
        let mut cursor = LogCursor {
            stage: Some(Stage::Xnu),
            next_sequence: 100,
        };
        let packet = LogPacket {
            sequence: 2,
            dropped: false,
            stage: Stage::Xnu,
            data: b"new",
        };

        assert_eq!(cursor.accept(&packet), CursorUpdate::Reset(Stage::Xnu));
        assert_eq!(cursor.next_sequence, 5);
    }

    #[test]
    fn parse_rejects_payload_length_mismatch() {
        let bytes = [0, 0, 0, 0, 1, 0, 1, 1];

        assert_eq!(parse_packet(&bytes), Err(PacketError::InvalidLength));
    }

    #[test]
    fn cursor_handles_sequence_wrap() {
        let mut cursor = LogCursor {
            stage: Some(Stage::Xnu),
            next_sequence: u32::MAX - 1,
        };
        let packet = LogPacket {
            sequence: u32::MAX - 1,
            dropped: false,
            stage: Stage::Xnu,
            data: b"ab",
        };

        assert_eq!(cursor.accept(&packet), CursorUpdate::Data);
        assert_eq!(cursor.next_sequence, 0);
    }

    #[test]
    fn log_request_splits_sequence_into_value_and_index() {
        let request = get_log_request(0x1234_5678);

        assert_eq!(request.request_type, 0xc0);
        assert_eq!(request.request, GET_LOG_REQUEST);
        assert_eq!(request.value, 0x5678);
        assert_eq!(request.index, 0x1234);
        assert_eq!(request.length, LOG_PACKET_SIZE as u16);
    }
}
