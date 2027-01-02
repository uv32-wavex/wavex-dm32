// SPDX-License-Identifier: GPL-3.0-or-later
// TETRA direct mode (tetra_dmo.h). Clauses are EN 300 396-3's
#include <stddef.h>
#include <string.h>
#include "tetra_dmo.h"

#define REP_HOLD	160u		// timeslots a repeater is taken to be there after it last showed
#define QUIET_SLOTS	288		// 4 s
#define ECHO_SLOTS	8u		// a repeater still sends what was said before the end
#define BLOCK1		(34u + 14u)	// a normal burst's blocks in its timeslot, and a synchronization burst's
#define BLOCK2		(34u + 252u)
#define SCH_S		(34u + 94u)

enum { COMM_DIRECT, COMM_REPEATER, COMM_GATEWAY, COMM_BOTH };
enum { DM_RESERVED = 0, DM_SETUP = 8, DM_SETUP_PRES = 9, DM_CONNECT_ACK = 12, DM_OCCUPIED = 13, DM_RELEASE = 14,
       DM_TX_CEASED = 15, DM_INFO = 21, DM_SDS_UDATA = 22, DM_SDS_DATA = 23, DM_GATEWAY = 25 };
enum { DM_GSETUP = 0, DM_GCONNECT = 1, DM_GACK = 2, DM_GRELEASE = 3 };	// gateway message subtypes (EN 300 396-5 14.6.1)
#define FRAG_SLOTS	(72u * 3u)	// a fragmented message not ended in this long is given up
#define GW_WAIT_SLOTS	288u		// 4 s: a call asked of a gateway and not answered is no call

typedef struct {
	const uint8_t *b;
	unsigned at, end;
} rd_t;

typedef struct {
	uint8_t comm, aie, dst_type, msg;
	uint32_t dst, src, mni;
} head_t;

static uint32_t rd(rd_t *r, unsigned n)
{
	uint32_t v = r->at + n <= r->end ? tetra_val(r->b, r->at, n) : 0;

	r->at += n;
	return v;
}

static unsigned tn(const tetra_dmo_t *m) { return m->idx % 4u + 1u; }
static unsigned fn(const tetra_dmo_t *m) { return m->idx / 4u + 1u; }

static void clear_call(tetra_dmo_t *m)
{
	m->in_call = m->talking = false;
	m->talker = m->gw_caller = 0;
	m->gw_call = m->via_gw = false;
}

void tetra_dmo_quiet(tetra_dmo_t *m)
{
	clear_call(m);
	m->coded = m->timed = m->frag_on = false;
	m->repeater = 0xFFFF;
}

void tetra_dmo_init(tetra_dmo_t *m, tetra_slot_fn on_slot, void *ctx)
{
	memset(m, 0, sizeof *m);
	m->on_slot = on_slot;
	m->ctx = ctx;
	m->repeater = 0xFFFF;
	m->ceased = 0xFF;
	tetra_scramble(m->seq0, 216, 3);	// color code 0
}

// n bits of the timeslot from pos on, descrambled
static void bits(const tetra_burst_t *b, unsigned pos, unsigned n, const uint8_t *seq, unsigned from, uint8_t *out,
		 unsigned to)
{
	for (unsigned i = 0; i < n; i++)
		tetra_put(out, to + i, tetra_get(b->bits, pos + i) ^ tetra_get(seq, from + i));
}

static bool decode(tetra_dmo_t *m, const uint8_t *coded, unsigned n)
{
	bool ok = tetra_decode(coded, n, m->surv, m->pdu);

	if (ok)
		m->crc_good++;
	else
		m->crc_bad++;
	return ok;
}

// The scrambling of a call's bursts (8.2.4): the repeater or the network, and who talks
static void code(tetra_dmo_t *m, const head_t *h)
{
	uint32_t key = h->comm != COMM_DIRECT ? m->relay : h->mni;

	tetra_scramble(m->seq, 432, (((key & 0x3Fu) << 24 | h->src) << 2) | 3u);
	m->coded = true;
}

static bool addresses(rd_t *r, head_t *h, uint32_t src)
{
	unsigned src_type;

	h->dst_type = (uint8_t)rd(r, 2);
	h->dst = h->dst_type != 2 ? rd(r, 24) : 0;
	src_type = rd(r, 2);
	h->src = src_type != 2 ? rd(r, 24) : src;
	// The network's number: through a gateway only with a true address
	h->mni = h->comm <= COMM_REPEATER || h->dst_type == 0 || src_type == 0 ? rd(r, 24) : 0;
	h->msg = (uint8_t)rd(r, 5);
	return r->at <= r->end;
}

