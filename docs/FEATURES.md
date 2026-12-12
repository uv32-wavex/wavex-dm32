# WaveX DM-32 features (0.6.1)

[x] works on the radio  [b] built and checked in the simulator, not yet on the radio  [ ] to do


## 1.4
- [x] P25 receive: damaged voice frames repeated or muted (TIA-102.BABA), no squawks; receive audio collected by a timer interrupt, no drop-outs while the screen updates; same repeat and mute on NXDN, YSF, dPMR
- [x] Digital transmit (P25, NXDN, YSF, M17, D-STAR) keeps up when the main loop is slow; P25 voice unit built in the slot interrupt when the queue runs low; PTT again while an over ends starts a new one
- [x] NXDN: a call needs a VCALL with a good CRC (or a whole SACCH superframe), 4800 and 9600; no false calls on noise
- [x] YSF: standard wide deviation and a lead-in preamble (hotspots and repeaters decode it) (W4PFI, #63)
- [x] Tools > Reflectors: D-STAR / M17 / P25 / NXDN / YSF / DMR gateway commands; D-STAR Route: Gateway header for MMDVMHost (EA7JRS, #59)
- [x] Air band always AM; HUNT finds the mode from decoded frames; a channel made from the VFO keeps the mode
- [b] Settings > Decoders no longer stops P25 / NXDN / YSF / M17 / D-STAR / dPMR receive; the APRS app listens in FM on the APRS frequency
- [x] DMR unchanged from 1.3
## APRS group watch, Group page and EAI (EA7JRS, on 1.4)
- [b] Group watch (ARTS-like, by APRS): five callsigns (* on a station's card), IN / OUT by time unheard (5 to 60 min) and by distance (5 to 100 km), a banner and chimes on the change; poll: "ping" to the silent ones; "ping" answered "pong, 73!" (as the tracker)
- [b] Group page (5 in the list; after Yaesu's GM): members with distance, bearing and age; # radar (the map with the group only); OK the card (GO TO, message); * ping, 0 ping all, 1 a quick text to all IN
- [b] EAI by message: "EAI <code>" from a member starts your emergency for 1 to 50 min, "EAI STOP <code>" ends it; answers "EAI ON nmin" / "EAI OFF"; no answer to a wrong code or sender; off by default
- [b] Emergency signal on the channel: half-second beeps every 2.5 s, or the microphone open 50 s of every 60; "SOS DE call" in Morse at the start and every 10 min
- [b] Man down: no key for 5 to 30 min starts the emergency, with a warning 30 s before
- [b] ARTS as Yaesu's: with the channel's or the VFO's DCS code, a poll of about a second every 25 s (15 / 30), IN RANGE / OUT OF RANGE (four polls unheard) with a banner and chimes, callsign in Morse every 10 min (Morse app > CW beacon > Mode: ARTS); not tried against a Yaesu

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
