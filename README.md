<!-- SPDX-License-Identifier: MIT -->
# merlin-ec
STM32 embedded controller for Raspberry Pi 5 running Kestrel RTOS. A Linux SPI driver exposes its GPIO with IRQs, watchdog and ADC/DAC (IIO) as standard Linux devices. Includes a CRC-checked protocol and firmware updates from Linux.

## Status: WIP

## Hardware

- **Embedded controller:** ST NUCLEO-F303RE (STM32F303RE, Cortex-M4F, 72 MHz)
- **Host:** Raspberry Pi 5, running a Buildroot image

## Licensing

Each file carries an `SPDX-License-Identifier` header. License texts are in
[`LICENSES/`](LICENSES/).

| Part | License |
|---|---|
| `firmware/`, `tools/`, `buildroot-external/`, `docs/` | MIT |
| `linux/driver/` | GPL-2.0-only |
| `linux/dts/`, `linux/bindings/` | GPL-2.0-only OR BSD-2-Clause |
