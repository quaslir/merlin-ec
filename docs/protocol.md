<!-- SPDX-License-Identifier: MIT -->
# merlin-ec Host ↔ EC Protocol

**Status:** draft r1 (2026-12-13). Protocol version **1.0** (not frozen).
Everything marked **Decision (to confirm)** was chosen on the author's behalf
and needs review. A list of all of them is in
[§16](#16-decisions-to-confirm).

## Contents

1. [Overview](#1-overview)
2. [Conventions](#2-conventions)
3. [SPI physical layer](#3-spi-physical-layer)
4. [SPI transaction model](#4-spi-transaction-model)
5. [Frame format](#5-frame-format)
6. [CRC](#6-crc)
7. [UART transport](#7-uart-transport)
8. [Status codes](#8-status-codes)
9. [Sequence numbers, retries and the replay cache](#9-sequence-numbers-retries-and-the-replay-cache)
10. [IRQ line](#10-irq-line)
11. [Startup handshake and EC reset detection](#11-startup-handshake-and-ec-reset-detection)
12. [Command reference](#12-command-reference)
13. [Timing parameters](#13-timing-parameters)
14. [Versioning and compatibility rules](#14-versioning-and-compatibility-rules)
15. [Test vectors](#15-test-vectors)
16. [Decisions to confirm](#16-decisions-to-confirm)
17. [References](#17-references)

---

## 1. Overview

merlin-ec is an embedded controller (EC): an STM32F303RE (NUCLEO-F303RE,
Kestrel RTOS) attached to a Raspberry Pi 5. The Pi (the **host**) talks to
the EC over **SPI**; the EC exposes GPIO lines with interrupts, a watchdog for
the Pi, ADC and DAC channels, and firmware update. A Linux driver on the Pi
turns these into a `gpiochip` with a nested threaded irqchip, a
`watchdog_device`, IIO devices and a `request_firmware()`-based updater.

```
 Raspberry Pi 5 (host, SPI master)            NUCLEO-F303RE (EC, SPI slave)
 ┌──────────────────────────────┐             ┌──────────────────────────────┐
 │ merlin-ec Linux driver       │  SPI0 CE0   │ SPI2 (PB12-15, AF5) + DMA    │
 │  core / gpio / wdt / iio / fw│◄───────────►│ protocol task, command table │
 │                              │  IRQ line   │                              │
 │  GPIO input (level, low)     │◄────────────│ GPIO output (push-pull)      │
 │  GPIO (open-drain) ──────────│────────────►│ NRST                         │
 │  J2 power button header      │◄────────────│ GPIO open-drain (watchdog)   │
 └──────────────────────────────┘             └──────────────────────────────┘
 Laptop (debug host) ── USB ── ST-LINK VCP ── USART2 (PA2/PA3): same protocol
```

Design goals:

- **Transport-independent frames.** The same frame (header, payload, CRC) is
  carried over SPI and over UART. On UART the frames are COBS-encoded
  (§7). This lets the whole command set be developed and tested from a laptop
  before the Pi exists.
- **The EC never has to react while SCK is running.** All timing-critical
  work happens between transactions (§4). The slave's DMA is always armed with
  a complete, valid frame.
- **Every failure is recoverable by the host**: a bad CRC in either direction,
  a lost request, a lost response, an EC reset in the middle of a command.
- **One outstanding request at a time.** The host serializes commands (a
  mutex in the driver). No pipelining in protocol version 1.

Roles: the host always initiates. The EC can only ask for attention with the
IRQ line (SPI) or with an unsolicited event frame (UART, §7.4).

## 2. Conventions

- "MUST", "SHOULD", "MAY" as in RFC 2119.
- All multi-byte integers are **little-endian** (both the Cortex-M4 and the
  Cortex-A76 are little-endian; no swapping on either side for packed
  structures, but implementations SHOULD still use explicit
  `get_unaligned_le*()`/byte assembly instead of casting buffers to structs).
- `u8`, `u16`, `u32`, `s16`, `s32`: unsigned/signed integers of that width.
- Bit 0 is the least significant bit. Bitfields are given by bit number.
- **Reserved** fields and bits MUST be sent as zero and MUST be ignored on
  receive.
- Offsets in payload tables are from the start of the payload (byte 8 of the
  frame), unless stated otherwise.
- "Request" = host → EC frame. "Response" = EC → host frame. A
  "placeholder" is a response-format frame the EC sends when it has no real
  response yet (§4.4).

## 3. SPI physical layer

| Parameter | Value |
|---|---|
| Host controller | Pi 5 SPI0 (RP1), chip select CE0 (GPIO8) |
| EC peripheral | SPI2 on PB12 (NSS), PB13 (SCK), PB14 (MISO), PB15 (MOSI), AF5 |
| Role | Pi = master, STM32 = slave |
| SPI mode | **Mode 0** (CPOL = 0, CPHA = 0) |
| Bit order | MSB first |
| Word size | 8 bits |
| Chip select | Active low, hardware NSS on the EC (`SSM = 0`) |
| Bring-up SCK | 1 MHz |
| Nominal SCK | **4 MHz** |
| Stretch goal | 8 MHz, only after measuring error counters at that speed |
| Absolute ceiling | f<sub>PCLK1</sub>/2 = 18 MHz (SPI2 is on APB1 = 36 MHz). Not a target |
| Voltage | 3.3 V on both sides, no level shifting |

> **Decision (to confirm) D1: SPI mode 0, 4 MHz nominal.** Mode 0 is what
> ChromeOS EC uses and is the default of most tooling (`spidev_test`, logic
> analyser decoders). The F303 datasheet (DS9118, "SPI characteristics")
> allows the slave up to f<sub>PCLK</sub>/2, but the real limit for a slave
> *transmitter* is the MISO valid time t<sub>v(SO)</sub> plus wiring on
> jumper cables: at 18 MHz half a clock is ~28 ns, which leaves no margin.
> 4 MHz moves a full 256-byte frame in ~0.5 ms, which is plenty for GPIO,
> watchdog and a moderate ADC stream (§12.6). Raise it only with data from
> the error counters (`GET_STATS`) and a logic analyser. The RP1 divides a
> 200 MHz clock by an even divisor, so the actual SCK is the nearest value
> **at or below** `spi-max-frequency`.

Wiring notes:

- Keep the four SPI wires short and run a GND wire next to them
  (architecture.md, "Pin map").
- **NSS setup time.** In mode 0 the slave must have the first MISO bit
  valid before the first SCK edge. The F303 needs t<sub>su(NSS)</sub> ≈
  4·t<sub>PCLK</sub> (~110 ns at 36 MHz). The RP1 controller already leaves
  more than that between CS assertion and the first edge; the host MAY
  additionally set `spi-cs-setup-delay-ns` in the device tree if a logic
  analyser shows otherwise.
- **The EC needs to see NSS edges, not only the SPI peripheral.** NSS rising
  is the "transaction finished" event that drives the whole state machine
  (§4.5). PB12 stays in AF mode; its EXTI line (EXTI12, `EXTI15_10_IRQn`)
  still sees the pin because the input buffer is active in AF mode
  (RM0316, GPIO "alternate function configuration"). EXTI13 is used by the
  user button (PC13); there is no conflict.

## 4. SPI transaction model

### 4.1 The problem

An SPI slave cannot delay the master. When the Pi clocks a byte, the EC must
already have put it in the TX FIFO. The EC also cannot know what to answer
until the request has been fully received, its CRC checked and the command
executed, which takes microseconds (GPIO) to tens of milliseconds (flash
erase).

### 4.2 How ChromeOS EC solves it (and why we do it differently)

`drivers/platform/chrome/cros_ec_spi.c` uses **one** chip-select-asserted
transaction per command:

1. The host clocks out the request. Meanwhile the EC clocks out status
   bytes (`EC_SPI_RECEIVING` 0xf9, `EC_SPI_PROCESSING` 0xfa, …).
2. Without releasing CS, the host keeps reading in chunks of
   `EC_MSG_PREAMBLE_COUNT` (32) bytes, scanning for `EC_SPI_FRAME_START`
   (0xec), until a deadline (`EC_MSG_DEADLINE_MS`, 200 ms). Bytes 0xed
   (past end), 0xfb (bad data), 0xfc (not ready) abort the scan.
3. After the frame start byte, it reads the response header and body.
4. Between transactions the host waits at least
   `EC_SPI_RECOVERY_TIME_NS` (200 µs) so the EC can re-arm its SPI
   hardware. Device-tree properties `google,cros-ec-spi-pre-delay` and
   `google,cros-ec-spi-msg-delay` add delays for slow ECs.

This works, but it requires the EC firmware to **switch what it transmits
in the middle of a transaction** (from "processing" filler to the frame start
and the response) with byte-level timing, while SCK keeps running. On an
F303 with a 4-byte TX FIFO, DMA and an RTOS with non-zero interrupt latency
this is hard to get right and very hard to test.

### 4.3 merlin-ec design: two transactions per command, always-armed buffers

> **Decision (to confirm) D2: two-phase transaction model.** Every command
> uses (at least) two SPI transactions:
>
> 1. a **write transaction**: the host sends the request frame;
> 2. one or more **read transactions**: the host sends zeros and reads the
>    frame the EC has armed. If the EC is still working, that frame is an
>    `IN_PROGRESS` placeholder and the host reads again later.
>
> The EC's RX and TX DMA are **always armed** with full-size buffers. The TX
> buffer always contains a complete, CRC-valid frame (a placeholder or a
> response). The EC only changes what is armed **while NSS is high**.

Why this design:

- The EC never has to make a decision while SCK runs. Everything that is
  timing-critical happens in one place: the NSS-rising-edge handler, with a
  bounded amount of work (§4.5), and the host guarantees a minimum gap
  T<sub>RECOVER</sub> before the next transaction.
- A response stays armed until the next valid request. So a read with a
  corrupted MISO byte is simply **repeated** without re-executing the command.
- The host side is simple: no byte scanning, no preamble, plain
  `spi_write()`/`spi_read()` (or `spi_sync()` with one transfer each).
- Placeholders carry the `flags` byte, so even a "not ready yet" read tells
  the host whether events are pending and whether the EC has rebooted.

Cost: one extra transaction per command (≈ T<sub>RECOVER</sub> + one frame
time). At 4 MHz with a 32-byte read this is ~0.2 ms; measured latency goes
into the README's "kernel driver vs spidev" table.

Rejected alternatives:

| Alternative | Why not |
|---|---|
| cros_ec-style single transaction with preamble scan | Needs byte-accurate mid-transaction TX switching on the EC (see §4.2) |
| Response to request N in the MISO of transaction N+1 (full-duplex pipeline) | Saves a transaction only when the host has the *next* request ready; error recovery has to reason about two commands at once. Can be added in a later minor version as an optimisation |
| Separate "ready" GPIO line from EC to host | One more wire, and the host still needs a timeout path. Polling with placeholders works without it |

### 4.4 Transaction types

A **transaction** is NSS falling edge → N bytes → NSS rising edge. N is
between 1 and `FRAME_MAX` (256). The EC classifies each finished
transaction by what it received on MOSI:

| MOSI byte 0 | Received | EC treats it as |
|---|---|---|
| `0x5A` (request SOF) | complete, valid frame (§5.3) | **request** |
| `0x5A` | invalid (bad version, length, CRC, or fewer bytes than the header announces) | **bad request** → error response (§8) |
| anything else (normally `0x00`) | — | **read**: no request; MOSI ignored |

Rules for the host:

- A write transaction MUST send the request frame starting at byte 0. It MAY
  stop clocking right after the last CRC byte (it does not have to send
  `FRAME_MAX` bytes). It MUST NOT send anything after the CRC except
  `0x00` padding.
- A read transaction MUST send `0x00` on MOSI (in Linux: `tx_buf = NULL`).
  The host MAY clock fewer than `FRAME_MAX` bytes if it knows the maximum
  response size of the command (header + payload + CRC). If the decoded
  `len` shows the response did not fit, the host simply repeats the read
  with `FRAME_MAX` bytes; the response is still armed.
- The MISO data of a write transaction is whatever was armed before it (a
  placeholder or the previous response). The host MAY parse it for the
  `flags` byte; it MUST NOT treat it as the response to the request it is
  sending.
- Between the end of one transaction (NSS high) and the start of the next
  (NSS low) the host MUST wait at least **T<sub>RECOVER</sub>** (§13).

### 4.5 EC state machine (SPI)

The EC keeps one **armed frame** in its TX buffer at all times. It is one of:

| Armed frame | `cmd` | `seq` | `status` | Meaning |
|---|---|---|---|---|
| IDLE placeholder | 0x00 | 0 or last `seq` | `NO_REQUEST` | Nothing pending: EC just booted, or the last request was lost |
| IN_PROGRESS placeholder | request `cmd` | request `seq` | `IN_PROGRESS` | Request accepted, handler not finished |
| Response | request `cmd` | request `seq` | result | Final answer, stays armed until the next valid request |
| Error response | received `cmd` (best effort) | received `seq` (best effort) | `BAD_CRC` / `BAD_FRAME` | Last request transaction was garbled |

Events and actions:

**E1. NSS rising edge** (end of any transaction). In the interrupt handler,
bounded work only:

1. Stop RX and TX DMA. Read how many bytes were received (DMA counter).
2. Classify the transaction (§4.4).
3. Decide the next armed frame:
   - **read** → re-arm the **same** frame from its first byte (refresh its
     `flags` byte and CRC if a flag changed).
   - **request** that matches the replay cache (§9.3) → arm the cached
     response, with flag `CACHED`.
   - **request** while a handler is still running for an earlier request →
     drop it, count it in `rx_dropped_busy`, keep the current
     IN_PROGRESS placeholder (which carries the *old* `seq`).
   - **request** otherwise → arm an IN_PROGRESS placeholder and hand the
     request to the protocol task (queue/notification).
   - **bad request** → arm an error response (`BAD_CRC` or `BAD_FRAME`).
4. **Reset the SPI peripheral's TX path before re-arming.** A transaction
   that ended early leaves stale bytes in the 4-byte TX FIFO and a
   half-consumed DMA. On the F303 the reliable way to flush the FIFO is to
   disable SPI2 and pulse its reset bit in `RCC_APB1RSTR`, then reconfigure
   it (RM0316, SPI "disabling the SPI" and "data packing" sections). Then
   re-arm RX DMA for `FRAME_MAX` bytes and TX DMA with the new frame, and
   enable SPI2 so the first TX bytes are preloaded into the FIFO.
5. Record the time of this edge (for the late-re-arm counter).

**E2. Handler finished** (protocol task). Store the response in the replay
cache. If NSS is high, arm it now (in a critical section with the NSS
handler); if NSS is low, mark it pending and let E1 arm it.

**E3. Event flag changed** (an `events` bit set or cleared, §10). Update the
IRQ line immediately. The `flags.EVT` bit in the armed frame is refreshed on
the next E1, not in the middle of a transaction.

**E4. RX DMA transfer complete** (`FRAME_MAX` bytes received before NSS
rose). Ignore; wait for E1. Bytes beyond `FRAME_MAX` in the same
transaction are discarded and the transaction is a bad request if it
started with `0x5A`.

If the host violates T<sub>RECOVER</sub> and starts a transaction before
step 4 finished, the host reads garbage (CRC error) and the EC may miss the
request. Both are recovered by the host's retry rules (§9). The EC counts
these in `tx_rearm_late`.

> **Note on flash operations.** The F303 has one flash bank. While a page is
> erased or programmed, any code fetch from flash stalls the CPU, including
> the NSS interrupt. During `FW_*` commands the EC therefore cannot re-arm in
> time, and the host sees garbled reads. Two complementary mitigations: (a)
> the host waits the command's documented minimum latency before the first
> read (§12.8); (b) the EC SHOULD place the NSS handler, the DMA re-arm code
> and the vector table it uses in RAM (CCM SRAM can execute code on the F303).

### 4.6 Host procedure for one command (SPI)

Inputs: `cmd`, request payload, per-command deadline (default
T<sub>DEADLINE</sub>) and minimum latency (default 0).

1. Take the transport mutex. Allocate the next `seq` (§9.1).
2. **Write transaction** with the request frame.
3. Wait max(T<sub>RECOVER</sub>, command minimum latency).
4. **Read transaction.**
5. Validate the frame (§5.3). If invalid: count `rx_bad_crc`/`rx_bad_frame`,
   wait T<sub>RECOVER</sub>, go to 4. After `READ_RETRIES` (3)
   consecutive invalid reads, go to step 10 (resend).
6. If `flags.FRESH` is set and the host had completed the handshake:
   the EC has rebooted. Finish this command as described in §11.3.
7. If `status = IN_PROGRESS` and `seq` matches: wait (backoff starting at
   T<sub>POLL_MIN</sub>, doubling up to T<sub>POLL_MAX</sub>), then go to 4.
   If the deadline has passed, go to 10.
8. If `status` is `BAD_CRC` or `BAD_FRAME` (regardless of `seq`): the request
   was corrupted. Go to 10.
9. If `status = NO_REQUEST`, or `seq`/`cmd` do not match: the request was
   lost or dropped. Go to 10. Otherwise this is **the response**: release
   the mutex and return `status` (mapped to an errno, §8) and the payload.
10. **Resend**: if fewer than `RESENDS` (2) resends were done, wait
    T<sub>RECOVER</sub> and go to 2 **with the same `seq`** and an identical
    request (so the replay cache can recognise it). Otherwise give up:
    return `-ETIMEDOUT` (deadline) or `-EIO` (everything else), increment
    the failure counter, release the mutex.

After `LINK_FAIL_LIMIT` (5) consecutive failed commands the host declares the
link down and runs the handshake (§11) before accepting new commands.

> **Decision (to confirm) D3: retry budget.** 3 re-reads per read phase,
> 2 resends per command, link declared down after 5 consecutive failed
> commands. All three are host-side constants and SHOULD be module
> parameters or debugfs knobs so fault-injection tests can vary them.

## 5. Frame format

### 5.1 Layout

Requests and responses have the same layout.

| Offset | Size | Field | Request | Response |
|---|---|---|---|---|
| 0 | 1 | `sof` | `0x5A` | `0xA5` |
| 1 | 1 | `ver` | Protocol major version (1) | Protocol major version (1) |
| 2 | 1 | `cmd` | Command ID (§12) | Echo of the request `cmd`; 0x00 in IDLE placeholders |
| 3 | 1 | `seq` | Sequence number (§9) | Echo of the request `seq` |
| 4 | 1 | `status` | Reserved, 0 | Status code (§8) |
| 5 | 1 | `flags` | Request flags (§5.2) | Response flags (§5.2) |
| 6 | 2 | `len` | Payload length L, 0 … `PAYLOAD_MAX` | same |
| 8 | L | `payload` | Command-specific | Command-specific |
| 8 + L | 4 | `crc` | CRC-32 of bytes 0 … 7 + L (§6) | same |
| 12 + L | … | padding | `0x00`, not covered by CRC, MAY be omitted | `0x00`, not covered by CRC |

Sizes:

| Constant | Value |
|---|---|
| `HDR_SIZE` | 8 |
| `CRC_SIZE` | 4 |
| `FRAME_MAX` | **256** |
| `PAYLOAD_MAX` | `FRAME_MAX − HDR_SIZE − CRC_SIZE` = **244** |

> **Decision (to confirm) D4: fixed 256-byte maximum frame, 8-byte header,
> 1-byte command and sequence numbers.** 256 bytes keeps the EC's buffers
> small (RX + TX + replay cache ≈ 0.8 KB) and a full frame at 4 MHz takes
> ~0.5 ms. 244 bytes of payload fit 112 ADC samples per read (§12.6) and
> 240 bytes of firmware per `FW_WRITE`. A 1-byte command ID gives 255
> commands, grouped by the high nibble (§12.1). `FRAME_MAX` is fixed per
> protocol major version; it is also reported by `GET_FEATURES` for
> diagnostics.

Distinct start bytes for each direction (`0x5A`/`0xA5`) make several faults
visible immediately: a stuck MISO line reads `0x00` or `0xFF`, a host reading
its own echo (loopback wiring mistake) sees `0x5A`, and a bit shift turns the
start byte into something else.

### 5.2 Flags

Response flags (EC → host):

| Bit | Name | Meaning |
|---|---|---|
| 0 | `EVT` | At least one enabled event is pending (`events & event_mask ≠ 0`, §10). Mirrors the IRQ line. Lets the host work without an IRQ line (polling mode) |
| 1 | `FRESH` | The EC has booted and no successful `HELLO` has happened since. Primary EC-reset detector (§11) |
| 2 | `BOOTLOADER` | The running image is the bootloader; only core and `FW_*` commands are available |
| 3 | `ASYNC` | Unsolicited frame (UART only, §7.4). Never set on SPI |
| 4 | `CACHED` | This response was replayed from the replay cache (§9.3), the command was not executed again. Informational |
| 5–7 | — | Reserved |

Request flags (host → EC):

| Bit | Name | Meaning |
|---|---|---|
| 0 | `RETRY` | This request is a resend (§4.6 step 10). Informational, for EC statistics only. It MUST NOT be included in the replay-cache comparison |
| 1–7 | — | Reserved |

Note: because `RETRY` changes a header byte, it changes the request CRC.
The replay cache (§9.3) therefore compares `cmd`, `seq`, `len` and payload,
not the CRC.

### 5.3 Validation

A receiver accepts a frame only if all of these hold, in this order:

1. `sof` is the expected value for the direction.
2. `ver` equals the receiver's protocol major version.
3. `len ≤ PAYLOAD_MAX`.
4. At least `12 + len` bytes were received.
5. The CRC matches.

The EC answers a request that fails 2–4 with `BAD_FRAME` and one that fails
5 with `BAD_CRC`. A request that fails 1 is not a request (§4.4). The host
treats any failure as "invalid read" (§4.6 step 5).

Command-level checks (known `cmd`, payload length for that command, field
ranges) happen after frame validation and produce `INVALID_COMMAND`,
`INVALID_LENGTH`, `INVALID_PARAM` (§8).

## 6. CRC

> **Decision (to confirm) D5: CRC-32/ISO-HDLC** (the "zlib"/Ethernet CRC-32).

| Parameter | Value |
|---|---|
| Polynomial | `0x04C11DB7` |
| Initial value | `0xFFFFFFFF` |
| Input reflected | yes (per byte) |
| Output reflected | yes |
| Final XOR | `0xFFFFFFFF` |
| Check value (`"123456789"`) | `0xCBF43926` |
| Coverage | frame bytes 0 … 7 + `len` (header and payload) |
| Stored as | `u32`, little-endian, right after the payload |

Why CRC-32 and not CRC-16/CCITT:

- The **F303 CRC unit** (RM0316, "Cyclic redundancy check calculation unit")
  has a programmable polynomial and size (7/8/16/32 bit), but its reset
  values are exactly this polynomial and initial value. Configuration for
  this CRC: `POLYSIZE = 32-bit`, `REV_IN = by byte`, `REV_OUT = 1`,
  `CRC_INIT = 0xFFFFFFFF`, feed bytes with 8-bit writes to `CRC_DR`, XOR the
  result with `0xFFFFFFFF` in software.
- **The same CRC is used for firmware images** (`FW_BEGIN` carries the CRC-32
  of the whole image), so the EC and the bootloader need only one CRC
  configuration.
- **Every host tool already has it**: Linux `crc32_le()` (seed `~0`, invert the
  result) in `<linux/crc32.h>`, Python `zlib.crc32()`, `binascii.crc32()`.
- The 2 extra bytes per frame are irrelevant at 256-byte frames, and CRC-32
  detects all burst errors up to 32 bits.

Why not the SPI peripheral's own hardware CRC (`CRCEN` in `SPI_CR1`): it
needs the transfer length known in advance, adds a CRC phase that complicates
early-terminated transactions, and does not exist on the UART path. The
protocol CRC must be transport-independent.

Implementation notes:

- The CRC unit is shared hardware. If more than one task can use it (protocol
  task, firmware verification), access must be serialized. Alternatively the
  protocol layer uses a table-driven software CRC, which also makes the
  host-side unit tests (Stage 2) run the exact same code. Either is
  conformant.
- The EC's NSS handler (§4.5) does **not** need to compute the request CRC:
  it can hand the raw bytes to the protocol task and arm IN_PROGRESS
  unconditionally, then let the task replace it with `BAD_CRC`. This keeps
  the interrupt short. The replay-cache check then also moves to the task.
  Both variants are conformant as long as the armed-frame rules hold.

## 7. UART transport

Used for development from a laptop (ST-LINK V2-1 virtual COM port) and for
fault-injection tests. Same frames, same commands, same status codes.

### 7.1 Physical

| Parameter | Value |
|---|---|
| EC peripheral | USART2, PA2 (TX) / PA3 (RX), ST-LINK VCP |
| Format | 8N1, no flow control |
| Baud rate | **115200** |

> **Decision (to confirm) D6: 115200 baud.** Works with every terminal and
> the ST-LINK VCP without surprises. ADC streaming over UART is then limited
> to roughly 5 kS/s of 16-bit samples, which is enough for testing. A later
> minor version MAY add a `UART_SET_BAUD` command.

### 7.2 Framing: COBS

> **Decision (to confirm) D7: COBS** (Consistent Overhead Byte Stuffing)
> with `0x00` as the frame delimiter.

Each frame (bytes 0 … 11 + `len`, **no padding**) is COBS-encoded and
followed by one `0x00` byte. Rationale against SLIP: COBS has a fixed worst-case
overhead (1 byte per 254, so a 256-byte frame is at most 258 bytes + delimiter)
and the delimiter is a value that never appears inside an encoded frame, so
resynchronisation after garbage is just "skip to the next `0x00`". SLIP's
escaping can double the size and needs two special values.

Rules:

- A sender SHOULD also send a `0x00` **before** its first frame after opening
  the port or after boot, to terminate any partial garbage in the receiver.
- A receiver collects bytes until `0x00`, decodes, and then validates the
  frame (§5.3). Empty chunks (two `0x00` in a row) are ignored. A chunk longer
  than 259 bytes before a `0x00` is discarded entirely (count as
  `rx_bad_frame`) and the receiver waits for the next delimiter.
- Decoding errors (a COBS code byte pointing past the end) are `BAD_FRAME`.

### 7.3 Request/response on UART

UART is full-duplex and the EC can transmit whenever it wants, so the
placeholder mechanism of §4 is not used:

- The host sends a request and waits for **the** response (matching `seq` and
  `cmd`) up to the command's deadline. There are no `IN_PROGRESS` or
  `NO_REQUEST` frames on UART.
- On a bad request the EC sends a `BAD_CRC`/`BAD_FRAME` response with
  `seq` and `cmd` taken from the received header, best effort.
- Retry rules: on timeout or `BAD_*` the host resends with the same `seq`
  (§9); the replay cache works the same as on SPI.
- Responses with a `seq` the host is not waiting for are discarded.

### 7.4 Events on UART

There is no IRQ line to the laptop. Instead, whenever the IRQ line **would
go from inactive to active** (§10), the EC sends an unsolicited frame:

| Field | Value |
|---|---|
| `cmd` | `EVENT_NOTIFY` (0x2F) |
| `seq` | 0 |
| `status` | `OK` |
| `flags` | `ASYNC` (+ `EVT`, `FRESH` as usual) |
| payload | Same layout as the `IRQ_STATUS` response (§12.4) |

The host MUST NOT answer it. It reacts exactly like to an IRQ: send
`IRQ_STATUS`/`IRQ_ACK`. An `EVENT_NOTIFY` may arrive between a request and
its response; the host must accept it there. The EC also sends one at boot
(the `EC_BOOT` event).

### 7.5 Both transports at once

> **Decision (to confirm) D8:** the EC accepts requests on SPI and UART at
> the same time. Each transport has its own armed frame, replay cache and
> statistics; one protocol task executes commands from both in arrival order.
> Shared state (GPIO configuration, event mask, watchdog) is global.
> The laptop host is for debugging, so the two hosts are expected to stay out
> of each other's way; the protocol does not arbitrate.

Debug text output (`printf`) MUST NOT be sent on USART2 while it carries the
protocol. Use SWO/ITM, semihosting or a different USART for logs, or the
`GET_STATS` command.

## 8. Status codes

The `status` byte of a response.

| Code | Name | Meaning | Host action | Linux errno |
|---|---|---|---|---|
| 0x00 | `OK` | Success | — | 0 |
| 0x01 | `IN_PROGRESS` | Placeholder: request accepted, still running (SPI only) | Poll again | — |
| 0x02 | `NO_REQUEST` | Placeholder: EC has no request to answer (SPI only) | Resend | — |
| 0x03 | `BAD_CRC` | Request CRC mismatch | Resend | `-EIO` after retries |
| 0x04 | `BAD_FRAME` | Request header invalid: `ver`, `len`, truncated, COBS error | Resend | `-EIO` after retries |
| 0x05 | `INVALID_COMMAND` | Unknown `cmd`, or not available in this image (bootloader/app) | Do not retry | `-EOPNOTSUPP` |
| 0x06 | `INVALID_LENGTH` | Payload length wrong for this command | Do not retry (host bug) | `-EINVAL` |
| 0x07 | `INVALID_PARAM` | A field is out of range | Do not retry | `-EINVAL` |
| 0x08 | `UNSUPPORTED` | Valid command, but this feature/line/channel/option isn't supported | Do not retry | `-EOPNOTSUPP` |
| 0x09 | `BUSY` | Resource busy (stream running, flash in use) | Caller decides | `-EBUSY` |
| 0x0A | `NOT_PERMITTED` | Wrong state (e.g. `FW_WRITE` without `FW_BEGIN`, `HELLO` major mismatch) | Do not retry | `-EPERM` |
| 0x0B | `TIMEOUT` | EC-internal timeout (peripheral did not respond) | Caller decides | `-ETIMEDOUT` |
| 0x0C | `OVERFLOW` | Data lost or buffer full | Caller decides | `-EOVERFLOW` |
| 0x0D | `HW_ERROR` | Peripheral or flash error | Do not retry | `-EIO` |
| 0x0E | `INTERNAL` | EC bug (assertion, unexpected state) | Do not retry | `-EIO` |
| 0x0F–0x7F | — | Reserved for future generic codes | Treat as `INTERNAL` | `-EIO` |
| 0x80–0xFF | — | Command-specific codes, defined per command | Per command | Per command |

A response with `status ≠ OK` has `len = 0` unless the command says
otherwise.

## 9. Sequence numbers, retries and the replay cache

### 9.1 Sequence numbers

- `seq` is chosen by the host, per transport. It increments by one for every
  **new** request and wraps from 255 to **1**. The value 0 is reserved for
  EC-originated frames (IDLE placeholders, `EVENT_NOTIFY`).
- A resend of the same request reuses the same `seq` (and the identical
  payload).
- The host's counter survives EC resets. The EC does not require any
  particular starting value and does not check that `seq` increments; it
  only uses `seq` for matching and for the replay cache.

### 9.2 Matching

A response belongs to a request if `seq` and `cmd` both match. With only one
outstanding request and `seq` wrapping at 255, a stale response from 255
commands ago cannot be confused with the current one within a deadline.

### 9.3 Replay cache (exactly-once execution for resends)

Some commands are not idempotent: `IRQ_ACK`, `FW_WRITE`, `WDT_PING`
(harmless), `ADC_STREAM_READ` (consumes a block). If a response is lost and the
host resends, the command must not run twice.

The EC keeps, per transport, the **last completed request** (`cmd`, `seq`,
`len`, payload) and its response. When a new valid request arrives:

- if `cmd`, `seq`, `len` and payload are identical to the cached request, the
  EC does **not** execute it; it re-sends the cached response with
  `flags.CACHED` set;
- otherwise it executes it and replaces the cache when done.

The cache is lost on EC reset (it lives in RAM). The host detects the reset
through `FRESH` (§11) and must assume that a command in flight at that moment
may or may not have executed.

> **Decision (to confirm) D9:** a one-entry replay cache comparing the
> whole request instead of a per-command "idempotent" flag. Simple, works for
> every command, and costs one 256-byte buffer per transport. It assumes the
> host never sends two *different* requests with the same `seq` back to back,
> which §9.1 guarantees.

### 9.4 Retry summary

| What the host sees | Re-read | Resend (same `seq`) | Notes |
|---|---|---|---|
| Invalid frame on read (CRC, SOF, `ver`, `len`) | yes, up to 3 | then yes | SPI only; UART just waits for the next frame |
| `IN_PROGRESS`, same `seq` | yes, with backoff | after deadline | |
| `NO_REQUEST` | — | yes | Request lost or EC rebooted |
| `seq`/`cmd` mismatch | — | yes | Request dropped (EC busy) or lost |
| `BAD_CRC`, `BAD_FRAME` | — | yes | |
| No response (UART) | — | yes, after deadline | |
| Any other `status` | — | no | Final answer |

## 10. IRQ line

### 10.1 Electrical

| Parameter | Value |
|---|---|
| Direction | EC output → Pi GPIO input |
| Polarity | **Active low** |
| Trigger type (host) | **Level low** (`IRQ_TYPE_LEVEL_LOW`) |
| EC drive | Push-pull while the application runs |
| Bias | Pull-up on the Pi side (`bias-pull-up` in the DT pinctrl) |
| Pins | TBD (architecture.md "Pin map"): one free EC GPIO, one free Pi GPIO |

> **Decision (to confirm) D10: active-low, level-triggered.**
> *Level*, not edge: if the host misses an edge (handler busy, IRQ disabled
> during probe), a level line stays asserted until the cause is acknowledged,
> so no event can be lost. With `IRQF_ONESHOT` the threaded handler runs with
> the line masked, which is exactly what a slow SPI-attached interrupt
> controller needs. *Active low* with a host-side pull-up: while the EC is in
> reset or in the bootloader its pins are inputs (high-Z), and the pull-up
> keeps the line **inactive**, so an EC reset does not cause an interrupt
> storm. (The `EC_BOOT` event announces the reset properly once the
> application runs.) Check that the RP1 GPIO controller supports level
> interrupts on the chosen pin; if not, use falling-edge and the "loop until
> zero" rule of §10.3.

### 10.2 Events and the event mask

The EC has a 32-bit `events` register and a 32-bit `event_mask`.

| Bit | Event | Set when | Cleared by |
|---|---|---|---|
| 0 | `EC_BOOT` | EC application started | `HELLO` or `IRQ_ACK` |
| 1 | `GPIO` | Any bit in `gpio_pending` is set (summary bit) | Automatically when `gpio_pending` becomes 0 |
| 2 | `ADC_DATA` | ADC stream has ≥ `threshold` unread blocks (§12.6) | Automatically when below threshold |
| 3 | `ADC_OVERRUN` | ADC stream dropped a block | `IRQ_ACK` |
| 4 | `WDT_PRETIMEOUT` | Watchdog pretimeout reached (§12.5) | `IRQ_ACK` |
| 5 | `FW_DONE` | A long firmware operation finished (reserved for an async FW design) | `IRQ_ACK` |
| 6 | `ERROR` | EC recorded an internal error (see `GET_STATS`) | `IRQ_ACK` |
| 7–31 | — | Reserved | — |

The IRQ line is **asserted iff `(events & event_mask) ≠ 0`**. `flags.EVT`
in every response has the same value.

`event_mask` after EC boot: only `EC_BOOT` (bit 0) is enabled. `EC_BOOT`
cannot be masked (writes to bit 0 of the mask are ignored). The host enables
other bits with `IRQ_SET_MASK` after the handshake.

GPIO interrupts have a second level: per-line `gpio_pending` bits (§12.3).
A line only sets its pending bit if its interrupt is unmasked
(`GPIO_IRQ_SET_MASK`) and configured (`GPIO_IRQ_SET_TYPE`).

### 10.3 Host interrupt handling

In the threaded handler (process context, SPI access allowed):

1. `IRQ_STATUS` → `events`, `gpio_pending`.
2. For each set bit in `gpio_pending`: `handle_nested_irq()` on the mapped
   Linux IRQ. Other events: wake the IIO buffer, call the watchdog pretimeout
   notifier, schedule reset handling, …
3. `IRQ_ACK` with exactly the bits handled. The response to `IRQ_ACK`
   contains the **new** status (same layout as `IRQ_STATUS`).
4. If the new status still has bits set, go to 2 with them (bounded, e.g. 8
   rounds, then return and let the level line re-trigger).

EC guarantees:

- `IRQ_ACK` clears only the bits named in the request (write-1-to-clear).
  Events that arrive between `IRQ_STATUS` and `IRQ_ACK` stay pending and keep
  the line asserted. No event can be lost by this race.
- The EC updates the IRQ line **before** it arms the `IRQ_ACK` response.
  So when the host has the `IRQ_ACK` response in hand and returns from its
  handler, the line already shows the new state, and the unmask after
  `IRQF_ONESHOT` does not cause a spurious second interrupt.

### 10.4 Polling mode

If the device tree has no `interrupts` property, the host MAY poll: any
response with `flags.EVT = 1` (or a periodic `IRQ_STATUS`) triggers the same
handler. This is useful for the first SPI bring-up and for UART.

## 11. Startup handshake and EC reset detection

### 11.1 EC side at boot

1. Initialise SPI2 and USART2; arm the **IDLE placeholder** with
   `flags = FRESH | EVT`, `cmd = 0`, `seq = 0`, `status = NO_REQUEST`.
2. Set `events.EC_BOOT`; assert the IRQ line.
3. On UART, send `0x00` and an `EVENT_NOTIFY` frame.
4. Accept all commands. `FRESH` stays set in every response until a
   successful `HELLO`.

The time from NRST release to step 1 must be at most T<sub>BOOT</sub>
(§13), including the bootloader's own checks.

### 11.2 Host handshake

Run at probe, after the host resets the EC through NRST, and after a reset is
detected:

1. **Wait for life.** Read transactions every 10 ms until a valid frame with
   SOF `0xA5` arrives, at most T<sub>BOOT</sub> + 1 s. No valid frame → the EC
   is absent or dead; the host MAY pulse NRST once (≥ 1 ms low, open-drain)
   and try again, then fail probe with `-ENODEV`.
2. **`GET_VERSION`.** If `proto_major ≠ 1` → refuse (`-ENODEV`, log both
   versions). If `image = BOOTLOADER` → enter firmware-recovery mode: only
   `FW_*` is used, no other subsystems are registered.
3. **`HELLO`** with the host's protocol version. On `OK` the EC clears
   `FRESH` and `EC_BOOT` and the response carries the EC's `boot_id`.
4. **`GET_FEATURES`**: decides which subsystems to register (GPIO, IRQ, WDT,
   ADC, DAC, FW) and their sizes.
5. Configure: GPIO directions, IRQ types and masks, watchdog state (§12.5),
   then `IRQ_SET_MASK`.
6. `IRQ_STATUS` + `IRQ_ACK` once to drop anything stale, then enable the
   Linux IRQ.

### 11.3 Detecting an EC reset during operation

The EC can reset because the Pi pulsed NRST, because of a brown-out or its
own watchdog, or because of a firmware update. The host detects this by any
of:

1. **`flags.FRESH = 1`** in any frame after a successful handshake
   (primary, works on every transaction, also on placeholders and on the MISO
   side of write transactions).
2. The `EC_BOOT` event (IRQ line / `EVENT_NOTIFY`).
3. A different `boot_id` in `GET_VERSION`/`HELLO`.
4. `NO_REQUEST` replies to requests that were just sent (weak signal).

On detection the host:

1. Fails the command in flight with `-EAGAIN` internally and does **not**
   retry it automatically if it is non-idempotent (`FW_WRITE`, `IRQ_ACK`);
   idempotent commands MAY be retried after step 3.
2. Increments the `ec_resets` counter (debugfs).
3. Runs §11.2 steps 2–6, **restoring** the state the host had configured
   (GPIO outputs and directions, IRQ types/masks, watchdog if it was running,
   ADC stream if it was running). The EC keeps no configuration across reset
   in protocol version 1.

> **Decision (to confirm) D11: the EC starts with everything disabled and
> the host restores state.** No configuration is kept in flash or backup
> registers. Simpler and always consistent; the cost is a short window after an
> EC reset in which outputs are at their defaults and the watchdog is not
> running.

`boot_id` (u32): a counter kept in an RTC backup register (`RTC_BKP0R`),
incremented at every boot. It survives NRST and software resets but restarts
at 1 after power-on. It is informational; `FRESH` is the reliable detector.

## 12. Command reference

### 12.1 Command map

| Range | Group |
|---|---|
| 0x00 | Reserved (IDLE placeholder `cmd`; never a valid request) |
| 0x01–0x0F | Core |
| 0x10–0x1F | GPIO |
| 0x20–0x2F | IRQ / events |
| 0x30–0x3F | Watchdog |
| 0x40–0x4F | ADC |
| 0x50–0x5F | DAC |
| 0x60–0x6F | Firmware update |
| 0x70–0xEF | Reserved |
| 0xF0–0xFF | Debug / development, not for production drivers |

| ID | Name | Spec level | Available in bootloader |
|---|---|---|---|
| 0x01 | `GET_VERSION` | full | yes |
| 0x02 | `HELLO` | full | yes |
| 0x03 | `GET_FEATURES` | full | yes |
| 0x04 | `PING` | full | yes |
| 0x05 | `GET_STATS` | outline | yes |
| 0x10 | `GPIO_GET_INFO` | full | no |
| 0x11 | `GPIO_SET_CONFIG` | full | no |
| 0x12 | `GPIO_GET` | full | no |
| 0x13 | `GPIO_SET` | full | no |
| 0x14 | `GPIO_IRQ_SET_TYPE` | full | no |
| 0x15 | `GPIO_IRQ_SET_MASK` | full | no |
| 0x20 | `IRQ_STATUS` | full | no |
| 0x21 | `IRQ_ACK` | full | no |
| 0x22 | `IRQ_SET_MASK` | full | no |
| 0x2F | `EVENT_NOTIFY` | full (EC → host, UART only) | no |
| 0x30–0x34 | `WDT_*` | outline | no |
| 0x40–0x45 | `ADC_*` | outline | no |
| 0x50–0x54 | `DAC_*` | outline | no |
| 0x60–0x66 | `FW_*` | outline | yes |

Each command below lists: request payload, response payload (for
`status = OK`), possible statuses besides the generic ones (`BAD_*`,
`INVALID_COMMAND`, `INVALID_LENGTH`), and timing. Every command MUST reject a
request whose `len` is not exactly the documented request length (or not in
the documented range) with `INVALID_LENGTH`.

### 12.2 Core commands

#### 0x01 `GET_VERSION`

Request: empty (`len = 0`).

Response (`len = 44`):

| Off | Size | Field | Description |
|---|---|---|---|
| 0 | 1 | `proto_major` | 1 |
| 1 | 1 | `proto_minor` | 0 for this document |
| 2 | 1 | `image` | 0 = bootloader, 1 = application |
| 3 | 1 | `slot` | Flash slot the image runs from (0 if no A/B scheme) |
| 4 | 1 | `fw_major` | Firmware version, semantic versioning |
| 5 | 1 | `fw_minor` | |
| 6 | 2 | `fw_patch` | |
| 8 | 4 | `boot_id` | §11.3 |
| 12 | 4 | `uptime_ms` | Milliseconds since boot (wraps after ~49 days) |
| 16 | 1 | `reset_cause` | Bitmap from `RCC_CSR` at boot: bit0 POR/BOR, bit1 NRST pin, bit2 software, bit3 IWDG, bit4 WWDG, bit5 low-power, bit6 option-byte load |
| 17 | 3 | reserved | |
| 20 | 24 | `build_id` | ASCII, NUL-padded, e.g. output of `git describe --dirty`, truncated |

Allowed in any state. Does not clear `FRESH`. Latency: immediate.

#### 0x02 `HELLO`

Request (`len = 4`):

| Off | Size | Field | Description |
|---|---|---|---|
| 0 | 1 | `host_major` | Host's protocol major version |
| 1 | 1 | `host_minor` | Host's protocol minor version |
| 2 | 2 | `host_flags` | Reserved, 0 |

Response (`len = 8`):

| Off | Size | Field | Description |
|---|---|---|---|
| 0 | 1 | `proto_major` | EC's |
| 1 | 1 | `proto_minor` | EC's |
| 2 | 2 | reserved | |
| 4 | 4 | `boot_id` | |

Effect on `OK`: clears `FRESH` and the `EC_BOOT` event. If `host_major ≠
proto_major`, status `NOT_PERMITTED` and nothing changes. The EC MAY use
`host_minor` to keep behaviour compatible with an older host (§14). A
`HELLO` when `FRESH` is already clear is allowed and returns `OK`.

#### 0x03 `GET_FEATURES`

Request: empty.

Response (`len = 16`):

| Off | Size | Field | Description |
|---|---|---|---|
| 0 | 8 | `features` | u64 bitmap, see below |
| 8 | 2 | `frame_max` | 256 |
| 10 | 2 | `payload_max` | 244 |
| 12 | 1 | `gpio_lines` | Number of GPIO lines (0–32) |
| 13 | 1 | `adc_channels` | Number of ADC channels |
| 14 | 1 | `dac_channels` | Number of DAC channels |
| 15 | 1 | reserved | |

Feature bits:

| Bit | Feature |
|---|---|
| 0 | `GPIO` (0x10–0x13) |
| 1 | `GPIO_IRQ` (0x14–0x15, `GPIO` event) |
| 2 | `IRQ_LINE` (IRQ line is wired and driven) |
| 3 | `WDT` |
| 4 | `WDT_PRETIMEOUT` |
| 5 | `ADC` (single reads) |
| 6 | `ADC_STREAM` |
| 7 | `DAC` |
| 8 | `DAC_WAVE` |
| 9 | `FW_UPDATE` |
| 10 | `STATS` |
| 11–63 | Reserved |

#### 0x04 `PING`

Request: 0 … 244 bytes, arbitrary. Response: the same bytes. For link tests,
fault injection and latency/throughput measurements (the README's "driver vs
spidev" table).

#### 0x05 `GET_STATS` (outline)

Request: empty. Response: a list of `u32` counters since boot, at least:
`rx_frames`, `rx_bad_crc`, `rx_bad_frame`, `rx_dropped_busy`,
`cache_replays`, `tx_rearm_late`, `uart_rx_overrun`, `adc_overruns`,
`errors`. Order and exact list TBD; new counters are appended (§14). Exposed
by the driver in debugfs next to the host-side counters.

### 12.3 GPIO

The EC exposes up to 32 **logical lines** numbered 0 … `gpio_lines − 1`. A
table in the firmware maps each logical line to a physical pin. The host
never sees port/pin numbers, only line numbers and names.

> **Decision (to confirm) D12: initial line map.**
>
> | Line | Pin | Name | Default | Notes |
> |---|---|---|---|---|
> | 0 | PA5 | `LD2` | output, low | User LED |
> | 1 | PC13 | `B1` | input, no bias | User button, active low on the board, IRQ capable |
> | 2… | TBD | `EXP0`… | input | Free header pins, chosen when wiring (architecture.md) |
>
> Pins used by the protocol itself (SPI2, USART2, IRQ line, power-button
> output, DAC, ADC, SWD) are never exposed as lines. A line can have IRQ
> capability only if no other user owns its EXTI number (EXTI lines are shared
> by pin number across ports; EXTI12 is NSS).

All lines return to their defaults at EC boot (§11.3).

#### 0x10 `GPIO_GET_INFO`

Request (`len = 1`): `u8 line`.

Response (`len = 20`):

| Off | Size | Field | Description |
|---|---|---|---|
| 0 | 1 | `line` | Echo |
| 1 | 1 | `caps` | Capabilities, bitmap below |
| 2 | 1 | `config` | Current configuration, same layout as `GPIO_SET_CONFIG.config` |
| 3 | 1 | `irq_type` | Current IRQ type (see `GPIO_IRQ_SET_TYPE`) |
| 4 | 16 | `name` | ASCII, NUL-padded |

`caps` bits: 0 `INPUT`, 1 `OUTPUT`, 2 `PULL_UP`, 3 `PULL_DOWN`,
4 `OPEN_DRAIN`, 5 `IRQ_EDGE`, 6 `IRQ_LEVEL`, 7 reserved.

Status: `INVALID_PARAM` if `line ≥ gpio_lines`.

#### 0x11 `GPIO_SET_CONFIG`

Request (`len = 3`):

| Off | Size | Field | Description |
|---|---|---|---|
| 0 | 1 | `line` | |
| 1 | 1 | `config` | bit0: direction (0 = input, 1 = output); bit1: drive (0 = push-pull, 1 = open-drain); bits 2–3: bias (0 none, 1 pull-up, 2 pull-down, 3 reserved); bits 4–7 reserved |
| 2 | 1 | `value` | Initial output level (0/1) when switching to output; ignored for input |

Response: empty.

When switching to output, the EC writes `value` to the output data register
**before** changing the mode, so there is no glitch. Status:
`INVALID_PARAM` (line out of range, reserved bits set, bias 3),
`UNSUPPORTED` (combination not in `caps`), `BUSY` (line is an input with an
unmasked IRQ and the request makes it an output: mask the IRQ first).

Maps to `gpio_chip.direction_input/direction_output/set_config`.

#### 0x12 `GPIO_GET`

Request (`len = 4`): `u32 mask` — lines to read.

Response (`len = 8`):

| Off | Size | Field | Description |
|---|---|---|---|
| 0 | 4 | `values` | Bit *n* = level of line *n* (input: pin level; output: pin level as read back from IDR). Bits not in `mask` are 0 |
| 4 | 4 | `mask` | Echo of the valid part of the request mask |

Bits for lines that don't exist are ignored (not an error), and cleared in
the echoed mask. Maps to `get`/`get_multiple`.

#### 0x13 `GPIO_SET`

Request (`len = 8`): `u32 mask`, `u32 values`. For each bit set in `mask`,
the line is driven to the corresponding bit of `values`. All lines in the
mask on the same port change in one register write (BSRR) where possible.

Response: empty.

Status: `INVALID_PARAM` if `mask` names a non-existent line,
`NOT_PERMITTED` if `mask` names a line configured as input. Maps to
`set`/`set_multiple`.

#### 0x14 `GPIO_IRQ_SET_TYPE`

Request (`len = 2`):

| Off | Size | Field | Description |
|---|---|---|---|
| 0 | 1 | `line` | |
| 1 | 1 | `type` | 0 none, 1 edge rising, 2 edge falling, 3 edge both, 4 level high, 5 level low |

Response: empty.

Changing the type clears the line's `gpio_pending` bit. Status:
`INVALID_PARAM`, `UNSUPPORTED` (line lacks `IRQ_EDGE`/`IRQ_LEVEL`).
Sent from the driver's `irq_bus_sync_unlock()` for lines whose type changed.

#### 0x15 `GPIO_IRQ_SET_MASK`

Request (`len = 8`): `u32 mask` (lines affected), `u32 enable` (1 = unmask,
0 = mask, for each line in `mask`).

Response (`len = 4`): `u32 enabled` — the full set of unmasked lines after
the change.

Sent from `irq_bus_sync_unlock()`; one command updates all lines changed
inside the bus-lock section.

Semantics of GPIO interrupts on the EC:

- **Edge** types: an edge on an unmasked line sets its `gpio_pending` bit.
  Several edges before `IRQ_ACK` are **coalesced** into one pending bit (no
  counting). Edges while masked are **not** latched.
- **Level** types: the pending bit is set while the line is unmasked and the
  level is active. After `IRQ_ACK` clears it, it is set again immediately if
  the level is still active. (The Linux side masks the line while its handler
  runs, as usual for level IRQs.)
- Masking a line clears its pending bit.
- Detection: EXTI on the pin (edges); level types are implemented as EXTI on
  both edges plus a level check when acked. Input sampling rate and debounce:
  none in protocol version 1 (raw pin events).

> **Decision (to confirm) D13: masked edges are dropped, multiple edges are
> coalesced, no debounce.** This matches what most I²C/SPI GPIO expander
> drivers in Linux provide. The B1 button bounces; that is visible in
> `gpiomon` and is acceptable for a demo. Debounce can be added later as a
> `GPIO_SET_DEBOUNCE` command (§14).

### 12.4 IRQ / events

#### 0x20 `IRQ_STATUS`

Request: empty.

Response (`len = 12`):

| Off | Size | Field | Description |
|---|---|---|---|
| 0 | 4 | `events` | Current `events` register (§10.2), **all** bits, masked or not |
| 4 | 4 | `gpio_pending` | Pending GPIO lines |
| 8 | 4 | `event_mask` | Current `event_mask` |

Reading has no side effects.

#### 0x21 `IRQ_ACK`

Request (`len = 8`): `u32 events`, `u32 gpio`. Write-1-to-clear: each set bit
in `events` clears that event (bits that are cleared "automatically", like
`GPIO` and `ADC_DATA`, are ignored); each set bit in `gpio` clears that line's
pending bit.

Response (`len = 12`): same layout as `IRQ_STATUS`, **after** the clear.

The EC updates the IRQ line before arming this response (§10.3). Clearing
`EC_BOOT` with `IRQ_ACK` does **not** clear `FRESH`; only `HELLO` does.
Not idempotent; protected by the replay cache (§9.3).

#### 0x22 `IRQ_SET_MASK`

Request (`len = 4`): `u32 event_mask`. Bit 0 (`EC_BOOT`) is forced to 1.
Unknown bits: `INVALID_PARAM`.

Response (`len = 4`): `u32 event_mask` as stored.

#### 0x2F `EVENT_NOTIFY` (EC → host, UART only)

See §7.4. Payload as `IRQ_STATUS`. On SPI this ID is never sent; a host
request with this ID gets `INVALID_COMMAND`.

### 12.5 Watchdog (outline)

The EC watches the Pi. If the Pi does not ping within the timeout, the EC
"presses" the Pi 5 power button through the J2 header (open-drain, low =
pressed) to force a power cycle.

| ID | Name | Request | Response |
|---|---|---|---|
| 0x30 | `WDT_GET_INFO` | — | `u32 min_timeout_ms`, `u32 max_timeout_ms`, `u32 flags` (bit0 pretimeout supported) |
| 0x31 | `WDT_START` | `u32 timeout_ms`, `u32 pretimeout_ms` (0 = none) | — |
| 0x32 | `WDT_STOP` | — | — |
| 0x33 | `WDT_PING` | — | — |
| 0x34 | `WDT_GET_STATUS` | — | `u8 running`, 3 reserved, `u32 timeout_ms`, `u32 time_left_ms`, `u8 last_action` (0 none, 1 EC reset the Pi since EC boot), 3 reserved |

Semantics to define in the next revision:

- `WDT_START` while running changes the timeout and restarts the countdown
  (maps to `set_timeout` + `ping`).
- **Only `WDT_PING` and `WDT_START` restart the countdown**, not arbitrary
  traffic. A wedged kernel can still have a working SPI driver; only an
  explicit ping proves that the watchdog user (systemd/watchdog daemon) is
  alive. Loss of the SPI link therefore leads to a Pi reset, as the plan
  requires (Stage 7).
- Action sequence on timeout: long press (force power-off), pause, short
  press (power-on). **Press durations: TBD from the Pi 5 documentation for the
  J2 header**; they are EC firmware constants, not protocol fields.
- The watchdog **keeps running across a Pi reboot** (that is its job: catch
  hangs during boot as well). At probe the driver calls `WDT_GET_STATUS`; if
  `running`, it sets `WDOG_HW_RUNNING` so the kernel pings until userspace
  opens `/dev/watchdog`, and reports `WDIOF_CARDRESET` in `bootstatus` if
  `last_action = 1`.
- After an **EC** reset the watchdog is stopped (§11.3, D11); the host
  restores it.
- `WDT_PRETIMEOUT` event: set when `time_left ≤ pretimeout`; the driver calls
  `watchdog_notify_pretimeout()`.

### 12.6 ADC (outline)

Channel numbering: logical channels 0 … `adc_channels − 1`. Initial map:
channel 0 = PA0 (ADC1_IN1), the DAC loopback input (proposal in
architecture.md). Samples are `u16`, right-aligned 12-bit codes.

| ID | Name | Request | Response |
|---|---|---|---|
| 0x40 | `ADC_GET_INFO` | `u8 channel` | `u8 channel`, `u8 bits` (12), `u16 vref_mv`, `u32 max_rate_hz`, `char name[16]` |
| 0x41 | `ADC_READ` | `u8 channel` | `u16 code` (single conversion, blocking, < 1 ms) |
| 0x42 | `ADC_STREAM_START` | `u32 channel_mask`, `u32 rate_hz`, `u8 threshold` (blocks), 3 reserved | `u32 actual_rate_hz` |
| 0x43 | `ADC_STREAM_STOP` | — | — |
| 0x44 | `ADC_STREAM_READ` | — | one block, see below; `status = 0x80 NO_DATA` if empty |
| 0x45 | `ADC_STREAM_STATUS` | — | `u16 blocks_ready`, `u16 blocks_capacity`, `u32 next_block_seq`, `u32 overruns` |

Streaming design: a timer triggers the ADC, DMA writes into a ring of
fixed-size **blocks** in EC RAM. `ADC_STREAM_READ` returns the oldest unread
block and frees it.

Block layout (response payload, `len = 12 + 2·n`):

| Off | Size | Field | Description |
|---|---|---|---|
| 0 | 4 | `block_seq` | Increments by 1 per block produced since `ADC_STREAM_START`. A gap tells the host exactly how many blocks were lost |
| 4 | 4 | `first_sample_tick` | Sample index of the first sample since stream start (for timestamps) |
| 8 | 2 | `n` | Number of `u16` samples in this block: 112 |
| 10 | 1 | `channels` | Number of channels interleaved (popcount of `channel_mask`) |
| 11 | 1 | `flags` | bit0: an overrun happened right before this block |
| 12 | 2·n | samples | Interleaved by channel in ascending channel order |

Notes:

- 112 samples = 224 bytes + 12 = 236 ≤ 244; 112 is divisible by 1, 2, 4, 7, 8
  so blocks always hold whole scans.
- The `ADC_DATA` event drives the IIO buffer: the IRQ thread reads blocks
  until `NO_DATA`. `ADC_STREAM_READ` is not idempotent; the replay cache makes
  resends safe.
- Expected throughput (SPI, 4 MHz, ~0.8 ms per command including two
  transactions and polling): ~140 kS/s ceiling; plan targets well below.
  Measure, don't trust this estimate.
- A later minor version MAY add a "read next block in the same transaction"
  optimisation (§4.3, pipeline).

### 12.7 DAC (outline)

DAC1 channel 1 on PA4, 12-bit.

| ID | Name | Request | Response |
|---|---|---|---|
| 0x50 | `DAC_GET_INFO` | `u8 channel` | `u8 channel`, `u8 bits`, `u16 vref_mv`, `u16 wave_max_samples`, `u32 max_rate_hz` |
| 0x51 | `DAC_SET` | `u8 channel`, 1 reserved, `u16 code` | — (stops a running waveform) |
| 0x52 | `DAC_WAVE_LOAD` | `u16 offset`, `u16 codes[1…120]` | — (writes into the waveform table) |
| 0x53 | `DAC_WAVE_START` | `u8 channel`, 1 reserved, `u16 length`, `u32 sample_rate_hz` | `u32 actual_rate_hz` |
| 0x54 | `DAC_WAVE_STOP` | `u8 channel` | — |

The waveform (e.g. a sine table computed on the host) is loaded in chunks,
then played in a loop by timer-triggered DMA. Loading while playing:
`BUSY`.

### 12.8 Firmware update (outline)

The design of the bootloader (A/B slots vs. bootloader + one application)
is still open (plan, Stage 9). The command set below works for both.

| ID | Name | Request | Response | Min latency / deadline |
|---|---|---|---|---|
| 0x60 | `FW_GET_INFO` | — | `u8 image`, `u8 active_slot`, `u8 slots`, `u8 flags` (bit0: running image is confirmed), `u32 slot_size`, `u32 page_size` (2048), `u32 max_chunk` (240) | immediate |
| 0x61 | `FW_ENTER_BOOTLOADER` | — | — then the EC resets | host waits T<sub>BOOT</sub>, handshake sees `BOOTLOADER` |
| 0x62 | `FW_BEGIN` | `u32 image_size`, `u32 image_crc32`, `u32 fw_version` | — | immediate (no erase here) |
| 0x63 | `FW_WRITE` | `u32 offset`, data (1 … 240 bytes, multiple of 2) | — | first read after 50 ms, deadline 200 ms |
| 0x64 | `FW_FINISH` | — | `u32 computed_crc32` | deadline 1 s |
| 0x65 | `FW_REBOOT` | `u8 target` (0 app, 1 bootloader) | — then the EC resets | |
| 0x66 | `FW_CONFIRM` | — | — | marks the running image good (rollback otherwise) |

Rules to define in the next revision:

- `FW_WRITE` must be sequential (`offset` = previous offset + previous
  length), otherwise `INVALID_PARAM`. Offsets are relative to the start of
  the target slot.
- **Erase is lazy**: a `FW_WRITE` that enters a new 2 KB page erases that page
  first (~20–40 ms on the F303). This keeps every command under its deadline,
  instead of one `FW_BEGIN` that erases the whole slot for seconds.
- While flash is busy, SPI re-arming may be late (§4.5 note): the host MUST
  wait the minimum latency before the first read and expect some invalid
  reads.
- `FW_FINISH` compares the CRC-32 (§6, same algorithm) over `image_size`
  bytes with `image_crc32`; mismatch → status `0x80 CRC_MISMATCH`, image not
  marked bootable.
- Image file: the raw `merlin_ec.bin` from CI, loaded by the driver with
  `request_firmware()` from `/lib/firmware/`. A small header with magic,
  version and CRC (prepended by CI) is recommended so the driver can refuse a
  wrong file before talking to the EC. Format TBD.
- In application mode only `FW_GET_INFO`, `FW_ENTER_BOOTLOADER` and
  `FW_CONFIRM` are allowed (others → `NOT_PERMITTED`), unless an A/B
  scheme lets the application write the inactive slot itself.

### 12.9 Debug (0xF0–0xFF)

Reserved for development commands (fault injection on the EC side, e.g.
"corrupt the next response CRC", "stall the next command for N ms",
"reset now"). Not used by the production driver; the firmware MAY compile
them out.

## 13. Timing parameters

| Name | Value | Meaning |
|---|---|---|
| T<sub>RECOVER</sub> | **≥ 100 µs** | Minimum NSS-high time between two SPI transactions (host waits) |
| T<sub>POLL_MIN</sub> | 50 µs | First backoff when the host reads `IN_PROGRESS` |
| T<sub>POLL_MAX</sub> | 2 ms | Maximum backoff between `IN_PROGRESS` polls |
| T<sub>DEADLINE</sub> | 100 ms | Default per-command deadline (overridden per command, §12.8) |
| T<sub>UART_TIMEOUT</sub> | 100 ms + frame time | UART response timeout |
| T<sub>BOOT</sub> | 300 ms | Max time from NRST release to the EC arming the IDLE frame (bootloader + application start) |
| T<sub>NRST_PULSE</sub> | ≥ 1 ms | Host's NRST low pulse |
| T<sub>IRQ</sub> | ≤ 50 µs | Max time from an event to the IRQ line changing (EC requirement) |

> **Decision (to confirm) D14: T<sub>RECOVER</sub> = 100 µs.** ChromeOS
> EC uses 200 µs (`EC_SPI_RECOVERY_TIME_NS`) for a much more complex
> re-arm. Our NSS handler only stops DMA, resets SPI2 and re-arms two DMA
> channels. Start at 100 µs, measure the handler's worst-case time with a GPIO
> toggle and a logic analyser, keep 3× margin, and document the measured
> value here. The host can implement the gap like cros_ec does: remember
> the time of the last transfer and `ndelay()`/`usleep_range()` the
> difference.

## 14. Versioning and compatibility rules

Two numbers: `proto_major.proto_minor` (this document: **1.0**). The frame
header carries only the major (`ver`); the minor is exchanged by
`GET_VERSION`/`HELLO`.

**Major** changes whenever an old peer could misinterpret new traffic:
changing the frame layout, `FRAME_MAX`, the CRC, the meaning or layout of an
existing field, or removing a command. Peers with different majors do not
talk (`BAD_FRAME` on every frame, `NOT_PERMITTED` on `HELLO`); the host logs
both versions and only allows a firmware update if the bootloader speaks its
major. **The bootloader's protocol major must never change**, or the update path
can brick itself.

**Minor** increments for backwards-compatible additions:

1. New commands (old EC answers `INVALID_COMMAND`; the host checks
   `GET_FEATURES`/the minor before using them).
2. New fields **appended** to the end of a response payload. A host MUST
   accept a response **longer** than it knows and ignore the tail. A host
   MUST accept a response shorter than the newest layout if it is at least
   the size defined for the EC's minor version.
3. New fields appended to a request payload. The EC MUST accept the old,
   shorter request and use documented defaults for the missing fields. So for
   commands that may grow, `INVALID_LENGTH` checks are "at least *N* bytes",
   not "exactly *N*". (Commands in this document are exact; a command that
   grows changes to "at least" in the revision that grows it.)
4. New status codes, event bits, feature bits, flag bits from reserved
   ranges. Receivers ignore unknown bits and map unknown status codes to
   `INTERNAL` (§8).
5. New enum values (GPIO IRQ types, etc.). An old EC answers
   `INVALID_PARAM`.

Never reuse a command ID, a bit or a status code for something else within
the same major.

Development rule: until the first tagged release of merlin-ec, the version
stays 1.0 and the document may change freely; each change is noted in the
changelog at the end of this file. After the release, the rules above apply.

## 15. Test vectors

All frames below are complete and CRC-valid (computed with `zlib.crc32`).
Hex bytes in transmission order. Host-side unit tests (Stage 2) should
include these verbatim, in both directions (build and parse).

| # | Frame | Bytes | COBS + delimiter (UART) |
|---|---|---|---|
| 1 | `GET_VERSION` request, `seq = 1` | `5A 01 01 01 00 00 00 00 C6 C1 8F F1` | `05 5A 01 01 01 01 01 01 05 C6 C1 8F F1 00` |
| 2 | IDLE placeholder after EC boot (`NO_REQUEST`, flags `EVT\|FRESH`) | `A5 01 00 00 02 03 00 00 E7 4B B7 89` | `03 A5 01 01 03 02 03 01 05 E7 4B B7 89 00` |
| 3 | `GPIO_SET` request, `seq = 2`, mask = 1, values = 1 (LD2 on) | `5A 01 13 02 00 00 08 00 01 00 00 00 01 00 00 00 06 69 E4 74` | `05 5A 01 13 02 01 02 08 02 01 01 01 02 01 01 01 05 06 69 E4 74 00` |
| 4 | `IN_PROGRESS` placeholder for #3 | `A5 01 13 02 01 00 00 00 05 79 C6 66` | `06 A5 01 13 02 01 01 01 05 05 79 C6 66 00` |
| 5 | `GPIO_SET` response `OK` for #3 | `A5 01 13 02 00 00 00 00 60 1E 7A DE` | `05 A5 01 13 02 01 01 01 05 60 1E 7A DE 00` |
| 6 | `IRQ_ACK` request, `seq = 3`, events = `GPIO`, gpio = line 1 | `5A 01 21 03 00 00 08 00 02 00 00 00 02 00 00 00 97 98 F0 7F` | `05 5A 01 21 03 01 02 08 02 02 01 01 02 02 01 01 05 97 98 F0 7F 00` |

CRC self-check: CRC-32 of ASCII `123456789` = `0xCBF43926`.

Recommended additional host tests: every single-bit flip of vector 3 must be
rejected; truncation at every length must be rejected; `len = 245` must give
`BAD_FRAME`; a COBS chunk of 300 non-zero bytes must be discarded without
breaking the next valid frame.

## 16. Decisions to confirm

| ID | Section | Decision |
|---|---|---|
| D1 | §3 | SPI mode 0, MSB first, 4 MHz nominal (1 MHz bring-up, 8 MHz stretch) |
| D2 | §4.3 | Two-phase model: write transaction + read/poll transactions, always-armed DMA, placeholders |
| D3 | §4.6 | Host retry budget: 3 re-reads, 2 resends, link down after 5 failed commands |
| D4 | §5.1 | `FRAME_MAX` 256, 8-byte header, `PAYLOAD_MAX` 244, u8 `cmd` and `seq`, SOF `0x5A`/`0xA5` |
| D5 | §6 | CRC-32/ISO-HDLC over header + payload, shared with firmware image CRC |
| D6 | §7.1 | UART 115200 8N1 |
| D7 | §7.2 | COBS with `0x00` delimiter (not SLIP) |
| D8 | §7.5 | SPI and UART active at the same time, separate per-transport state |
| D9 | §9.3 | One-entry replay cache comparing the whole request |
| D10 | §10.1 | IRQ line active-low, level-triggered, push-pull, pull-up on the Pi |
| D11 | §11.3 | EC keeps no configuration across reset; host restores state |
| D12 | §12.3 | Initial GPIO line map (LD2, B1, then expansion pins) |
| D13 | §12.3 | GPIO IRQ: masked edges dropped, edges coalesced, no debounce |
| D14 | §13 | T<sub>RECOVER</sub> = 100 µs, to be replaced by a measured value |

Open questions (not decided here):

- IRQ line pins on both boards; power-button press timings for J2 (§12.5).
- Bootloader layout (A/B vs bootloader + app) and firmware image header (§12.8).
- Exact `GET_STATS` counter list (§12.2).
- Whether the ADC stream needs the pipelined read optimisation (decide after
  measuring, Stage 8).

## 17. References

- Linux `drivers/platform/chrome/cros_ec_spi.c` and
  `include/linux/platform_data/cros_ec_commands.h` (`EC_SPI_*` bytes,
  `EC_MSG_PREAMBLE_COUNT`, `EC_SPI_RECOVERY_TIME_NS`, `EC_MSG_DEADLINE_MS`).
- Linux `drivers/platform/cznic/turris-omnia-mcu-*.c` (command set of a real
  EC-style MCU driver; note it uses I²C, so its transport differs).
- RM0316 (STM32F303 reference manual): CRC calculation unit; SPI (slave
  mode, NSS, TX/RX FIFO, DMA, disabling procedure); RCC (`APB1RSTR`, `CSR`
  reset flags); EXTI; flash (page erase, read-while-write stall); backup
  registers.
- DS9118 (STM32F303xD/E datasheet): SPI timing characteristics.
- UM1724 (NUCLEO-64 user manual): connectors, ST-LINK VCP, solder bridges.
- Linux docs: `Documentation/spi/spi-summary.rst`,
  `Documentation/driver-api/gpio/driver.rst` (threaded/nested irqchips,
  `irq_bus_lock`), `Documentation/watchdog/watchdog-kernel-api.rst`,
  `Documentation/core-api/genericirq.rst`.
- COBS: S. Cheshire, M. Baker, "Consistent Overhead Byte Stuffing",
  IEEE/ACM Transactions on Networking, 1999.
- CRC catalogue: "CRC-32/ISO-HDLC" in Greg Cook's *Catalogue of parametrised
  CRC algorithms*.

## Changelog

- r1 (2026-12-13): first full draft.
