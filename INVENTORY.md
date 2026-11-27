# Phase 2 — Upstream XNU x86_64 inventory (2026-11-27, kareem)

Checked on kareem: `~/w/xnu-upstream`, clone --depth 1 of
`apple-oss-distributions/xnu`, commit `f6217f8 xnu-12377.1.9`.

## Headline: the x86_64 machine layer SURVIVES in xnu-12377
- `osfmk/i386/` exists: `acpi.c`, `cpu.c`, `cpuid.c`, `cpu_data.h`,
  `cpu_topology.c`, `i386_timer.c`, `i386_vm_init.c`, `pmap_x86_common.c`,
  `locks_i386.c`, `commpage/`, `AT386/`, `fp_simd.s`, `fpu.c`, etc.
- `osfmk/x86_64/` exists: `pmap.c`, `pmap_pcid.c`, `locore.s`, `start.s`,
  `cswitch.s`, `idt64.s`, `idt_table.h`, `boot_pt.c`, `machine_routines_asm.s`,
  `pal_routines_asm.s`, `copyio.c`, `counter.c`, `monotonic_x86_64.c`, etc.
- `osfmk/conf/files.x86_64`, `osfmk/conf/Makefile.x86_64`,
  `config/MASTER.x86_64`, `config/*.x86_64.exports` all exist.
- Upstream README still documents `ARCH_CONFIGS=X86_64`.

So Phase 6 is NOT starting from zero: we adapt the existing x86_64
pmap / thread / timer / IDT code, and add a `LINUX86` config on top of it,
the same way `LINUX64` sits on top of the ARM64 machine layer.
What is NOT yet proven: that xnu-12377.121.6 (the exact k27 tree xnulinux
uses) builds and boots for X86_64, and that its BSD/IOKit layers still
work with an Intel macOS userspace. That is Phase 6/7, build + boot test.

## kareem CPU — AMD, not Intel (important)
- `AMD Ryzen 5 4600H with Radeon Graphics`, 6C/12T
- Kernel: `6.8.0-51-generic`, Ubuntu 24.04.1 LTS
- CPU flags found: `svm smap smep` — AMD-V present, no `vmx` (Intel VT-x),
  no `cet_ss`/`cet_ibt`, no `pcid`/`invpcid` in the grep.
- Toolchain on kareem: clang 18.1.3, gcc, make, python3; linux-headers
  for 6.8.0-51-generic present.
- Consequence: XNU x86_64 expects Intel CPUID / LAPIC / MSR behaviour.
  On AMD, Hackintosh kernels need AMD-specific patches (AMD Vanilla).
  The LINUX86 layer must not assume Intel-only CPUID leaves, and the
  first boot test must record CPUID / LAPIC behaviour explicitly.
  This does not block Phases 3–5 (ABI / FKI / world switch are CPU-vendor
  neutral at the Linux-module level), but it is a known Phase 6/7 risk.

## What to reuse vs rewrite (first pass)
Reuse (arch-neutral, from xnulinux):
- `fki-ko/fki_common.c`, `fki_hostcall.c`, `fki_l4h.c` (mostly)
- `xnu-ko/macho.c`, `adt.c`, kexts' C++ (check per-kext in Phase 9)
- `xnu-patches/include/linux64_abi.h` as the template for `linux86_abi.h`
- DroidVM toolchain flow (`scripts/vm-xnu-build.sh` notes x86_64 Linux
  works with that toolchain)

Rewrite / port (ARM → x86):
- `fki_arm64.c` (649 lines) → `fki_x86_64.c`
- `world.S` (348 lines, ARM) → `world-x86.S`
- `0001-linux64-machine-layer.patch` (12,402 lines) → `0001-linux86-machine-layer.patch`,
  but seeded from `osfmk/x86_64/` + `osfmk/i386/` instead of from ARM64.
- `rtclock` (generic timer/GIC) → LAPIC timer + FKI hrtimer
- pmap: ARM `TTBR` hooks → x86 `CR3` / Linux mm hooks
- PAC: drop, no x86 equivalent on this CPU (no CET)

## Next
Phase 3: `linux86_abi.h` + `docs/linux86.md` — ARM→x86 register mapping,
call numbers, ABI version. Then Phase 4: FKI x86 skeleton.
