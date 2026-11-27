// SPDX-License-Identifier: APSL-2.0
/*
 * LINUX86 ABI — the interface between a hosted XNU (the LINUX86 machine
 * layer, x86_64) and its host, xnu.ko. Mirrors linux64_abi.h (ABI v5).
 *
 * xnu.ko calls x86_init with linux86_hook set to its entry point.
 * XNU calls into the host with `call linux86_hook`:
 *   rdi = the call (enum linux86_call), rsi and rdx = its arguments;
 *   rax on return is 0 to go on, non-zero when the host ends the run.
 * Requests are in XNU memory (the host and XNU share the kernel address
 * space); `result` fields are filled by the host: a count, or a negative
 * Linux errno.
 *
 * ARM -> x86 mapping (see docs/linux86.md):
 *   TPIDR_EL1 / TPIDR_EL0 -> GS base (kernel) / FS base (user)
 *   TTBR0 + TCR.T0SZ      -> CR3 (user page-table base)
 *   VBAR_EL1              -> IDT (Linux keeps it; FKI forwards faults)
 *   ESR / FAR             -> #PF error code / CR2
 *   NEON state (520B)     -> XSAVE state (see linux86_xsave_req)
 *   PAC keys              -> none on x86 (no CET on kareem's Ryzen 4600H);
 *                            LINUX64_CALL_USER_PAC_OP is dropped, not stubbed.
 *   Generic timer + GIC   -> LAPIC timer + LAPIC IPI, via FKI hrtimers
 *   EL0 user entry        -> ring 3 user entry, same UTCB_RUN shape
 *
 * This header is shared by both sides and includes nothing: it is copied
 * into XNU's tree (osfmk/i386) when the patches are applied, and xnu.ko
 * includes it from here.
 */
#ifndef _LINUX86_ABI_H_
#define _LINUX86_ABI_H_

#define LINUX86_ABI_VERSION 1

enum linux86_call {
	LINUX86_CALL_KERNEL_TABLES  = 210,	/* boot: a1 = XNU's kernel page tables; the host installs its kernel-range entries */
	LINUX86_CALL_KMAP           = 211,	/* a1 = struct linux86_map_req: map [va, va+size) -> pa in high window */
	LINUX86_CALL_KUNMAP         = 212,	/* a1 = struct linux86_map_req: unmap [va, va+size) from high window */
	LINUX86_CALL_KFLUSH         = 213,	/* a1 = va, a2 = size: flush high window TLB (INVLPG / INVPCID where available) */
	LINUX86_CALL_KMAP_TXN       = 214,	/* a1 = struct linux86_map_req: high-window overwrite rollback txn */
	LINUX86_CALL_AS_CREATE      = 220,	/* create user address space (a CR3 / mm) */
	LINUX86_CALL_AS_DESTROY     = 221,	/* destroy user address space */
	LINUX86_CALL_AS_MAP         = 222,	/* map pages in user address space */
	LINUX86_CALL_AS_UNMAP       = 223,	/* unmap pages in user address space */
	LINUX86_CALL_AS_FLUSH       = 224,	/* flush user address space TLB */
	LINUX86_CALL_UTCB_FPU_SYNC  = 226,	/* flush/invalidate user FPU (XSAVE) state */
	LINUX86_CALL_UTCB_RESUME    = 227,	/* resume user context with unchanged GP regs after PF */
	LINUX86_CALL_UTCB_SYNC_REGS = 228,	/* read full GP regs after a lazy PF stop */
	LINUX86_CALL_ICACHE_FLUSH   = 229,	/* a1 = va, a2 = size: cross-CPU icache flush (CLFLUSH / wbinvd scope TBD) */
	/* 230 retired on x86: LINUX64_CALL_USER_PAC_OP has no x86 counterpart */
	LINUX86_CALL_UTCB_RUN       = 231,	/* run user context (ring 3) */
	LINUX86_CALL_IDLE           = 810,	/* a1 = ns to XNU's next timer, a2 = pending-IPI word; host runs Linux meanwhile */
	LINUX86_CALL_PREEMPTED      = 811,	/* a host interrupt is pending: let Linux handle it; a1 = 1 kernel, 0 user */
	LINUX86_CALL_WALLCLOCK      = 812,	/* a1 = u64[2]: {seconds, nanoseconds} UTC */
	LINUX86_CALL_NET_SEND       = 816,	/* a1 = struct linux86_buf_req: one Ethernet frame */
	LINUX86_CALL_NET_RECV       = 817,	/* a1 = struct linux86_buf_req: one Ethernet frame, result 0 when none */
	LINUX86_CALL_INPUT_READ     = 818,	/* a1 = struct linux86_buf_req: whole struct linux86_input_event records */
	LINUX86_CALL_KEYSTORE_RW    = 819,	/* a1 = struct linux86_rw_req on the keystore file */
	LINUX86_CALL_DISK_RW        = 820,	/* a1 = struct linux86_rw_req on the system disk */
	LINUX86_CALL_DISK_SIZE      = 821,	/* a1 = u64 *: the system disk's size in bytes, 0 when there is none */
	LINUX86_CALL_RANDOM         = 822,	/* a1 = buffer, a2 = length: bytes from the host's cryptographic generator */
	LINUX86_CALL_HOSTCALL       = 830,	/* a1 = struct linux86_hostcall_req: a message to a Linux service and its reply */
	LINUX86_CALL_CPU_START      = 840,	/* a1 = a CPU's APIC ID, a2 = its cpu_data_t: the host enters linux86_cpu_entry(a2) there */
	LINUX86_CALL_IPI            = 841,	/* a1 = the target CPU's APIC ID: set its linux86_ipi_pending slot */
	LINUX86_CALL_HALT           = 992,	/* a1 = 1 restart, 0 halt: the hosted system shut down; the run ends */
	LINUX86_CALL_CONSOLE_READ   = 993,	/* a1 = struct linux86_buf_req: console input bytes */
	LINUX86_CALL_RAMDISK_RW     = 994,	/* a1 = struct linux86_rw_req on the host-file md disk */
	LINUX86_CALL_RAMDISK_SIZE   = 995,	/* a1 = u64 *: the host-file md disk's size, 0 when there is none */
	LINUX86_CALL_CONSOLE_WRITE  = 996,	/* a1 = bytes, a2 = length: /dev/console output */
	LINUX86_CALL_ASSERT         = 997,	/* a1 = struct linux86_assert_info: a failed assert(); non-zero return ends the run */
	LINUX86_CALL_KPRINTF        = 998,	/* a1 = a NUL-terminated line of kprintf/printf output */
	LINUX86_CALL_PANIC          = 999,	/* a1 = the panic message, a2 = the caller; the run ends */
	LINUX86_CALL_USER_ENTER     = 9100,	/* a1 = user rip: the first entry into user space */
};

