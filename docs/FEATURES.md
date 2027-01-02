# WaveX DM-32 features

[x] works on the radio  [b] built and checked in the simulator, not yet on the radio  [ ] to do


## Next (not released yet)
- [b] TETRA receive (DIGITAL > TETRA): searches a 10 MHz band (380-400, 410-470 MHz) in a minute or so and lists the networks: frequency, network code (as 204-641), level, area and whether the cell has encryption; OK stays on one and shows signal, quality, colour code and offset. Digits type a frequency, and it opens on the last cell heard. A cell shows its calls: the talkgroup, who talks and how long, and the talkgroups heard; OK marks them, # hears only the marked ones. Clear calls play once the ETSI speech tables, which may not be passed on, are added on your own computer (the installer takes them from the zip you download from ETSI, or tools/tetra_tables.py); encrypted calls are shown and stay silent. Direct mode too (# after a frequency, or 0): radios that talk to each other without a network, also through a repeater or gateway, on the same page. Text and status messages sent in clear have a page of their own (in memory only, never saved). A TETRA channel in a zone (P1 on the calls saves one, P1 on the list every cell found, in a zone for each band, or the channel editor's mode) starts it by itself, with the call on the home screen; scans and dual watch skip it. Receive only. The decoder is DM32-NK's (EA1NK, the M17Forge contributors, lyra XE1POC).

