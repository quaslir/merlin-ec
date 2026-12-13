<!-- SPDX-License-Identifier: MIT -->
# merlin-ec Architecture

## Firmware dependencies

### Kestrel RTOS: CMake FetchContent with a pinned version

**Decision.** Kestrel RTOS is pulled into the firmware (`firmware/`) via CMake
`FetchContent`, with the version pinned in
[`firmware/CMakeLists.txt`](../firmware/CMakeLists.txt). We do not use a git
submodule.

```cmake
include(FetchContent)

FetchContent_Declare(kestrel
    GIT_REPOSITORY https://github.com/quaslir/Kestrel-RTOS.git
    GIT_TAG        a718887b69c51099a598582746758f1e033a08fa   # v1.0
    GIT_SHALLOW    FALSE
    GIT_PROGRESS   TRUE)
FetchContent_MakeAvailable(kestrel)
```

Current pin: **Kestrel v1.0**, commit `a718887b69c51099a598582746758f1e033a08fa`
(the annotated tag object `v1.0` is `48891c15…`; we pin the commit it points to).

`GIT_TAG` holds the full SHA of the commit the release tag points to, with the
tag itself noted in a comment next to it. A git tag can be moved but a SHA
cannot, so the build stays reproducible even if upstream re-releases the tag.
Updating Kestrel means changing one line in a dedicated commit
`firmware: bump Kestrel to vX.Y.Z`.

### Why not a submodule

1. **Only the firmware needs Kestrel.** merlin-ec is a monorepo: firmware, a
   Linux driver, a Buildroot external tree and host utilities. A submodule ties
   the RTOS version to the whole repository. People working on the driver or
   Buildroot would have to remember `--recursive` and `git submodule update`
   even though they don't need Kestrel. With FetchContent the RTOS is
   downloaded only when `firmware/` is configured.
2. **`git clone` and `cmake` are enough.** No more "empty `kestrel/` directory"
   errors after a plain clone, or after a `git pull` that changed the submodule
   pointer without anyone running `submodule update`.
3. **The version lives in one place and shows up in diffs.** The RTOS version
   sits in `CMakeLists.txt` alongside the rest of the build configuration. A
   bump shows up in review as a readable line with the tag, not an opaque
   gitlink change (`Subproject commit …`).
4. **Source archives.** `git archive` and the automatic GitHub/GitLab release
   archives do not include submodule contents. With FetchContent, a merlin-ec
   release archive builds the same way a clone does.
5. **We don't patch Kestrel.** We use the RTOS as an external library. The main
   advantage of a submodule, conveniently editing dependency code in-tree, is
   something we don't need. For local debugging of Kestrel itself there is a
   standard mechanism (see below).

### Drawbacks and how we handle them

| FetchContent drawback | What we do |
|---|---|
| The first configure needs network access | After that, the sources in the build directory's `_deps/` are reused. CI ([`.github/workflows/firmware.yml`](../.github/workflows/firmware.yml)) sets `FETCHCONTENT_BASE_DIR=build/fetchcontent` and caches that directory with `actions/cache`, keyed on the hash of `firmware/CMakeLists.txt` |
| Offline builds | Pre-fetch the sources and pass `-DFETCHCONTENT_SOURCE_DIR_KESTREL=/path/to/kestrel` or `-DFETCHCONTENT_FULLY_DISCONNECTED=ON`. Buildroot does not build the firmware at all (see "Firmware update") |
| Debugging Kestrel itself is inconvenient | Work in a local Kestrel clone and point to it with `-DFETCHCONTENT_SOURCE_DIR_KESTREL=...`. Nothing is committed to the repository |
| Upstream may move a tag | Pin the full SHA, not the tag name |

### How Kestrel is used by the build

- Kestrel provides the kernel (`Kestrel::kernel`), its board drivers
  (`Kestrel::drivers`: clock, GPIO, SysTick, UART), CMSIS headers and the
  helper `kestrel_add_firmware()`, which produces `.elf`, `.bin`, `.hex`,
  `.map` and a size report.
- **Startup code, linker script and clock setup are merlin-ec's own**, in
  `firmware/app/`. `firmware/CMakeLists.txt` sets the cache variables
  `KESTREL_STARTUP_SOURCE` and `KESTREL_LINKER_SCRIPT` to them before Kestrel
  is fetched, so Kestrel's `startup/` files are not used. Own files are needed
  anyway for the bootloader / application split (Stage 9).
- `Kestrel::drivers` is always linked, including Kestrel's `clock.c`
  (`clock_setup_72MHz()`). merlin-ec's own clock code must therefore use
  different symbol names.
- Kestrel fetches CMSIS (`STMicroelectronics/cmsis_core`,
  `cmsis_device_f3`) by **tag** with a shallow clone, not by SHA. That is a
  known reproducibility gap of Kestrel v1.0; fix it upstream in Kestrel.

