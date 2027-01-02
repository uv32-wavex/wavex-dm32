// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: your own channels and zones (1.1), in the data flash at FLASH_CH, written by the website's channel
// editor or edited on the radio. Read as needed (only the zone list stays in memory), so thousands of channels fit.
//
// Layout (all little-endian):
//   sector 0: "WXC1", zones (u16), records in use (u16, informational), then 128 zone entries of 24 bytes:
//             name (16, zero padded), first member (u16, index into the member list), member count (u16), 4 spare
//   sectors 1-2: the member list: u16 record numbers, zone by zone (4096 entries)
//   sector 3 on: 40-byte channel records; a free record starts FF FF FF FF at its receive frequency:
//             0 name (14, zero padded)   14 rx Hz (u32)   18 tx Hz (u32, 0 = receive only)
//             22 rx tone (u16)   24 tx tone (u16)   (0 none; CTCSS 0.1 Hz; DCS 0x8000 | octal, 0x4000 inverted)
//             26 flags: bit 0 wide, bit 1 group call, bits 4-5 power (0 the radio's setting, 1 low, 2 mid, 3 high)
//             27 digital: 0 FM, 1 DMR, 2 NXDN, 3 P25, 4 NXDN 9600, 6 YSF, 7 M17, 8 D-STAR, 9 TETRA (receive only: tx 0;
//                a WaveX without TETRA takes it for a receive-only FM channel, and the PC editor keeps it as it is)
//             28 DMR color code (low 4 bits), timeslot 2 (bit 4)   29 spare   30 talk group or ID (u32)   34-39 spare
//   1.1.3: flags bits 2-3 receive AM (1) / SSB (2) on an FM channel; byte 29 squelch (0 the radio's setting, 1-10 = SQ 0-9);
//   1.3: flags bit 6: left out of scans.
//             byte 34 receive talk group list (0 none: every group plays; 1-16). Sector 0 from 0xC20: the 16 lists, 56 bytes
//             each: name (8, zero padded), 12 talk groups (u32; 0 or FFFFFFFF unused)
//   1.7: each digital mode's own settings (chmode.h reads and writes them). Only with byte 28 bit 7 set; without it,
//             or on a channel written before 1.7, each is the radio's setting (Settings > Digital), as before. 0 in a
//             field is the radio's setting too. On a digital channel bytes 22-25 are these (an FM channel's tones
//             otherwise). Byte 28 bits 0-4 stay DMR's color code and timeslot, byte 30 the talk group or ID, byte 34
//             the receive list, byte 26 bit 1 group (1) or private / unit call (0), where a mode has them.
//             DMR      35-37 this radio's ID on the channel (u24)
//             P25      22-23 RX NAC (0x8000 | NAC; F7E / F7F any)   24-25 TX NAC (0 the RX NAC)   35-37 unit ID (u24)
//                      38 bit 0 selective (only our talk group, the all call FFFF, unit calls to us and the receive list)
//             NXDN     22 RX RAN (1 + RAN; RAN 0 hears every RAN)   23 TX RAN (0 the RX RAN)   35-36 unit ID (u16)
//             NXDN96   38 bit 0 selective (our group, the all call FFFF, calls to us and the receive list)
//             dPMR     22 color code (1 + CC, 0-63)   35-37 this radio's ID (u24)   38 bit 0 selective; 30 the ID called
//             YSF      30 TX DG-ID (1-99, 100 = 00, as 1.6)   22 RX DG-ID (0 open: every DG-ID; 1-99)   35-37 WIRES-X room
//             M17      22 bits 0-4 CAN (1 + CAN), bit 7 only that CAN is heard   23 talk to (0 the radio's, 1 @ALL, 2 ECHO)
//                      24-25 and 35-37 the reflector (base-40, 40 bits: 24-25 low, 35-37 high)   38 its module (A-Z)
//             D-STAR   22-25 and 39 the repeater's callsign (base-40, 40 bits; 0 the radio's gateway callsign)
//                      35 bits 0-4 route (0 the radio's, 1-26 that repeater's module A-Z, 31 direct), bits 5-6 UR
//                      (0 the radio's, 1 CQCQCQ, 2 echo)   36-37 and byte 28 bit 5 the reflector: bits 0-9 number,
//                      10-11 kind (1 REF, 2 XRF, 3 DCS), 12-16 module (1-26 = A-Z)
//             TETRA    35 bit 0 direct mode (0 a network)   22-25 stay 0
#pragma once
#include <stdint.h>
#include "radio.h"