## 1.8
- [x] What people reported on 1.7 is fixed (#241): DMR channels no longer turn into TG 0 or "-", dual watch doesn't hang on a busy side B or miss the start of calls, leaving APRS or the Pager puts you back on your channel, and sides A and B each keep their own squelch. A clock you type is kept with the radio off.
- [x] The radio doesn't transmit by itself on DMR: the APRS app's emergency beeps and open microphone, the Morse app's CW beacon, fox and ARTS could key up a DMR talk group. They now work on FM only. The emergency position still goes out over DMR, once a minute. Share GPS follows your own voice only, and timed positions over DMR are at least a minute apart.
- [x] M17 voice is clear: no robotic sound behind the voice, and the speaker shuts when an M17 or D-STAR call ends (it could stay open).
- [x] D-STAR (queztor, #251, #252, #254): clearer receive, louder microphone, and a narrower transmit signal (1000 Hz deviation) that an IC-9700 reads better (#175, #248). Whole text messages only, and the caller as CALL/SUFX. TOOLS > Radio check, key 8, steps the deviation.
- [x] DMR, YSF, NXDN and dPMR microphone 6 dB lower than in 1.7, which was too hot for many; still louder than 1.6.
- [x] Texts are kept with the radio off (#191), DMR texts and Chats included. Ham messages (73, QRZ?, QSY ...) among the quick texts (EA7JRS, #233), and your grid and position as a quick text (#189). Long pager messages are shown whole (#164).
- [x] The Call app rings with dual watch on, on side A or B, and a call that ended badly no longer blocks the next one.
- [x] dPMR no longer slows or locks the radio (#213, #237). The channel knob counts every click, both ways (#214, wvunderground, #245).
- [x] Zone name over a large channel name on the home screen (#212, wvunderground, #246): Settings > Display & sound > Zone name. New fonts with digits of the same width, and number entry that shows what you type (Eric, #205). The S-meter holds its peak (EA7JRS, #218) and follows the signal in digital calls (#242).
- [x] PTT B (thiccnugget, #204): give it to SK1 or SK2 held in Settings > Keys, and talk on side B without leaving A.
- [x] Tone scan and Hunt: Tone scan finds CTCSS and names DCS codes the right way up, and puts your channel back. Hunt finds the frequency within about 0.01 MHz (#201).
- [x] APRS (#188): packets decoded with dual watch or the battery saver on. More beacon times, from 2 to 60 minutes (#220), key 9 deletes a station (#221), wind gust and rain on weather stations (#222), long station types shown whole (#230); all by EA7JRS.
- [x] WIRES-X: the room list works on repeaters, openSPOT and WPSD (#207), and rooms can be searched by name (#243); both by W4PFI.
- [x] Quieter: no clicks from the speaker while scanning or on dual watch (#216); an encrypted P25 trunked call stays silent from the start (#178). The screen comes back after a PC read or from dark (#215).
- [x] FM radio RDS: accented letters and stations with several frequency lists (#210). ARS: -1.6 MHz on Region 1 repeaters at 434.6-434.9875 MHz (#211); both by EA7JRS. A channel set to FM on 27 MHz stays FM (#202).
- [x] On the website: the [WaveX CPS](https://wavexradio.com/dm32/cps) and the [Channel Manager 1.4 beta](https://wavexradio.com/dm32/manager) know 1.8. Repeaters keep their own mode, separate TX and RX tones, and DMR settings (#187, #244); OpenDMR / OpenGD77 files import (#198); old Baofeng zones can be hidden (#193); satellites with six-digit numbers (#249). The backup page and installer ask again when a cable misses the first question (#256), and FF FF is no longer read as a password (#255).
- [x] For developers: the interface is split into modules (Eric, #203), and the tests build on Fedora (vincentlarkin, #238).

## 1.7
- [x] Each digital mode's own channel settings (record byte 28 bit 7; chmode.c), "Default" = the radio's own, so 1.6 channels work as before: DMR color code, timeslot, talk group, call, RX list, My ID; P25 NAC (or Any), TX NAC, talk group, call, RX list, Hear, My ID; NXDN RAN, TX RAN and the same; dPMR color code, Talk to, call, RX list, Hear, My ID; YSF Voice (DN / VW), DG-ID TX and RX, room; M17 CAN, Hear, Talk to, reflector and module; D-STAR route, repeater, To (UR), reflector, number and module (#166)
- [x] A call the channel keeps quiet shows MUTED in grey on the home card, and why (DG-ID, NAC, RAN, CC, CAN, or not for this channel)
- [x] Contacts: a page for each mode, each with its settings; DMR contacts made and edited on the radio, 255 in name order, sector 0xFBC000 (David Arroyo, #151); PC talk groups, the names the CPS loaded (#182); Last heard; P25 and NXDN talk groups, dPMR contacts, YSF rooms, FM IDs; the 16 RX lists made and edited on the radio
- [x] dPMR transmit: ETSI TS 102 658 Mode 1, peer to peer (header, superframes, end frame); 7-digit IDs as dPMR radios show them, talk groups with * in the last places, the all call, the colour code (#82)
- [x] YSF VW (full-rate voice) transmit, per channel or the radio's default (x[50] bit 5); no voice codec needed for it
- [b] DMR, YSF DN, NXDN and dPMR voice 12 dB louder, with a limiter (the DM-32's mic is low); RPT OK on the TX line once a DMR repeater answers (#168)
- [x] Squelch tail: a strong FM carrier that drops shuts the speaker at once, weak stations keep the short hold; Radio check "tails cut" (#125). No pops scanning DMR channels, no buzz from a digital side B (#168)
- [x] Dual watch hears a side B that listens for a tone or code (#159)
- [b] Roger beep whole through repeaters, on DCS channels too; WIRES-X requests with a lead-in that Pi-Star hotspots hear (#159); room lists, FCS search and FCS rooms by DTMF (EA7JRS, #120)
- [x] Reflectors: This channel links the channel's own reflector or room; DMR+ reflectors and the DMRGateway prefix (EA7JRS, #105); P25 and NXDN parrot On / Off
- [x] Chats: DMR texts as conversations, by person or talk group; screens without flicker (David Arroyo, #162, #155)
- [b] DMR texts from Baofeng's own firmware (D-SMS, H-SMS, M-SMS) read and answered, call alerts both ways (#75); the Call app rings another make with call alerts (#161)
- [x] Call app: with an ID typed, P1 (group) and P2 (private) call on the channel the radio was on; in Region 1 a Call freq outside 430-440 MHz becomes 433.450 MHz (#183)
- [x] Quick settings on a key, SK2 hold on a new install: the channel's talk group, slot and color code, then more settings (remko janse, #153)
- [x] The radio's own clock (RTC) keeps the time with the radio off; CLOCK, Up: the GPS time beside the radio's clock, OK sets it (Eric, #157)
- [b] FM radio RDS: programme type, traffic news, RadioText+, clock time, other frequencies; de-emphasis by region (EA7JRS, #122)
- [x] Waypoints: 20 named places (sector 0xFBD000), saved where you are or typed, with distance, bearing and GO TO; 1.6's three come over as Point 1-3; read and written by the CPS (#167)
- [b] Satellites: FM on the pass, then the radio as it was (David Arroyo, #163)
- [x] IMAGES tile in SSTV's place: SSTV and SSDV (SSDV out of TOOLS) (EA7JRS, #123)
- [b] D-STAR header and M17 LSF read at the start, so the first words aren't lost; M17 GNSS and text (EA7JRS, #117, #118, #113)
- [b] M17 and NXDN receive by soft decision; NXDN 9600 through its own filter (EA7JRS, #94)
- [x] P25: an encrypted call (the link control's protected bit) muted from its first voice frame (#178)
- [b] Winlink over KISS (KISS on: x[45] bit 5) (EA7JRS, #107); band plan notes when a frequency isn't meant for the mode (EA7JRS, #100)
- [x] Screens: Settings rows wrap, scroll bars, key hints written out, frequency digits that don't jump, 6.25 kHz frequencies whole, times in the 12 / 24 h format; VFO-A / VFO-B with the shift and tone on the name line, Back stops a scan (EA7JRS, #180)

## 1.6
- [x] MESSAGES home tile: Inbox of everything received as text (APRS messages and bulletins, POCSAG, FLEX, DMR, WaveX, D-STAR and M17 texts; 16 newest until power-off, the same sender and text within ten minutes once), APRS messages, Pager and Text; badge with the new count; opening it clears the top bar's message icon (EA7JRS, #133)
- [x] DIGITAL home tile in P25's place: P25 trunking, Reflectors, WIRES-X, DMR check (out of TOOLS); M17, D-STAR and P25 receive share 11.6 KB (src/dvmem.h) (EA7JRS, #124)
- [x] DMR texts: banner with the sender (callsign from the ID database), screen wakes, message icon with the count until Text is opened (#136, bug 41)
- [x] DMR private calls: the screen wakes; not answered in 20 s: "Missed private call", chime, Recent calls entry, phone icon with the count (#136, bug 42)
- [x] Call app: typed ID + P2 = a standard DMR private call on the DMR channel or VFO in use; OK stays WaveX's ringing call on the Call freq (#136, bug 44)
- [x] DMR repeater counted as up only while heard on its colour code; OK beep, failure tones, "Repeater lost" (David Arroyo, #143)
- [x] Reflectors on DMR: XLX through DMRGateway (Base 64000), Link status (EA7JRS, #146)
- [x] YSF: each channel its own DG-ID (the channel's TG / ID field, 1-99); Edit channel shows DG-ID; Reflectors shows "(channel)"; WIRES-X commands with DG-ID 00 on such a channel (#142, bug 46; EA7JRS, #145)
- [x] C4FM GPS: Yaesu positions from the voice frames to the APRS list, the group watch and the home screen; Share GPS (Off by default) sends ours in YSF (EA7JRS, #99)
- [x] D-STAR: end-of-transmission pattern read (the call stops at once); six voice frames in a row that only noise decodes to mute the rest until a sync; the sync's polarity taken from the signal; lock kept over a missed sync (EA7JRS, #102, #112)
- [x] D-STAR reflectors: 295 REF, 612 XRF, 548 DCS (EA7JRS, #147)
- [x] APRS: Custom frequency (144.000-148.000 MHz, x[102..103]) (#111); third slicer on high-passed audio, one/two-bit FCS repair only when it reads as APRS (EA7JRS, #96, #116); symbol names, group messages, ALL/QST/CQ as bulletins, -12 stations not offered for messages (EA7JRS, #144)
- [x] ARS: the repeater offset from the region's band plan, Settings > Channel > ARS (was Auto offset), Off by default (EA7JRS, #98)
- [x] GPS: course smoothed from 10 km/h, 15 m steps when slow, kept when still; fixes averaged standing still; error in m or ft (EA7JRS, #149)
- [x] Dual watch with side B's whole state (channel, tone, squelch, decoder); B kept 5 s; a talk group picked on a DMR channel stays on the channel; Recent calls opens a channel; SSTV restores the radio (EA7JRS, #137)
- [x] Beep level (Mid, Low, High; x[45] bits 1-2); DTMF pair set before it starts; compass waits while receiving; Pager says receive only (EA7JRS, #140)
- [x] A refused transmission says why: no transmitter below 136 MHz (CB), marine receive only, 406.0-406.1 never, GMRS FM only, listen-only install, synthesizer not locked (EA7JRS, #135)
- [x] Tools > CB: # switches AM / FM (x[45] bits 3-4) (EA7JRS, #121)
- [x] FM radio presets kept over power-off (x[169..177], 8 presets; 1.5 wrote the last Settings rows over them)
- [x] DMR with Decoders On: no FM decoder on the DMR audio (#104)
- [x] FLEX fed every audio chunk again (remko janse, #115)
- [x] DMR check, key 0: raw page (last data header, first 48 octets of the packet, last three CSBKs) (#75)
- [x] CAT / rigctld: split, CTCSS, mode; saved 20 s after the last change (EA7JRS, #110)
- [x] Low-stack warning: kept in the crash log over a restart, a toast once, Radio check "Stack low" (EA7JRS, #119)
- [x] Flicker-free Settings and list rows (Eric, #141); Inbox and Pager rows three to a screen with the message on two lines; titles that don't fit drawn a size smaller

## 1.5
- [x] DMR with Baofeng's own firmware and other makes (#75): private call requests, radio checks (ETSI and Motorola forms) and call alerts answered; confirmed data acknowledged; Motorola TMS texts read and acknowledged; texts with their own header read. Settings > DMR & digital > DMR replies (On: answers only this radio's ID) and Text format (Standard, ETSI, Motorola); WaveX texts as in 1.4
- [x] Radio check and call alert sent as the standard CSBKs; a request's copies shown once
- [x] P25 receiver: integrate-and-dump C4FM, soft-decision Golay (Chase), syndrome table, NID flywheel; Radio check shows P25's DSP by part (EA7JRS, #85)
- [x] P25: the scan passes encrypted calls; encrypted voice muted
- [x] DMR roaming from Settings: Roaming On / Keep TG, Roam below, Roam after, Roam now (SK2 key); the card back on the channel's talk group after a call; DTMF lead-in (EA7JRS, #77, #66)
- [x] dPMR receive: the caller's and the called ID from CCHs with a good CRC (#83)
- [x] SSTV transmit: Robot 36/72, Martin M1/M2, Scottie S1/S2 with the VIS code, the start-up picture (whole or filling the frame) or a test card, the callsign in a bar and in Morse; FM, ham bands, not the satellite sub-bands; PC loopback test through the receiver
- [x] SSTV receive starts on the VIS code in its mode; a Morse ID is no line sync; SSTV keeps the radio in FM while open (EA7JRS, #90, #88)
- [x] FLEX pager 1600 bps 2-level (P2000), capcode filter, Pager mode and Page alert rows (remko janse, #60)
- [x] FM radio presets: 10, # saves, * lists (remko janse, #65); RDS name piece by piece, PI from corrected blocks, 2B radio text
- [x] Weather: SAME alerts for up to four counties, an alerts page, the NOAA channels with S-meters, APRS weather (EA7JRS, #56)
- [x] Satellites: sorted by the next pass, pass to the second, sky and pointing pages, Doppler on both links, SO-50's 74.4 Hz (EA7JRS, #48)
- [x] APRS by satellite (145.825, ARISS path), Japan 1200, South Korea (EA7JRS, #52); APRS QSY (#70); APRS+ themes (#58)
- [x] APRS group watch: in / out of range, radar, ping and poll (answered only with Answer queries on), man down, emergency signal (EA7JRS, #71); My beacon page; Packet sound
- [x] Scope: frequency scale, marker, S units, peak hold, noise floor, a waterfall scaled to it, pause (EA7JRS, #53)
- [x] Hunt: a list of the six strongest signals found (1-6 listens, * clears); attenuator (0)
- [x] VOR: the nearest VORs (OurAirports), tune, ident check, the radial from the GPS (EA7JRS, #54)
- [x] SSDV images in FSK, 4800 / 2400 Bd, kept in flash (EA7JRS, #68)
- [x] Tone finder: CTCSS and DCS from the flat audio (EA7JRS, #45)
- [x] Morse app: CW beacon, fox and ARTS (EA7JRS, #44, #72), all Off until set
- [x] Repeaters with their mode (48-byte records), tools/repeaters.html (EA7JRS, #69)
- [x] IARU region (Auto from the GPS, or set) for what the radio sends by itself (EA7JRS, #50)
- [x] Audio: Mic TX for FM and for the digital modes, FM RX gain, digital RX AGC and RX gain (EA7JRS, #78, #76); Roger Off / On / Long / Low / Melody and Roger level
- [b] Mic meter while transmitting in the digital modes
- [x] Transmit: High power Full (default, as stock) or 5 W; never 406.0-406.1 MHz; factory range to 470 MHz; 50 % duty over 6 min for automatic sends (EA7JRS, #86); Freq trim in 0.1 ppm (#67)
- [x] Encryption refused on the ham bands of Region 1 only when the region is known
- [x] Outdoor theme (#75), LED patterns (EA7JRS, #57), screens drawn without clearing first (EA7JRS, #80, #74), Settings rows in one size, the Apps screen ring (Eric, #93)
- [x] Waypoints with an arrow, N E S W, distance and bearing; the compass asks to move for a heading; Time zone: # opens the UTC offset; the clock keeps counting when the GPS drops (EA7JRS, #46)
- [x] Call app keeps P1, P2, Back and OK while transmitting; hands-free talk ends after 3 min with no TX limit; Key lock on a held key unlocks too; GPS app * turns the GPS on and off
- [x] Signal path built at -O2 with queue barriers (EA7JRS, #81)
- [x] make demo: the browser emulator served locally (Eric, #51)
- [ ] VOX: taken out of 1.5 while it is rebuilt on the mic level the factory firmware reads (ADC channel 1); a level kept from 1.4 is cleared

### 1.5 in detail: DMR roaming (EA7JRS, #77; issue #66)
- [x] Roaming now works from Settings: it used to start only after Trunking had been used, and on DMR it judged the repeater by the last FM reading (so a look began only after a wake-up wasn't answered)
- [x] Settings > DMR > Roaming: Off / On / Keep TG: with Keep TG the talk group, slot and call type you were on go with you from repeater to repeater (the card says "TALKGROUP (roaming)"); a channel picked by hand ends it
- [x] Roam below (-90 to -115 dBm) and Roam after (5 s to 2 min); a change only for a repeater 6 dB better (or when this one isn't heard); at most 32 repeaters looked at (the Repeaters zone is nearest first)
- [x] A repeater that didn't answer a wake-up is left out for 5 minutes and the next best is taken
- [x] SK2 key: Roam now
- [x] The card goes back to the channel's talk group when a call ends with no destination (it showed TG 0)
- [x] Settings > FM > DTMF lead-in: 0.3 to 2 s of carrier before the dialer's first digit (repeaters, EchoLink)
- tests/roam_test.sh (needs build/sim): 10 checks

### 1.5 in detail: audio settings that say RX or TX (EA7JRS, #78; issue #76)
- [x] Settings > FM > "Mic TX" (it was "Mic"): the microphone gain, for FM and, unless set apart, the digital modes
- [x] Settings > DMR & digital > "Mic TX": the digital modes' own microphone gain (As FM, or 0-7), set when you key up in a digital mode
- [x] Settings > DMR & digital > "RX AGC" (it was "Digital level"), and "RX gain": the decoded voice's fixed gain when the AGC is off (-6 to +12 dB)
- [b] Transmitting FM, the home meter shows the microphone (the FD6818's mic amplitude, 6 dB a segment) in the S-meter's colours instead of the power level in red

## 1.4
- [x] P25 receive: damaged voice frames repeated or muted (TIA-102.BABA), no squawks; receive audio collected by a timer interrupt, no drop-outs while the screen updates; same repeat and mute on NXDN, YSF, dPMR
- [x] Digital transmit (P25, NXDN, YSF, M17, D-STAR) keeps up when the main loop is slow; P25 voice unit built in the slot interrupt when the queue runs low; PTT again while an over ends starts a new one
- [x] NXDN: a call needs a VCALL with a good CRC (or a whole SACCH superframe), 4800 and 9600; no false calls on noise
- [x] YSF: standard wide deviation and a lead-in preamble (hotspots and repeaters decode it) (W4PFI, #63)
- [x] Tools > Reflectors: D-STAR / M17 / P25 / NXDN / YSF / DMR gateway commands; D-STAR Route: Gateway header for MMDVMHost (EA7JRS, #59)
- [x] Air band always AM; HUNT finds the mode from decoded frames; a channel made from the VFO keeps the mode
- [b] Settings > Decoders no longer stops P25 / NXDN / YSF / M17 / D-STAR / dPMR receive; the APRS app listens in FM on the APRS frequency
- [x] DMR unchanged from 1.3

## 1.2
- [b] FM receive plays with Text alerts on (it was silent unless dual watch, scan or an app was open)
- [b] Squelch: only the noise reading opens it; the signal level only holds it open, from the radio's own quiet reading; SQ 4 for new installs; P1/P2 squelch kept after power-off
- [b] DMR: a call ends 1 s after its last voice (empty slots no longer count); 1.1.2's timing after transmitting
- [b] VOX listens to the mic; PTT takes over; 60 s limit; VOX TX on the home screen
- [b] YSF, NXDN, P25, M17, D-STAR: the carrier drops when PTT is released
- [b] Dual watch: side B shows only while heard; PTT doesn't turn it off. Battery saver listens between naps
- [b] SK1 cycles every mode again; YSF and D-STAR channels show their own mode
- [b] Per channel: squelch, power, AM / SSB receive, DMR receive talk group list (16 lists of 12 groups)
- [b] Zones: delete (* twice), copy an old radio zone (5), the zone in use kept when zones are added or deleted; Repeaters zone up to 250
- [b] Settings > Zones & region: hide WaveX's or the old zones, 27 time zones, APRS frequency and path, CB regions
- [b] Channel number entry on the home screen; LED setting (with a standby blink); Green theme; Radio ID in About
- [b] APRS map; APRS and Pager put your channel back; Pager: DAPNET 439.9875 and your own frequency
- [b] Installer: "No keys" (beta) through the radio's boot ROM with RadioFoundry's universal loader (checked against its radio simulator); the DM-32's bootloader ID checked first, only 0xC000 up written, each sector checked by CRC; update mode's first answer skips the cable's leftover bytes
- [b] Installer and builder: a red "still being worked on" box to tick before installing
- [b] Website: voice codec from every Baofeng build (01.032 to 01.050); backup Restore and Radio ID; more CSV layouts and zone splitting; own contacts in the ID database

## 1.1.1
- [x] DM-32s with firmware 01.050 (FD6818B radio chip, section B): detected at start-up; squelch closes on an empty channel and the signal meter reads right (checked on a 01.050 radio)
- [b] Cable port: set up only while the line is quiet, divisor from the real clock; Radio check shows bytes heard on the cable and clock / divisor

## 1.1
- [b] Your own zones stored on the radio: up to 128 zones and 4,000 channels (FM, DMR, NXDN, P25, YSF, M17, D-STAR); edit, add, delete and move on the radio; a new zone with # in Zones; the website's editor (CHIRP/CSV import) at wavexradio.com/dm32/zones
- [b] Find any channel by name across every zone (Tools, or 1 in a channel list); priority channel (7); scan all zones
- [b] Settings > Keys: SK1 short, and SK1 / SK2 / P1 / P2 held, set to an app or action
- [b] Any repeater offset: +-600k, 1.6M, 3M, 5M, 7.6M, 12M, or a custom one you type; any DMR talk group (Settings > Talkgroup = Custom, or type it in the Call app and press Group)
- [b] GPS track logger with GPX export on the website; NOAA 1050 Hz weather alert watch; satellite pass alarm; sleep timer
- [b] Talker alias send (your call sign); battery saver; watchdog (off by default) and crash log in Radio check
- [b] Freq counter (experimental), VOR ident (Morse ID; the bearing needs audio this radio can't sample), antenna check in the S-meter

## Radio
- [x] Boots, screen, keys (incl. SK1, SK2, PTT), GPS, battery, clock, time zones with daylight saving
- [b] FM receive on both RF sections (A classic, B newer); squelch, signal meter, air band AM
- [b] FM transmit with your radio's factory calibration (page at 0xA7000): Low ~1 W, Mid ~5 W, High full; ramps; no PA unless the PLL locks
- [b] CTCSS (51 tones) and DCS (104 codes, N/I) both ways; offsets; 1750 Hz burst (SK1 while transmitting); roger beep; DCS tail; TX limit; busy lock
- [b] Broadcast FM (SK2), NOAA weather, scan, dual watch, band scope
- [b] DMR Tier II receive and transmit: talkgroups, private calls, caller ID, color code, timeslot, codeplug TX contacts, your DMR ID (voice codec from your own Baofeng file, added by the installer)
- [ ] DMR through a repeater: TX timing aligned to the repeater (receive works; TX uses its own slot timing)
- [ ] NXDN 4800 receive (demodulator and frame decoder written, not yet in the menus), then transmit
- [ ] P25 Phase 1 receive and transmit, then trunking (needs the IMBE voice codec, written from scratch)
- [ ] DTMF, MDC-1200, VOX, DMR texts, hotspot, web channel editor
- P25 Phase 2: not planned (the HR_C7000 can't, and local Phase 2 systems are on 700/800 MHz, outside the DM-32)

## Channels
- [b] Your codeplug's zones and channels; WaveX zone (calling, NOAA, GMRS, MURS, marine, air guard); Memories (Tools > Save VFO); repeaters for your area loaded from wavexradio.com, nearest first from GPS (or your last GPS position)
- [b] Settings saved across power-off (one 4 KB sector at 0xFFF000; nothing else in the data flash is written)

## Apps
- [b] APRS (decode, distances, beacons, callsign), Pager (POCSAG), Satellites (own SGP4, passes, Doppler tuning), Recent, Contacts, Tools (key test, radio check, save VFO)

## Compared with stock DM32_NRF_049 (FD6818)
- Receive set-up on section A matches stock, including the 0x09 table
- 0x07 "no tone" now 0x046F as stock
- Stock's 53/4B/27/29 sets, its transmit gain set (0x300E6E4 with 1), the tone blocks at 0x300EA48 / 0x300EFD0 (3B/3C/3D/41, 70/72/58-5C) and the 0x43 values 205C/2028 are not called anywhere in that build (checked: direct calls at every halfword, calls from its RAM code, and their addresses as data). Stock only uses 0x43 = 4048 and 3028, as WaveX does. On this radio transmitted tones come from the HR_C7000, not the FD6818
- Section B values can't come from the NRF file (it's the classic-section build); WaveX keeps the set-up known to work on B
- HR_C7000 FM transmit and mic: comparison with stock still open (stock writes the modem through helper functions; being traced)
