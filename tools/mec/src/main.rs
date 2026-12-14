mod cobs;
mod frame;
use anyhow::{Context, Result, anyhow, bail};
use clap::{Parser, Subcommand};
use serialport::SerialPort;
use std::io::Write;
use std::time::{Duration, Instant};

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

#[derive(Subcommand)]
enum Command {
    /// Send PING and expect the same payload back
    Ping {
        /// Payload text
        #[arg(default_value = "")]
        text: String,
    },
}

fn open(cli: &Cli) -> Result<Box<dyn serialport::SerialPort>> {
    let mut port = serialport::new(&cli.port, cli.baud)
        .timeout(Duration::from_millis(cli.timeout_ms))
        .open()
        .with_context(|| format!("cannot open {}", cli.port))?;
    port.write_all(&[0])?;
    Ok(port)
}

fn send(port: &mut dyn SerialPort, frame: &Frame) -> Result<()> {
    let encoded = frame.encode().map_err(|e| anyhow!("{e:?}"))?;
    let mut buf = cobs::encode(&encoded);
    buf.push(0);
    port.write_all(&buf).map_err(|e| anyhow!("{e:?}"))?;
    Ok(())
}

fn recv(port: &mut dyn SerialPort) -> Result<Frame> {
    let mut buf = [0u8; 1];
    let mut acc = Vec::new();
    loop {
        match port.read_exact(&mut buf) {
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

fn cmd_ping(port: &mut dyn SerialPort, text: &str) -> Result<()> {
    let req = Frame {
        sof: SOF_REQ,
        ver: VERSION,
        cmd: 0x04,
        seq: 1,
        status: 0,
        flags: 0,
        payload: text.as_bytes().to_vec(),
    };

    let t = Instant::now();
    send(port, &req)?;
    let resp = recv(port)?;

    let rtt = t.elapsed();

    if resp.cmd != req.cmd {
        bail!("cmd mismatch: sent {:#04x}, got {:#04x}", req.cmd, resp.cmd);
    }
    if resp.seq != req.seq {
        bail!("seq mismatch: sent {}, got {}", req.seq, resp.seq);
    }
    if resp.status != 0 {
        bail!("EC returned status {:#04x}", resp.status);
    }
    if resp.payload != req.payload {
        bail!(
            "payload mismatch: sent {} bytes {:02x?}, got {} bytes {:02x?}",
            req.payload.len(),
            req.payload,
            resp.payload.len(),
            resp.payload
        );
    }

    println!(
        "PING ok: {:?} ({} bytes) seq={} rtt={:?}",
        text,
        req.payload.len(),
        resp.seq,
        rtt
    );

    Ok(())
}

fn main() -> Result<()> {
    let cli = Cli::parse();
    let mut port = open(&cli)?;
    match cli.command {
        Command::Ping { text } => cmd_ping(port.as_mut(), &text)?,
    }

    Ok(())
}
