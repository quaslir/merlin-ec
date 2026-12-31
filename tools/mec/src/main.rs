mod cobs;
mod commands;
mod frame;
use anyhow::{Context, Result, anyhow, bail};
use clap::{Parser, Subcommand, ValueEnum};
use serialport::SerialPort;
use std::io::Write;
use std::time::{Duration, Instant};

use crate::commands::*;
use crate::frame::{Frame, SOF_REQ, VERSION};

/// Host tool for the Merlin embedded controller.
#[derive(Parser)]
#[command(version, about)]
struct Cli {
    /// Serial port of the EC
    #[arg(short, long, default_value = "/dev/ttyACM0")]
    port: String,

    /// Baud rate
    #[arg(short, long, default_value_t = 115_200)]
    baud: u32,

    /// Response timeout in milliseconds
    #[arg(short, long, default_value_t = 500)]
    timeout_ms: u64,

    #[command(subcommand)]
    command: Command,
}

#[derive(Clone, Copy, PartialEq, ValueEnum)]
enum Direction {
    In,
    Out,
}

#[derive(Clone, Copy, ValueEnum)]
enum Pull {
    None = 0,
    Up = 1,
    Down = 2,
}

#[derive(Clone, Copy, PartialEq, ValueEnum)]
enum IrqType {
    None = 0,
    Rising = 1,
    Falling = 2,
    Both = 3,
    High = 4,
    Low = 5,
}

#[derive(Subcommand)]
enum Command {
    /// Echo text through the EC (PING, 0x04)
    Ping {
        text: String,
    },
    /// Query EC capabilities (GET_FEATURES, 0x03)
    Features,
    /// Show EC counters since boot (GET_STATS, 0x05)
    Stats,
    /// Query protocol and firmware version (GET_VERSION, 0x01)
    Version,

    Hello,

    /// Read a GPIO line (GPIO_GET, 0x12)
    GpioGet {
        #[arg(value_parser = clap::value_parser!(u8).range(0..32))]
        line: u8,
    },
    /// Drive a GPIO line (GPIO_SET, 0x13)
    GpioSet {
        #[arg(value_parser = clap::value_parser!(u8).range(0..32))]
        line: u8,
        #[arg(value_parser = clap::value_parser!(u8).range(0..2))]
        value: u8,
    },

    /// Configure a GPIO line (GPIO_SET_CONFIG, 0x11)
    GpioConfig {
        #[arg(value_parser = clap::value_parser!(u8).range(0..32))]
        line: u8,
        direction: Direction,
        #[arg(long, value_enum, default_value = "none")]
        pull: Pull,
        #[arg(long)]
        open_drain: bool,
        /// Initial level for an output
        #[arg(long, default_value_t = 0, value_parser = clap::value_parser!(u8).range(0..2))]
        value: u8,
    },

    /// Show a GPIO line (GPIO_GET_INFO, 0x10)
    GpioInfo {
        #[arg(value_parser = clap::value_parser!(u8).range(0..32))]
        line: u8,
    },

    /// Watch a GPIO line for events, or stop with `none` (0x14, 0x15, 0x22)
    GpioIrq {
        #[arg(value_parser = clap::value_parser!(u8).range(0..32))]
        line: u8,
        irq_type: IrqType,
    },
    /// Show pending events (IRQ_STATUS, 0x20)
    Irq,
    /// Acknowledge all pending events (IRQ_ACK, 0x21)
    IrqAck,
    /// Print events as they arrive (EVENT_NOTIFY, 0x2f), Ctrl+C to stop
    Listen,
}

struct Link {
    port: Box<dyn SerialPort>,
    seq: u8,
}

impl Link {
    fn send(&mut self, frame: &Frame) -> Result<()> {
        let encoded = frame.encode().map_err(|e| anyhow!("{e:?}"))?;
        let mut buf = cobs::encode(&encoded);
        buf.push(0);
        self.port.write_all(&buf).map_err(|e| anyhow!("{e:?}"))?;
        Ok(())
    }

    fn recv(&mut self) -> Result<Frame> {
        let mut buf = [0u8; 1];
        let mut acc = Vec::new();
        loop {
            match self.port.read_exact(&mut buf) {
                Ok(()) => {}
                Err(e) => match e.kind() {
                    std::io::ErrorKind::TimedOut => bail!("no response"),
                    _ => return Err(e.into()),
                },
            }
            if buf[0] == 0x00 && acc.is_empty() {
                continue;
            } else if buf[0] == 0x00 {
                break;
            }

            if acc.len() >= cobs::max_encoded_len(frame::FRAME_MAX) {
                bail!("frame too long");
            }
            acc.push(buf[0]);
        }

        let frame_cobs_decoded = cobs::decode(&acc).map_err(|e| anyhow!("{e:?}"))?;
        let frame =
            frame::decode(&frame_cobs_decoded, frame::SOF_RESP).map_err(|e| anyhow!("{e:?}"))?;
        Ok(frame)
    }