// DM-SETUP, DM-CONNECT-ACK, DM-OCCUPIED (tables 31 to 36)
static void circuit(tetra_dmo_t *m, const head_t *h, rd_t *r)
{
	bool enc = h->aie != 0, group = true;

	r->at += 11 + 4 + 4 + 2;		// timing, the circuit's type, priority
	if (h->aie == 0) {
		enc = rd(r, 1) != 0;
		group = rd(r, 1) != 0;
	}
	if (r->at > r->end || (!m->talking && m->master == h->src && m->ceased < ECHO_SLOTS && m->repeater < REP_HOLD))
		return;
	if (!m->in_call || m->dst != h->dst || !m->talking || m->talker != h->src)
		m->overs++;
	code(m, h);
	m->master = h->src;
	m->gw_caller = 0;			// a call of its own now: no gateway request to show, nor to give up
	m->gw_call = false;
	m->via_gw = h->comm == COMM_GATEWAY || h->comm == COMM_BOTH;
	if (!m->in_call || m->dst != h->dst || h->aie == 0)
		m->group = group;
	m->in_call = m->talking = true;
	m->dst = h->dst;
	m->talker = h->src;
	m->enc = enc;
	m->mcc = (uint16_t)(h->mni >> 14);
	m->mnc = (uint16_t)(h->mni & 0x3FFFu);
}

// DM-SDS UDATA, DM-SDS DATA (9.5.15, 9.5.16) from the message dependent elements on. A message is sent several times:
// the Messages list keeps it once
static void short_data(tetra_dmo_t *m, uint32_t dst, uint32_t src, const uint8_t *b, unsigned at, unsigned end)
{
	tetra_sds_t sds;

	if (m->on_sds && tetra_sds_decode_dm(b, at, end, src, dst, &sds)) {
		m->sds++;
		m->on_sds(m->ctx, &sds);
	}
}

// Gateway-specific messages (EN 300 396-5 14.5, message type 11001): a radio asking the gateway for a call into the
// network (DM-GSETUP: whom, group or not, end-to-end encrypted or not), the gateway connecting it and ending it. The
// rest is the radios' and the gateway's own business (changeover, pre-emption, registration)
static void gateway(tetra_dmo_t *m, const head_t *h, rd_t *r)
{
	unsigned subtype = rd(r, 5);

	if (r->at > r->end)
		return;
	// A request is made on a free channel, a DM-GCONNECT confirms one: on a call that talks they change nothing, nor a
	// DM-GCONNECT on a call that didn't come from the gateway
	if ((subtype == DM_GSETUP && m->talking) ||
	    (subtype == DM_GCONNECT && (m->talking || (m->in_call && !m->gw_call))))
		return;
	if ((subtype == DM_GSETUP || subtype == DM_GCONNECT) && h->aie != 0) {
		// The subtype is in clear, the DM-SDU encrypted (DM-2-A, DM-2-B): a call, whose not known
		if (subtype == DM_GSETUP || !m->in_call) {
			m->dst = 0;
			m->gw_caller = subtype == DM_GSETUP ? h->src : 0;
			m->group = true;	// (group or not is in the encrypted part: shown as a hidden call)
		}
		if (subtype == DM_GSETUP) {
			m->talking = false;
			m->talker = 0;
		}
		m->gw_age = 0;
		m->gw_call = m->in_call = m->enc = true;
	} else if (subtype == DM_GSETUP) {
		bool enc, group;
		uint32_t called, caller = h->src;

		r->at += 4 + 4 + 2;		// circuit mode type, reserved, priority (table 9)
		enc = rd(r, 1) != 0;
		group = rd(r, 1) != 0;
		r->at += 2 + 4;			// reserved, request label
		bool tsi = rd(r, 1) != 0;	// the called party with its MNI
		called = rd(r, 24);
		r->at += tsi ? 24u + 4u : 4u;	// the MNI, the area selection
		if (rd(r, 1)) {			// additional addressing (EN 300 396-5 table 25)
			unsigned type = rd(r, 4);

			if (type == 1u || type == 3u || type == 5u) {	// the caller's true TSI: layer 2 has a pseudo address
				r->at += 24;
				caller = rd(r, 24);
			}
		}
		if (r->at > r->end || !called)
			return;
		m->gw_setups++;
		m->in_call = true;
		m->talking = false;
		m->talker = 0;
		m->group = group;
		m->enc = enc;
		m->dst = called;
		m->gw_caller = caller;
		m->gw_age = 0;
		m->gw_call = true;
	} else if (subtype == DM_GCONNECT) {
		bool enc, group;

		r->at += 3 + 1 + 1 + 1 + 4 + 4;	// power class and control, reserved, encryption on the SwMI, circuit, reserved
		enc = rd(r, 1) != 0;
		group = rd(r, 1) != 0;
		if (r->at > r->end)
			return;
		if (!m->in_call) {		// its DM-GSETUP not heard: whom it is for isn't known
			m->dst = 0;
			m->gw_caller = 0;
		}
		m->in_call = m->gw_call = true;
		m->group = group;
		m->enc = enc;
		m->gw_age = 0;
	} else if (subtype == DM_GACK) {
		m->gw_age = 0;			// the gateway asks the radio to wait: the request goes on
	} else if (subtype == DM_GRELEASE && (!m->in_call || m->gw_call || m->via_gw)) {
		clear_call(m);			// (a call between the radios themselves is not the gateway's to end)
	}
}

