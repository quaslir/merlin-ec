pub const CMD_GET_VERSION: u8 = 0x01;
pub const CMD_GET_FEATURES: u8 = 0x03;
pub const CMD_PING: u8 = 0x04;
pub const CMD_HELLO: u8 = 0x02;

/* Host protocol version sent in HELLO; must match EC MEC_PROTO_MAJOR (frame.h). */
pub const PROTO_MAJOR: u8 = 1;
pub const PROTO_MINOR: u8 = 0;

/* HELLO response (8 B), protocol.md §8 / cmd_hello */
pub const HELLO_RESP_LEN: usize = 8;
pub const HELLO_RESP_OFF_PROTO_MAJOR: usize = 0;
pub const HELLO_RESP_OFF_PROTO_MINOR: usize = 1;
pub const HELLO_RESP_OFF_BOOT_ID: usize = 4; /* u32 LE, bytes 4..8 */

pub const CMD_GPIO_GET: u8 = 0x12;
pub const CMD_GPIO_SET: u8 = 0x13;

/* GPIO_GET response (8 B): u32 values, u32 mask */
pub const GPIO_GET_RESP_LEN: usize = 8;
pub const GPIO_GET_RESP_OFF_VALUES: usize = 0;
pub const GPIO_GET_RESP_OFF_MASK: usize = 4;

pub const CMD_GPIO_SET_CONFIG: u8 = 0x11;

/* GPIO_SET_CONFIG config byte, protocol.md §12.3 */
pub const GPIO_CFG_OUTPUT: u8 = 1 << 0;
pub const GPIO_CFG_OPEN_DRAIN: u8 = 1 << 1;
pub const GPIO_CFG_BIAS_SHIFT: u8 = 2;

pub const CMD_GPIO_GET_INFO: u8 = 0x10;
pub const GPIO_GET_INFO_RESP_LEN: usize = 20;

pub const CMD_GET_STATS: u8 = 0x05;

/* GET_STATS response: u32 LE counters, in this order (protocol.md §12.2) */
pub const STATS_NAMES: [&str; 9] = [
    "rx_frames",
    "rx_bad_crc",
    "rx_bad_frame",
    "rx_dropped_busy",
    "cache_replays",
    "tx_rearm_late",
    "uart_rx_overrun",
    "adc_overruns",
    "errors",
];

pub const CMD_GPIO_IRQ_SET_TYPE: u8 = 0x14;
pub const CMD_GPIO_IRQ_SET_MASK: u8 = 0x15;
pub const CMD_IRQ_STATUS: u8 = 0x20;
pub const CMD_IRQ_ACK: u8 = 0x21;
pub const CMD_IRQ_SET_MASK: u8 = 0x22;

/* Event bits, protocol.md §10.2 */
pub const EVENT_EC_BOOT: u32 = 1 << 0;
pub const EVENT_GPIO: u32 = 1 << 1;
pub const CMD_EVENT_NOTIFY: u8 = 0x2f;