    fn transact(&mut self, cmd: u8, payload: Vec<u8>) -> Result<(Frame, Duration)> {
        let seq = self.seq;
        self.seq = self.seq.wrapping_add(1);
        let req = Frame {
            sof: SOF_REQ,
            ver: VERSION,
            cmd,
            seq,
            status: 0,
            flags: 0,
            payload,
        };

        let t = Instant::now();

        self.send(&req)?;
        let resp = loop {
            let frame = self.recv()?;
            if frame.cmd != CMD_EVENT_NOTIFY {
                break frame;
            }
        };

        let rtt = t.elapsed();

        check_res(&req, &resp)?;

        Ok((resp, rtt))
    }
}

fn open(cli: &Cli) -> Result<Box<dyn serialport::SerialPort>> {
    let mut port = serialport::new(&cli.port, cli.baud)
        .timeout(Duration::from_millis(cli.timeout_ms))
        .open()
        .with_context(|| format!("cannot open {}", cli.port))?;
    std::thread::sleep(Duration::from_millis(50));
    port.clear(serialport::ClearBuffer::Input)?;
    port.write_all(&[0])?;
    Ok(port)
}

fn check_res(req: &Frame, resp: &Frame) -> Result<()> {
    if resp.cmd != req.cmd {
        bail!("cmd mismatch: sent {:#04x}, got {:#04x}", req.cmd, resp.cmd);
    }
    if resp.seq != req.seq {
        bail!("seq mismatch: sent {}, got {}", req.seq, resp.seq);
    }
    if resp.status != 0 {
        bail!("EC returned status {:#04x}", resp.status);
    }

    Ok(())
}

fn cmd_ping(link: &mut Link, text: &str) -> Result<()> {
    let (resp, rtt) = link.transact(CMD_PING, text.as_bytes().to_vec())?;
    if resp.payload != text.as_bytes() {
        bail!(
            "payload mismatch: sent {} bytes {:02x?}, got {} bytes {:02x?}",
            text.len(),
            text.as_bytes(),
            resp.payload.len(),
            resp.payload
        );
    }

    println!(
        "PING ok: {:?} ({} bytes) seq={} rtt={:?}",
        text,
        text.len(),
        resp.seq,
        rtt
    );

    Ok(())
}

fn cmd_features(link: &mut Link) -> Result<()> {
    let (resp, rtt) = link.transact(CMD_GET_FEATURES, Vec::new())?;
    if resp.payload.len() != 16 {
        bail!(
            "GET_FEATURES: expected 16 bytes, got {}",
            resp.payload.len()
        );
    }

    let features = u64::from_le_bytes(resp.payload[0..8].try_into()?);
    let frame_max = u16::from_le_bytes(resp.payload[8..10].try_into()?);
    let payload_max = u16::from_le_bytes(resp.payload[10..12].try_into()?);
    let gpio = resp.payload[12];
    let adc = resp.payload[13];
    let dac = resp.payload[14];

    println!("features    = {:#018x}", features);
    println!("frame_max   = {}", frame_max);
    println!("payload_max = {}", payload_max);
    println!("gpio={} adc={} dac={}", gpio, adc, dac);
    println!("rtt         = {:?}", rtt);

    Ok(())
}

fn cmd_stats(link: &mut Link) -> Result<()> {
    let (resp, rtt) = link.transact(CMD_GET_STATS, Vec::new())?;

    // New counters may be appended later, so a longer response is fine.
    let expected = STATS_NAMES.len() * 4;
    if resp.payload.len() < expected {
        bail!(
            "GET_STATS: expected at least {} bytes, got {}",
            expected,
            resp.payload.len()
        );
    }

    for (name, chunk) in STATS_NAMES.iter().zip(resp.payload.as_chunks::<4>().0) {
        let value = u32::from_le_bytes(*chunk);
        println!("{:<16} = {}", name, value);
    }
    println!("{:<16} = {:?}", "rtt", rtt);

    Ok(())
}

