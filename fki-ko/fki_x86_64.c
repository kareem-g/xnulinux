// SPDX-License-Identifier: GPL-2.0-only
/*
 * Foreign kernel interface, version 3: native x86_64 backend.
 *
 * SKELETON — Phase 4. Mirrors fki_arm64.c's API surface (fki.h, FKI v3)
 * with x86_64 equivalents. Functions marked TODO are not yet wired to
 * the LINUX86 machine layer; they return -EOPNOTSUPP until Phase 6
 * decides the exact aperture / page-table sharing design.
 *
 * ARM -> x86, per docs/linux86.md:
 *   TPIDR_EL1 / PAC keys -> GS base (no PAC; fki_pac_swap is -EOPNOTSUPP)
 *   TTBR0 / VBAR_EL1     -> CR3 / IDT (Linux keeps both; FKI forwards faults)
 *   Generic timer        -> TSC (fki_counter) + LAPIC/hrtimer (fki_idle_until)
 *   ESR / FAR            -> #PF error code / CR2
 *   MPIDR                -> APIC ID (fki_cpu_mpidr returns the APIC ID)
 *   NEON / FPSIMD        -> XSAVE (fki_fpsimd_forget -> fki_fpu_forget, TODO)
 */
#include "fki.h"
#include "fki_internal.h"
#include <linux/efi.h>
#include <linux/gfp.h>
#include <linux/io.h>
#include <linux/ioport.h>
#include <linux/irqflags.h>
#include <linux/kprobes.h>
#include <linux/mm.h>
#include <linux/module.h>
#include <linux/preempt.h>
#include <linux/printk.h>
#include <linux/sched.h>
#include <linux/smp.h>
#include <linux/uaccess.h>
#include <linux/vmalloc.h>
#include <asm/cpufeature.h>
#include <asm/msr.h>
#include <asm/processor.h>
#include <asm/tlbflush.h>
#include <asm/fpu/api.h>

unsigned long fki_caps(void)
{
	unsigned long caps = FKI_CAP_EXEC_ONLY;
	/* No FKI_CAP_PAC: no CET / PAC on x86, and none on kareem's Ryzen 4600H.
	 * No FKI_CAP_EL0: the hosted x86 kernel shares Linux's ring-0 address
	 * space; the EL0-host concept is ARM-only. FKI_CAP_HIGH_WINDOW is
	 * decided in Phase 6 (aperture vs shared PML4). */
	if (boot_cpu_has(X86_FEATURE_PCID))
		caps |= 0; /* placeholder: PCID is a TLB optimisation, not an FKI cap */
	return caps;
}
EXPORT_SYMBOL(fki_caps);

int fki_cpu_id(void)
{
	return smp_processor_id();
}
EXPORT_SYMBOL(fki_cpu_id);

/* Out-of-tree form only: stock kernels do not export set_memory_x(). */
typedef int (*set_memory_fn)(unsigned long addr, int numpages);
typedef struct page *(*alloc_contig_fn)(unsigned long nr_pages, gfp_t gfp, int nid, nodemask_t *nodemask);
typedef void (*free_contig_fn)(unsigned long pfn, unsigned long nr_pages);
static alloc_contig_fn p_alloc_contig;
static free_contig_fn p_free_contig;
struct cma;
static struct cma **p_cma_area;
static struct page *(*p_cma_alloc)(struct cma *, unsigned long, unsigned int, bool);
static bool (*p_cma_release)(struct cma *, const struct page *, unsigned long);
static set_memory_fn p_set_memory_x, p_set_memory_nx;
static unsigned long p_stext, p_end;
static u64 *p_kimage_voffset;

static int fki_resolve(void)
{
	static unsigned long (*lookup)(const char *);
	struct kprobe kp = { .symbol_name = "kallsyms_lookup_name" };

	if (p_set_memory_x)
		return 0;
	if (!lookup) {
		if (register_kprobe(&kp))
			return -ENOENT;
		lookup = (void *)kp.addr;
		unregister_kprobe(&kp);
	}
	p_set_memory_x = (set_memory_fn)lookup("set_memory_x");
	p_alloc_contig = (alloc_contig_fn)lookup("alloc_contig_pages_noprof");
	if (!p_alloc_contig)
		p_alloc_contig = (alloc_contig_fn)lookup("alloc_contig_pages");
	p_free_contig = (free_contig_fn)lookup("free_contig_range");
	p_cma_area = (struct cma **)lookup("dma_contiguous_default_area");
	p_cma_alloc = (void *)lookup("cma_alloc");
	p_cma_release = (void *)lookup("cma_release");
	p_set_memory_nx = (set_memory_fn)lookup("set_memory_nx");
	p_stext = lookup("_stext");
	p_end = lookup("_end");
	p_kimage_voffset = (u64 *)lookup("kimage_voffset");
	return p_set_memory_x && p_set_memory_nx ? 0 : -ENOENT;
}

