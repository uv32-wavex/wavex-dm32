<div align="center">

<img src="assets/wavex-logo.png" width="140" alt="WaveX logo">

# WaveX — custom firmware for the Baofeng DM-32

**A new operating system for the Baofeng DM-32 DMR handheld.** Phone-style apps, a Call app for private DMR calls, P25 with trunking, NXDN, YSF with WIRES-X, M17, D-STAR, APRS, satellites, SSTV both ways, FLEX and POCSAG pagers, NOAA alerts, a spectrum scope, the repeaters near your ZIP code, a network page on the cable, and Pac-Man.

Install it from your browser. No software to install. The radio's update mode is never touched, so Baofeng's firmware can always go back on.

![Version](https://img.shields.io/badge/firmware-1.8-2EB7FF)
![Size](https://img.shields.io/badge/size-761%20of%20880%20KB-orange)
![MCU](https://img.shields.io/badge/MCU-C--SKY%20CK803S-blue)
![License](https://img.shields.io/badge/license-GPL--3.0-green)
![Views](https://komarev.com/ghpvc/?username=uv32-wavex-wavex-dm32&label=views&color=8a2be2)
[![Discord](https://img.shields.io/badge/Discord-join%20the%20chat-5865F2?logo=discord&logoColor=white)](https://wavexradio.com/discord)
[![Ko-fi](https://img.shields.io/badge/Ko--fi-buy%20us%20a%20coffee-FF5E5B?logo=ko-fi&logoColor=white)](https://ko-fi.com/wavexradio)

**[🌐 wavexradio.com/dm32](https://wavexradio.com/dm32/)** · **[⚡ Install it now](https://wavexradio.com/dm32/install)** · **[🛠 Build your radio](https://wavexradio.com/dm32/build)** · **[🧰 WaveX CPS](https://wavexradio.com/dm32/cps)** · **[🎨 Studio](https://wavexradio.com/dm32/studio)** · **[📖 Features](docs/FEATURES.md)** · **[📺 YouTube](https://www.youtube.com/@WaveX-Radio)**

**[▶ Watch the video tour](https://www.youtube.com/watch?v=DjnWMp19cbg)** · **[🎮 Try it in your browser](https://wavexradio.com/dm32/try)** · **[📡 Repeaters by ZIP code](https://wavexradio.com/dm32/repeaters)** · **[🩺 Radio check](https://wavexradio.com/dm32/check)** · **[💬 Discord](https://wavexradio.com/discord)** · **[☕ Support](https://ko-fi.com/wavexradio)**

<img src="screenshots/banner.png" alt="WaveX DM-32 screens: home, apps, Call, Text, P25, scope">

</div>

> [!IMPORTANT]
> **Back up first.** Run the [backup page](https://wavexradio.com/dm32/backup) once while the radio is still on Baofeng's firmware: it saves your calibration and channels. Unlike the UV-32, the DM-32 **can always go back to stock**: WaveX never writes the radio's update mode, so Baofeng's own firmware installs again with the same installer, even after a failed install.
>
> **You use this at your own risk.** Transmitting needs the right licence (amateur and/or GMRS). Read [Legal and safety](#legal-and-safety) before you key up.

---

## New in 1.8

- 🛠 **What people reported on 1.7 is fixed** ([#241](https://github.com/uv32-wavex/wavex-dm32/issues/241)): DMR channels no longer turn into TG 0 or "-", dual watch doesn't hang on a busy side B or miss the start of calls, leaving APRS or the Pager puts you back on your channel, and sides A and B each keep their own squelch. A clock you type is kept with the radio off.
- 🔇 **The radio doesn't transmit by itself on DMR**: the APRS app's emergency beeps and open microphone, the Morse app's CW beacon, fox and ARTS could key up a DMR talk group. They now work on FM only. The emergency position still goes out over DMR, once a minute. Share GPS follows your own voice only, and timed positions over DMR are at least a minute apart.
- 🎙 **M17 voice is clear**: no robotic sound behind the voice, and the speaker shuts when an M17 or D-STAR call ends (it could stay open).
- 📶 **D-STAR** (queztor, [#251](https://github.com/uv32-wavex/wavex-dm32/pull/251), [#252](https://github.com/uv32-wavex/wavex-dm32/pull/252), [#254](https://github.com/uv32-wavex/wavex-dm32/pull/254)): clearer receive, louder microphone, and a narrower transmit signal (1000 Hz deviation) that an IC-9700 reads better ([#175](https://github.com/uv32-wavex/wavex-dm32/issues/175), [#248](https://github.com/uv32-wavex/wavex-dm32/issues/248)). Whole text messages only, and the caller as CALL/SUFX. TOOLS > Radio check, key 8, steps the deviation.
- 🔊 **DMR, YSF, NXDN and dPMR microphone** 6 dB lower than in 1.7, which was too hot for many; still louder than 1.6.
- 💬 **Texts are kept with the radio off** ([#191](https://github.com/uv32-wavex/wavex-dm32/issues/191)), DMR texts and Chats included. Ham messages (73, QRZ?, QSY ...) among the quick texts (EA7JRS, [#233](https://github.com/uv32-wavex/wavex-dm32/pull/233)), and your grid and position as a quick text ([#189](https://github.com/uv32-wavex/wavex-dm32/issues/189)). Long pager messages are shown whole ([#164](https://github.com/uv32-wavex/wavex-dm32/issues/164)).
- 📞 **The Call app rings with dual watch on**, on side A or B, and a call that ended badly no longer blocks the next one.
- ⚡ **dPMR no longer slows or locks the radio** ([#213](https://github.com/uv32-wavex/wavex-dm32/issues/213), [#237](https://github.com/uv32-wavex/wavex-dm32/issues/237)). **The channel knob** counts every click, both ways ([#214](https://github.com/uv32-wavex/wavex-dm32/issues/214), wvunderground, [#245](https://github.com/uv32-wavex/wavex-dm32/pull/245)).
- 🏠 **Zone name** over a large channel name on the home screen ([#212](https://github.com/uv32-wavex/wavex-dm32/issues/212), wvunderground, [#246](https://github.com/uv32-wavex/wavex-dm32/pull/246)): Settings > Display & sound > Zone name. New fonts with digits of the same width, and number entry that shows what you type (Eric, [#205](https://github.com/uv32-wavex/wavex-dm32/pull/205)). The S-meter holds its peak (EA7JRS, [#218](https://github.com/uv32-wavex/wavex-dm32/pull/218)) and follows the signal in digital calls ([#242](https://github.com/uv32-wavex/wavex-dm32/issues/242)).
- 🔘 **PTT B** (thiccnugget, [#204](https://github.com/uv32-wavex/wavex-dm32/pull/204)): give it to SK1 or SK2 held in Settings > Keys, and talk on side B without leaving A.
- 🎯 **Tone scan and Hunt**: Tone scan finds CTCSS and names DCS codes the right way up, and puts your channel back. Hunt finds the frequency within about 0.01 MHz ([#201](https://github.com/uv32-wavex/wavex-dm32/issues/201)).
- 📡 **APRS** ([#188](https://github.com/uv32-wavex/wavex-dm32/issues/188)): packets decoded with dual watch or the battery saver on. More beacon times, from 2 to 60 minutes ([#220](https://github.com/uv32-wavex/wavex-dm32/pull/220)), key 9 deletes a station ([#221](https://github.com/uv32-wavex/wavex-dm32/pull/221)), wind gust and rain on weather stations ([#222](https://github.com/uv32-wavex/wavex-dm32/pull/222)), long station types shown whole ([#230](https://github.com/uv32-wavex/wavex-dm32/pull/230)); all by EA7JRS.
- 🟡 **WIRES-X**: the room list works on repeaters, openSPOT and WPSD ([#207](https://github.com/uv32-wavex/wavex-dm32/pull/207)), and rooms can be searched by name ([#243](https://github.com/uv32-wavex/wavex-dm32/pull/243)); both by W4PFI.
- 🔈 **Quieter**: no clicks from the speaker while scanning or on dual watch ([#216](https://github.com/uv32-wavex/wavex-dm32/issues/216)); an encrypted P25 trunked call stays silent from the start ([#178](https://github.com/uv32-wavex/wavex-dm32/issues/178)). The screen comes back after a PC read or from dark ([#215](https://github.com/uv32-wavex/wavex-dm32/issues/215)).
- 📻 **FM radio RDS**: accented letters and stations with several frequency lists ([#210](https://github.com/uv32-wavex/wavex-dm32/pull/210)). **ARS**: -1.6 MHz on Region 1 repeaters at 434.6-434.9875 MHz ([#211](https://github.com/uv32-wavex/wavex-dm32/pull/211)); both by EA7JRS. A channel set to FM on 27 MHz stays FM ([#202](https://github.com/uv32-wavex/wavex-dm32/issues/202)).
- 🧰 **On the website**: the [WaveX CPS](https://wavexradio.com/dm32/cps) and the [Channel Manager 1.4 beta](https://wavexradio.com/dm32/manager) know 1.8. Repeaters keep their own mode, separate TX and RX tones, and DMR settings ([#187](https://github.com/uv32-wavex/wavex-dm32/issues/187), [#244](https://github.com/uv32-wavex/wavex-dm32/issues/244)); OpenDMR / OpenGD77 files import ([#198](https://github.com/uv32-wavex/wavex-dm32/issues/198)); old Baofeng zones can be hidden ([#193](https://github.com/uv32-wavex/wavex-dm32/issues/193)); satellites with six-digit numbers ([#249](https://github.com/uv32-wavex/wavex-dm32/issues/249)). The backup page and installer ask again when a cable misses the first question ([#256](https://github.com/uv32-wavex/wavex-dm32/issues/256)), and FF FF is no longer read as a password ([#255](https://github.com/uv32-wavex/wavex-dm32/issues/255)).
- 🧱 **For developers**: the interface is split into modules (Eric, [#203](https://github.com/uv32-wavex/wavex-dm32/pull/203)), and the tests build on Fedora (vincentlarkin, [#238](https://github.com/uv32-wavex/wavex-dm32/pull/238)).

Thanks to everyone who tested the 1.8 builds and sent reports and fixes on GitHub and Discord.

## New in 1.7

- 🎛 **Every digital mode has its own channel settings** ([#166](https://github.com/uv32-wavex/wavex-dm32/issues/166)): Edit channel shows each mode's own rows, in the radio's words. DMR: color code, timeslot, talk group, call, RX list, My ID. P25: NAC, TX NAC, talk group, call, RX list, Hear, My ID. NXDN: RAN, TX RAN and the same. dPMR: color code, Talk to, call, RX list, Hear, My ID. YSF: Voice (DN or VW), DG-ID TX and RX, WIRES-X room. M17: CAN, Hear, Talk to, reflector and module. D-STAR: route, repeater, To (UR), reflector. "Default" means the radio's own setting, so channels from 1.6 work as before. A call the channel keeps quiet (another DG-ID, NAC, RAN, color code or CAN, or not for this channel) now says **MUTED** and why, in grey.
- 📇 **Contacts for every mode**: a page for each mode. DMR contacts you add and edit on the radio, and talk to without leaving your channel (David Arroyo, [#151](https://github.com/uv32-wavex/wavex-dm32/pull/151)); the talk groups the CPS loaded (**PC talk groups**, [#182](https://github.com/uv32-wavex/wavex-dm32/issues/182)); the last caller; P25 and NXDN talk groups, dPMR contacts, YSF rooms, FM IDs, and **RX lists** you make and change on the radio.
- 📡 **dPMR transmit** ([#82](https://github.com/uv32-wavex/wavex-dm32/issues/82)): ETSI TS 102 658 Mode 1 voice, with IDs as dPMR radios show them (7 digits, talk groups like 123456*, All call) and the channel's color code.
- 🟡 **YSF VW transmit**: full-rate voice as many Yaesu repeaters use, set per channel or for the radio, and no voice codec needed for it. **WIRES-X**: the node's rooms to pick from, FCS rooms by DTMF (EA7JRS, [#120](https://github.com/uv32-wavex/wavex-dm32/pull/120)), and requests that Pi-Star hotspots hear ([#159](https://github.com/uv32-wavex/wavex-dm32/issues/159)).
- 🔊 **Louder on the networks** ([#168](https://github.com/uv32-wavex/wavex-dm32/issues/168)): DMR, YSF DN, NXDN and dPMR voice 12 dB louder, with a limiter, since the DM-32's mic is low. **RPT OK** on the TX line once a DMR repeater answers.
- 🤫 **No squelch tail** ([#125](https://github.com/uv32-wavex/wavex-dm32/issues/125)): the speaker shuts the moment a strong FM carrier goes, and weak stations aren't chopped. No pops while scanning DMR channels, no buzz from a digital side B in dual watch ([#168](https://github.com/uv32-wavex/wavex-dm32/issues/168)). Dual watch hears a side B that listens for a tone or code, and the roger beep comes through repeaters whole, on DCS channels too ([#159](https://github.com/uv32-wavex/wavex-dm32/issues/159)).
- 🔗 **Reflectors**: "This channel" links the channel's own reflector or room when you press Link. **DMR+ reflectors** and the DMRGateway prefix (EA7JRS, [#105](https://github.com/uv32-wavex/wavex-dm32/pull/105)). The P25 and NXDN parrot as On / Off.
- 💬 **Chats** (David Arroyo, [#162](https://github.com/uv32-wavex/wavex-dm32/pull/162), [#155](https://github.com/uv32-wavex/wavex-dm32/pull/155)): DMR texts as conversations, by person or talk group, and screens that no longer flicker. **Texts with Baofeng's own firmware** read and answered, and call alerts both ways ([#75](https://github.com/uv32-wavex/wavex-dm32/issues/75)). The Call app rings other makes with call alerts ([#161](https://github.com/uv32-wavex/wavex-dm32/issues/161)); with an ID typed, its P1 (group) and P2 (private) now call on the channel you were on, and in Region 1 its call channel is 433.450 MHz unless you set one inside 430-440 MHz ([#183](https://github.com/uv32-wavex/wavex-dm32/issues/183)).
- ⚡ **Quick settings** (remko janse, [#153](https://github.com/uv32-wavex/wavex-dm32/pull/153)): a short page with the channel's own talk group, slot and color code, and more settings. Put it on a key in Settings > Keys (a new install has it on SK2 held).
- 🕐 **The radio's own clock** (Eric, [#157](https://github.com/uv32-wavex/wavex-dm32/pull/157)): the time is kept with the radio off, and set from the GPS. **FM radio**: RDS programme type, traffic news, RadioText+, the clock time and other frequencies, with de-emphasis by region (EA7JRS, [#122](https://github.com/uv32-wavex/wavex-dm32/pull/122)).
- 📍 **Waypoints** ([#167](https://github.com/uv32-wavex/wavex-dm32/issues/167)): 20 named places, saved where you are or typed, with distance, bearing and GO TO. The CPS reads and writes them.
- 🛰 **Satellites** (David Arroyo, [#163](https://github.com/uv32-wavex/wavex-dm32/pull/163)): FM on the pass, then the radio back as it was. **IMAGES** tile: SSTV and SSDV (EA7JRS, [#123](https://github.com/uv32-wavex/wavex-dm32/pull/123)).
- 🧠 **Better decoding**: the D-STAR header and the M17 LSF read at the start, so the first words aren't lost, and M17 GNSS and text (EA7JRS, [#117](https://github.com/uv32-wavex/wavex-dm32/pull/117), [#118](https://github.com/uv32-wavex/wavex-dm32/pull/118), [#113](https://github.com/uv32-wavex/wavex-dm32/pull/113)). Soft decision for M17 and NXDN, and NXDN 9600 through its own filter (EA7JRS, [#94](https://github.com/uv32-wavex/wavex-dm32/pull/94)). Encrypted P25 calls are silent from their first frame ([#178](https://github.com/uv32-wavex/wavex-dm32/issues/178)).
- 🧰 **Winlink over KISS** (EA7JRS, [#107](https://github.com/uv32-wavex/wavex-dm32/pull/107)) and **band plan notes** that say when a frequency isn't meant for the mode (EA7JRS, [#100](https://github.com/uv32-wavex/wavex-dm32/pull/100)).
- 🖥 **Screens**: Settings rows wrap instead of cutting names, scroll bars, key hints written out, frequency digits that don't jump, 6.25 kHz frequencies shown whole, and every time in your 12 or 24 h format. **VFO-A / VFO-B** on the name line, with the shift and the tone beside it, and **Back** stops a scan (EA7JRS, [#180](https://github.com/uv32-wavex/wavex-dm32/pull/180)).
- 🧰 **On the website:** the [WaveX CPS](https://wavexradio.com/dm32/cps) and the [WaveX Channel Manager 1.3.1 beta](https://wavexradio.com/dm32/manager) read and write everything new in 1.7: each mode's own settings, DMR contacts, waypoints, and receive lists in WaveX CSV files. Boxes with a list open on one click. In the CPS: FM radio presets, bulk edit of ticked channels, and Up / Down to move a channel in its zone ([#158](https://github.com/uv32-wavex/wavex-dm32/issues/158)).

Thanks to everyone who tested the 1.7 builds and sent reports, captures and ideas on GitHub and Discord.

Older versions (1.1 to 1.6): their notes are on the [releases page](../../releases) and at [wavexradio.com/dm32/releases](https://wavexradio.com/dm32/releases).

## Why

The DM-32 has a colour screen, GPS, a DMR baseband and a fast processor, and the stock firmware uses a fraction of it. WaveX is written from scratch in C for the radio's C-SKY CK803S, with its own UI, its own radio logic and its own digital modes.

## Highlights

| | |
|---|---|
| 📱 **Phone-style apps** | The WaveX look from the UV-32: home card, app grid and a dock (Call, Text, Radio, Settings). 8 themes plus Auto, brightness, dimming, your own boot picture and sound. |
| 📞 **Call app** | Private DMR calls like a phone: keypad, ringing, answer and decline, recents and redial. Call sign and name from the DMR ID database, with distance and direction. |
| 📶 **DMR** | Tier II voice, talkgroups, contacts, talker alias, roaming, emergency, call alert, radio check, Tier III trunking receive, privacy with your own keys. Answers the radio checks, call alerts and texts of Baofeng's own firmware and the other makes. |
| 🚓 **P25 and trunking** | P25 Phase 1 receive and conventional transmit; P25 trunking receive follows the control channel and its alternates, with talkgroup hold and lockout. |
| 🔀 **More digital modes** | NXDN 4800/9600 with trunking receive, Yaesu System Fusion (DN and VW) with **WIRES-X room control**, M17 (Codec 2), D-STAR, dPMR, reflector linking through hotspots. Each channel keeps its own digital settings (NAC, RAN, DG-IDs, CAN, reflector). |
| 📡 **Repeaters near you** | Type your ZIP code at [wavexradio.com/dm32/repeaters](https://wavexradio.com/dm32/repeaters): the repeaters around you go into the radio, and it shows the nearest by GPS with offset, tone, distance and direction. No reflash. |
| 🛰 **Satellites** | Fresh orbits from the website; the radio works out the passes to the second, points you and follows Doppler on both links. APRS through the ISS. |
| 🧰 **WaveX CPS** | Plug in the cable and open [wavexradio.com/dm32/cps](https://wavexradio.com/dm32/cps): zones and channels (import from CHIRP), repeaters, satellites, contacts and the DMR ID database, settings, Studio and live tools, all without reinstalling. The classic [My radio](https://wavexradio.com/dm32/radio) page is still there, and the [Channel Manager](https://wavexradio.com/dm32/manager) works offline. |
| 🌐 **Network on the cable** | The radio as a live web page at 10.73.0.1 over the programming cable, and rigctld on port 4532 for ham programs. Also MMDVM hotspot, KISS TNC and CAT. |
| 📍 **GPS, APRS, waypoints** | Position, grid, compass, APRS with smart beaconing, waypoints with distance and direction, Share GPS over DMR. |
| 📈 **Scope, signal graph, hunt** | Spectrum scope with waterfall, marker, S units and peak hold, needle S-meter, signal graph, fox hunt with mode detection and a list of what it found, tone finder, VOR. |
| 📻 **Analog and extras** | FM with CTCSS/DCS, roger, 1750 Hz, air band and CB receive (AM), wide receive to 1300 MHz, broadcast FM with RDS and presets, NOAA weather with SAME alerts, POCSAG and FLEX pagers, SSTV send and receive, SSDV, Morse with a CW beacon and fox. |
| 🎮 **Games** | Snake, Tetris, Flappy and Pac-Man. On a DMR radio. |

Full list: **[docs/FEATURES.md](docs/FEATURES.md)**

<div align="center">
<img src="screenshots/call.png" width="200"> <img src="screenshots/p25.png" width="200"> <img src="screenshots/repeat.png" width="200"> <img src="screenshots/wiresx.png" width="200">
</div>

## Install it in 5 minutes

You need: a DM-32 (DM-32UV), its USB programming cable (two-pin K-plug), and **Chrome or Edge on a computer** (they support Web Serial).

1. **Back up first:** run the [backup page](https://wavexradio.com/dm32/backup) once, with the radio on Baofeng's firmware.
2. Close Baofeng's CPS and CHIRP.
3. **Update mode:** radio off, cable in, then hold **PTT** and **SK1** while turning it on, until the green light shows. (Or, new in 1.2 and still beta: pick **No keys** in the installer, leave the radio off and switch it on after clicking Connect and install.)
4. Open **[the web installer](https://wavexradio.com/dm32/flash)** and click **Get the free codec** for digital voice (any Baofeng version works, 01.032 to 01.050; or pick your own Baofeng file).
5. Click **Connect and install** and choose the cable's port. About 1 to 2 minutes; the radio restarts into WaveX.

**Then make it yours:** turn the radio on normally with the cable in and open the [WaveX CPS](https://wavexradio.com/dm32/cps) for channels, repeaters, satellites, settings and Studio (or the classic [My radio](https://wavexradio.com/dm32/radio) page).

Offline: `firmware/wavex-dm32-1.8-installer.html` is the same installer as one file. Every version, each with its installer, firmware, source and SHA-256 checksums: [wavexradio.com/dm32/releases](https://wavexradio.com/dm32/releases).

**The voice codec:** WaveX does not contain Baofeng's voice codec. The installer takes it from Baofeng's own free DM-32 firmware on your computer and writes it to its own slot on the radio.

**Sound on TETRA calls:** this needs ETSI's speech tables, which WaveX does not contain either. Pick the zip you download from ETSI in the one-file installer ([how](docs/GUIDE.md), under TETRA).

## Build from source

```sh
sh tools/build-csky-toolchain.sh     # C-SKY GCC, installs to ~/tc
make                                 # -> build/wavex-dm32.bin
python3 tools/make_flasher.py 1.8    # -> build/wavex-dm32-installer.html
make sim                             # desktop simulator
make test                            # the tests on the PC
sh wasm/build.sh                     # the browser emulator on wavexradio.com
make demo                            # the browser emulator, served on your computer
```

`firmware/wavex-dm32-1.8.bin` is the published 1.8 image; `make` builds the current checkout. Personal builds: `make EXTRA=-DWAVEX_MINE` adds your own channel list as a zone; make `src/mine.h` from a CHIRP .csv with `tools/gen_mine.py` (it is never part of this repository).

### UI layout

- [`src/ui.h`](src/ui.h) is the radio-facing interface. [`src/ui/core.c`](src/ui/core.c) owns the active screen, input priority, and entry, exit, and interruption policy. [`app_views.c`](src/ui/app_views.c) routes foreground drawing and ordinary keys to separately compiled screens.
- Screens own their state. [`receiver_tools.c`](src/ui/receiver_tools.c) contains VOR and the frequency counter; [`sweep_tools.c`](src/ui/sweep_tools.c) contains Scope and Hunt, including the waterfall storage reused by the WIRES-X rooms list. Shared list, overlay, chrome, drawing and formatting code lives beside them. [`preferences.c`](src/ui/preferences.c) owns the Settings values and saved layout; [`settings_view.c`](src/ui/settings_view.c) owns navigation through those values.
- [`tick.c`](src/ui/tick.c) calls the UI phases in order. Keep background services independent of which screen is open where appropriate (for example RDS while FM plays); don't move destructive event reads or expiry across the redraw gates. Keep partial redraws in the owning screen: the physical display has no framebuffer.
- [`weather_view.c`](src/ui/weather_view.c) owns both the Weather app and SAME alert presentation. The shell switches to the alert without running ordinary app-entry logic.
- [`channel_views.c`](src/ui/channel_views.c) owns Channels, Zones, Find, and the channel editor. The shared multi-tap state lives in [`name_entry.c`](src/ui/name_entry.c); the separate Settings number-entry page lives in [`number_entry.c`](src/ui/number_entry.c).
- [`radio_views.c`](src/ui/radio_views.c) owns Scan, Dual watch, Repeaters, Recent, and Key test. [`text_view.c`](src/ui/text_view.c) keeps the shared Text/Chats composer and refresh state together; Inbox, Pager, Contacts, Reflectors, Call, and SSTV have their own modules.
- The firmware, desktop simulator, sanitizer build, and browser emulator share the `UI_SRC` list in [`Makefile`](Makefile). For UI changes, `make sim && sh tests/flicker_test.sh` checks partial redraws, and `make asan` exercises the simulator under address and undefined-behavior sanitizers.

## Status

| | |
|---|---|
| ✅ Confirmed on a real radio | Install with the WaveX installer, receive, transmit, screen, keys and apps, repeaters and satellites sent from the website, app hiding from the builder |
| 🧪 Tested in an emulator or on the bench only (feedback welcome) | Going back to stock from WaveX, WIRES-X room control on air, the network page and rigctld with real ham programs, P25/NXDN trunking on a live system |

If you try something from the second row, please [open an issue](../../issues/new) with what happened.

## Legal and safety

- **By default, transmit is locked in the firmware** to the US amateur bands (144–148 MHz, 420–450 MHz) and GMRS. Everything else is receive-only. A build can instead be **listen only**, or, after the user accepts a disclaimer, use the radio's factory range.
- No trunked transmit, no encrypted transmit on P25/NXDN, no encryption on ham or GMRS, no 220 MHz or CB transmit, and never on 406.0-406.1 MHz (the emergency beacons' band) in any build.
- What the radio sends by itself (APRS beacons, the CW beacon and fox, ARTS, frames from the PC) waits when it has been on the air for half of the last 6 minutes, and follows your IARU region. PTT is never held back.
- You need an **amateur licence** for the ham bands and a **GMRS licence** for GMRS (US). Check your own country's rules.
- No warranty. Not affiliated with or endorsed by Baofeng. Baofeng is a trademark of its owner.

## Community and support

- **[💬 Discord](https://wavexradio.com/discord)**: live help, setups, feature ideas and release news.
- **[🗺 Roadmap](https://wavexradio.com/roadmap)**: see what's being built and vote on what comes next.
- **[☕ Ko-fi](https://ko-fi.com/wavexradio)**: WaveX is free and stays free. Tips pay for test radios and hosting.

## Contributors

In 1.8: **queztor** (D-STAR receive, transmit and texts), **Eric** (the interface in modules, fonts and number entry), **W4PFI** (WIRES-X rooms), **wvunderground** (channel knob, zone name), **thiccnugget** (PTT B), **vincentlarkin** (building on Fedora) and **EA7JRS** (APRS, RDS, ARS, S-meter, texts).

Thanks to **Manuel EA7JRS** (APRS, GPS, compass, S-meter, scan, distances, reflectors; in 1.7 WIRES-X FCS rooms, DMR+ reflectors, IMAGES and SSDV, the D-STAR header and M17 LSF, GNSS and text, soft-decision M17 and NXDN, Winlink over KISS, band plan notes, RDS and the VFO name line; in 1.6 MESSAGES, DIGITAL, dual watch, XLX, C4FM GPS, the DG-ID for each channel, D-STAR lock and reflectors, APRS decoding, ARS, CAT and the Beep level; in 1.5 the P25 receiver, roaming, weather and SAME, satellites, scope, VOR, SSDV, the tone finder, CW beacon, fox and ARTS, APRS group watch, LED patterns, the audio settings and the transmit limits), **Jlecouffe** (SSTV, POCSAG, the computer page), **W4PFI** (YSF through hotspots), **remko janse** (the FLEX pager, FM radio presets and Quick settings), **Eric** (the local demo, the Apps screen, flicker-free lists and the radio's own clock) and **David Arroyo** (DMR repeater answers and tones, DMR contacts on the radio, Chats and FM on satellite passes) for their pull requests, and to everyone who tested and reported on Discord and GitHub.

## License

GPL-3.0, see [LICENSE](LICENSE). Parts: the P25 IMBE vocoder by Pavel Yazev (GPL), the MBE 2400 front end and Golay code from Radio Foundry (MIT, notices kept in the files), Codec 2 (LGPL), SSTV receive ported from PicoSSTV by Jonathan P Dawson (MIT, notice in `src/sstv.c`). D-STAR and YSF follow the JARL and Yaesu specifications, with DM32-nxdn-p25 by lyra XE1POC (GPL-3.0) and MMDVMHost as references for the frame details (D-STAR header interleave and bit orders, YSF framing; noted in `src/dstar.c` and `src/ysf.c`). The installer's no-keys way is ported from RadioFoundry's web flasher and carries its universal loader (MIT, the notice is in `tools/flasher-template.html`). Reflector lists: D-STAR from DStarGateway's DStar_Hosts.json (G4KLX) and the reflector names of PA7LIM's BlueDV host lists (DPlus, DExtra, DCS), M17 from the M17 Project's host files (reflector data by DVRef, CC BY 4.0); see `src/dstar_refl.h` and `src/m17_refl.h`. Voice frame repeat and mute follow the P25 vocoder standard (TIA-102.BABA). FLEX is written from multimon-ng's FLEX decoder (GPL). SSDV follows Philip Heron's ssdv (GPL-3.0) and RadioLib's SSDVClient (MIT); its Reed-Solomon code is Phil Karn's (KA9Q, LGPL; the notice is in `src/rs8.c`). TETRA receive (`src/tetra/`) is the decoder of DM32-NK by EA1NK, with the work of the M17Forge contributors and lyra XE1POC (GPL-3.0), which is partly ported from pyopower's portapack-tetra (GPL-3.0-or-later) and uses parts of tetra-kit (GPL-3.0), arancormonk's mbelib-neo (GPL-2.0-or-later) and RadioFoundry (MIT, `src/tetra/LICENSE-MIT`); the way to get 32 kHz samples out of the HR_C7000 and the receive filter's correction are theirs too (`src/tetra/THIRD_PARTY`). The VOR list is from OurAirports (public domain), the SSTV transmit timings from N7CXI's mode specifications.

<div align="center">

⭐ **If WaveX is useful to you, a star helps other DM-32 owners find it.**

[💬 Join the Discord](https://wavexradio.com/discord) · [☕ Buy us a coffee](https://ko-fi.com/wavexradio)

</div>
