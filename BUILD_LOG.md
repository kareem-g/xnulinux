# First x86 build — fki.ko on kareem (2026-11-27)

Host: kareem, Ubuntu 24.04.1, kernel 6.8.0-51-generic, gcc 13.3, clang 18.1.3
Module: `fki-ko/fki.ko`, 1.1 MB, built 2026-11-27 19:10 EET

## Build 1 — FAIL (upstream code, 6.8 kernel)
`make -C /lib/modules/6.8.0-51-generic/build M=fki-ko modules`
- `fki_hostcall.c:186`: `follow_pfnmap_args` / `follow_pfnmap_start` /
  `follow_pfnmap_end` do not exist in 6.8 (added in 6.10).
- `fki_hostcall.c:196`: `page_to_phys` not in 6.8 x86 headers.
- Upstream CI targets "the newest generic arm64 Ubuntu kernel's headers
  (Ubuntu 24.04 with its HWE kernel)" — HWE on kareem's apt is now 7.0.0-44,
  kareem runs the 6.8 GA kernel.

## Fix (commit 47000ef)
- `follow_pfnmap_*` → `follow_pfn(vma, va, &pfn)` under
  `#if LINUX_VERSION_CODE < KERNEL_VERSION(6, 10, 0)`, upstream path kept for >=6.10.
- `page_to_phys(pg)` → `page_to_pfn(pg) << PAGE_SHIFT`.

## Build 2 — FAIL at link (modpost)
- `fki_x86_64.o` and `fki_hostcall.o` compiled cleanly.
- Undefined: `fki_arch_linux_runs`, `fki_fpsimd_forget`, `fki_arch_init`,
  `fki_arch_exit` — ARM-only implementations in `fki_arm64.c`, no x86 versions yet.

## Fix (commit 0ddb191)
- `fki_fpsimd_forget`: `kernel_fpu_begin()` / `kernel_fpu_end()`.
- `fki_arch_init` / `fki_arch_exit`: allocate / free per-CPU alt stacks
  (`FKI_ALT_STACK_ORDER`, `alloc_pages`), no CMA reserve yet (TODO Phase 6).
- `fki_arch_linux_runs`: direct call for now, alt-stack switch is a TODO
  (Phase 5/6, `world-x86.S` coordination).

## Build 3 — SUCCESS
```
CC fki_hostcall.o
CC fki_x86_64.o
LD fki.o
MODPOST Module.symvers
LD fki.ko (1.1M)
```
No errors. Compiler warning only: kernel built by gcc-13 13.3.0-6ubuntu2,
building with 13.3.0-6ubuntu2~24.04.1 (patch-level difference, harmless).

## Load test — BLOCKED (needs Nathan)
- `sudo -n insmod fki.ko` → "sudo: a password is required"
- `dmesg` also requires privilege on kareem.
- To test on kareem, run on kareem itself:
  ```
  cd ~/xnulinux/fki-ko
  sudo insmod fki.ko
  lsmod | grep fki; ls -l /dev/xnu-hostcall; ip link show xnu0
  dmesg | tail -20
  sudo rmmod fki
  ```
- Do NOT paste the sudo password in chat.

## Next
- Phase 6: XNU x86_64 build with DroidVM toolchain (fetch k27 tree on kareem).
  That is the big build — GBs, 30+ min — start it only after the sys-image
  question is settled, or run it in the background on kareem and report the log.
- Phase 5: wire `world-x86.S` into `xnu-ko/Makefile` (`world.o` → `world-x86.o`
  on CONFIG_X86_64) and assemble-test it.