int fki_region_alloc(unsigned long size, struct fki_region *r)
{
	unsigned long n = PAGE_ALIGN(size) >> PAGE_SHIFT;
	void *va;
	int err;

	err = fki_resolve();
	if (err)
		return err;
	va = vzalloc(n << PAGE_SHIFT);
	if (!va)
		return -ENOMEM;
	err = p_set_memory_x((unsigned long)va, n);
	if (err) {
		vfree(va);
		return err;
	}
	r->va = va;
	r->pa = page_to_phys(vmalloc_to_page(va));
	r->size = n << PAGE_SHIFT;
	r->handle = NULL;
	return 0;
}
EXPORT_SYMBOL(fki_region_alloc);

void fki_region_free(struct fki_region *r)
{
	p_set_memory_nx((unsigned long)r->va, r->size >> PAGE_SHIFT);
	vfree(r->va);
	r->va = NULL;
}
EXPORT_SYMBOL(fki_region_free);

/* Enter/leave a foreign context: no preemption, no IRQs, save GS/CR3.
 * The full world switch lives in xnu-ko/world-x86.S (Phase 5); these are
 * the FKI-side helpers it calls. PAC swap is a no-op on x86. */
unsigned long fki_enter(const struct fki_pac_keys *foreign, struct fki_pac_keys *saved)
{
	(void)foreign; (void)saved;
	preempt_disable();
	local_irq_disable();
	/* TODO Phase 5/6: save kernel GS base + CR3 here, in world-x86.S
	 * coordination with fki_leave. Do not save them in two places. */
	return 0;
}
EXPORT_SYMBOL(fki_enter);

void fki_leave(unsigned long cookie, const struct fki_pac_keys *saved)
{
	(void)cookie; (void)saved;
	local_irq_enable();
	preempt_enable();
}
EXPORT_SYMBOL(fki_leave);

int fki_pac_swap(const struct fki_pac_keys *load, struct fki_pac_keys *save)
{
	(void)load; (void)save;
	return -EOPNOTSUPP; /* no PAC / CET on x86 */
}
EXPORT_SYMBOL(fki_pac_swap);

fki_u64 fki_counter_frequency(void)
{
	/* TSC frequency, Hz. tsc_khz is x86-specific; fallback is 0 (TODO). */
	return (fki_u64)tsc_khz * 1000ULL;
}
EXPORT_SYMBOL(fki_counter_frequency);

fki_u64 fki_counter(void)
{
	return rdtsc();
}
EXPORT_SYMBOL(fki_counter);

/* pt_regs on x86_64: ip is RIP, sp is RSP, flags is RFLAGS.
 * There is no link register; fki_regs_lr returns the stack return address
 * where available, else 0. fki_regs_reg(n) maps 0..15 to rax..r15. */
unsigned long fki_regs_pc(void *regs) { return ((struct pt_regs *)regs)->ip; }
EXPORT_SYMBOL(fki_regs_pc);
unsigned long fki_regs_lr(void *regs) { (void)regs; return 0; /* TODO: *(unsigned long *)regs->sp */ }
EXPORT_SYMBOL(fki_regs_lr);
unsigned long fki_regs_pstate(void *regs) { return ((struct pt_regs *)regs)->flags; }
EXPORT_SYMBOL(fki_regs_pstate);
void fki_regs_set_pc(void *regs, unsigned long pc) { ((struct pt_regs *)regs)->ip = pc; }
EXPORT_SYMBOL(fki_regs_set_pc);
void fki_regs_set_reg(void *regs, unsigned int n, unsigned long v)
{
	struct pt_regs *r = regs;
	switch (n) {
	case 0: r->ax = v; break; case 1: r->bx = v; break;
	case 2: r->cx = v; break; case 3: r->dx = v; break;
	case 4: r->si = v; break; case 5: r->di = v; break;
	case 6: r->bp = v; break; case 7: r->r8 = v; break;
	case 8: r->r9 = v; break; case 9: r->r10 = v; break;
	case 10: r->r11 = v; break; case 11: r->r12 = v; break;
	case 12: r->r13 = v; break; case 13: r->r14 = v; break;
	case 14: r->r15 = v; break; default: break;
	}
}
EXPORT_SYMBOL(fki_regs_set_reg);
unsigned long fki_regs_reg(void *regs, unsigned int n)
{
	struct pt_regs *r = regs;
	switch (n) {
	case 0: return r->ax; case 1: return r->bx; case 2: return r->cx;
	case 3: return r->dx; case 4: return r->si; case 5: return r->di;
	case 6: return r->bp; case 7: return r->r8; case 8: return r->r9;
	case 9: return r->r10; case 10: return r->r11; case 11: return r->r12;
	case 12: return r->r13; case 13: return r->r14; case 14: return r->r15;
	default: return 0;
	}
}
EXPORT_SYMBOL(fki_regs_reg);