static void message(tetra_dmo_t *m, const head_t *h, rd_t *r)
{
	switch (h->msg) {
	case DM_SDS_UDATA:
	case DM_SDS_DATA:
		m->master = h->src;		// who sends short data is the master (8.4.5.1.13)
		if (h->aie == 0)		// else the DM-SDU is encrypted, the addresses alone in clear (9.3.2)
			short_data(m, h->dst, h->src, r->b, r->at, r->end);
		break;
	case DM_SETUP:
	case DM_CONNECT_ACK:
	case DM_OCCUPIED:
		circuit(m, h, r);
		break;
	case DM_SETUP_PRES:			// a private call that asks whether the other one is there
		if (!m->in_call || m->dst != h->dst)
			m->enc = h->aie != 0;
		m->gw_caller = 0;
		m->gw_call = false;
		m->via_gw = h->comm == COMM_GATEWAY || h->comm == COMM_BOTH;
		m->in_call = true;
		m->group = false;
		m->dst = h->dst;
		break;
	case DM_TX_CEASED:
		if (m->talking)
			m->ceased = 0;
		m->talking = false;
		m->talker = 0;
		break;
	case DM_RELEASE:
		clear_call(m);
		break;
	case DM_GATEWAY:
		gateway(m, h, r);
		break;
	case DM_RESERVED: {
		unsigned left;

		r->at += 1;
		left = rd(r, 6);
		m->talking = false;
		m->talker = 0;
		if (!left && fn(m) % 6 == 0) {
			clear_call(m);
		} else if (!m->in_call) {
			m->in_call = m->group = true;
			m->gw_call = false;
			m->via_gw = h->comm == COMM_GATEWAY || h->comm == COMM_BOTH;
			m->enc = false;
			m->dst = h->dst;
		}
		break;
	}
	case DM_INFO:				// who talks behind a gateway
		if (h->aie == 0 && rd(r, 3) == 0) {
			uint32_t ssi;

			r->at += 24;
			ssi = rd(r, 24);
			if (r->at <= r->end && m->talking && ssi && ssi != m->talker) {
				m->talker = ssi;
				m->overs++;
			}
		}
		break;
	default:
		break;
	}
}

static void set_time(tetra_dmo_t *m, unsigned slot, unsigned frame, bool slave)
{
	if (frame < 1 || frame > 18)
		return;
	m->idx = (uint8_t)(((frame - 1) * 4 + slot + (slave ? 3 : 0)) % 72);	// the slave link is 3 timeslots late
	m->timed = true;
}