fn cmd_version(link: &mut Link) -> Result<()> {
    let (resp, rtt) = link.transact(CMD_GET_VERSION, Vec::new())?;

    if resp.payload.len() != 44 {
        bail!("GET_VERSION: expected 44 bytes, got {}", resp.payload.len());
    }

    let proto_major = resp.payload[0];
    let proto_minor = resp.payload[1];
    let image = resp.payload[2];
    let slot = resp.payload[3];
    let major = resp.payload[4];
    let minor = resp.payload[5];

    let fw_patch = u16::from_le_bytes(resp.payload[6..8].try_into()?);
    let boot_id = u32::from_le_bytes(resp.payload[8..12].try_into()?);
    let uptime_ms = u32::from_le_bytes(resp.payload[12..16].try_into()?);

    let reset_cause = resp.payload[16];
    let build_raw = String::from_utf8_lossy(&resp.payload[20..44]);
    let build_id = build_raw.trim_end_matches('\0');

    let image_name = match image {
        0 => "bootloader",
        1 => "app",
        _ => "unknown",
    };

    println!("protocol  = {}.{}", proto_major, proto_minor);
    println!(
        "firmware  = {}.{}.{} ({}, slot {})",
        major, minor, fw_patch, image_name, slot
    );
    println!("build     = {}", build_id);
    println!("uptime    = {:.3} s", uptime_ms as f64 / 1000.0);
    println!("boot_id   = {:#010x}", boot_id);
    println!("reset     = {:#04x}", reset_cause);
    println!("rtt       = {:?}", rtt);
    Ok(())
}

fn cmd_hello(link: &mut Link) -> Result<()> {
    let (resp, rtt) = link.transact(CMD_HELLO, vec![PROTO_MAJOR, PROTO_MINOR, 0, 0])?;
    if resp.payload.len() != HELLO_RESP_LEN {
        bail!("HELLO: expected 8 bytes, got {}", resp.payload.len());
    }
    let proto_major = resp.payload[HELLO_RESP_OFF_PROTO_MAJOR];
    let proto_minor = resp.payload[HELLO_RESP_OFF_PROTO_MINOR];

    let boot_id = u32::from_le_bytes(
        resp.payload[HELLO_RESP_OFF_BOOT_ID..HELLO_RESP_OFF_BOOT_ID + 4].try_into()?,
    );

    if proto_major != PROTO_MAJOR {
        bail!(
            "HELLO: protocol major mismatch: host {}, EC {}",
            PROTO_MAJOR,
            proto_major
        );
    }
    println!(
        "HELLO ok: proto={}.{} boot_id={:#010x} flags={:#04x} rtt={:?}",
        proto_major, proto_minor, boot_id, resp.flags, rtt
    );
    Ok(())
}
fn cmd_gpio_get(link: &mut Link, line: u8) -> Result<()> {
    let mask = 1u32 << line;
    let (resp, rtt) = link.transact(CMD_GPIO_GET, mask.to_le_bytes().to_vec())?;

    if resp.payload.len() != GPIO_GET_RESP_LEN {
        bail!("GPIO_GET: expected 8 bytes, got {}", resp.payload.len());
    }

    let values = u32::from_le_bytes(
        resp.payload[GPIO_GET_RESP_OFF_VALUES..GPIO_GET_RESP_OFF_VALUES + 4].try_into()?,
    );

    let valid = u32::from_le_bytes(
        resp.payload[GPIO_GET_RESP_OFF_MASK..GPIO_GET_RESP_OFF_MASK + 4].try_into()?,
    );

    if valid & mask == 0 {
        bail!("GPIO_GET: line {} does not exist on the EC", line);
    }

    let level = (values >> line) & 1;
    println!("GPIO line {} = {} rtt={:?}", line, level, rtt);
    Ok(())
}

fn cmd_gpio_set(link: &mut Link, line: u8, value: u8) -> Result<()> {
    let mask = 1u32 << line;
    let values = u32::from(value) << line;
    let mut payload = mask.to_le_bytes().to_vec();
    payload.extend_from_slice(&values.to_le_bytes());
    let (_, rtt) = link.transact(CMD_GPIO_SET, payload)?;
    println!("GPIO line {} set to {} rtt={:?}", line, value, rtt);
    Ok(())
}

