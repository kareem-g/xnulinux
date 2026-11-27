// SPDX-License-Identifier: APSL-2.0
/* World switch, x86_64 — SKELETON, Phase 5.
 * Mirrors xnu-ko/world.S (ARM, 348 lines) for x86_64.
 *
 * Linux keeps the IDT, its own CR3 for the current task, and its own GS.
 * xnu_world_call(fn, arg):
 *   1. save Linux callee-saved regs, GS base, CR3, RFLAGS;
 *   2. load XNU's GS base and user CR3 (from the per-CPU save area);
 *   3. call fn(arg) — XNU runs on the Linux task stack, as on ARM;
 *   4. restore everything on return.
 * Upcalls from XNU into FKI go through a stub that does the reverse
 * switch, so Linux code always runs with Linux state.
 * No PAC, no TPIDR_EL1, no TTBR0 — CR3 + GS instead.
 * TODO Phase 6: fill in the exact per-CPU save-area layout (matching
 * world.h), the CR3 switch + TLB flush (INVLPG / INVPCID where available),
 * and the fault-abort path (xnu_world_abort / abort_cr3).
 * This file is NOT yet wired into the build; it is a design skeleton
 * for review, to be assembled and tested in Phase 5/6.
 */
	.text
	.globl	xnu_world_call
	.type	xnu_world_call, @function
xnu_world_call:
	/* rdi = fn, rsi = arg. Save callee-saved regs on the stack. */
	push	%rbp
	push	%rbx
	push	%r12
	push	%r13
	push	%r14
	push	%r15
	pushf
	/* TODO: save Linux GS base (rdgsbase / swapgs path) and CR3
	 * (mov %cr3, %rax) into this CPU's xnu_worlds[slot] save area.
	 * Slot = APIC ID low 8 bits, mirroring LINUX64_CPU_SLOT(MPIDR). */
	/* TODO: load XNU GS base + user CR3, flush TLB for the switch. */
	mov	%rsi, %rdi	/* arg -> first arg of fn */
	call	*%rax		/* placeholder: fn pointer was in rdi on entry;
				 * TODO: keep fn in a callee-saved reg across the
				 * GS/CR3 switch above */
	/* TODO: restore Linux CR3 + GS, TLB flush. */
	popf
	pop	%r15
	pop	%r14
	pop	%r13
	pop	%r12
	pop	%rbx
	pop	%rbp
	ret
	.size	xnu_world_call, .-xnu_world_call

	.globl	xnu_world_abort
	.type	xnu_world_abort, @function
xnu_world_abort:
	/* TODO: from a fault in XNU — XNU's user CR3 is live.
	 * Restore Linux CR3 + GS, then fall through to the common restore. */
	ud2
	.size	xnu_world_abort, .-xnu_world_abort
