# Commit Description

## Title
`feat: add narrowband ISM433 RX/TX and 400-406 MHz RSonde decoders, UI, history, and tests`

## Summary
Implemented two new narrowband (≤ 25 kHz IF) radio applications for the WaveX DM-32 firmware, PC simulator, and WASM demo:
1. **ISM433 (`A_ISM433`)**: 433.92 MHz OOK/ASK/2-FSK receiver, pulse-timing decoder suite, Timer 3 TX modulator/replay engine, and multi-view UI with a scrollable last-10 decoded signal history page.
2. **RSonde (`A_SONDE`)**: 400–406 MHz multi-protocol radiosonde receiver supporting 13 sonde profiles, GPS tracking/navigation handoff, burst detection, and multi-view UI with a scrollable last-10 decoded sonde history page.

## Changes

### ISM433 Subsystem (`src/ism/`)
- **`src/ism/ism433.h`, `src/ism/ism433.c`**:
  - Added 10 fixed narrowband channel profiles (`OOK ALL`, `Nexus`, `Oregon v2.1`, `Acurite 606`, `Acurite 592`, `LaCrosse`, `EV1527`, `Prologue`, `2-FSK 4k8`, `2-FSK 9k6`).
  - Implemented 8 kHz PCM adaptive/fixed OOK & 2-FSK pulse slicer (`ism433_rx_samples`), Timer 3 fast-capture RX (`60 us` poll) and TX symbol modulator (`ism433_tx_template`, `ism433_tx_replay`, `ism433_tx_abort`), and 10-entry deduplicated history ring (`ISM_HIST_N = 10`) with `ism433_clear_history()`.
- **`src/ism/ism433_bits.h`, `src/ism/ism433_bits.c`, `src/ism/ism433_dec.c`**:
  - Added compact `rtl_433`-style pulse/bitbuffer helpers (`ism_bitbuf_t`, `ism_pulse_data_t`) and 8 decoders (`Nexus`, `Oregon v2.1`, `Acurite 606TX`, `Acurite 592TXR`, `LaCrosse TX141`, `EV1527`, `2-FSK NB`, `Prologue`) plus `RAW-OOK` fallback and TX frame encoders (`ism433_encode_frame`).
- **`src/ism/ism433_ui.inc`**:
  - Added views for **Channel Select** (`RV_CHSEL`), **Live RX Monitor** (`RV_MON`), **TX Send/Replay** (`RV_TX`), **Decoder Config** (`RV_CFG`), and **Last-10 Signal History** (`RV_HIST`).
  - History page displays 3 stacked protocol-colored cards per viewport with `HH:MM:SS` timestamps (or age fallback), metadata/telemetry rows, vertical scrollbar, `Up`/`Down`/`P1`/`P2` scrolling, `OK` inspect, `PTT` replay, and `*` clear.

### RSonde Subsystem (`src/sonde/`)
- **`src/sonde/sonde.h`, `src/sonde/sonde_int.h`, `src/sonde/sonde.c`**:
  - Added 3x windowed-sinc interpolator and dispatcher for 13 radiosonde protocols (`RS41`, `RS92`, `DFM17/09/06`, `M10`, `M20`, `iMet-4`, `iMet-54`, `LMS6-403`, `MRZ`, `WxR-301`, `MTS01`, `CF-06`, `SRS-C50`), ECEF-to-WGS84 conversion, balloon burst detection, and a 10-entry deduplicated history ring (`SONDE_HIST_N = 10`) preserved across sonde type changes with `sonde_clear_history()`.
- **Protocol Decoders**:
  - `src/sonde/sonde_vaisala.c` (RS41-SG/SGP/SGM/NG, RS92-SGP)
  - `src/sonde/sonde_dfm.c` (Graw DFM17/09/06)
  - `src/sonde/sonde_modem.c` (Meteomodem M10/M20)
  - `src/sonde/sonde_imet.c` (InterMet iMet-4 AFSK & iMet-54 GFSK)
  - `src/sonde/sonde_intl.c` (LMS6, MRZ, WxR-301, MTS01, CF-06, SRS-C50)
- **`src/sonde/sonde_ui.inc`**:
  - Added **Live Telemetry Monitor** (`SV_MON`, with Maidenhead locator, distance/bearing/elevation, and `*` GPS nav handoff), **Type Picker** (`SV_PICK`), and **Last-10 History** (`SV_HIST`) with 3-card viewport, scrollbar, `OK` tune/inspect, `#` GPS nav, and `*` clear.

### RF, Radio, Icons & Main UI Integration
- **`src/rf.h`, `src/rf.c`, `src/radio.h`, `src/radio.c`**: Added `radio_ism433()` / `radio_sonde()` narrowband RX/TX configuration and `rf_ism_*` RSSI/OOK/FSK baseband helpers.
- **`src/dvmem.h`**: Added `DV_ISM433` and `DV_SONDE` workspace owners in shared `dvmem`.
- **`src/icons.h`, `tools/gen_icons.py`**: Generated and registered `IC_ISM433` and `IC_SONDE` app icons.
- **`src/ui.c`, `src/mini.h`**: Registered `A_ISM433` and `A_SONDE` apps, added `ui_stamp_hms()` for wall-clock history timestamps, and wired `ui_key` / `ui_ptt` / `ui_tick` / `sonde_ui_back()`.

### Build, Simulator & Tests
- **`Makefile`, `wasm/build.sh`**: Added `src/ism/*.c` and `src/sonde/*.c` to firmware (`-O2` fast path), PC simulator, and WASM builds.
- **`sim/sim.c`, `sim/sim_hw.c`**: Added `ismair:`, `ismstat`, `ismhist`, `sondeair:`, `sondestat`, `sondehist` simulator commands and RF/Timer3 hardware stubs.
- **`tests/ism433_test.c`, `tests/ism_sonde_sim_test.sh`, `tests/rf_test.c`**: Added comprehensive unit tests, 8 kHz PCM E2E tests, 10-entry history ring tests, and simulator E2E tests.

## Verification
- `build/ism433_test`: all ISM433 and 13-profile RSonde unit, PCM E2E, and history ring tests passed.
- `sh tests/ism_sonde_sim_test.sh`: all 13 simulator checks passed (RX decode, UI rendering, history pages, and `*` clear).
- `make test`: full test suite passed including `asan_ui.py quick` (`asan_ui: nothing found`).
- `make`: C-SKY DM-32 firmware (`build/wavex-dm32.bin`, `build/wavex-dm32-baofeng.bin`) compiled cleanly.