fn cmd_gpio_config(
    link: &mut Link,
    line: u8,
    dir: Direction,
    pull: Pull,
    open_drain: bool,
    value: u8,
) -> Result<()> {
    let mut config = (pull as u8) << GPIO_CFG_BIAS_SHIFT;
    if dir == Direction::Out {
        config |= GPIO_CFG_OUTPUT;
    }
    if open_drain {
        config |= GPIO_CFG_OPEN_DRAIN;
    }

    let (_, rtt) = link.transact(CMD_GPIO_SET_CONFIG, vec![line, config, value])?;
    println!("GPIO line {} config={:#04x} rtt={:?}", line, config, rtt);

    Ok(())
}
fn cmd_gpio_info(link: &mut Link, line: u8) -> Result<()> {
    let (resp, _) = link.transact(CMD_GPIO_GET_INFO, vec![line])?;
    let p = resp.payload;

    if p.len() != GPIO_GET_INFO_RESP_LEN {
        bail!("GPIO_GET_INFO: expected 20 bytes, got {}", p.len());
    }
    let name = String::from_utf8_lossy(&p[4..20]);

    println!(
        "line {}: {:<6} caps={:#04x} config={:#04x} irq={}",
        p[0],
        name.trim_end_matches('\0'),
        p[1],
        p[2],
        p[3]
    );

    Ok(())
}

fn u32_at(payload: &[u8], off: usize) -> Result<u32> {
    let bytes = payload.get(off..off + 4).context("response too short")?;
    Ok(u32::from_le_bytes(bytes.try_into()?))
}

fn print_irq_status(payload: &[u8]) -> Result<()> {
    println!("events       = {:#04x}", u32_at(payload, 0)?);
    println!("gpio_pending = {:#04x}", u32_at(payload, 4)?);
    println!("event_mask   = {:#04x}", u32_at(payload, 8)?);
    Ok(())
}

fn cmd_gpio_irq(link: &mut Link, line: u8, irq_type: IrqType) -> Result<()> {
    link.transact(CMD_GPIO_IRQ_SET_TYPE, vec![line, irq_type as u8])?;

    let mask = 1u32 << line;
    let enable = if irq_type == IrqType::None { 0 } else { mask };
    let mut payload = mask.to_le_bytes().to_vec();
    payload.extend_from_slice(&enable.to_le_bytes());
    let (resp, _) = link.transact(CMD_GPIO_IRQ_SET_MASK, payload)?;
    println!("enabled lines = {:#04x}", u32_at(&resp.payload, 0)?);

    if enable != 0 {
        let events = EVENT_EC_BOOT | EVENT_GPIO;
        link.transact(CMD_IRQ_SET_MASK, events.to_le_bytes().to_vec())?;
    }
    Ok(())
}

fn cmd_irq(link: &mut Link) -> Result<()> {
    let (resp, _) = link.transact(CMD_IRQ_STATUS, Vec::new())?;
    print_irq_status(&resp.payload)
}

fn cmd_irq_ack(link: &mut Link) -> Result<()> {
    let (status, _) = link.transact(CMD_IRQ_STATUS, Vec::new())?;
    let ack = status.payload.get(0..8).context("response too short")?;
    let (resp, _) = link.transact(CMD_IRQ_ACK, ack.to_vec())?;
    print_irq_status(&resp.payload)
}

fn cmd_listen(link: &mut Link) -> Result<()> {
    link.port.set_timeout(Duration::from_secs(3600))?;
    println!("listening, Ctrl+C to stop");
    loop {
        let frame = link.recv()?;
        if frame.cmd != CMD_EVENT_NOTIFY {
            continue;
        }
        println!("--- event, flags={:#04x}", frame.flags);
        print_irq_status(&frame.payload)?;

        // Ack exactly what was reported; repeat if something new came in.
        let mut status = frame.payload;
        while u32_at(&status, 0)? != 0 {
            let ack = status.get(0..8).context("response too short")?.to_vec();
            status = link.transact(CMD_IRQ_ACK, ack)?.0.payload;
        }
    }
}

fn main() -> Result<()> {
    let cli = Cli::parse();
    let mut link = Link {
        port: open(&cli)?,
        seq: 1,
    };
    match cli.command {
        Command::Ping { text } => cmd_ping(&mut link, &text)?,
        Command::Features => cmd_features(&mut link)?,
        Command::Stats => cmd_stats(&mut link)?,
        Command::Version => cmd_version(&mut link)?,
        Command::Hello => cmd_hello(&mut link)?,
        Command::GpioGet { line } => cmd_gpio_get(&mut link, line)?,
        Command::GpioSet { line, value } => cmd_gpio_set(&mut link, line, value)?,
        Command::GpioConfig {
            line,
            direction,
            pull,
            open_drain,
            value,
        } => cmd_gpio_config(&mut link, line, direction, pull, open_drain, value)?,
        Command::GpioInfo { line } => cmd_gpio_info(&mut link, line)?,
        Command::GpioIrq { line, irq_type } => cmd_gpio_irq(&mut link, line, irq_type)?,
        Command::Irq => cmd_irq(&mut link)?,
        Command::IrqAck => cmd_irq_ack(&mut link)?,
        Command::Listen => cmd_listen(&mut link)?,
    }

    Ok(())
}