// DMAC-SYNC and DPRES-SYNC (9.1, 9.3): SCH/S, then SCH/H
static void sync(tetra_dmo_t *m, const tetra_burst_t *b)
{
	uint8_t c[27], s[10];
	rd_t r = { s, 4, 60 };
	head_t h;
	unsigned type, slot, frame, frag, slots;
	bool link, relayed, fill;

	bits(b, SCH_S, 120, m->seq0, 0, c, 0);
	if (!decode(m, c, 120))
		return;
	if (!(m->pdu[0] & 0x80u)) {		// the system code of a network
		m->networks++;
		return;
	}
	m->syncs++;
	memcpy(s, m->pdu, sizeof s);
	type = rd(&r, 2);
	h.comm = (uint8_t)rd(&r, 2);
	if (type == 1) {			// a repeater or gateway says it is there
		bool repeats;

		if (h.comm == COMM_DIRECT)
			return;
		repeats = h.comm != COMM_GATEWAY || tetra_get(s, 10);
		r.at = 20;
		link = rd(&r, 1) != 0;
		r.at += 4;
		slot = rd(&r, 2);
		frame = rd(&r, 5);
		set_time(m, slot, frame, repeats && !link);
		if (repeats)
			m->repeater = 0;
		return;
	}
	if (type != 0)
		return;
	link = rd(&r, 1) != 0;
	r.at += 3;				// made by a gateway, channel A or B
	slot = rd(&r, 2);
	frame = rd(&r, 5);
	h.aie = (uint8_t)rd(&r, 2);
	relayed = h.comm == COMM_REPEATER || h.comm == COMM_BOTH;

	bits(b, BLOCK2, 216, m->seq0, 0, c, 0);
	if (!decode(m, c, 216))
		return;
	set_time(m, slot, frame, relayed && !link);
	if (relayed)
		m->repeater = 0;
	r = (rd_t){ m->pdu, 0, 124 };
	m->comm = h.comm;
	m->relay = (uint16_t)rd(&r, 10);
	if (h.comm == COMM_DIRECT)
		m->relay = 0;
	fill = rd(&r, 1) != 0;
	frag = rd(&r, 1);
	slots = frag ? rd(&r, 4) : 0;		// SCH/F slots after it
	r.at += 2;				// frames left of it
	if (h.aie == 1) {
		m->hidden++;
		return;
	}
	if (!addresses(&r, &h, 0))
		return;
	r.end = tetra_no_fill(m->pdu, r.at, 124, fill);
	// A message being put together: this is its start sent again (frame countdown), or the message is over
	if (m->frag_on) {
		bool again = frag && !m->frag_got && m->frag_src == h.src && m->frag_dst == h.dst &&
			     m->frag_len == r.end - r.at;

		for (unsigned i = 0; again && i < m->frag_len; i++)
			again = tetra_get(m->frag, i) == tetra_get(m->pdu, r.at + i);
		if (again) {
			m->frag_age = 0;	// (a retry after fragments never seen: waited for from this one)
			return;
		}
		m->frag_on = false;
	}
	if (!frag || (h.msg == DM_GATEWAY && h.aie != 0)) {
		message(m, &h, &r);		// (an encrypted gateway message: its subtype in clear, in the first part)
		return;
	}
	// The start of a message longer than a burst: short data, or a gateway's message (EN 300 396-5 13.4.4). In clear,
	// direct or through a gateway: through a repeater the fragments come in its timeslots, which are not followed here
	if ((h.msg != DM_SDS_UDATA && h.msg != DM_SDS_DATA &&
	     (h.msg != DM_GATEWAY || r.at + 5u > r.end || tetra_val(m->pdu, r.at, 5) != DM_GSETUP)) || h.aie != 0 ||
	    (h.comm != COMM_DIRECT && h.comm != COMM_GATEWAY) || !slots || slots > 9)
		return;
	m->talking = false;			// its sender is the master now: what was said before is over
	m->talker = 0;
	m->master = h.src;
	m->frag_on = true;
	m->frag_left = (uint8_t)slots;
	m->frag_got = 0;
	m->frag_age = 0;
	m->frag_dst = h.dst;
	m->frag_src = h.src;
	m->frag_msg = h.msg;
	m->frag_comm = h.comm;
	m->frag_len = 0;
	for (unsigned i = r.at; i < r.end; i++)
		tetra_put(m->frag, m->frag_len++, tetra_get(m->pdu, i));
	code(m, &h);				// the fragments are scrambled for who sent it (8.2.4)
}

static bool data(tetra_dmo_t *m, unsigned n);

// A fragment in timeslot 1 (9.2.2, 9.2.3). An SCH/F that isn't one, or is lost, ends the message
static void fragment(tetra_dmo_t *m, const tetra_burst_t *b)
{
	uint8_t c[54];
	unsigned end;
	uint32_t bad = m->crc_bad;
	bool last;

	bits(b, BLOCK1, 216, m->seq, 0, c, 0);
	bits(b, BLOCK2, 216, m->seq, 216, c, 216);
	if (!decode(m, c, 432) || tetra_val(m->pdu, 0, 2) != 1u) {
		m->frag_on = false;
		if (m->crc_bad == bad && tetra_val(m->pdu, 0, 2) == 0)
			data(m, 268);		// a DMAC-DATA that cut it short: taken for itself (8.5.4.2)
		return;
	}
	last = tetra_get(m->pdu, 2);
	end = tetra_no_fill(m->pdu, 4, 268, tetra_get(m->pdu, 3));
	for (unsigned i = 4; i < end && m->frag_len < sizeof m->frag * 8u; i++)
		tetra_put(m->frag, m->frag_len++, tetra_get(m->pdu, i));
	m->frag_got++;
	if (!last && m->frag_got < m->frag_left)
		return;
	m->frag_on = false;
	if (last && m->frag_got == m->frag_left) {	// all its slots came: none missed unseen
		head_t h = { .comm = m->frag_comm, .aie = 0, .msg = m->frag_msg, .dst = m->frag_dst, .src = m->frag_src };
		rd_t r = { m->frag, 0, m->frag_len };

		message(m, &h, &r);
	}
}