/* Page mapping protection bits (match FKI_PROT_*). */
#define LINUX86_PROT_READ  (1 << 0)
#define LINUX86_PROT_WRITE (1 << 1)
#define LINUX86_PROT_EXEC  (1 << 2)

/*
 * Pure ring-3 host: where the host maps all of the hosted system's DRAM,
 * linearly, for good (the kernel's physical aperture). x86_64 Linux uses
 * the canonical 48-bit layout; the aperture lives in the high half,
 * below the kernel link window, mirroring LINUX64_EL0_APERTURE_VA.
 * Exact VA is TBD in Phase 6 (must not collide with Linux's vmalloc /
 * fixmap / vsyscall ranges on 6.8.0-51-generic).
 */
#define LINUX86_APERTURE_VA 0xffffc00000000000ULL
#define LINUX86_APERTURE_END 0xffffd00000000000ULL

/* Host capability bits exported to XNU via linux86_caps. */
#define LINUX86_CAP_EXEC_ONLY (1U << 0)	/* host supports execute-only (--x) user mappings */
#define LINUX86_CAP_XO_COMPAT (1U << 1)	/* opt-in: relax --x to r-x when host lacks EXEC_ONLY */
#define LINUX86_CAP_SVM       (1U << 2)	/* AMD-V present (kareem: yes) */
#define LINUX86_CAP_VMX       (1U << 3)	/* Intel VT-x present (kareem: no) */
#define LINUX86_CAP_PCID      (1U << 4)	/* PCID / INVPCID available */
#define LINUX86_CAP_CET       (1U << 5)	/* CET shadow stack / IBT (kareem: no) */

/* High-window overwrite transaction ops (LINUX86_CALL_KMAP_TXN). */
enum {
	LINUX86_KMAP_TXN_BEGIN   = 0,
	LINUX86_KMAP_TXN_RESTORE = 1,
	LINUX86_KMAP_TXN_END     = 2,
};

