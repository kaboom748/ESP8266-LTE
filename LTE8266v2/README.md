<img width="1269" height="922" alt="Capture d’écran 2026-12-26 020346" src="https://github.com/user-attachments/assets/2cd05257-b5ae-48ef-9e89-68ed23630322" />
# LTE8266 Crystal 2.9.1

Console 2.9.1 uses the unchanged 2.9 firmware. If the board already runs 2.9, open the new HTML file and skip the firmware upload.

This is a receive-only Arduino sketch and a standalone English browser console for the ESP8266EX. It extends [ESP8266-LTE](https://github.com/kaboom748/ESP8266-LTE) revision b97f09c with per-capture clock readings and host-side LTE timing analysis. A single board provides the I/Q data and all four hardware or system counters. A computer runs the decoder and supplies the optional initial UTC setting.

## Build and connect

1. Install ESP8266 by ESP8266 Community 3.1.2 in Arduino IDE. The board manager URL is https://arduino.esp8266.com/stable/package_esp8266com_index.json.
2. Open `LTE8266v1/LTE8266v1.ino` and keep the header files next to it. The tested configuration uses Generic ESP8266 Module, a 26 MHz crystal, 160 MHz CPU and DOUT flash mode. Use a flash layout suitable for your board. The included binary uses the generic 1 MB layout and the 40 MHz flash clock.
3. Verify and upload using the IDE. The supplied `firmware/LTE8266v1.ino.bin` is the compiled image tested on COM28. No external Arduino libraries are needed beyond the ESP8266 core.
4. Close serial monitors. Open `LTE8266-Crystal-2.9.1.html` as a local file in desktop Chrome or Edge, click **Connect USB** and choose the board. The receiver uses 1,500,000 baud, 8N1. Use the new console with build 2.9. The updated console also supports 2.7 for the original receiver functions and the radio offset view.

For an Arduino CLI build, use these commands from the extracted directory. Replace COM28 with the board port as needed.

```text
arduino-cli compile --fqbn esp8266:esp8266:generic:xtal=160,FlashMode=dout --build-path build LTE8266v1
arduino-cli upload --port COM28 --fqbn esp8266:esp8266:generic:xtal=160,FlashMode=dout --build-path build LTE8266v1
```

## Take a measurement

- Select **Crystal**. In **Receiver settings**, choose a detected four-port LTE FDD cell with a valid MIB or enter the center frequency, PCI and bandwidth. Scanner can discover cells first. For the original bench location, 1955 MHz, PCI 374, 20 MHz, gain 34 and an initial correction of 19000 Hz worked. Use your local cell and board settings elsewhere.
- **Start measurement** pauses normal reception. **Stop measurement** restores the previous running or paused setting. Use Stop before disconnecting. USB loss interrupts the run.
- **Sync with PC** performs five timestamp exchanges and uses the shortest round trip. The board starts two time-of-day readings from the same UTC origin. The ESP8266 RTC count advances one reading and the CPU cycle count advances the other. The computer value is sampled when the capture acknowledgment arrives. USB latency, scheduling and computer time error limit the UTC comparison. A new sync replaces the UTC origin. No network time service is required.
- **LTE elapsed** counts 10 ms LTE frames from the first verified frame in the current timing segment. It may start before PC sync. Elapsed time and frequency drift can be measured without UTC. The SFN repeats every 10.24 seconds. No SIB16 time is assumed.
- **LTE correction** becomes available after PC sync, at least eight timings over ten seconds and eight seconds of aligned readings after sync. It sends a rate estimate to the ESP8266 with each timed capture. The board applies that rate to elapsed RTC time since the PC anchor, giving a separate corrected time reading. The uncorrected RTC and CPU remain available in CSV. The correction is volatile and session-specific. It does not tune the crystal, update the operating system clock or maintain UTC in Deep Sleep.
- Switch between **Crystal**, **RTC**, **CPU**, **FRC2** and **System** for the 60 s, 10 min, 1 h and 24 h views. Export the current measurement before starting a new run. The CSV stores the latest 20,000 attempts. Older plotted data retain a verified point about every 10 seconds for up to 24 hours.

## Warm-up and stability

Select **Crystal** and start a measurement. The RTC view in **Clock history** opens automatically on the first timed run unless another clock has been selected. Switch clocks to inspect all five estimates. **Sync with PC** is optional for these measurements. **LTE correction** affects the displayed RTC time, while the estimates in this panel always use uncorrected counters.

- **Initial RTC offset vs SDK** compares the first usable 10-second window during the first 30 seconds of the timing segment with the board's RTC calibration. The other counter views use nominal rates. The Crystal view uses the LTE pilot estimate.
- **Warm-up shift** compares the reference frequency with the initial measured frequency. The first usable window beginning at or after 60 seconds becomes the fixed reference. Its earliest possible interval is 60 to 70 seconds.
- **Change since warm-up** compares each later usable window with that reference. Enable **Plot relative to warm reference** to see individual window estimates against a zero line. This also places earlier windows on the same scale.
- **Spread after warm-up** is the median absolute deviation of the last three to six consecutive usable estimates starting with the reference or later. The **Trend** is the median of their pairwise slopes in ppm/min. The earliest result is after 90 seconds of verified LTE time. A low spread can accompany a slow drift, so check both figures.

Each 10-second interval uses its own samples. Counter rates come from a linear fit of raw tick counts against LTE frame time corrected for the measured capture delay. The Crystal value is the median of radio estimates within the interval. An interval needs at least five aligned readings covering at least six seconds with no internal gap above five seconds. An unusable interval or a gap over five seconds between intervals restarts the spread calculation. A new timing segment clears both references. A missing startup estimate leaves the warm-up shift blank.

The window begins with the first verified reference frame. To study a cold start, begin measuring soon after power-up and keep the board stationary. The 60-second mark is a measurement convention. The board may already be warm or may still be changing. Temperature is not measured. Signal conditions, supply changes and timing noise can affect these estimates. They do not establish a temperature coefficient or certified accuracy.

In the CSV, filter for a populated `block_quality` to find completed intervals. A completed interval is attached to its last aligned reading when the next interval starts. Empty intervals have no row. The final incomplete interval has no estimate. The fields ending in `_block_ppm`, `_warmup_shift_ppm`, `_since_warm_ppm`, `_post_mad_ppm` and `_trend_ppm_min` are provided for all five clocks. Empty fields mean the estimate was unavailable.

## Measurement method

Each TIQ request captures 16,480 complex signed 8-bit samples in 10.3 ms. The firmware reads RTC ticks, Xtensa CCOUNT, APB/256 and the SDK microsecond counter. It measures the CPU cycles from that snapshot to the first scheduled I/Q sample. The timing record has its own CRC32 and includes the I/Q CRC32 and a per-request identifier. The browser checks the request, radio settings, transfer integrity, PSS/SSS, PBCH CRC, bandwidth and CRS coherence. It rejects incorrect or incomplete measurements.

The main offset uses LTE pilot phase within each burst. Total receive correction in Hz is the starting correction plus the residual estimate. Estimated crystal ppm is the negative of that correction divided by the carrier frequency in MHz. The number includes receiver synthesizer error, transmitter offset and possible motion. The rolling median and median absolute deviation use up to 15 verified samples.

For clock measurements, the decoder estimates the start of the decoded LTE frame relative to sample zero. The board timestamp is adjusted to this frame boundary. A previous and current SFN establish elapsed frames. Board counter deltas resolve SFN wraps and validate skipped frames. Rates use least-squares fits against elapsed LTE time, with at least five aligned samples over four seconds and a maximum 60-second window. The RTC baseline is fixed from the median of five initial SDK calibrations. Its nominal frequency is board-dependent. FRC2 counts at a nominal 312.5 kHz. The system timer counts microseconds. The CPU stays at 160 MHz for acquisition. Only the existing optional Turbo scan accelerates PSS processing.

The daily error column projects the fitted rate assuming a constant rate for 24 hours. Use raw phase error and rate history to inspect warm-up and changes. CPU, APB and system counters may share a clock source. Agreement does not establish absolute accuracy. The raw RTC rate can change with temperature.

## Loss and recovery

No replacement values are generated for missing frames. Live radio values clear after five seconds without verification. The correction turns off on stale timing. A gap of 20 seconds or repeated timing inconsistencies starts a new segment. A fresh UTC sync may be needed. Data with an invalid transport checksum are discarded. Serial loss can still reduce throughput. Keep the board stationary and use a short reliable USB connection.

CSV timestamps and clock fields are separate. The UTC fields ending in `_us` contain Unix microseconds. The RTC, CPU, FRC2 and system columns include original 32-bit counters, with modular arithmetic used for rate calculation. The clock-to-frame offset includes the measured delay before sample zero. Empty values indicate unavailable measurements.

## Scope and license

This experimental receiver uses the internal Wi-Fi radio outside its intended operation. The detector is limited to the 1900–2200 MHz tuning range in this firmware. Cell availability, gain, oscillator offset and signal quality determine what can be decoded. Active LTE measurement requires the browser and a compatible four-port cell. No private handset traffic or SIM access is required.

GPL-3.0-or-later. See LICENSE and the attribution notices in the firmware and HTML.