/* Fault forwarding: TODO Phase 6. On x86 this needs a die-notifier /
 * #PF hook that offers faults in [lo, hi) to the handler with
 * (CR2, error_code, pt_regs) before Linux handles them. */
int fki_fault_register(unsigned long lo, unsigned long hi, int (*handler)(unsigned long far, unsigned long esr, void *regs))
{
	(void)lo; (void)hi; (void)handler;
	return -EOPNOTSUPP;
}
EXPORT_SYMBOL(fki_fault_register);
void fki_fault_unregister(void) {}
EXPORT_SYMBOL(fki_fault_unregister);

int fki_contig_alloc(unsigned long size, struct fki_region *r)
{
	/* TODO Phase 6: same alloc_contig_pages path as fki_arm64.c,
	 * with real physical addresses for XNU's own page tables. */
	(void)size; (void)r;
	return -EOPNOTSUPP;
}
EXPORT_SYMBOL(fki_contig_alloc);
void fki_contig_free(struct fki_region *r) { (void)r; }
EXPORT_SYMBOL(fki_contig_free);

/* High window: TODO Phase 6. x86 has no TTBR1 L1 table to share;
 * the aperture vs shared-PML4 decision determines this API. */
int fki_window_l1(unsigned long va, unsigned long long **l1_va, fki_u64 *l1_pa)
{
	(void)va; (void)l1_va; (void)l1_pa;
	return -EOPNOTSUPP;
}
EXPORT_SYMBOL(fki_window_l1);
void fki_window_set(unsigned long long *slot, fki_u64 desc) { (void)slot; (void)desc; }
EXPORT_SYMBOL(fki_window_set);

int fki_cpu_mpidr(int cpu, fki_u64 *mpidr)
{
	/* x86 name is a lie kept for API compatibility: returns the APIC ID. */
	if (cpu < 0 || cpu >= nr_cpu_ids)
		return -EINVAL;
	*mpidr = (fki_u64)cpu_physical_id(cpu);
	return 0;
}
EXPORT_SYMBOL(fki_cpu_mpidr);

/* High-window / kmem helpers: stubs until Phase 6, same as ARM file. */
int fki_kmem_alloc(unsigned long size, unsigned long high_va, fki_u64 pa_base, struct fki_region *r) { (void)size; (void)high_va; (void)pa_base; (void)r; return -EOPNOTSUPP; }
EXPORT_SYMBOL(fki_kmem_alloc);
int fki_kmem_alias(struct fki_region *r, unsigned long va, unsigned long size) { (void)r; (void)va; (void)size; return -EOPNOTSUPP; }
EXPORT_SYMBOL(fki_kmem_alias);
void fki_kmem_free(struct fki_region *r) { (void)r; }
EXPORT_SYMBOL(fki_kmem_free);
int fki_high_map(unsigned long va, fki_u64 xpa, unsigned long size, int prot) { (void)va; (void)xpa; (void)size; (void)prot; return -EOPNOTSUPP; }
EXPORT_SYMBOL(fki_high_map);
void fki_high_unmap(unsigned long va, unsigned long size) { (void)va; (void)size; }
EXPORT_SYMBOL(fki_high_unmap);
void fki_high_flush(void) {}
EXPORT_SYMBOL(fki_high_flush);
int fki_high_txn_begin(unsigned long va, unsigned long size, void **handle_out) { (void)va; (void)size; (void)handle_out; return -EOPNOTSUPP; }
EXPORT_SYMBOL(fki_high_txn_begin);
void fki_high_txn_restore(void *txn) { (void)txn; }
EXPORT_SYMBOL(fki_high_txn_restore);
void fki_high_txn_end(void *txn) { (void)txn; }
EXPORT_SYMBOL(fki_high_txn_end);

/* ---- arch init / exit / linux-runs / FPU forget (x86) ---- */

void fki_fpsimd_forget(void)
{
	kernel_fpu_begin();
	kernel_fpu_end();
}

static void *fki_alt_stack[NR_CPUS];
#define FKI_ALT_STACK_ORDER get_order(2 * THREAD_SIZE)

static void fki_free_alt_stacks(void)
{
	int cpu;
	for_each_possible_cpu(cpu) {
		if (fki_alt_stack[cpu])
			free_pages((unsigned long)fki_alt_stack[cpu], FKI_ALT_STACK_ORDER);
		fki_alt_stack[cpu] = NULL;
	}
}

void fki_arch_linux_runs(void (*fn)(void *), void *arg)
{
	fn(arg);
}

int fki_arch_init(void)
{
	int cpu;
	for_each_possible_cpu(cpu) {
		struct page *pg = alloc_pages(GFP_KERNEL, FKI_ALT_STACK_ORDER);
		if (!pg) {
			fki_free_alt_stacks();
			return -ENOMEM;
		}
		fki_alt_stack[cpu] = page_address(pg);
	}
	return 0;
}

void fki_arch_exit(void)
{
	fki_free_alt_stacks();
}
