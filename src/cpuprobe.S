/* Copyright (C) 2026 Manuel - EA7JRS. SPDX-License-Identifier: GPL-3.0-or-later
 * WaveX DM-32: does this C-SKY core run the DSP or the FPU instructions? (board_cpu_ext in board.c)
 * cpu_try_dsp / cpu_try_fpu run one instruction of each, written as numbers so this file builds for plain ck803s:
 * mfhi r0 (DSP: reads the HI register) and fmuls fr0, fr0, fr1 (FPU). While board_cpu_ext tries them, every
 * exception goes to cpu_probe_entry, which notes that it came and which one, and goes on after the instruction. */
	.text
	.global	cpu_try_dsp
	.type	cpu_try_dsp, @function
	.balign	4
cpu_try_dsp:
	.short	0xc400, 0x9c20		/* mfhi r0 */
	rts
	.size	cpu_try_dsp, . - cpu_try_dsp

	.global	cpu_try_fpu
	.type	cpu_try_fpu, @function
	.balign	4
cpu_try_fpu:
	.short	0xf420, 0x0200		/* fmuls fr0, fr0, fr1 */
	rts
	.size	cpu_try_fpu, . - cpu_try_fpu

	.global	cpu_probe_entry
	.type	cpu_probe_entry, @function
	.balign	4
cpu_probe_entry:
	subi	sp, 8
	stw	r0, (sp, 0)
	stw	r1, (sp, 4)
	mfcr	r0, epc			/* past the 32-bit instruction that was refused */
	addi	r0, 4
	mtcr	r0, epc
	mfcr	r0, psr			/* which exception (PSR bits 23:16), + 1 so that 0 means none */
	lsri	r0, r0, 16
	zextb	r0, r0
	addi	r0, 1
	lrw	r1, cpu_probe_vec
	stw	r0, (r1, 0)
	ldw	r0, (sp, 0)
	ldw	r1, (sp, 4)
	addi	sp, 8
	rte
	.size	cpu_probe_entry, . - cpu_probe_entry
