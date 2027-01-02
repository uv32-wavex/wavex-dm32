# Using WaveX on the DM-32

For WaveX 1.8 on the Baofeng DM-32. What each key does, how to switch between channels, the VFO, zones, sides A and B and the modes, DMR and the other digital modes, every app and setting, and what to do when something does not work. Every screen here is the real firmware. You can try the keys in the [emulator](https://wavexradio.com/dm32/try) first. This guide is also on the website: [wavexradio.com/dm32/guide](https://wavexradio.com/dm32/guide).

**Contents:** [New in 1.8](#new18) · [New in 1.7](#new17) · [The keys](#keys) · [The home screen](#home) · [How do I ...](#howto) · [Zones, channels and the VFO](#channels) · [Scanning](#scan) · [Sides A and B, dual watch](#ab) · [Talking](#talk) · [DMR and the digital modes](#digital) · [FM broadcast radio](#fm) · [The apps](#apps) · [Settings](#settings) · [The PC pages](#pc) · [Troubleshooting](#trouble) · [Going back to stock](#stock)

<a id="new18"></a>

## New in 1.8

Where to find what is new. The rest of this guide has the details.

- **The radio never transmits by itself on a DMR talk group**: the APRS app's emergency beeps and open microphone, and the Morse app's CW beacon, fox and ARTS, are for FM channels only. On DMR the emergency still sends your position, once a minute.
- **Home**: the zone's name over a large channel name; Settings \> Display & sound \> **Zone name** turns it off. The S-meter holds its highest segment for about two seconds.
- **PTT B**: Settings \> Keys \> SK1 hold or SK2 hold. Hold that key to talk on side B; the card says TX B, and you are back on side A when you let go.
- **Squelch**: sides A and B each keep their own.
- **Texts** stay on the radio when it is off. In TEXT, <kbd>P1</kbd> and <kbd>P2</kbd> also bring 73, QRZ?, QRL?, QSY, QRX, QRT, QRV, THANKS, URGENT and, at the end, your grid and position.
- **APRS**: <kbd>&#35;</kbd> goes through more beacon times (2 to 60 minutes, After TX, Smart), <kbd>9</kbd> on a station's card takes it off the list, and weather stations show gust and rain.
- **DIGITAL \> WIRES-X**: <kbd>Up</kbd> searches the rooms by name.
- **TOOLS \> Tone scan** finds CTCSS tones and DCS codes, and gives your channel back when you leave.
- **D-STAR**: if another radio hears you badly, TOOLS \> Radio check, <kbd>8</kbd> steps the transmit deviation (1000 to 1400 Hz; 1000 to start).

<a id="new17"></a>

## New in 1.7

Where to find what is new. The rest of this guide has the details.

- **Edit channel** (<kbd>&#35;</kbd> on a channel in one of your zones): each digital mode has its own rows, in the radio's words: DMR (Color code, Timeslot, Talk group, Call, RX list, My ID), P25 (NAC, TX NAC, Talk group, Call, RX list, Hear, My ID), NXDN (RAN, TX RAN and the same), dPMR (Color code, Talk to, Call, RX list, Hear, My ID), YSF (Voice DN or VW, DG-ID TX and RX, Room), M17 (CAN, Hear, Talk to, Reflector, Module) and D-STAR (Route, Repeater, To (UR), Reflector). **Default** is the radio's own setting. The bottom line says what the keys do on each row.
- **Hear**: Every call, or My calls (your ID, your talk group, or one on the channel's RX list). A call the channel keeps quiet shows **MUTED** in grey on the home card, and why (DG-ID, NAC, RAN, CC, CAN, or not for this channel).
- **CONTACTS**: a page for each mode (<kbd>P1</kbd> <kbd>P2</kbd>): DMR contacts, P25 and NXDN talk groups, dPMR contacts, YSF rooms, FM IDs and **RX lists**. Each starts with that mode's settings (your IDs). DMR contacts: <kbd>OK</kbd> use, <kbd>0</kbd> text, <kbd>&#35;</kbd> edit, <kbd>&#42;</kbd> twice delete; the CPS's **PC talk groups** and **Last heard** are at the top. RX lists: <kbd>OK</kbd> opens one (an empty one starts a new list), then <kbd>&#35;</kbd> adds a talk group, <kbd>&#42;</kbd> twice takes one out, <kbd>0</kbd> names it.
- **dPMR** and **YSF VW** transmit with PTT. A YSF channel's Voice row picks DN or VW; CONTACTS \> YSF settings \> Voice sent is the radio's own.
- **Quick settings**: put it on a key in Settings \> Keys (a new install has it on SK2 held). On a DMR channel: its talk group, slot and color code first, then more settings.
- **DIGITAL \> Reflectors**: This channel links the channel's own reflector or room. On DMR: DMR+ reflectors and the Gateway prefix.
- **MESSAGES \> Chats**: DMR texts as conversations, one for each person or talk group. **TOOLS \> Waypoints**: up to 20 named places, with distance, bearing and GO TO. **IMAGES** (apps, page 3, where SSTV was): SSTV and SSDV.
- **CLOCK**: the radio's own clock keeps the time while it is off. <kbd>Up</kbd> shows the GPS time beside the radio's clock; <kbd>OK</kbd> sets the radio's clock from the GPS.
- **CALL**: with an ID typed, <kbd>P1</kbd> calls it as a talk group and <kbd>P2</kbd> as a private call, on the channel you were on (not the Call freq). In Region 1 the Call freq is 433.450 MHz unless you set one inside 430-440 MHz.
- **Home**: on the VFO the name line says VFO-A or VFO-B; at its right, the shift (+ or -) and the tone (T, TSQ, SQL, DCS). <kbd>Back</kbd> stops a scan where it is.

<a id="keys"></a>

## The keys

The numbers on the photo match the table. "Press" is a short press on the home screen. The side keys are SK1 (upper) and SK2 (lower).

<p><img src="guide/keys.jpg" width="360" alt="The DM-32 with numbered markers on its keys, knobs and side keys"></p>

*The DM-32 with WaveX: the keys and knobs, numbered as in the table.*

| Key | Press | Hold |
|---|---|---|
| 1 <kbd>PTT</kbd> | Talk while you hold it (see [Talking](#talk)). | - |
| 2 <kbd>SK1</kbd> | The mode button: from a channel to the VFO in FM, then AM, SSB, P25, DMR, NXDN, NXDN96, YSF, M17, D-STAR, dPMR, then back to the channels. | On the VFO: back to the channels. On a channel: the next ticked zone ([channel mode](#channels)). Settings \> Keys can give it another job. |
| 3 <kbd>SK2</kbd> | The broadcast FM radio. After a DMR group call on the VFO: talk back to that talk group. | Nothing, unless Settings \> Keys gives it a job. |
| 4 <kbd>OK</kbd> | The apps. | - |
| 5 <kbd>Back</kbd> | While typing: deletes a digit. | 1.5 s: lock the keys (home screen) or unlock them (any screen). PTT still works. |
| 6 <kbd>Up</kbd>  7 <kbd>Down</kbd> | The next or previous channel, or one step on the VFO. While scanning: on to the next one, that way. | - |
| 8 <kbd>P1</kbd> | Squelch down. | Nothing, unless Settings \> Keys gives it a job. |
| 9 <kbd>P2</kbd> | Squelch up. | Nothing, unless Settings \> Keys gives it a job. |
| 10 <kbd>0</kbd>-<kbd>9</kbd> | On a channel: a channel number. On the VFO: a frequency. | - |
| 11 <kbd>&#42;</kbd> | Swap sides A and B. While scanning: skip this channel. | 0.8 s: Monitor (the squelch held open) on or off. |
| 12 <kbd>&#35;</kbd> | Scan on or off. | - |
| 13 Channel knob | Turn: as <kbd>Up</kbd> and <kbd>Down</kbd> (in the FM radio it tunes 0.1 MHz). | - |
| 14 Volume knob | Turns the radio on and off, and sets the volume. | - |

While you transmit: <kbd>SK1</kbd> sends a 1750 Hz burst (repeater access), and on FM <kbd>0</kbd>-<kbd>9</kbd>, <kbd>&#42;</kbd> and <kbd>&#35;</kbd> send DTMF tones.

**Settings \> Keys** can change what a press of SK1 and SK2 does, and give SK1, SK2, P1 and P2 a job when held (0.7 s): FM radio, Flashlight, Monitor, Scan, Call app, S-meter, VFO / channel, Next zone, TX power, Key lock, Dual watch, Text app, GPS, Weather, Find channel or Quick settings; SK1 hold and SK2 hold also have PTT B (talk on side B). P1 and P2 holds work on the home screen only.

<a id="home"></a>

## The home screen

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/home_callouts.png" width="200" alt="The home screen with numbered callouts"><br><sub>The home screen on channel 1 of the Home zone, a strong signal heard.</sub></td></tr>
</table>

1. **Clock** from the GPS. It shows "--:--" until the first fix. Settings \> Display & sound sets 12 or 24 hours and the time zone.
2. **GPS pin**: green with a fix.
3. **Signal bars**.
4. **Battery**.
5. **Name** of the channel, with its zone above it (Settings \> Display & sound \> Zone name), or VFO-A / VFO-B. "TX" in red while you transmit.
6. **Dot**: green while a signal is heard, red while you transmit.
7. **Frequency** in MHz.
8. **A** or **B** (red): the side in use.
9. **Channel number** (blue), or **VFO**, or **SCAN** (red) while scanning.
10. **SQ 4**: the squelch level, or **MON** while the monitor holds it open (orange).
11. **Mode**: FM, DMR, P25 and so on, each in its own colour. **DW** (teal) appears with dual watch on.
12. **S-meter**: S1 to S9, then +20, +40, +60. The highest segment stays lit for about two seconds. It turns grey when the signal is muted (see below).
13. **S reading**, or while you transmit the power and the seconds.
14. **Detail line**: FM W or FM N (wide or narrow), + or - for a repeater offset, the tone (T100.0, D023N; "tx" before it when it is only sent). In digital modes: TS and CC for DMR, NAC for P25, and so on.
15. **Second card**: the other side ("SIDE B (\* swaps)"), or in a digital mode the call: talk group, its name and who is talking.
16. **Bottom card**: GPS satellites, battery volts and percent. Short messages appear over it.

**A signal without the right tone or code.** When the receive tone or code keeps a signal muted, the meter turns grey and the detail line says "no tone" or "no code"; once a message says "Muted: signal without tone" and the tone it heard, and "Hold \* to hear it". Holding <kbd>&#42;</kbd> (Monitor) opens it.

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/home_rpt.png" width="200" alt="A repeater channel: - offset, tx T100.0."><br><sub>A repeater channel: - offset, tx T100.0.</sub></td><td align="center" valign="top" width="220"><img src="guide/home_dmr.png" width="200" alt="A DMR call: talk group, name and caller."><br><sub>A DMR call: talk group, name and caller.</sub></td><td align="center" valign="top" width="220"><img src="guide/home_muted.png" width="200" alt="A signal muted by the receive tone: no tone."><br><sub>A signal muted by the receive tone: no tone.</sub></td></tr>
<tr><td align="center" valign="top" width="220"><img src="guide/home_tx.png" width="200" alt="Transmitting: TX, power and seconds."><br><sub>Transmitting: TX, power and seconds.</sub></td></tr>
</table>

<a id="howto"></a>

## How do I ...

| To | Do this |
|---|---|
| Switch from a channel to the VFO | Press <kbd>SK1</kbd>. Keep pressing it through the modes: after dPMR it goes back to the channels. |
| Go to the next channel | <kbd>Up</kbd> or <kbd>Down</kbd>, or turn the channel knob. |
| Go to another zone | OK, ZONES, pick the zone, <kbd>OK</kbd>, then <kbd>OK</kbd> on a channel. In a channel list <kbd>P1</kbd> / <kbd>P2</kbd> change zone. |
| Swap sides A and B | Press <kbd>&#42;</kbd>. |
| Change the mode | On the VFO, press <kbd>SK1</kbd> until the mode pill shows it, or Settings \> Channel \> Mode. A channel brings its own mode. |
| Type a frequency | On the VFO, type up to seven digits: <kbd>1</kbd><kbd>4</kbd><kbd>6</kbd><kbd>5</kbd><kbd>2</kbd> then <kbd>&#35;</kbd> is 146.5200 MHz. |
| Type a channel number | On a channel, type the number; it goes when it cannot get longer, or press <kbd>&#35;</kbd>. <kbd>&#42;</kbd> turns it into a frequency. |
| Scan and skip | <kbd>&#35;</kbd> starts and stops; <kbd>Back</kbd> stops it too. While scanning, <kbd>&#42;</kbd> skips a channel until power-off; <kbd>&#42;</kbd> again within 3 s leaves it out for good. |
| Change the squelch | <kbd>P1</kbd> lower, <kbd>P2</kbd> higher. |
| Monitor | Hold <kbd>&#42;</kbd> for 0.8 s. Again to stop. |
| Lock the keys | Hold <kbd>Back</kbd> for 1.5 s. Again to unlock. |
| Change transmit power | Settings \> Channel \> TX power, or a key set to TX power in Settings \> Keys. |
| Listen to FM broadcast radio | Press <kbd>SK2</kbd>. |
| Open the apps | <kbd>OK</kbd>. |
| Open Settings | <kbd>OK</kbd>, then SETUP (the gear in the bottom row). |
| Turn dual watch on or off | The DUAL app, <kbd>OK</kbd>. |
| Go back to the channels from the VFO | Hold <kbd>SK1</kbd>. |
| Step through several zones as one | Tick them with <kbd>0</kbd> in ZONES (channel mode, below). |
| Set a repeater offset and tones | Settings \> Channel \> Offset (or ARS, the automatic repeater shift); Settings \> FM \> CTCSS or DCS. These set the VFO; a channel keeps its own. |
| Save a VFO frequency as a channel | TOOLS \> Save VFO: it goes into Memories. Or in one of your zones, <kbd>5</kbd> adds what the radio is on. |

<a id="channels"></a>

## Zones, channels and the VFO

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/zones.png" width="200" alt="ZONES: WaveX, Home, GMRS, DMR, Listening."><br><sub>ZONES: WaveX, Home, GMRS, DMR, Listening.</sub></td><td align="center" valign="top" width="220"><img src="guide/chlist.png" width="200" alt="A channel list (your own zone, Home)."><br><sub>A channel list (your own zone, Home).</sub></td></tr>
</table>

**Zones.** The ZONES app lists them: WaveX's own zone (40 channels; Settings \> Zones & region can hide it), Memories and Repeaters (when they hold channels), your own zones, and the zones the previous firmware left on the radio (marked "old", read only; Settings can hide them too).

| In the zone list | What it does |
|---|---|
| <kbd>OK</kbd> | Open the zone's channels. |
| <kbd>&#35;</kbd> | A new zone of your own. |
| <kbd>&#42;</kbd> twice | Delete one of your zones. |
| <kbd>7</kbd> | Rename one of your zones (digits type letters, <kbd>&#35;</kbd> deletes, <kbd>OK</kbd> saves). |
| <kbd>5</kbd> | On an old zone: copy it into a zone of your own that you can edit. |
| <kbd>0</kbd> | Tick or untick the zone for channel mode (below). |

<kbd>&#42;</kbd> on a zone that cannot be deleted says why, for example "Built in. Settings can hide it".

### Channel mode: several zones as one

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/zones_ch.png" width="200" alt="GMRS and DMR ticked: Up / Down go through both."><br><sub>GMRS and DMR ticked: Up / Down go through both.</sub></td></tr>
</table>

Tick the zones you use with <kbd>0</kbd> in the zone list: a box at the left of each zone shows it. On the home screen, <kbd>Up</kbd> / <kbd>Down</kbd> and the knob then go on from the last channel of one ticked zone into the first channel of the next, and a "CH" message names the zone you are in. Scan \> My zones scans the ticked zones. A tick stays with the zone.

- Hold <kbd>SK1</kbd> on the VFO: straight back to the channels, from any mode.
- Hold <kbd>SK1</kbd> on a channel: the first channel of the next ticked zone (with two or more ticked).
- A quick press of <kbd>SK1</kbd> still steps through the modes as before.

| In a channel list | What it does |
|---|---|
| <kbd>OK</kbd> | Listen to that channel. |
| <kbd>P1</kbd> <kbd>P2</kbd> | The previous or next zone. |
| <kbd>3</kbd> <kbd>9</kbd> | A page up or down. |
| <kbd>1</kbd> | Find a channel by name, in every zone. |
| <kbd>7</kbd> | The priority channel (on or off). It is used when Settings \> Scan & more \> Priority ch. is On. |
| <kbd>4</kbd> | Leave the channel out of scans, or put it back ("skip" shows on the row). |
| <kbd>&#35;</kbd> | Your zones: edit the channel. Memories: rename it. |
| <kbd>5</kbd> | Your zones: add a channel after this one, from what the radio is on now. |
| <kbd>&#42;</kbd> | Your zones: delete (press twice). Memories: delete. |
| <kbd>2</kbd> <kbd>8</kbd> | Your zones: move the channel up or down. |
| <kbd>0</kbd> | Share the channel over DMR to the talk group you are on (in DMR). <kbd>8</kbd> in Memories saves a channel someone shared. |

### The channel editor

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/ched.png" width="200" alt="Editing a channel."><br><sub>Editing a channel.</sub></td><td align="center" valign="top" width="220"><img src="guide/ched2.png" width="200" alt="Further down: mode, width, tones."><br><sub>Further down: mode, width, tones.</sub></td></tr>
</table>

Rows: Name, Receive, Transmit (<kbd>&#35;</kbd> makes it receive only), Mode (FM, AM (RX), SSB (RX), DMR, NXDN, P25, NXDN96, dPMR, YSF, M17, D-STAR), then the mode's own rows, Power and Scan (Yes or Skip):

- **FM**: Width, RX tone, TX tone, Squelch. **AM** and **SSB** (receive only): Width, Squelch.
- **DMR**: Color code, Timeslot, Talk group, Call (Group or Private), RX list, My ID.
- **P25**: NAC (or Any), TX NAC, Talk group, Call, RX list, Hear, My ID. **NXDN**: RAN, TX RAN and the same.
- **dPMR**: Color code, Talk to, Call, RX list, Hear, My ID.
- **YSF**: Voice (DN or VW), DG-ID TX, DG-ID RX, Room. **M17**: CAN, Hear (This CAN or Every CAN), Talk to, Reflector, Module. **D-STAR**: Route, Repeater, To (UR), Reflector, Ref number, Ref module.

**Default** is the radio's own setting (CONTACTS, each mode's settings). **Hear**: Every call, or My calls (your ID, your talk group or one on the channel's RX list); a call the channel keeps quiet shows MUTED on the home card, and why.

- <kbd>Up</kbd> / <kbd>Down</kbd>: the row. <kbd>OK</kbd>, <kbd>P1</kbd>, <kbd>P2</kbd>: change it. Digits type; <kbd>&#42;</kbd> is the decimal point in a frequency. The bottom line says what the keys do on each row: on RX list, <kbd>OK</kbd> <kbd>P1</kbd> <kbd>P2</kbd> pick a list (the lists are made in CONTACTS \> RX lists); in a dPMR Talk to, <kbd>&#42;</kbd> makes every place from there any digit, as in 765432\*.
- <kbd>Back</kbd>: save and leave. <kbd>&#42;</kbd> (when not typing a frequency): cancel.

A channel can have its own squelch and power; they win over the home screen's. Pressing <kbd>P1</kbd> / <kbd>P2</kbd> on such a channel says "This channel has its own squelch".

### Finding a channel

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/find.png" width="200" alt="Find: G M R typed, the GMRS channels found."><br><sub>Find: G M R typed, the GMRS channels found.</sub></td></tr>
</table>

<kbd>1</kbd> in a channel list (or TOOLS \> Find channel). Type part of a name, letters as on a phone keypad; every zone is searched. <kbd>OK</kbd> listens, <kbd>Up</kbd> / <kbd>Down</kbd> pick, <kbd>Back</kbd> deletes a letter.

### The VFO

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/home_vfo.png" width="200" alt="The VFO (SK1 from a channel)."><br><sub>The VFO (SK1 from a channel).</sub></td><td align="center" valign="top" width="220"><img src="guide/home_type.png" width="200" alt="Typing a frequency."><br><sub>Typing a frequency.</sub></td><td align="center" valign="top" width="220"><img src="guide/home_chtype.png" width="200" alt="Typing a channel number: OK goes, * makes it MHz."><br><sub>Typing a channel number: OK goes, * makes it MHz.</sub></td></tr>
</table>

<kbd>SK1</kbd> on a channel opens the VFO in FM on the same frequency. Type up to seven digits (<kbd>1</kbd><kbd>4</kbd><kbd>6</kbd><kbd>5</kbd><kbd>2</kbd><kbd>0</kbd><kbd>0</kbd> is 146.5200 MHz); <kbd>&#35;</kbd> or <kbd>OK</kbd> ends it early, <kbd>Back</kbd> deletes. A frequency out of range says "Out of range".

**New in 1.3**: a frequency typed on the VFO, one taken from an app (Recent, Scope, Hunt, CB, Freq counter, SSTV) and the VFO opened from a channel start without the last offset, tone or code. A message says what was turned off, for example "Offset and tone turned off". <kbd>Up</kbd> and <kbd>Down</kbd> keep what you set afterwards. Settings \> Channel \> ARS (automatic repeater shift) sets the usual repeater split for a typed frequency, by the band plan of your region (Settings \> Zones & region \> Region): Region 1, the IARU plan (145.600-145.7875 MHz: -600 kHz; 438.650-439.425 MHz: -7.6 MHz; 430.025-430.375 MHz: +1.6 MHz); Region 2, the US plan (2 m: 600 kHz; 442-445 MHz: +5 MHz; 447-450 MHz: -5 MHz); Region 3, only 146.61-147.4 MHz. It follows the VFO as you move it with Up / Down, and takes the offset off again outside the repeater range when it put it (one set by hand stays).

Settings \> Scan & more \> Wide receive lets the VFO receive up to 1300 MHz (receive only); then <kbd>&#42;</kbd> while typing allows four MHz digits.

### Channels from the PC

The [zone editor](https://wavexradio.com/dm32/zones) makes zones and channels, imports CHIRP and CSV files and receive talk group lists, and writes them over the cable. The repeaters near you come from the [Repeaters](https://wavexradio.com/dm32/repeaters) page and show as the Repeaters zone.

<a id="scan"></a>

## Scanning

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/home_scan.png" width="200" alt="Scanning: the SCAN pill."><br><sub>Scanning: the SCAN pill.</sub></td><td align="center" valign="top" width="220"><img src="guide/chlist_skip.png" width="200" alt="A channel left out of scans: skip."><br><sub>A channel left out of scans: skip.</sub></td></tr>
</table>

<kbd>&#35;</kbd> on the home screen starts and stops the scan (or the SCAN app, <kbd>OK</kbd>); <kbd>Back</kbd> stops it where it is. It stops on a signal.

On the VFO the name line says VFO-A or VFO-B, and at its right shows the repeater shift (+ / -) and, in FM, the tone in use: T (sent), TSQ (sent and listened for), SQL (listened for) or DCS. A channel shows them too when its name leaves room.

- <kbd>Up</kbd> / <kbd>Down</kbd>: on to the next one, that way.
- <kbd>&#42;</kbd>: skip this channel until the radio is turned off ("Skipped. \* again: for good"); <kbd>&#42;</kbd> again within 3 s leaves it out for good.
- <kbd>4</kbd> in a channel list leaves a channel out, or puts it back.
- Settings \> Scan & more: **Resume** (Carrier, 5 s, Stop), **Scan** (This zone, My zones, All zones), **Priority ch.**, **Scan at start**.

<a id="ab"></a>

## Sides A and B, dual watch

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/home_sideb.png" width="200" alt="Side B in use."><br><sub>Side B in use.</sub></td><td align="center" valign="top" width="220"><img src="guide/dual.png" width="200" alt="The DUAL app."><br><sub>The DUAL app.</sub></td><td align="center" valign="top" width="220"><img src="guide/home_dual.png" width="200" alt="Dual watch on."><br><sub>Dual watch on.</sub></td></tr>
</table>

The red **A** or **B** shows the side in use. Each side keeps its own channel or VFO frequency and mode. <kbd>&#42;</kbd> swaps them; the second card shows the other side.

**Dual watch** (the DUAL app, <kbd>OK</kbd>) listens to the other side too and switches to it when it hears something. In the app <kbd>Up</kbd> / <kbd>Down</kbd> pick the other side's channel and <kbd>P1</kbd> / <kbd>P2</kbd> its zone. PTT talks on side A, and dual watch carries on when you let go. It stays on after the radio is turned off and on.

<a id="talk"></a>

## Talking

Hold <kbd>PTT</kbd> and talk; let go to listen. The name turns to "TX" in red, with the power and the seconds.

**Where it transmits** (the standard install): FM, DMR, P25 (conventional), NXDN, YSF, M17 and D-STAR on the 2 m (144-148 MHz) and 70 cm (420-450 MHz) ham bands, and FM on GMRS. CB, the air band, AM, SSB and dPMR are receive only. It never transmits on a trunked system, and DMR privacy never transmits encrypted on the ham bands or GMRS. [Build your radio](https://wavexradio.com/dm32/build) can make a listen-only install.

> You need the licence for the band you transmit on: an amateur licence for the ham bands, a GMRS licence for GMRS.

- **Power**: Settings \> Channel \> TX power (Low, Mid, High); a channel can have its own.
- **Time limit**: Settings \> Channel \> TX limit (Off, 30 s to 5 min). When it runs out: "Transmit timeout". Settings \> Lock & power \> PTT latch (one press talks, the next stops) works only with a TX limit set.
- **Repeater offset**: Settings \> Channel \> Offset (+600k, -600k, +5M ... or Custom, typed in kHz), or ARS (automatic repeater shift).
- **CTCSS / DCS**: Settings \> FM \> CTCSS or DCS, each a page with Receive and Transmit. <kbd>&#35;</kbd> turns a row off. These set the VFO; a channel keeps its own.
- **1750 Hz**: press <kbd>SK1</kbd> while transmitting.
- **DTMF**: on FM, <kbd>0</kbd>-<kbd>9</kbd>, <kbd>&#42;</kbd> and <kbd>&#35;</kbd> while transmitting; or TOOLS \> DTMF dialer.
- **Busy lock** and **High power** (Full, or 5 W for the High setting) are in Settings \> Channel; **Roger** (Off, On, Long, Low, Melody), **Roger level**, **Mic TX**, **MDC ID** and the **DTMF lead-in** in Settings \> FM. There is no VOX in 1.8: it is being rebuilt.

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/set_ctcss.png" width="200" alt="Settings &gt; FM &gt; CTCSS: Transmit 100.0."><br><sub>Settings &gt; FM &gt; CTCSS: Transmit 100.0.</sub></td></tr>
</table>

### When the radio will not transmit

It shows why, as a message:

| Message | Why |
|---|---|
| No transmitter below 136 MHz / No transmitter on this frequency | The radio transmits on 136-174 and 400-470 MHz only (CB is receive only). |
| Not in this install's TX bands | Outside the bands this install transmits on. |
| Marine VHF: receive only | Marine channels are receive only. |
| GMRS: FM only | No digital modes on GMRS. |
| 406.0-406.1 MHz: distress beacons | Never transmitted. |
| TX synthesizer did not lock | Try again; Radio check counts it. |
| Receive-only channel | The channel has no transmit frequency. |
| AM is receive only / SSB is receive only / dPMR: receive only | That mode does not transmit. |
| Channel busy | Busy lock is on and a signal is there. |
| Listen-only install | This install was made listen only. |
| Set your DMR ID (Contacts) | DMR needs your ID: CONTACTS \> My DMR ID. |
| Set your radio ID (Contacts) | P25 needs your radio ID. |
| Set your callsign (APRS app) | YSF, M17, D-STAR and APRS send your call sign: set it in APRS. |
| No voice codec installed | Digital voice needs the codec from the installer. |
| No encryption on ham or GMRS | Encrypt my TX is on: DMR privacy is clear only there. |
| Talking on a trunked system needs registration | P25 trunking is on: it is receive only. |
| Transmit timeout | The TX limit ran out. |
| Radio chip not locked | The radio part did not start right: turn the radio off and on. |

<a id="digital"></a>

## DMR and the digital modes

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/home_dmr.png" width="200" alt="DMR: TS2 CC1, a call on TG 91."><br><sub>DMR: TS2 CC1, a call on TG 91.</sub></td><td align="center" valign="top" width="220"><img src="guide/contacts.png" width="200" alt="CONTACTS: DMR contacts, the first page."><br><sub>CONTACTS: DMR contacts, the first page.</sub></td></tr>
</table>

Pick a mode with <kbd>SK1</kbd> on the VFO, in Settings \> Channel \> Mode, or on a channel in the zone editor. The digital voice codec is not part of WaveX: the [web installer](https://wavexradio.com/dm32/install) loads Baofeng's own free DM-32 firmware from Baofeng straight into the page and takes only the codec from it. Without it, FM and everything else still work.

### DMR

- **Your DMR ID**: CONTACTS \> DMR settings \> My DMR ID (type it, <kbd>OK</kbd>), or the [WaveX CPS](https://wavexradio.com/dm32/cps). Your call sign goes in APRS.
- **Color code, timeslot, talk group**: Settings \> DMR & digital (Talkgroup: 91, 93, 3100 ... or Custom), or the channel.
- Every DMR call on the channel's color code and timeslot plays, whatever the talk group; a channel's RX list narrows that down.
- **Talk groups**: CONTACTS \> DMR contacts (the CPS's PC talk groups are at its top); <kbd>OK</kbd> on one calls it on the DMR channel you're on (until you pick another channel), or on the VFO in DMR from anywhere else. After a group call on the VFO, <kbd>SK2</kbd> talks back to that talk group.
- **Talk group names** show on the home screen: your own names first (from the zone editor), then the built-in ones. Caller names need the DMR ID database from the [WaveX CPS](https://wavexradio.com/dm32/cps) (or the classic [My radio](https://wavexradio.com/dm32/radio) page).
- **Private calls**: the CALL app, like a phone.
- **Texts**: the TEXT app sends DMR texts while the radio is in DMR.
- **Privacy**: CONTACTS \> DMR settings: DMR privacy, Privacy key, Encrypt my TX. On the ham bands and GMRS it never transmits encrypted ("No encryption on ham or GMRS").
- **Other makes**: radio checks, call alerts and texts from Baofeng's own firmware, Anytone, TYT and Motorola are answered while Settings \> DMR & digital \> **DMR replies** is On (only for this radio's ID). **Text format** sets how your texts go out: Standard (Anytone, TYT, Baofeng), ETSI or Motorola. Texts between WaveX radios work whatever it is set to.
- **Roaming**: Settings \> DMR & digital \> Roaming On, or Keep TG; Roam below and Roam after say when it looks for a stronger repeater. SK2 key = Roam now moves at once.
- **Tier III trunking** (receive): tune the control channel in DMR, then Settings \> DMR & digital \> Trunking = All calls or My group.

### P25

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/home_p25.png" width="200" alt="A P25 call: NAC 293, TG 100."><br><sub>A P25 call: NAC 293, TG 100.</sub></td><td align="center" valign="top" width="220"><img src="guide/p25live.png" width="200" alt="The P25 app."><br><sub>The P25 app.</sub></td></tr>
</table>

Conventional P25 (Phase 1) receives and transmits on the ham bands; set your radio ID first (CONTACTS \> P25 settings \> My P25 ID). Each P25 channel can have its own NAC, TX NAC, talk group and RX list (the channel editor). The P25 app (DIGITAL \> P25 trunking) shows calls and can follow trunked systems (receive only).

- <kbd>OK</kbd>: P25 on or off. <kbd>&#42;</kbd>: the talk group you send to. <kbd>&#35;</kbd>: the NAC.
- <kbd>0</kbd>: trunking on or off. <kbd>1</kbd>: filter (every talk group, yours first, or yours only). <kbd>2</kbd> / <kbd>3</kbd>: add this control channel to the systems / clear the list.
- In a trunk call: <kbd>4</kbd> skips that talk group, <kbd>5</kbd> holds it.
- Encrypted calls are muted, and the scan passes them.

### NXDN, YSF, M17, D-STAR, dPMR

- **NXDN** and **NXDN96**: your ID, talk group and RAN in CONTACTS \> NXDN settings, or each channel's own (RAN, TX RAN, Talk group, RX list).
- **YSF**: sends your call sign, in DN or in VW (full rate, as many Yaesu repeaters use): the channel's Voice row, or CONTACTS \> YSF settings \> Voice sent. A YSF channel can carry its own DG-IDs (DG-ID TX and DG-ID RX) and WIRES-X room. DIGITAL \> WIRES-X connects to a room on a YSF channel.
- **M17** and **D-STAR**: send your call sign (set it in APRS).
- **dPMR**: receives and transmits (Mode 1, peer to peer). IDs have 7 digits, as dPMR radios show them; a talk group has \* in its last places (123456\*), and an empty Talk to is the all call. Your ID: CONTACTS \> dPMR settings \> My dPMR ID, or the channel's My ID.
- All of them transmit only on the 2 m and 70 cm ham bands.

<a id="fm"></a>

## FM broadcast radio

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/fm.png" width="200" alt="The FM radio."><br><sub>The FM radio.</sub></td></tr>
</table>

<kbd>SK2</kbd> on the home screen (or the FM app). It pauses while you transmit.

- <kbd>Up</kbd> / <kbd>Down</kbd>: seek the next station.
- <kbd>P1</kbd> / <kbd>P2</kbd> or the channel knob: 0.1 MHz.
- Digits: <kbd>1</kbd><kbd>0</kbd><kbd>1</kbd><kbd>1</kbd> or <kbd>9</kbd><kbd>9</kbd><kbd>9</kbd> types 101.1 or 99.9; <kbd>&#35;</kbd> or <kbd>OK</kbd> goes there; <kbd>&#42;</kbd> deletes a digit.
- <kbd>OK</kbd>: on or off. <kbd>SK2</kbd>: stop, back to the radio.
- <kbd>&#35;</kbd>: save the station as a preset (up to 10). <kbd>&#42;</kbd>: the presets (<kbd>Up</kbd> / <kbd>Down</kbd> pick, <kbd>OK</kbd> or a digit tunes, <kbd>&#42;</kbd> deletes, <kbd>Back</kbd> closes).

<a id="apps"></a>

## The apps

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/apps1.png" width="200" alt="Apps, page 1."><br><sub>Apps, page 1.</sub></td><td align="center" valign="top" width="220"><img src="guide/apps2.png" width="200" alt="Apps, page 2."><br><sub>Apps, page 2.</sub></td><td align="center" valign="top" width="220"><img src="guide/apps3.png" width="200" alt="Apps, page 3."><br><sub>Apps, page 3.</sub></td></tr>
</table>

<kbd>OK</kbd> on the home screen. Three pages of nine tiles and a row of four at the bottom: CALL, TEXT, RADIO (home) and SETUP (Settings).

- <kbd>1</kbd>-<kbd>9</kbd>: open that tile. <kbd>0</kbd>: the next page.
- <kbd>P1</kbd> / <kbd>P2</kbd>: left and right. <kbd>Up</kbd> / <kbd>Down</kbd>: rows. <kbd>OK</kbd> opens. <kbd>Back</kbd>: home.
- Page 1: DIGITAL, SCOPE, SCAN, CONTACTS, ZONES, CHANNELS, RECENT, APRS, SAT.
- Page 2: WEATHER, REPEATERS, FM, PAGER, DUAL, CLOCK, SIGNALS, HUNT, GAMES.
- Page 3: TOOLS, GPS, CB, IMAGES (SSTV and SSDV), MESSAGES.

<kbd>Back</kbd> leaves an app. [Build your radio](https://wavexradio.com/dm32/build) can leave apps out.

### DIGITAL

The digital voice apps in one place: **P25 trunking** (the P25 app), **Reflectors** (rooms through a hotspot or repeater with Pi-Star: M17, D-STAR, YSF and DMR, with XLX and Link status on DMR), **WIRES-X** and **DMR check** (<kbd>0</kbd>: the raw page; <kbd>OK</kbd> clears it) and **TETRA**. <kbd>Back</kbd> from any of them returns here.

**TETRA** shows the TETRA networks around you. It opens on the last cell you listened to, also after the radio was off. The first time it searches: it measures a band of 10 MHz (420-430 MHz, or the one your channel is in), tries the strong signals and lists every cell: frequency, network code (country and network, such as 204-641), level, area, and *encryption* or *clear*. This takes one to two minutes.

- <kbd>OK</kbd>: stay on the selected cell and see its calls (below). <kbd>Back</kbd>: the list again
- type a frequency (380 to 470 MHz), such as <kbd>4</kbd><kbd>2</kbd><kbd>2</kbd><kbd>6</kbd><kbd>1</kbd><kbd>2</kbd><kbd>5</kbd>, then <kbd>OK</kbd>: listen there for a network (<kbd>#</kbd> instead: direct mode, below). Your channel and VFO stay as they are
- <kbd>0</kbd> on the list: listen on your channel's or VFO's frequency
- <kbd>*</kbd> on the list: search again. <kbd>#</kbd> on the list: the next band, 380-390 up to 460-470 MHz; the band is remembered
- <kbd>P1</kbd> on the list, when the search is done: save every cell found as a channel, at once. <kbd>OK</kbd> saves them all, <kbd>#</kbd> only the clear ones, any other key none. They go into a zone for each band, such as *TETRA 420-430*, named after the network and the frequency (*6359 421.2125*). Cells that are a channel already are left out, so search the next band, or this one again, and save again

**The calls of a cell.** The card shows the call on the air: the talkgroup (green: you hear it, orange: encrypted), the number of the radio that talks and for how long. Under it are the talkgroups heard since you opened the cell, the latest first.

- <kbd>Up</kbd>/<kbd>Down</kbd>: select a talkgroup. <kbd>OK</kbd>: mark it (a green *), or take the mark away
- <kbd>#</kbd>: hear only the marked talkgroups, or all again. The first four marks are remembered after the radio was off
- <kbd>*</kbd>: the details: signal, quality, area and colour code, main carrier, offset, and how busy the decoder is. *Signaling* counts what the cell sends to its radios, and how much of it was short data: when it counts up but there are no calls, reception is fine and the network is just quiet. <kbd>OK</kbd> there is a sound test: a tone of 1.4 seconds, after which *Sound* should say about 8000 a second. <kbd>#</kbd> there turns the audio the other way up, a test for when known cells are never found

Encrypted calls are shown and stay silent: nobody can hear them without the key. Their talkgroup numbers are often scrambled too. Private calls (one radio to another) are shown but not played.

**Messages.** <kbd>*</kbd> twice on the calls page: the text and status messages sent in clear, on a network or in direct mode, with the sender and who it was for. The calls page says so when there are new ones. A status is a number whose meaning each network decides; only 0 is fixed, an emergency. Much short data is for machines (positions, for example) and isn't shown. When you hear only the marked talkgroups, you see only their messages.

- <kbd>Up</kbd>/<kbd>Down</kbd>: older ones, the last ten. <kbd>#</kbd>: clear them. They are never saved: gone when the radio is off

**Direct mode.** TETRA radios can also talk to each other without a network, like FM simplex. Type the frequency and press <kbd>#</kbd> instead of <kbd>OK</kbd>. The page is the same one, called *TETRA direct*: who talks, the talkgroups, the marks and the sound. Nothing is on the air between two calls, so *No call* and no quality is normal then. A call through a TETRA repeater or gateway shows its number.

- <kbd>0</kbd> on the calls page: direct mode, and <kbd>0</kbd> again: back to the network. Each keeps its own last frequency, and TETRA opens in the one you used last
- *A network* on the card: this frequency belongs to a network; <kbd>0</kbd> listens to it
- the details (<kbd>*</kbd>) count the bursts and blocks received, for a weak signal

**Sound.** Clear calls need the speech tables of the TETRA standard. They belong to ETSI and may not be passed on, so no WaveX download has them: the page then says *no sound* and only shows the calls. You can add them for your own radio: download [EN 300 395-2](https://www.etsi.org/deliver/etsi_en/300300_300399/30039502/01.03.03_60/en_30039502v010303p0.zip) from ETSI (free) and pick that zip in step 1 of the one-file installer, under your Baofeng file. The installer checks it and puts the tables into the firmware on your own computer; nothing is sent anywhere. Do it again at every update. If you build WaveX yourself, `make tetra-voice ETSI=<the zip>` makes an installer with the tables in it. Don't share that installer or its firmware.

**TETRA channels.** <kbd>P1</kbd> on the calls page saves what you listen to, a network or direct mode, as a channel: give it a name, pick one of your zones or the one of its band (such as *TETRA 420-430*), and <kbd>Back</kbd> saves it. <kbd>P1</kbd> on the list saves every cell found. In the channel editor *TETRA (RX)* is also a mode. Turn to the channel and TETRA starts by itself, a third of a second after you stop there. The home screen shows the network or *direct mode*, the talkgroup and who talks, and clear calls play. Open TETRA there for the talkgroups, marks and messages of that channel; the marks count for all channels.

- like a TETRA radio it goes to a stronger mast of the same network by itself, and follows a call to another frequency: the lower card then says which frequency it is on
- it is receive only: PTT is refused, and beacons wait until you are on another channel
- scans, dual watch and the priority channel leave TETRA channels alone
- the Channel Manager on the PC calls the mode *Other (9)* and keeps the channel as it is. A WaveX without TETRA sees a receive-only FM channel; don't edit it there

It only receives: PTT, beacons and digital voice are off while TETRA is open.

### SCOPE

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/scope.png" width="200" alt="SCOPE around 146.520."><br><sub>SCOPE around 146.520.</sub></td></tr>
</table>

The band around the frequency, as bars and a waterfall, with a scale, the level in S units, a peak hold and the noise floor.

- <kbd>Up</kbd> / <kbd>Down</kbd>: move.
- <kbd>1</kbd> / <kbd>3</kbd>: narrower or wider. <kbd>5</kbd>: centre on the marker.
- <kbd>&#42;</kbd> / <kbd>&#35;</kbd>: move the marker. <kbd>P1</kbd> / <kbd>P2</kbd>: the next signal.
- <kbd>0</kbd>: pause. <kbd>OK</kbd>: listen at the marker.

### SCAN, ZONES, CHANNELS

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/scan_app.png" width="200" alt="The SCAN app."><br><sub>The SCAN app.</sub></td></tr>
</table>

SCAN: <kbd>OK</kbd> starts or stops, <kbd>Up</kbd> / <kbd>Down</kbd> the next. ZONES and CHANNELS: see [Zones, channels and the VFO](#channels).

### CONTACTS

A page for each mode, <kbd>P1</kbd> <kbd>P2</kbd> from one to the next: DMR contacts, P25 talk groups, NXDN talk groups, dPMR contacts, YSF rooms, FM IDs and RX lists. Each mode's page starts with its settings (DMR: My DMR ID, Emergency calls, DMR privacy, Privacy key, Encrypt my TX; P25: My P25 ID, NAC, Talk group; NXDN: My NXDN ID, Talk group, RAN; dPMR: My dPMR ID; YSF: DG-ID sent, Voice sent; FM IDs: My MDC ID). <kbd>OK</kbd> on a setting changes it.

- **DMR contacts**: the talk groups and radios you call (up to 255), made here or by the CPS. <kbd>OK</kbd> uses one on the DMR channel you're on (or on the VFO in DMR), <kbd>0</kbd> sends it a text, <kbd>&#35;</kbd> edits it, <kbd>&#42;</kbd> twice deletes it. **PC talk groups** (the names the CPS loaded) and **Last heard** are at the top: <kbd>&#35;</kbd> keeps one as a contact.
- **P25 talk groups**, **NXDN talk groups**, **dPMR contacts**, **YSF rooms**: the names the radio shows for numbers on channels and calls. <kbd>OK</kbd> uses one (on a YSF channel, a room connects), <kbd>&#35;</kbd> edits, <kbd>&#42;</kbd> twice deletes.
- **RX lists**: the 16 receive lists. <kbd>OK</kbd> opens one (an empty one starts a new list); in a list <kbd>&#35;</kbd> adds a talk group, <kbd>&#42;</kbd> twice takes one out, <kbd>0</kbd> names the list. A channel's RX list row picks one.

### RECENT

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/recent.png" width="200" alt="RECENT."><br><sub>RECENT.</sub></td></tr>
</table>

Every signal heard, newest first. <kbd>OK</kbd>: go to that frequency. <kbd>&#35;</kbd>: call that ID.

### APRS

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/aprs.png" width="200" alt="APRS: stations heard (made-up examples)."><br><sub>APRS: stations heard (made-up examples).</sub></td><td align="center" valign="top" width="220"><img src="guide/aprs_map.png" width="200" alt="The map (0)."><br><sub>The map (0).</sub></td><td align="center" valign="top" width="220"><img src="guide/aprs_card.png" width="200" alt="A station&#x27;s card."><br><sub>A station&#x27;s card.</sub></td></tr>
</table>

Stations heard with their distance, and your own beacons. It transmits on the APRS frequency of Settings \> Zones & region \> APRS.

- <kbd>OK</kbd>: the station's card. <kbd>1</kbd>: messages. <kbd>2</kbd>: My beacon. <kbd>5</kbd>: your group. <kbd>0</kbd>: the map. <kbd>9</kbd>: setup (Packet sound Off keeps packets off the speaker).
- <kbd>P2</kbd>: send a beacon now. <kbd>&#42;</kbd>: your call sign. <kbd>&#35;</kbd>: how often it beacons (2 to 60 minutes, After TX, Smart). On a station's card, <kbd>9</kbd> takes it off the list.

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/aprs_msg.png" width="200" alt="APRS messages."><br><sub>APRS messages.</sub></td><td align="center" valign="top" width="220"><img src="guide/aprs_setup.png" width="200" alt="APRS setup."><br><sub>APRS setup.</sub></td></tr>
</table>

### SAT

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/sat.png" width="200" alt="The next passes."><br><sub>The next passes.</sub></td><td align="center" valign="top" width="220"><img src="guide/sat_pass.png" width="200" alt="A pass: pointing and tuning."><br><sub>A pass: pointing and tuning.</sub></td></tr>
</table>

The satellites sorted by the next pass, with a countdown. Orbits come from the [Satellites](https://wavexradio.com/dm32/satellites) page.

- <kbd>OK</kbd>: the satellite: the pass to the second, then <kbd>Up</kbd> / <kbd>Down</kbd> for the sky and the pointing pages.
- <kbd>OK</kbd> again: tune the radio, with Doppler correction on both links. <kbd>&#42;</kbd> / <kbd>&#35;</kbd>: trim. <kbd>0</kbd>: the 74.4 Hz tone that arms SO-50.

### WEATHER

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/weather.png" width="200" alt="WEATHER: the NOAA channels and how strong each one is."><br><sub>WEATHER: the NOAA channels and how strong each one is.</sub></td></tr>
</table>

Four pages, <kbd>P1</kbd> / <kbd>P2</kbd>: NOAA (the seven channels with their signal; <kbd>OK</kbd> listens), Alerts (the SAME alerts heard, newest first), APRS (weather stations heard, nearest first) and Area (up to four 6-digit SAME county codes: with any set, only alerts for them sound). Settings \> Scan & more \> Weather alert listens for the alert tone.

### REPEATERS

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/repeat.png" width="200" alt="REPEATERS before a list is loaded."><br><sub>REPEATERS before a list is loaded.</sub></td></tr>
</table>

The repeaters nearest you by GPS. Load them from [Repeaters](https://wavexradio.com/dm32/repeaters); until then "No repeaters yet". <kbd>OK</kbd> listens with the offset and tone set.

### PAGER

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/pager.png" width="200" alt="PAGER."><br><sub>PAGER.</sub></td></tr>
</table>

POCSAG and FLEX pages (Settings \> Display & sound \> Pager mode, Page alert). <kbd>P1</kbd> / <kbd>P2</kbd>: the pager channel. <kbd>OK</kbd>: read. Your channel comes back when you leave.

### DUAL

Dual watch: see [Sides A and B](#ab).

### CLOCK

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/clock.png" width="200" alt="CLOCK."><br><sub>CLOCK.</sub></td></tr>
</table>

The time and date, and a stopwatch. The radio's own clock keeps the time while it is off; the GPS, APRS or FM radio (RDS) can also set it, or type it (<kbd>Down</kbd>). The line under the time says where it came from. <kbd>Up</kbd> shows the GPS time beside the radio's clock: <kbd>OK</kbd> sets the radio's clock from the GPS. <kbd>OK</kbd>: start or stop. <kbd>&#42;</kbd>: reset. <kbd>&#35;</kbd>: the timer (digits set its minutes, <kbd>OK</kbd> starts).

### SIGNALS

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/signals.png" width="200" alt="SIGNALS."><br><sub>SIGNALS.</sub></td></tr>
</table>

What the FM decoders heard: DTMF, MDC-1200 and Morse. Turn on Settings \> DMR & digital \> Decoders first. <kbd>&#42;</kbd>: clear.

### HUNT

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/hunt.png" width="200" alt="HUNT, waiting."><br><sub>HUNT, waiting.</sub></td></tr>
</table>

Finds a nearby transmitter: it sweeps VHF and UHF and shows the strongest. <kbd>OK</kbd>: listen there; the radio then finds the signal's mode (DMR, P25, NXDN, YSF, M17 or D-STAR) from frames it can decode, or stays on FM. <kbd>&#35;</kbd>: fox mode (one frequency, strength only). It keeps the six strongest signals it found: <kbd>1</kbd>-<kbd>6</kbd> listens there, <kbd>&#42;</kbd> clears the list. <kbd>0</kbd>: the attenuator, for a transmitter close by.

### GAMES

A few small games.

### TOOLS

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/tools.png" width="200" alt="TOOLS, the top of the list."><br><sub>TOOLS, the top of the list.</sub></td><td align="center" valign="top" width="220"><img src="guide/tools2.png" width="200" alt="Further down."><br><sub>Further down.</sub></td><td align="center" valign="top" width="220"><img src="guide/tools3.png" width="200" alt="The end of the list."><br><sub>The end of the list.</sub></td></tr>
</table>

- **Signal graph**: dBm on this frequency over the last 20 s, even with the squelch shut. <kbd>OK</kbd>: auto or fixed scale.
- **Tone scan**: which CTCSS tone or DCS code a station sends (it must be talking). <kbd>OK</kbd> keeps it, <kbd>&#35;</kbd> turns a DCS code the other way up, <kbd>Back</kbd> gives your channel back.
- **Reverse**, **Talkaround**: <kbd>OK</kbd> turns them on or off on a repeater channel ("No repeater split here" otherwise).
- **Morse**: type a message; <kbd>OK</kbd> plays it here, <kbd>&#35;</kbd> sends it on the air (FM). <kbd>Down</kbd>: the CW beacon, the fox and ARTS (all Off until you set them). All of it is for FM channels in the amateur bands.
- **S-meter**: a needle. <kbd>OK</kbd>: reset the peak. <kbd>&#35;</kbd>: antenna check (save antenna A, then swap).
- **Waypoints**: up to 20 named places, each with its distance and bearing: add one where you are (with a GPS fix) or type its position. <kbd>OK</kbd> opens one, <kbd>&#35;</kbd> starts GO TO with the compass, <kbd>0</kbd> renames, <kbd>&#42;</kbd> twice deletes. 1.6's three places come over as Point 1 to 3.
- **DTMF dialer**: type digits, <kbd>OK</kbd> sends them on the air (FM).
- **Network**: the radio on your computer's network over the cable ([Network](https://wavexradio.com/dm32/network)).
- **GPS track**: the track as a GPX file over the cable (Settings \> Scan & more \> GPS track sets how often).
- **Freq counter** (experimental): finds a strong transmitter nearby; <kbd>OK</kbd> tunes to it.
- **VOR ident**: the VORs nearest you with distance and bearing; <kbd>OK</kbd> tunes one and checks its Morse identifier, with your radial worked out from the GPS; <kbd>&#35;</kbd> sends the compass there. Without a GPS position: tune a VOR (108-118 MHz) and its identifier shows.
- **Find channel**, **Reference** (phonetic alphabet, Q codes, band plans, tones), **Flashlight** (any key ends it).
- **Save VFO**: the VFO frequency into Memories ("In Memories as ch N").
- **Clone to radio**: this radio's settings and channels to another WaveX DM-32 over a radio-to-radio cable.
- **Radio check**: what the radio's chips report, for a bug report. WIRES-X, Reflectors and DMR check are in DIGITAL. **DMR check**: what the DMR modem received and sent, for a DMR bug report (a photo of it tells a lot). **About WaveX**.

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/graph.png" width="200" alt="Signal graph."><br><sub>Signal graph.</sub></td><td align="center" valign="top" width="220"><img src="guide/tonescan.png" width="200" alt="Tone scan."><br><sub>Tone scan.</sub></td><td align="center" valign="top" width="220"><img src="guide/smeter.png" width="200" alt="S-meter."><br><sub>S-meter.</sub></td></tr>
<tr><td align="center" valign="top" width="220"><img src="guide/waypt.png" width="200" alt="Waypoints."><br><sub>Waypoints.</sub></td><td align="center" valign="top" width="220"><img src="guide/dtmf.png" width="200" alt="DTMF dialer."><br><sub>DTMF dialer.</sub></td><td align="center" valign="top" width="220"><img src="guide/morse.png" width="200" alt="Morse."><br><sub>Morse.</sub></td></tr>
<tr><td align="center" valign="top" width="220"><img src="guide/ref.png" width="200" alt="Reference."><br><sub>Reference.</sub></td></tr>
</table>

### GPS

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/gps.png" width="200" alt="GPS: the simulator&#x27;s made-up fix."><br><sub>GPS: the simulator&#x27;s made-up fix.</sub></td><td align="center" valign="top" width="220"><img src="guide/compass.png" width="200" alt="The compass while moving."><br><sub>The compass while moving.</sub></td></tr>
</table>

Satellites, signals, position, grid, altitude and speed. Settings \> Scan & more \> GPS turns the GPS on or off.

- <kbd>Up</kbd> / <kbd>Down</kbd>: the satellite page or the compass.
- <kbd>OK</kbd>: units. <kbd>&#35;</kbd>: the position format.
- Compass: <kbd>&#35;</kbd> north up, <kbd>0</kbd> true or magnetic, <kbd>&#42;</kbd> ends GO TO.

### CB

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/cb.png" width="200" alt="CB, receive only."><br><sub>CB, receive only.</sub></td></tr>
</table>

The 40 CB channels, receive only, in AM. <kbd>OK</kbd>: listen. Settings \> Zones & region \> CB band picks the band plan.

### IMAGES: SSTV and SSDV

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/sstv.png" width="200" alt="SSTV, waiting for a picture."><br><sub>SSTV, waiting for a picture.</sub></td></tr>
</table>

**SSTV** receives slow-scan TV pictures (Martin, Scottie, PD, Robot, SC2, B&W) and draws them as they come; each starts from its VIS code. Digits type the frequency.

<kbd>&#35;</kbd>: the send page. <kbd>Up</kbd> / <kbd>Down</kbd>: the mode (Robot 36/72, Martin M1/M2, Scottie S1/S2). <kbd>&#42;</kbd>: the picture (your start-up picture, whole or filling the frame, or a test card). <kbd>OK</kbd> or <kbd>&#35;</kbd>: send it, then your callsign in Morse. Any key stops it. It sends only in FM on the ham bands (not 145.8-146.0 or 435-438 MHz) and needs your callsign (APRS app). <kbd>Back</kbd>: the receive page.

**SSDV** (IMAGES \> SSDV): pictures sent in FSK packets (as the APRS LoRa+ tracker sends them), drawn as they come; the last one is kept.

### MESSAGES

**Chats**, the **Inbox**, APRS messages, the Pager and Text. Chats shows DMR texts as conversations, one for each person or talk group. The Inbox keeps everything received as text (APRS messages and bulletins, POCSAG and FLEX pages, DMR, WaveX, D-STAR and M17 texts): the 16 newest until power-off, three to a screen. <kbd>OK</kbd> shows a message whole; <kbd>&#35;</kbd> opens it in its own app. The tile's red badge counts the new ones.

### CALL

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/call.png" width="200" alt="CALL: a DMR ID typed."><br><sub>CALL: a DMR ID typed.</sub></td></tr>
</table>

DMR private calls, like a phone. It tunes the call channel (Settings \> DMR & digital \> Call freq) and puts the radio back when you leave.

- Digits: the DMR ID. <kbd>OK</kbd>: call (WaveX's ringing call on the Call freq).
- <kbd>P2</kbd> with an ID typed: a standard DMR private call on the DMR channel or VFO you are on, which any make hears. <kbd>P2</kbd> with nothing typed: redial.
- <kbd>P1</kbd> with an ID typed: a group call to that talk group, on the channel you were on; with nothing typed: recent calls. <kbd>Back</kbd>: delete.
- <kbd>&#42;</kbd>: radio check. <kbd>&#35;</kbd>: call alert.

### TEXT

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/text.png" width="200" alt="TEXT on FM."><br><sub>TEXT on FM.</sub></td></tr>
</table>

DMR texts while the radio is in DMR; otherwise texts with WaveX UV-32 and AR-5RM radios on the same frequency.

- Digits type letters like a phone.
- <kbd>OK</kbd>: send. <kbd>&#42;</kbd> or <kbd>&#35;</kbd>: delete.
- <kbd>P1</kbd> / <kbd>P2</kbd>: quick texts (ham messages too, and your position at the end).

<a id="settings"></a>

## Settings

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/set_groups.png" width="200" alt="Settings: the groups."><br><sub>Settings: the groups.</sub></td><td align="center" valign="top" width="220"><img src="guide/set_channel.png" width="200" alt="Settings &gt; Channel."><br><sub>Settings &gt; Channel.</sub></td></tr>
</table>

<kbd>OK</kbd>, then SETUP. <kbd>Up</kbd> / <kbd>Down</kbd> pick a group, <kbd>OK</kbd> opens it. In a group: <kbd>OK</kbd> or <kbd>P2</kbd> the next value, <kbd>P1</kbd> the one before, <kbd>&#35;</kbd> off (or the first value), <kbd>Back</kbd> out. Settings are kept when the radio is off.

| Group | Rows |
|---|---|
| Channel | Mode (FM, DMR, NXDN, P25, NXDN96, dPMR (RX), YSF, M17, D-STAR, SSB (RX), AM (RX)), Squelch, Step (2.5k to 25k), Width (Narrow, Wide), Offset, ARS (the repeater offset from your region's band plan), TX power, High power (Full, 5 W), TX limit, Busy lock. |
| FM | CTCSS and DCS (pages with Receive and Transmit), Roger (Off, On, Long, Low, Melody), Roger level (High, Mid, Low), Mic TX (0-7), RX gain (-6 to +6 dB), MDC ID (Off, Start, End, Both), DTMF lead-in. |
| DMR & digital | Color code, Timeslot, Talkgroup, Trunking (Off, All calls, My group), Roaming (Off, On, Keep TG), Roam below, Roam after, Talk tone, Mic TX (As FM or 0-7), RX AGC (Off, Auto), RX gain, Decoders (DTMF, MDC, Morse on FM), Call freq (the CALL app's channel), Share GPS (your position after you talk on DMR, at most every 2 minutes), Send alias, DMR replies (On, Off), Text format (Standard, ETSI, Motorola). |
| Display & sound | Theme (with Outdoor), Brightness, Beep level (Mid, Low, High), Backlight, When idle (Dim, Dim + signal, Dark), LED (Off, RX / TX, RX/TX + blink, All), Clock (12 h, 24 h), Time zone (<kbd>&#35;</kbd>: the UTC offset), Start-up sound, End beep, Pager mode (POCSAG + FLEX, POCSAG only, FLEX only), Page alert, Zone name. |
| Lock & power | Auto lock, Power-on PIN (four digits asked at power-on), Auto off, Sleep timer, Battery saver, Watchdog, PTT latch, Battery trim. |
| Scan & more | Resume (Carrier, 5 s, Stop), Scan (This zone, My zones, All zones), Priority ch., Scan at start, Weather alert, GPS track, Pass alarm, Wide receive (to 1300 MHz, receive only), Freq trim (-5.0 to +5.0 ppm in 0.1 ppm steps), GPS, Text alerts, Cable. |
| Keys | SK1 key, SK2 key (with Roam now), SK1 hold, SK2 hold, P1 hold, P2 hold (see [The keys](#keys)). |
| Zones & region | WaveX zone and Old zones (shown or hidden), Time zone, Region (Auto from the GPS, or IARU Region 1, 2, 3: for what the radio sends by itself), APRS (the frequency for your region, or Custom: <kbd>&#35;</kbd> on the row types any 144.000-148.000 MHz), APRS path, CB band. |
| About | The version and the radio's ID. |

**Cable** (Scan & more): PC link (for the PC pages), Hotspot, KISS TNC, CAT, NMEA out, Network. It must be PC link for the PC pages.

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/set_fm.png" width="200" alt="FM."><br><sub>FM.</sub></td><td align="center" valign="top" width="220"><img src="guide/set_dmr.png" width="200" alt="DMR &amp; digital."><br><sub>DMR &amp; digital.</sub></td><td align="center" valign="top" width="220"><img src="guide/set_display.png" width="200" alt="Display &amp; sound."><br><sub>Display &amp; sound.</sub></td></tr>
<tr><td align="center" valign="top" width="220"><img src="guide/set_lock.png" width="200" alt="Lock &amp; power."><br><sub>Lock &amp; power.</sub></td><td align="center" valign="top" width="220"><img src="guide/set_scan.png" width="200" alt="Scan &amp; more."><br><sub>Scan &amp; more.</sub></td><td align="center" valign="top" width="220"><img src="guide/set_keys.png" width="200" alt="Keys."><br><sub>Keys.</sub></td></tr>
<tr><td align="center" valign="top" width="220"><img src="guide/set_zones.png" width="200" alt="Zones &amp; region."><br><sub>Zones &amp; region.</sub></td></tr>
</table>

<a id="pc"></a>

## The PC pages

All from Chrome or Edge on a computer with the programming cable (the Baofeng two-pin K-plug USB cable). Turn the radio on normally and set Settings \> Scan & more \> Cable = **PC link**. Close CHIRP and Baofeng's software first. If Windows says it cannot open the port, quit RGB lighting software (SignalRGB) too.

| Page | What it is for |
|---|---|
| [Web installer](https://wavexradio.com/dm32/flash) | Install or update WaveX (see the [install guide](https://wavexradio.com/dm32/install)). |
| [Builder](https://wavexradio.com/dm32/build) | Choose apps, the transmit range, your details, theme and boot picture. |
| [Zone editor](https://wavexradio.com/dm32/zones) | Zones and channels, CHIRP and CSV import, receive talk group lists. |
| [WaveX CPS](https://wavexradio.com/dm32/cps) (beta) | Everything in one place: zones and channels, repeaters, satellites, contacts and IDs, settings, Studio and the live screen, with undo and backups. For WaveX 1.4.1 and newer. |
| [My radio](https://wavexradio.com/dm32/radio) (classic) | Settings, call sign and IDs, privacy keys, trunking plans, the DMR ID database, a remote control. Still works with older WaveX versions. |
| [Channel Manager](https://wavexradio.com/dm32/manager) (beta) | Zones, channels and settings without the internet: one HTML file, or a Windows program. |
| [Backup](https://wavexradio.com/dm32/backup) | Save the radio's memory before installing, and restore it later. |
| [Repeaters](https://wavexradio.com/dm32/repeaters) | The repeaters near you, by ZIP code, location or a file. |
| [Satellites](https://wavexradio.com/dm32/satellites) | Fresh orbits for SAT. |
| [Studio](https://wavexradio.com/dm32/studio) | Theme, brightness, start-up sound, boot picture. |
| [Radio check](https://wavexradio.com/dm32/check) | Version, battery, GPS, signal and what the radio holds. |
| [Network](https://wavexradio.com/dm32/network) | The radio on your computer's network over the cable. |

<a id="trouble"></a>

## Troubleshooting

Find what you see. For anything else, open TOOLS \> Radio check, take a photo of it, and post it with what you did in a [GitHub issue](https://github.com/uv32-wavex/wavex-dm32/issues) or the [Community](https://wavexradio.com/community) page.

<details>
<summary>PTT shows a message and nothing goes out</summary>

See the table in [When the radio will not transmit](#talk). The usual ones: "Out of TX band" (outside 2 m, 70 cm and GMRS, or a digital mode on GMRS), "Set your DMR ID (Contacts)", "Set your callsign (APRS app)", "No voice codec installed".

</details>

<details>
<summary>&quot;No voice codec installed&quot;</summary>

Digital voice needs the codec. Run the [web installer](https://wavexradio.com/dm32/install) again and click Get the free codec for digital voice before installing. FM works without it.

</details>

<details>
<summary>The keys do nothing: &quot;Hold Back to unlock&quot;</summary>

The keys are locked. Hold <kbd>Back</kbd> for 1.5 s. Settings \> Lock & power \> Auto lock locks them by itself after a while.

</details>

<details>
<summary>No sound on a channel that should be heard</summary>

- The meter is grey and says "no tone" or "no code": the receive tone or code does not match. Hold <kbd>&#42;</kbd> (Monitor) to hear it, or change the channel's RX tone.
- Lower the squelch with <kbd>P1</kbd>. "This channel has its own squelch": change it in the channel editor.
- Check the volume knob.

</details>

<details>
<summary>&quot;Offset and tone turned off&quot;</summary>

Since 1.3 the VFO starts clean when you type a frequency or come from a channel. Set the offset and tone again, or turn on Settings \> Channel \> ARS.

</details>

<details>
<summary>A channel number or frequency does not take</summary>

"No channel N": the zone has no channel with that number. "Out of range": the frequency is outside what the radio receives (Wide receive goes further).

</details>

<details>
<summary>&quot;No channels loaded&quot;</summary>

There are no channels to go back to: write zones from the [zone editor](https://wavexradio.com/dm32/zones), or show WaveX's zone again in Settings \> Zones & region.

</details>

<details>
<summary>Scan skips channels or never stops</summary>

Channels left out with <kbd>&#42;</kbd> (for good) or <kbd>4</kbd> show "skip" in the list: <kbd>4</kbd> puts them back. Check Settings \> Scan & more \> Scan (which zones) and Resume.

</details>

<details>
<summary>The clock has no time after the radio was off</summary>

The DM-32 has no clock battery, so the time is lost at power-off. It comes back from the GPS (outdoors) or from APRS, or type it in the CLOCK app (<kbd>Down</kbd>). While the radio is on, the clock keeps counting after the GPS drops.

</details>

<details>
<summary>Where is VOX?</summary>

VOX is not in 1.5 to 1.8: it is being rebuilt on the microphone level Baofeng's own firmware uses. A VOX level set in 1.4 is turned off. Use PTT (or PTT latch, with a TX limit set).

</details>

<details>
<summary>Another make's radio check or call alert gets no answer</summary>

Settings \> DMR & digital \> DMR replies must be On (it is by default). The radio answers only its own DMR ID (CONTACTS \> My DMR ID). If texts from another make show as odd characters, or yours do on it, try Settings \> DMR & digital \> Text format: Standard for Anytone, TYT and Baofeng's own firmware, Motorola for Motorola radios.

</details>

<details>
<summary>An APRS beacon or the CW beacon waits: &quot;Duty cycle&quot;</summary>

What the radio sends by itself waits when it has been on the air for 3 of the last 6 minutes (the radio's 50 % duty limit). PTT is never held back.

</details>

<details>
<summary>&quot;FM chip didn&#x27;t answer&quot;</summary>

The broadcast FM chip did not answer. Turn the radio off and on. If it stays, run TOOLS \> Radio check and report it.

</details>

<details>
<summary>&quot;Use VFO first (SK1)&quot; or &quot;Memories are full&quot;</summary>

TOOLS \> Save VFO saves only from the VFO: press <kbd>SK1</kbd> first. When Memories are full, delete one (CHANNELS, Memories, <kbd>&#42;</kbd>).

</details>

<details>
<summary>&quot;No repeater split here&quot;</summary>

Reverse and Talkaround need a channel with a repeater offset.

</details>

<details>
<summary>&quot;Wrong PIN&quot;</summary>

Settings \> Lock & power \> Power-on PIN asks for four digits at power-on. Type them again; <kbd>Back</kbd> deletes a digit.

</details>

<details>
<summary>The PC page cannot open the port</summary>

- Use Chrome or Edge on a computer. Set Settings \> Scan & more \> Cable = PC link.
- Close CHIRP, Baofeng's software and RGB lighting software (SignalRGB), and other WaveX pages that are connected.

</details>

<details>
<summary>The screen says &quot;WaveX stopped&quot;</summary>

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/crash.png" width="200" alt="The crash screen."><br><sub>The crash screen.</sub></td></tr>
</table>

Something went wrong inside the firmware. Take a photo of the screen (the error number and address help), then turn the radio off and on. Post the photo with what you were doing.

</details>

<a id="stock"></a>

## Going back to stock

1. On the [install page](https://wavexradio.com/dm32/flash), pick **A firmware file** and choose Baofeng's own firmware, the version your radio came with: **NRFB 01.050** if Tools \> Radio check shows RF section B (FD6818B), otherwise NRF 01.049 or 01.049. The install page links to them.
2. With Baofeng's firmware running, open the [backup page](https://wavexradio.com/dm32/backup) and use **Restore** with the backup you made of this radio: your channels, contacts and settings come back. The calibration isn't written, and another radio's backup is refused.
3. If another radio's calibration got onto yours (someone else's backup restored with another tool, and the radio transmits off frequency), Restore with your own backup offers to put your radio's calibration back.

Settings \> About shows the radio's ID; the backup page shows the same ID and puts it in the backup's file name, so you can tell your radios' backups apart. A backup is a copy of the memory chip, not firmware: the install page can't install it.

---

WaveX is free, open-source firmware (GPL-3.0). Not affiliated with Baofeng. Transmit only where you are licensed to.
