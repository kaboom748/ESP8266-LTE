Please check on https://www.cellmapper.net/ whether the LTE cell at your current location transmits within the ESP8266’s receive frequency range.

<img width="1183" height="781" alt="Capture d’écran 2026-12-25 233109" src="https://github.com/user-attachments/assets/3088a6a1-7980-4594-a536-be5d4bb1df0f" />

> [!NOTE]
> You can check the accuracy of the ESP8266’s crystal oscillator using LTE signals.
> Cell towers use a very accurate frequency reference, so they make a great yardstick.

# ESP8266-LTE

**Receive LTE broadcasts with the Wi-Fi radio inside an ESP8266EX.** The board finds LTE FDD cells, detects their physical cell IDs and decodes the Master Information Block (MIB). A desktop browser can then recover the network codes and selected system information from short bursts of I/Q samples sent over USB.

LTE places its synchronization signals and broadcast channel in the central six resource blocks, spanning about **1.08 MHz**. An ESP8266 sampling at **1.60 million complex samples per second** can read the MIB of a **20 MHz** cell without recording the entire channel. Recovering the operator identity is harder because the network can schedule that information outside the captured slice.

[Build and flash](#build-and-flash) · [Run a scan](#run-a-scan) · [Identify networks](#identify-networks) · [How it works](#how-it-works) · [Limits and troubleshooting](#limits-and-troubleshooting)

![Scanner showing a completed 273-reading sweep and PCI 374 at 1955 MHz with a valid 20 MHz MIB](https://github.com/user-attachments/assets/9c93de18-e735-4a43-b6a6-18fc10dbadc9)

*The frequency map shows the best result at each tuning position. This sweep found one physical cell. A subsequent SIB1 decode identified two networks on that cell.*

## Build and flash

Use an **ESP8266EX board with a 26 MHz crystal**, its antenna, a USB data cable and a USB-to-UART adapter that supports **1,500,000 baud**. A board with a built-in USB serial adapter is sufficient. The scanner needs no external RF receiver, SIM, Wi-Fi connection or cellular subscription.

| File | Purpose |
| --- | --- |
| [LTE8266v1.ino](LTE8266v1/LTE8266v1/LTE8266v1.ino) | Arduino sketch. Keep all ten headers in the same directory. |
| [LTE8266-WorldV1.html](LTE8266v1/LTE8266-WorldV1.html) | Standalone console with the decoder, operator directory and flags embedded. |

The filenames use `v1`. The matching firmware and browser console identify themselves as **2.7**. Download the repository with **Code → Download ZIP** and extract it, or clone it with Git.

### Arduino IDE

1. In **Preferences**, add `https://arduino.esp8266.com/stable/package_esp8266com_index.json` to **Additional Boards Manager URLs**. See the [ESP8266 core installation guide](https://arduino-esp8266.readthedocs.io/en/3.1.2/installing.html).
2. In **Boards Manager**, install **esp8266 by ESP8266 Community**, version **3.1.2**. The core includes the required Wi-Fi library.
3. Open `LTE8266v1/LTE8266v1/LTE8266v1.ino`. Select the board's serial port and the settings below.
4. Click **Verify**, then **Upload**. Close the Serial Monitor and Serial Plotter before connecting the browser.

| Tools menu | Tested setting |
| --- | --- |
| Board | Generic ESP8266 Module |
| CPU Frequency | **160 MHz** |
| Crystal Frequency | 26 MHz |
| Flash Mode | DOUT (compatible) |
| Flash Size | 1 MB, 64 KB filesystem in the reference build |
| MMU | 32 KB cache + 32 KB IRAM (balanced) |

Use a flash layout that fits your module. Leave the other core settings at their defaults. The sketch checks for **160 MHz** at startup. Turbo is a runtime option during a sweep.

### Arduino CLI

With core 3.1.2 installed, run these commands from the repository root. Replace `COM28` with the board's port from `arduino-cli board list`.

```sh
arduino-cli board list
arduino-cli compile --fqbn esp8266:esp8266:generic:xtal=160,FlashMode=dout --build-path build LTE8266v1/LTE8266v1
arduino-cli upload --port COM28 --fqbn esp8266:esp8266:generic:xtal=160,FlashMode=dout --build-path build LTE8266v1/LTE8266v1
```

The reference build with Arduino CLI 1.5.1 used **72,288 / 80,192 bytes** of global and static RAM, **30,659 / 32,768 bytes** of IRAM for code and **257,232 bytes** of flash for code. The compiler's 96% IRAM figure includes the 32 KB instruction cache. There is little room for extra buffers or interrupt handlers.

## Run a scan

1. Open the downloaded **LTE8266-WorldV1.html** in desktop Chrome or Edge. GitHub's file preview only displays the source. The local file uses [Web Serial](https://developer.chrome.com/docs/capabilities/serial) and runs offline.
2. Click **Connect USB** and choose the board. The console opens the port at **1,500,000 baud, 8N1, no flow control**. This rate is fixed and independent of the bootloader upload speed.
3. Open **Scanner**. **Turbo 320 MHz** is checked automatically after the first compatible handshake. **Uncheck it for a first run at 160 MHz.** Read [the overclocking notes](#turbo-320-mhz) before enabling it.
4. Choose a downlink range and click **Start scan**. The default **1930–2155 MHz** sweep uses a **2.5 MHz** step and **3 readings per frequency**. That gives 91 positions and 273 readings per pass. **Repeat** runs five passes.
5. Look for a repeatable PCI and a **CRC passed** MIB. Click **Follow** to monitor that frequency in **Reception**, or **Identify** to collect I/Q for network identification.

The default sweep favors speed. A 2.5 MHz step can skip a carrier completely. For a thorough search, narrow the range to a local LTE downlink band and use **100 kHz** steps. Start with gain code **34** and correction **+19,000 Hz**. The best correction depends on the board and frequency.

![Reception view with the relative spectrum, paired PSS and SSS scores, and a recovered MIB for PCI 374](https://github.com/user-attachments/assets/a472887d-154f-4e38-a242-f72023209b46)

*The spectrum is relative to its strongest bin. Compare repeated synchronization and valid MIB counts when tuning. A tall spectral peak alone cannot identify LTE.*

## Identify networks

**Identify** is available for cells with a valid **15 MHz (75 RB)** or **20 MHz (100 RB)** MIB. RB stands for resource block. You can also enter a known center frequency, PCI, bandwidth, gain and frequency correction in **Networks**.

- Start with **128 captures**. Allow about **36 seconds per cell** for acquisition and USB transfer, plus browser processing time.
- Use **Identify all** to process every eligible scan result, including filtered rows. Enable **Identify after scan** to do this automatically after the final pass. Both use the scan's gain and correction.
- If SIB1 succeeds but further blocks are missing, try **256**, **512** or **1024** captures. The browser processes up to 128 bursts at a time. It combines additional system information across series only when each series independently yields identical SIB1 bytes and the receiver settings match.

![Networks view showing Bell and TELUS on a single cell, with PLMN 302-610, TAC 56005 and ECI 142262315 visible](https://github.com/user-attachments/assets/d00c4951-8202-4136-93aa-8330c9818aa4)

*This run received SIB1 at 1955 MHz. The cell broadcast the codes `302-610` and `302-220`. The offline directory supplies the labels Bell and TELUS. Both entries refer to PCI 374 and the same E-UTRAN cell identity (ECI).*

The directory contains **3,536 PLMN codes across 236 countries and territories**. The flag indicates the code assignment. It cannot locate the receiver. An unknown code remains visible as **Unlisted operator**. A blank operator column means there is no matching SIB1 result yet.

### Reading the results

| Result | What the receiver established |
| --- | --- |
| PSS + SSS | Timing and a physical cell ID (PCI, 0–503). Other cells can reuse that PCI. |
| Valid MIB | The Physical Broadcast Channel (PBCH) passed CRC-16 and field checks. The receiver reports the downlink bandwidth and system frame number (SFN). |
| Recovered MIB | A weaker synchronization candidate passed the same PBCH checks after a timing retry. It counts once in **Valid MIBs**. |
| SIB1 | The cell advertised one or more MCC/MNC pairs (PLMNs), a tracking area code, ECI, band, access conditions and a system information schedule. |
| SIB2 | Common radio settings such as random access parameters, paging cycle, configured reference signal power and optional uplink parameters. |
| SIB3 | Serving frequency priority, reselection thresholds, hysteresis and timers. |
| SIB5 | Other LTE carriers advertised for reselection. Scan those frequencies separately to establish reception. |
| SIB16 | The live decoder can show whether SIB1 schedules it. Broadcast time requires a compatible imported record containing SIB16. Ordinary capture timestamps come from the computer. |

**Scheduled only** means SIB1 announced a transmission window. The receiver has yet to verify the contents of that block.

![Cells view showing 173 valid MIBs including 30 recovered MIBs and a history of decoded frame numbers](https://github.com/user-attachments/assets/10122a03-9c68-4802-9c5b-715fc5bddfb4)

### Results from recorded I/Q

The browser decoder processed real I/Q recordings from two ESP8266EX boards tuned to **1955 MHz, PCI 374, 100 RB**. Both identified ECI `142262315` and the same two PLMN codes.

| Recording | Valid I/Q bursts | Valid MIBs | Frames combined for SIB1 | Verified blocks |
| --- | ---: | ---: | ---: | --- |
| Board A | 126 | 66 | 31 | SIB1, SIB2, SIB3 |
| Board B | 124 | 41 | 22 | SIB1 |

Both recordings announced SIB5 every 320 ms. Neither yielded a verified SIB5. Live SIB5 reception on the ESP8266 remains unconfirmed. Separate recordings at **2147.5 MHz, PCI 176, 75 RB** yielded SIB1 and SIB2 after combining matching series. Other attempts at that frequency failed to recover SIB1. These are individual observations. The screenshots show separate live measurements. The repository contains no sample recordings.

Use **Serial log → Save .log** and **Open capture** for measurement and spectrum replay. Use **Networks → Export JSON** and **Import JSON** for decoded network records. The JSON importer checks the message structure and relies on the source for the radio CRC result. Neither export contains raw I/Q. Network records can survive a refresh in the same browser tab. Use **Clear networks** to remove them. The optional **Follow local bridge** button requires a separate service that is outside this repository. USB reception runs independently.

## How it works

### 1. Retune the Wi-Fi receiver

[Front.h](LTE8266v1/LTE8266v1/Front.h) starts the station PHY on Wi-Fi channel 6 (2437 MHz), disconnects it and disables automatic reconnection and sleep. For each burst the firmware waits for serial output to finish, saves the MAC state and suspends normal Wi-Fi activity.

The firmware uses the internal synthesizer and a **5/6 receive mixer setting** observed on the tested ESP8266EX. It programs the synthesizer to approximately `6 × target / 5` using `set_rf_freq_offset`. For example, **2346 MHz × 5/6 = 1955 MHz** and **2577 MHz × 5/6 = 2147.5 MHz**.

[Bus.h](LTE8266v1/LTE8266v1/Bus.h) provides the internal register access. The code checks the synthesizer readback and lock, forces one of seven RF gain settings and one of eight baseband gain settings, then changes internal block 101, host 4, register 0 from `0xC6` to `0xE6`. It waits about 3 ms for settling. After the burst it restores the mixer, releases the forced gain and verifies channel 6 tuning before restoring the MAC.

### 2. Read I/Q directly from the PHY

The sample source is the Wi-Fi PHY's internal **I/Q estimator**. It exposes accumulated in-phase and quadrature values before Wi-Fi packet decoding. The sketch bypasses the packet interface. The A0 pin is unused, and the radio's full-rate ADC stream remains inaccessible through this path.

The acquisition loop runs from instruction RAM (IRAM) with interrupts masked. The Xtensa `CCOUNT` register sets each sampling deadline. The loop strobes `0x6000057C`, waits 26 `NOP` instructions, reads the I and Q sums at `0x600005DC` and `0x600005E0`, shifts each right by nine bits and stores two signed bytes. One buffer holds **16,480 complex pairs**, or **32,960 bytes**. The firmware rejects bursts whose total duration differs from the cycle budget by more than 110 CPU cycles.

| Mode at 160 MHz | CPU cycles per pair | Sample rate | Burst length |
| --- | ---: | ---: | ---: |
| Fixed reception and browser identification | 100 | 1.600 MS/s | 10.300 ms |
| Frequency sweep | 101 | 1.58416 MS/s | 10.403 ms |

At 100 cycles, an alias 1.6 MHz away can fall exactly on another 100 kHz channel. Using 101 cycles shifts that first image about **15.84 kHz** off the raster. The firmware then interpolates back to the 1.60 MS/s processing grid. This reduces false results from images but cannot eliminate them.

### 3. Synchronize and read the MIB on the ESP8266

1. [Scope.h](LTE8266v1/LTE8266v1/Scope.h) averages 32 Hann-windowed spectra into 128 bins spaced 12.5 kHz apart. [Detect.h](LTE8266v1/LTE8266v1/Detect.h) removes DC, rotates the samples by the frequency correction and applies a short low-pass filter.
2. The primary synchronization signal (PSS) repeats every 5 ms. The detector tests three PSS roots over 8,000 timing offsets and looks for matching peaks 8,000 samples apart. Two roots are complex conjugates, so the implementation reuses one correlation.
3. The secondary synchronization signal (SSS) distinguishes 168 cell groups and the two half-frame orderings. The receiver computes `PCI = 3 × group + PSS index` and locates subframe 0.
4. [Pbch.h](LTE8266v1/LTE8266v1/Pbch.h) extracts 72 central subcarriers, estimates the channel from cell-specific reference signals (CRS) and combines transmit-diversity symbols. [PbchBits.h](LTE8266v1/LTE8266v1/PbchBits.h) tries the four phases of the 40 ms PBCH cycle on 480 soft bits from one frame, reverses rate matching and runs a tail-biting Viterbi decoder. The firmware accepts the MIB only if the four-port CRC-16 check and the MIB field checks pass.

#### Turbo 320 MHz

**320 MHz exceeds the [ESP8266EX specified maximum of 160 MHz](https://documentation.espressif.com/0a-esp8266ex_datasheet_en.pdf).** Use the normal scan if the board resets or produces inconsistent results. The checks below cannot guarantee stability on every module.

[Turbo.h](LTE8266v1/LTE8266v1/Turbo.h) splits the integer PSS search into four batches of 2,000 offsets. For each batch, [Boost.h](LTE8266v1/LTE8266v1/Boost.h) temporarily changes the PLL setting from `0x88` to `0xC8`. The CPU and peripheral bus rise from 160/80 MHz to approximately 320/160 MHz. The firmware doubles the UART divider to compensate and keeps the inner loop in IRAM with interrupts masked. It avoids flash access, SDK calls, floating-point work and serial transmission during the boost.

Turbo requires the expected ROM CRC and PHY function table address. It checks CPU and bus clocks against the 26 MHz crystal before, during and after the boost. **Sampling, final correlation scoring, SSS, PBCH and USB transfers all run at 160 MHz.** Turbo reduces search time. It cannot widen the captured spectrum or improve RF sensitivity.

- `LOCAL` uses the normal search for one capture when a timer is busy.
- `FALLBACK` disables Turbo until reset. The diagnostic `CHECK` mode also disables it on a `MISMATCH` against a 160 MHz search of the same samples.
- `FAULT` can indicate failed timing or hardware restoration. Stop the scan, reset the board and retry with Turbo unchecked.

### 4. Recover system information in the browser

During identification the browser pauses streaming and requests batches of 32 bursts with `SIQ`. The firmware attaches a **CRC-32** to each binary record. That checksum protects the serial transfer. The LTE decoder separately checks the broadcast data.

A browser worker corrects the samples and interpolates them from 1.60 to 3.84 MS/s for a 256-point OFDM transform. Interpolation changes the processing grid without adding RF bandwidth. The worker verifies timing and PBCH again, then looks for complete subframe 5 observations in even-numbered frames. It needs at least three usable observations in a series to attempt SIB1.

The receiver sees only part of the Physical Downlink Shared Channel (PDSCH). It cannot read the full wideband control channel (PDCCH) to learn the allocation. It tries a limited set of distributed resource allocations, control region lengths and transport block sizes compatible with DCI format 1C. Unobserved resource elements contribute zero weight. The worker descrambles with the system information identifier (SI-RNTI), combines soft evidence across redundancy versions and runs the LTE turbo decoder. This error-correction algorithm is independent of the CPU overclock.

A live block must pass **CRC-24A** and the RRC message parser. Once SIB1 is valid, the worker uses its schedule to search for messages containing only SIB2, SIB3 and SIB5. Many valid LTE scheduling patterns fall outside this search.

## Limits and troubleshooting

| Symptom or constraint | What to check |
| --- | --- |
| USB will not connect | Close other serial clients, verify the port and use a USB adapter that supports 1.5 Mbaud. The `STATUS` command should report `BUILD 2.7`, `ready=1` and `cpu=160`. |
| No cells detected | [Sweep.h](LTE8266v1/LTE8266v1/Sweep.h) accepts 1900–2200 MHz on a 100 kHz grid. Actual sensitivity varies across that range. The antenna and front end were designed for 2.4 GHz Wi-Fi. Check the local downlink frequency and try a finer step. |
| Sync without a MIB | The receiver targets LTE FDD with a normal cyclic prefix. PBCH assumes four transmit antenna ports. Weak signals, other port configurations, interference and frequency error can all prevent a valid MIB. |
| MIB without an operator | USB identification supports only 75 or 100 RB. Even a strong cell may allocate too little system information inside the captured slice. More captures cannot recover every allocation. |
| Several possible bands or duplicate PCIs | Bands can overlap. The console calculates possible channel numbers (EARFCNs) from frequency. Check SIB1 for the band and ECI. A repeated PCI can also come from aliasing. |
| Results vary between boards | Try gain codes 0–55 and corrections within ±60,000 Hz. Gain codes select RF and baseband settings. **Calibration** tests 1955 and 1990 MHz only. It keeps profiles in memory. |
| Power differs from a phone | RSRP and RSSI estimates cover the central six RB and use gain-dependent dBFS. RSRQ is an estimate in dB. The minimum RX level in SIB1 and reference power in SIB2 are network settings. |
| Gaps between bursts | At 8N1, 32,960 bytes take at least 220 ms to send. Each burst covers about 10.3 ms of radio time. The receiver cannot continuously record a full LTE channel. |

This project receives public LTE downlink broadcasts. It does not register with the network, transmit LTE signals, decode subscriber traffic or scan LTE TDD or 5G NR.

## Credits and references

The receive loop and clock controls build on [ESP8266-ZigBee](https://github.com/kaboom748/ESP8266-ZigBee) and [ESP-AnalogRadio](https://github.com/kaboom748/ESP-AnalogRadio). The PHY tuning, gain control and estimator setup draw on [SP8ESA's ESP8266 radio work](https://github.com/SP8ESA/ESP8266_2.4GHz_SSB_TRX). See also the related [ESP8266-BluetoothLE](https://github.com/kaboom748/ESP8266-BluetoothLE) project.

For the LTE air interface, see 3GPP [TS 36.211, physical channels and signals](https://www.etsi.org/deliver/etsi_ts/136200_136299/136211/17.03.00_60/ts_136211v170300p.pdf), [TS 36.212, multiplexing and channel coding](https://www.etsi.org/deliver/etsi_ts/136200_136299/136212/17.01.00_60/ts_136212v170100p.pdf), [TS 36.213, physical layer procedures](https://www.etsi.org/deliver/etsi_ts/136200_136299/136213/17.03.00_60/ts_136213v170300p.pdf) and [TS 36.331, RRC and system information](https://www.etsi.org/deliver/etsi_ts/136300_136399/136331/17.03.00_60/ts_136331v170300p.pdf).

The firmware and embedded decoder sources carry [GPL-3.0-or-later](https://spdx.org/licenses/GPL-3.0-or-later.html) identifiers. Keep the third-party notices in `Front.h` and the HTML, including the directory data, flag artwork and decompression library.
<img width="1538" height="916" alt="Capture d’écran 2026-12-25 234928" src="https://github.com/user-attachments/assets/c6f0201d-c399-487e-a3e9-51bfe499138e" />