### When to revisit this decision

Switch to a submodule or to vendoring in `firmware/third_party/` if:

- we have to maintain our own Kestrel patches that upstream won't accept;
- the build must work with no network at all and no pre-populated cache, for
  example in a certified environment.

## Firmware stub (Stage 0)

Files expected by [`firmware/CMakeLists.txt`](../firmware/CMakeLists.txt);
configure stops with a list of missing files until they exist:

| File | Contents |
|---|---|
| `firmware/app/startup_stm32f303re.c` | Vector table, `Reset_Handler` (copy `.data`, zero `.bss`, enable FPU, call `main`) |
| `firmware/app/stm32f303re.ld` | Linker script: 512K flash, 64K SRAM, 16K CCM SRAM |
| `firmware/app/clock.c` | System clock setup (HSE bypass from ST-LINK MCO → PLL → 72 MHz) |
| `firmware/app/main.c` | Starts Kestrel with one task that blinks LD2 (PA5) |

Build, flash and debug (toolchain file:
[`firmware/cmake/arm-none-eabi-cortex-m4f.cmake`](../firmware/cmake/arm-none-eabi-cortex-m4f.cmake)):

```sh
cmake -S firmware -B build/firmware -G Ninja
cmake --build build/firmware                  # merlin_ec.elf / .bin / .hex / .map
cmake --build build/firmware --target flash   # OpenOCD, board/st_nucleo_f3.cfg
cmake --build build/firmware --target debug   # arm-none-eabi-gdb, OpenOCD over a pipe
```

## Pin map (NUCLEO-F303RE ↔ Raspberry Pi 5)

Sources: UM1724 (NUCLEO-64 user manual: connectors and solder bridges),
DS9118 (STM32F303xD/E datasheet: alternate function table), RM0316
(STM32F303 reference manual). Pi 5: Raspberry Pi 5 documentation (40-pin
header, J2 power-button header). Morpho connector pin numbers must be checked
against UM1724 before wiring.

Both boards use 3.3 V logic: no level shifters.

| Function | STM32 pin | NUCLEO connector | Raspberry Pi 5 | Notes | Status |
|---|---|---|---|---|---|
| SPI2_NSS | PB12 (AF5) | CN10 | GPIO8 / SPI0 CE0 (pin 24) | STM32 is **SPI slave**; hardware NSS | Decided |
| SPI2_SCK | PB13 (AF5) | CN10 | GPIO11 / SPI0 SCLK (pin 23) | | Decided |
| SPI2_MISO | PB14 (AF5) | CN10 | GPIO9 / SPI0 MISO (pin 21) | | Decided |
| SPI2_MOSI | PB15 (AF5) | CN10 | GPIO10 / SPI0 MOSI (pin 19) | | Decided |
| DAC1_OUT1 | PA4 | CN8 A2 | – | The only DAC channel. Arduino A2 is therefore **not** an ADC input | Decided |
| LD2 (user LED) | PA5 | CN5 D13 | – | Stays on PA5; as a result DAC1_OUT2 (also PA5) is **not used** | Decided |
| ADC input | PA0 (ADC1_IN1) | CN8 A0 | – | Free of DAC (PA4), LD2 (PA5), VCP (PA2/PA3), SWD (PA13/PA14) and SPI2 (PB12–PB15). Fallback: PA1 (ADC1_IN2, A1) | **Proposal, to confirm** |
| IRQ to Pi | TBD | TBD | TBD (GPIO) | STM32 output, Pi input. Polarity and level/edge decided in the protocol spec (Stage 1) | TBD |
| Pi 5 power button | TBD | TBD | J2 power-button header | STM32 drives it **open-drain** (pull low = press). Exact press timings from the Pi 5 documentation | TBD |
| STM32 NRST | NRST | CN7 | TBD (GPIO) | Driven from a Pi GPIO for recovery. The Pi side must only pull low or float (open-drain); NRST has an internal pull-up and is also driven by ST-LINK | TBD |
| GND | GND | CN7 / CN10 GND | GND (e.g. pin 25, next to SPI0) | At least one ground wire routed next to the SPI lines | Decided |

Reserved, do not use: PA2/PA3 (USART2 to ST-LINK VCP), PA13/PA14 (SWD),
PF0/PF1 (HSE input from ST-LINK MCO), PC14/PC15 (LSE), PC13 (user button B1).

## Firmware update

- The update path is merlin-ec's **own SPI bootloader** in
  `firmware/bootloader/` (Stage 9). The ST system bootloader (BOOT0) is not
  part of the update path.
- Buildroot does **not** build the firmware and contains no bare-metal
  toolchain. It ships the prebuilt `merlin_ec.bin` produced by CI
  ([`.github/workflows/firmware.yml`](../.github/workflows/firmware.yml))
  into `/lib/firmware/` of the Pi image, where the Linux driver loads it with
  the kernel firmware loader.
