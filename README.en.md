# RX651 flash self-programming: why move the flash driver into RAM first?

[简体中文](README.md) · [Application](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/RX6519ADFP_IDCODE_OTA.c#L29-L89) · [Configurator](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/RX6519ADFP_IDCODE_OTA.scfg) · [Historical linker map](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/DefaultBuild/RX6519ADFP_IDCODE_OTA.map#L58-L124)

In motor control, the ADC and PWM periods are usually the first things we think about. During in-system programming there is a different question: **where does the CPU fetch its next instruction while its own flash controller is busy programming?** This compact RX651 experiment gives us a useful view into that problem. It relocates the relevant Flash FIT driver into RAM, calls two routines for IDCODE-related configuration, reads the hardware fields after the operations, and sends the data to the debugger output channel.

The name contains OTA, but the repository only exercises a narrow on-chip configuration operation. It has **no firmware transport, image downloader, image authentication, power-failure recovery or automatic bank switching**. It is not an end-to-end OTA implementation, nor a general-purpose device-unlocking tool.

> **Experiment boundary:** this application writes non-volatile configuration that can affect device access, and prints configuration data. Do not download it to production boards, unfamiliar devices, or devices carrying real credentials. This article explains instruction location, clocking and verification, without reproducing IDCODE values or command sequences. Changes to actual authorized configuration should be performed by the device owner under the applicable RX651 hardware manual, access policy and approved procedure.

![Flash-driver location and experiment flow](docs/flash-execution-flow.svg)

## 1. Reconstruct the setup before touching the board

Unlike a demonstration that exists only as a screenshot, this repository preserves the CS+ project, Smart Configurator settings, linker subcommand and historical build report. We can check the configuration instead of guessing versions from the folder name.

| Item | Value checked in the repository | Evidence |
|---|---|---|
| MCU | RX651, R5F56519AxFP; BSP memory-size code 0x9 | [Project](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/RX6519ADFP_IDCODE_OTA.mtpj), [BSP memory definition](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/src/smc_gen/r_bsp/mcu/rx65n/mcu_info.h#L169-L188) |
| On-chip memory | Code flash 1 MiB, RAM 256 KiB, data flash 0 B for this configuration | [mcu_info.h](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/src/smc_gen/r_bsp/mcu/rx65n/mcu_info.h#L169-L188) |
| IDE / compiler | CS+ for CC V8.14.00, CC-RX V3.07.00, DefaultBuild | [Historical build report](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/QualityReport%28RX6519ADFP_IDCODE_OTA%2CDefaultBuild%29.txt) |
| Smart Configurator | RX Communication plug-in V1.02.28.01; C, no RTOS | [Report](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/QualityReport%28RX6519ADFP_IDCODE_OTA%2CDefaultBuild%29.txt), [.scfg](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/RX6519ADFP_IDCODE_OTA.scfg) |
| FIT modules | r_bsp 7.70, r_flash_rx 5.22 | [.scfg](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/RX6519ADFP_IDCODE_OTA.scfg) |
| Supply / debug | BSP configures 3300 mV VCC; historical RX E2 Lite debug tool; project target-supply option No | [BSP config](src/smc_gen/r_config/r_bsp_config.h), [Project](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/RX6519ADFP_IDCODE_OTA.mtpj) |
| Board peripherals | No additional pins configured in the Pins tab; no application ADC/PWM/SCI configuration | [Pin.c](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/src/smc_gen/r_pincfg/Pin.c#L42-L46), [.scfg](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/RX6519ADFP_IDCODE_OTA.scfg) |
| Flash modes | Code flash enabled; code/data BGO off; run-from-ROM off; bank-mode field selects Linear | [r_flash_rx_config.h](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/src/smc_gen/r_config/r_flash_rx_config.h#L30-L86), [Bank mode](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/src/smc_gen/r_config/r_bsp_config.h#L541-L558) |

There are no board schematics, board photographs, supply waveforms or captured runtime output. Consequently, the board model, actual populated package, measured supply voltage and experimental success rate remain unverified. Confirm the board's E2 Lite connector, debug mode and target power from its own documentation.

### Where does 120 MHz come from?

The example in the [BSP clock header](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/src/smc_gen/r_config/r_bsp_config.h#L264-L407) mentions a 24 MHz crystal. The actual active settings are different: main oscillator disabled, HOCO enabled at frequency setting 0 = 16 MHz, HOCO selected as PLL input, input divider /1 and multiplier ×15. It is not 24 MHz ×10.

| Clock | Calculation | Configured result |
|---|---:|---:|
| PLL | 16 MHz ÷ 1 × 15 | 240 MHz |
| ICLK, PCLKA | 240 MHz ÷ 2 | 120 MHz |
| PCLKB/C/D, FCLK | 240 MHz ÷ 4 | 60 MHz |
| BCLK | 240 MHz ÷ 2 | 120 MHz |

These are derived from the header, not instrument measurements. FCLK is the flash-interface clock, separate from the CPU clock. The CPU clock period is about 8.33 ns and the FCLK period about 16.67 ns. Neither period is the time required to program configuration: controller-internal state-machine timing must be determined from the manual and actual observations.

## 2. Declaring a function as RAM code is only part of the story

Imagine that the CPU is fetching instructions from address A when flash enters program/erase (P/E) mode. If that array is not readable, the CPU cannot continue fetching the flash-driver instructions normally, potentially failing to reach the code that exits P/E. Whether a separate bank remains readable depends on the exact device and configuration, not an assumption.

This project explicitly selects RAM execution (`FLASH_CFG_CODE_FLASH_RUN_FROM_ROM=0`). It does not copy the entire application. Instead, the necessary driver has two addresses:

* PFRAM: the initialization/load image in flash.
* RPFRAM: the run address in RAM.
* `R_FLASH_Open()` calls `R_FlashCodeCopy()` before initializing the flash driver. It copies essential code from the ROM load location to the RAM run location. The vector table is not included in this copy, an important distinction for the interrupt policy.

Here are the placements from the **historical** [linker subcommand](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/DefaultBuild/RX6519ADFP_IDCODE_OTA.clnk) and [map section list](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/DefaultBuild/RX6519ADFP_IDCODE_OTA.map#L58-L124):

![ROM load and RAM execution addresses](docs/map-ram-copy.svg)

| Object | Inclusive range | Size / meaning |
|---|---|---|
| PResetPRG | 0xFFF00000–0xFFF00055 | 86 B, startup code |
| PFRAM | 0xFFF03DB3–0xFFF046A2 | 0x8F0 = 2,288 B, flash load image |
| RPFRAM | 0x00001EDC–0x000027CB | 0x8F0 = 2,288 B, RAM execution section |
| EXCEPTVECT | 0xFFFFFF80–0xFFFFFFFB | 124 B, exception vectors |
| RESETVECT | 0xFFFFFFFC–0xFFFFFFFF | 4 B, reset vector |

To check this, do not look for a variable name containing RAM. Read the linker relationship `-rom=PFRAM=RPFRAM`, compare section sizes and check whether each relevant function lies inside the RPFRAM range. The two custom configuration-operation functions in the [historical symbol list](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/DefaultBuild/RX6519ADFP_IDCODE_OTA.map#L366-L374) do lie in it.

The calculation of 0x8F0 is 8×256+15×16 = 2,288 bytes. That is about 0.87% of the configured 256 KiB RAM capacity, but only for this driver-copy section, not the entire application. The historical map reports RAMDATA SECTION total 0x27C6 = 10,182 bytes; that figure does not establish peak runtime RAM use.

## 3. Follow main() once before studying the flash registers

Open the [application](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/RX6519ADFP_IDCODE_OTA.c#L29-L89). The experiment is deliberately short:

1. Initialize Flash FIT and check the return of `R_FLASH_Open()`; it enters an infinite loop on failure.
2. Disable maskable interrupts and call the first custom configuration operation; enable interrupts when it returns.
3. `read_and_print_ID()` samples 16 OSIS byte fields into a RAM array and outputs a line.
4. Repeat the same structure for a second configuration-restoration experiment and then read/output again.
5. Remain in the final loop; no additional upgrade work follows.

Why not print inside P/E mode? The library call introduces further code, data and debugger dependencies, whose placement in RAM is not guaranteed. Likewise, copying 2,288 bytes of driver routines does not automatically relocate the vector table or interrupt handlers. This example masks interrupts and places register reads and printing after each operation to simplify the path. This is not a substitute for reviewing non-maskable exceptions, the call graph and memory placement.

The [Flash Type 4 source](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/src/smc_gen/r_flash_rx/src/flash_type_4/r_flash_type4.c#L453-L554) includes two project-added functions after the original FIT routines, marked 2025-10-24. Both share the structure: enter P/E → initiate a configuration operation → block while waiting for Flash Ready (FRDY) → leave P/E. A bounded count and a stop path are present in the wait loop. **FRDY=1 alone does not prove correct programming**, only that the controller is no longer busy. Correct resulting content, security state after reset and recoverability after interrupted power are separate questions; the controller error state matters too.

## 4. Why might a serial terminal show nothing?

The application uses `printf`, not a configured physical SCI UART. `BSP_CFG_USER_CHARPUT_ENABLED=0`, so the default [charput](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/src/smc_gen/r_bsp/mcu/all/lowlvl.c#L64-L87) waits for a debugger transmit buffer and sends characters through the debug-output interface. No TX/RX pins have been configured.

In other words, the historical project is set up for debugger output. An empty serial terminal is not proof of a flash-programming failure. Likewise, Console output does not establish that the device state has been verified after a reset.

| Observation | The distinction to make |
|---|---|
| First infinite loop in main | Flash-driver initialization return; do not infer that later operations ran |
| No two lines in Console | Debugger connection, output-buffer consumer or execution state |
| Two lines in Console | Read/output path reached; separate return-code and state evidence still required |
| Two 0x8F0 sections in map | Historical linker placement, not proof of a fresh successful build |
| Unexpected access state after reset | Check the owner-approved configuration, post-reset state and hardware manual; no experiments on production hardware |

## 5. Turn an experiment that prints into one that can be reviewed

The checked-in source provides useful evidence and clear limitations:

* Main does not capture the return values from its two custom flash operations. Printing is no substitute for a success check. A production system should record status without exposing real configuration contents.
* `setpsw_i()` enables interrupts; this sequence is not a generic save/restore wrapper for the prior PSW state. It needs separate review before integration with real-time firmware.
* This is a blocking operation with no actual duration measurement, not BGO. If BGO is introduced, review relocated vectors, ISR/callback placement, concurrent access and failure transitions.
* The historical map places `main` and `read_and_print_ID` in the regular program section and the two custom routines in RAM. Every downstream dependency, including possible constant/literal accesses, still needs checking.
* Main also increments an uninitialized local counter `i` with no observable use. It is not a reliable runtime timer; review its C semantics.
* `BSP_CFG_CODE_FLASH_BANK_MODE=1` selects Linear mode configuration. No complete dual-bank application upgrade is demonstrated.
* Actual IDCODE semantics, device-dependent protection restrictions and authorized recovery procedures must come from the hardware manual. The experiment is not a general security policy.

### Safe static review workflow

There is no need to run security-modifying operations without a dedicated authorized test device. Start with read-only checks:

1. Open the [CS+ project](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/RX6519ADFP_IDCODE_OTA.mtpj) read-only and confirm the intended MCU; do not trigger download or target writes automatically.
2. Inspect the [Smart Configurator settings](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/RX6519ADFP_IDCODE_OTA.scfg) and the modified FIT module, verifying component versions. Avoid regenerating over custom changes.
3. Build offline in a separate workspace (not performed for this README). Compare a fresh map's PFRAM/RPFRAM sections, symbols, vector locations and memory settings.
4. Any authorized physical experiment requires the device owner's approval, a recoverable test device without production credentials, stable power and approved procedures. Record status, independent pre/post-reset observations and auditable evidence; keep sensitive values out of logs and Git.
5. For real OTA, design authenticated image verification, failure rollback, power-loss recovery, write boundaries and the lifecycle of security configuration separately. Do not treat this example as a ready OTA framework.

## 6. Historical evidence, not a board run performed today

The [QualityReport](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/QualityReport%28RX6519ADFP_IDCODE_OTA%2CDefaultBuild%29.txt) records a build with 0 errors and 0 warnings on 2025-11-04 19:28:55 under CS+ V8.14.00 / CC-RX V3.07.00. The historical [map](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/DefaultBuild/RX6519ADFP_IDCODE_OTA.map#L58-L124) reports a link on 2025-11-04 09:16:11. The times differ; the report and map are not necessarily evidence of the same complete rebuild. [DefaultBuild](DefaultBuild/) contains the checked-in .abs, .mot, .clnk and .map artifacts.

This explanation is based on source, linker records and configuration at commit `932623dfda3f88d94306dee5b46b0c2308f4864c`. **Documentation-only update; no fresh compilation, download, flash timing, reset-state or hardware run was performed.** See the included Renesas [Flash FIT application note Rev.5.22](src/smc_gen/r_flash_rx/doc/en/r01an2184ej0522-rx-flash.pdf). Original firmware, generated drivers and copyright information are unchanged.
