pub const CMD_GET_VERSION: u8 = 0x01;
pub const CMD_GET_FEATURES: u8 = 0x03;
pub const CMD_PING: u8 = 0x04;
pub const CMD_HELLO: u8 = 0x02;

/* Host protocol version sent in HELLO; must match EC MEC_PROTO_MAJOR (frame.h). */
pub const PROTO_MAJOR: u8 = 1;
pub const PROTO_MINOR: u8 = 0;

/* HELLO request (4 B): host_major, host_minor, u16 host_flags (reserved, 0) */
pub const HELLO_REQ_LEN: usize = 4;

/* HELLO response (8 B), protocol.md §8 / cmd_hello */
pub const HELLO_RESP_LEN: usize = 8;
pub const HELLO_RESP_OFF_PROTO_MAJOR: usize = 0;
pub const HELLO_RESP_OFF_PROTO_MINOR: usize = 1;
pub const HELLO_RESP_OFF_BOOT_ID: usize = 4; /* u32 LE, bytes 4..8 */