#define CH_ZONES 128
#define CH_MEMBERS 4096
#define CH_REC 40
#define CH_RECS 4000
#define CH_RXG 16
#define CH_RXG_N 12
#define CH_RXG_AT 0xC20u

void chans_load(void);
void chans_decode(const uint8_t *r, chan_t *c);	// a 40-byte record (as above) into a channel (the repeater list uses it too)				// read the zone list again (after the website wrote it)
int chans_zones(void);
const char *chans_zone_name(int z);
void chans_cache_clear(void);		// 1.8: forget the decoded channels (a sector was written over the cable)
int chans_zone_len(int z);
const chan_t *chans_get(int z, int i);		// i-th channel of zone z (a cached copy)
int chans_rec_of(int z, int i);		// its record number, -1 if none
// Editing on the radio (each returns 1 when written)
int chans_add(int z, int at, const chan_t *c);	// a new channel into zone z at position at (or the end)
int chans_append(int z, const chan_t *(*get)(int i), int n);	// 1.3: many at once onto the end of a (new) zone; how many went in
int chans_set(int z, int i, const chan_t *c);	// change a channel (every zone that holds it sees the change)
int chans_remove(int z, int i);		// take it out of the zone; the record is freed when no zone holds it
int chans_move(int z, int i, int to);		// reorder within the zone
int chans_new_zone(const char *name);		// a new empty zone, its number (-1 if full)
void chans_encode(const chan_t *c, uint8_t *r);	// 1.4.1: a channel as a 40-byte record (the PC reads any zone)
int chans_total(void);				// records in use
int chans_delete_zone(int z);			// 1.1.3: the zone and every channel only it held
int chans_remove_where(int z, int (*drop)(const chan_t *c));	// 1.3: every channel of the zone that drop() names; how many went (-1: a write failed)
int chans_rename_zone(int z, const char *name);
int chans_zone_flags(int z);			// 1.3: bit 0 = the zone is in channel mode
int chans_zone_set_flags(int z, int flags);
int chans_rxg(int n, char name[9], uint32_t *tg);	// 1.1.3: receive talk group list n (1..CH_RXG): its groups (tg may be 0), name
// 1.3: your own talk group names, in the unused end of the channel area (sectors 46-47): "WXTN", count (u16),
// record size (u16, 16), 8 spare; then records sorted by key: key (u32) = kind << 24 | number, name (12, zero padded)
#define CH_TGN_AT (46u * 4096u)
#define CH_TGN_MAX 511
enum { TGN_DMR = 1, TGN_P25 = 2, TGN_NXDN = 3, TGN_DPMR = 4, TGN_YSF = 5 };	// 1.7: dPMR IDs, YSF / WIRES-X rooms
const char *chans_tg_name(int kind, uint32_t number);	// 0 if it has none
int chans_tg_names(void);				// how many names there are
uint32_t chans_tg_step(int kind, uint32_t from, int dir);	// 1.7: the next (dir 1) or previous named number of a kind, 0 none
int chans_tg_set(int kind, uint32_t number, const char *name);	// 1.7: a name written on the radio (new, or renamed); 0 failed / full
int chans_tg_del(int kind, uint32_t number);
uint32_t chans_tg_at(int kind, int i);			// 1.7: the i-th named number of a kind (number order), 0 none
int chans_tg_count(int kind);
int chans_rxg_set(int n, const char *name, const uint32_t *tg, int count);	// 1.7: a receive list written on the radio