/* Kernel/user page mapping request. */
struct linux86_map_req {
	__UINT64_TYPE__ as_handle;
	__UINT64_TYPE__ va;
	__UINT64_TYPE__ pa;
	__UINT64_TYPE__ size;
	__UINT64_TYPE__ prot;
	__INT64_TYPE__ result;
};

/* User-context stop reasons (match FKI_STOP_*). */
enum {
	LINUX86_STOP_SYSCALL   = 1,
	LINUX86_STOP_PAGEFAULT = 2,
	LINUX86_STOP_EXCEPTION = 3,
	LINUX86_STOP_INTERRUPT = 4,
};

/* User-context FPU sync request — XSAVE area, not NEON. */
#define LINUX86_FPU_FLUSH      (1U << 0)
#define LINUX86_FPU_INVALIDATE (1U << 1)

struct linux86_fpu_sync_req {
	__UINT64_TYPE__ thread_id;
	__UINT64_TYPE__ xsave_ptr;	/* &thread->machine xsave area */
	__UINT32_TYPE__ flags;
	__INT32_TYPE__ result;
};

/* User-context execution request — x86_64 GP regs + CR2 / error code. */
struct linux86_utcb_req {
	__UINT64_TYPE__ as_handle;
	__UINT64_TYPE__ thread_id;
	__UINT64_TYPE__ rax, rbx, rcx, rdx, rsi, rdi, rbp;
	__UINT64_TYPE__ r8, r9, r10, r11, r12, r13, r14, r15;
	__UINT64_TYPE__ rsp, rip, rflags;
	__UINT64_TYPE__ fs_base, gs_base;	/* user TLS; kernel GS is saved separately by the world switch */
	__UINT64_TYPE__ xsave_ptr;
	__UINT32_TYPE__ fpu_dirty;
	__INT32_TYPE__ stop_kind;
	__UINT64_TYPE__ fault_addr;	/* CR2 on #PF */
	__UINT64_TYPE__ fault_ip;	/* RIP at fault */
	__UINT64_TYPE__ error_code;	/* #PF / #GP error code (replaces ESR) */
	__INT64_TYPE__ result;
};

/* A buffer: bytes to send or room to receive into. */
struct linux86_buf_req {
	void *buf;
	__UINT64_TYPE__ len;
	__INT64_TYPE__ result;
};

/* Reads or writes of a host file at an offset. */
struct linux86_rw_req {
	__UINT64_TYPE__ write;
	__UINT64_TYPE__ off;
	__UINT64_TYPE__ len;
	void *buf;
	__INT64_TYPE__ result;
};

/* A host call: request and reply in XNU memory. */
struct linux86_hostcall_req {
	const void *req;
	__UINT64_TYPE__ len;
	void *reply;
	__UINT64_TYPE__ max;
	__INT64_TYPE__ result;
};

struct linux86_assert_info {
	const char *file;
	long line;
	const char *expr;
};

/* An input event: Linux evdev's type, code and value. */
struct linux86_input_event {
	unsigned short type;
	unsigned short code;
	int value;
};

/*
 * Per-CPU state shared by XNU and the host lives in arrays indexed by a
 * CPU's slot: its APIC ID, low 8 bits. The host only starts CPUs whose
 * slots differ.
 */
#define LINUX86_CPU_SLOTS 256
#define LINUX86_CPU_SLOT(apic_id) ((unsigned)((apic_id) & 0xff))

#define LINUX86_MAX_CPUS 32

enum linux86_counter {
	LINUX86_CTR_IDLE_THREAD  = 0,
	LINUX86_CTR_MACHINE_IDLE = 1,
	LINUX86_CTR_CPU_IDLE     = 2,
	LINUX86_CTR_HOST_IDLE    = 3,
	LINUX86_CTR_SWITCHES     = 4,
	LINUX86_CTR_LAST_CALL    = 6,
	LINUX86_CTR_RTCLOCK      = 7,
	LINUX86_CTR_THREAD       = 9,
	LINUX86_CTR_EL0_EXC      = 10,
	LINUX86_CTR_EL0_ESR      = 11,	/* last #PF error code */
	LINUX86_CTR_EL0_FAR      = 12,	/* last CR2 */
	LINUX86_CTR_EL0_PC       = 13,	/* last fault RIP */
	LINUX86_CTR_BAD_ESR      = 14,
	LINUX86_CTR_DUMP_REQ     = 15,
	LINUX86_NCOUNTERS        = 16,
};

#endif /* _LINUX86_ABI_H_ */