// DMAC-DATA (9.2) in m->pdu, n bits. Returns whether the second half timeslot is signaling too
static bool data(tetra_dmo_t *m, unsigned n)
{
	rd_t r = { m->pdu, 0, n };
	unsigned type = rd(&r, 2);
	bool fill, half2, frag;
	head_t h;

	if (type == 3)				// DMAC-U-SIGNAL
		return rd(&r, 1) != 0;
	if (type != 0)
		return false;
	fill = rd(&r, 1) != 0;
	half2 = rd(&r, 1) != 0;
	frag = rd(&r, 1) != 0;
	if (rd(&r, 1))
		return half2;			// Null PDU
	r.at += 2;
	h.aie = (uint8_t)rd(&r, 2);
	h.comm = m->comm;
	if (h.aie == 1) {
		m->hidden++;
		return half2;
	}
	if (!frag && addresses(&r, &h, m->master)) {
		r.end = tetra_no_fill(m->pdu, r.at, n, fill);
		message(m, &h, &r);
	}
	return half2;
}

static void normal(tetra_dmo_t *m, const tetra_burst_t *b, bool repeated)
{
	uint8_t c[54];
	bool stolen = b->type == TETRA_BURST_HALVES;

	if (stolen) {
		bool half2 = !m->talking;

		bits(b, BLOCK1, 216, m->seq, 0, c, 0);
		if (decode(m, c, 216))
			half2 = data(m, 124);
		if (half2 || !m->talking) {
			bits(b, BLOCK2, 216, m->seq, 0, c, 0);
			if (decode(m, c, 216))
				data(m, 124);
			return;
		}
	}
	// Through a repeater a traffic timeslot comes twice in a frame: the second only if the first was missed
	if (m->talking && repeated && tn(m) == 4 && m->traffic_fn == fn(m))
		return;
	bits(b, BLOCK1, 216, m->seq, 0, c, 0);
	bits(b, BLOCK2, 216, m->seq, 216, c, 216);
	if (!m->talking) {
		if (decode(m, c, 432))
			data(m, 268);
		return;
	}
	m->traffic_fn = (uint8_t)fn(m);
	m->traffic++;
	if (m->on_slot)
		m->on_slot(m->ctx, 1, c, stolen);
}

void tetra_dmo_rx(tetra_dmo_t *m, const tetra_burst_t *b, int32_t slots)
{
	bool repeated;

	if (slots > QUIET_SLOTS || slots < 0)
		tetra_dmo_quiet(m);
	if (m->timed) {
		unsigned was = fn(m);

		m->idx = (uint8_t)((m->idx + (uint32_t)slots) % 72u);
		if (fn(m) != was && m->traffic_fn != fn(m))
			m->traffic_fn = 0;
		m->ceased = (uint8_t)(m->ceased + (uint32_t)slots < 0xFF ? m->ceased + slots : 0xFF);
		if (m->repeater < 0xFF00u)
			m->repeater = (uint16_t)(m->repeater + slots);
	}
	if (m->gw_call && !m->talking) {	// a gateway call with no voice in time: no call
		uint32_t age = m->gw_age + (uint32_t)(slots > 0 ? slots : 0);

		m->gw_age = (uint16_t)(age < 0xFFFFu ? age : 0xFFFFu);
		if (m->gw_age > GW_WAIT_SLOTS)
			clear_call(m);
	}
	if (m->frag_on) {
		uint32_t age = m->frag_age + (uint32_t)(slots > 0 ? slots : 0);

		m->frag_age = (uint16_t)(age < 0xFFFFu ? age : 0xFFFFu);
	}
	if (b->type == TETRA_BURST_SYNC) {
		sync(m, b);
		return;
	}
	if (m->frag_on) {
		if (m->frag_age > FRAG_SLOTS || !m->timed) {
			m->frag_on = false;
		} else if (tn(m) == 1 && fn(m) != 18) {	// timeslot 1 of frames 1 to 17
			if (b->type == TETRA_BURST_FULL) {
				fragment(m, b);
				return;
			}
			m->frag_on = false;	// signaling in a stolen slot: the message is over, the burst read as usual
		}
	}
	// Normal bursts come in timeslot 1, and from a repeater in 4 (its own 1)
	repeated = m->repeater < REP_HOLD;
	if (m->timed && m->coded && (tn(m) == 1 || (tn(m) == 4 && repeated)))
		normal(m, b, repeated);
}
