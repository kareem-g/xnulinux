# xnulinux on x86_64 — Plan (kareem, not VPS)

Fork: `kareem-g/xnulinux` (fork of `AFK-surf/xnulinux` @ e083534)
Host: kareem — Ubuntu 24.04.1 LTS, x86_64, 12 CPUs, 46 GB RAM, 394 GB free
Worked on: kareem only. No VPS work for this port.
Sys image: DO NOT download. Nathan has one already somewhere — location + Intel vs ARM still to be confirmed by him. Phases 1–7 do not need it; Phase 8 boot test does.

## The pivot that makes this feasible

Do NOT try to run ARM64 macOS 27 userspace on x86 by translating the ARM kernel.
That needs a Rosetta-style translator inside the kernel path, on top of a full
ARM→x86 kernel rewrite. It is the hardest route.

Instead, milestone 1 is:

**Build XNU for x86_64 (upstream still has that machine layer), create a
`LINUX86` machine layer mirroring `LINUX64`, and boot an *Intel* macOS disk
(macOS 15 / 26 — the last Intel releases) on x86_64 Linux.**

Upstream XNU itself says: "XNU runs on x86_64 and ARM64" and
`ARCH_CONFIGS=X86_64` is a supported build. The xnulinux docs also note
"XNU + collection build (x86_64 Linux works with the DroidVM toolchain)".
ARM64 macOS 27 translation (FEX / QEMU-user) is Phase 5, optional, only
after the Intel boot works.

## Phase 0 — Audit (done)
- `0001-linux64-machine-layer.patch`: 12,402 lines, ARM64 only.
- `fki-ko/fki_arm64.c`: 649 lines, ARM64 only (`TPIDR_EL1`, PAC keys, `VBAR_EL1`,
  `TTBR0/TCR`, generic timer, GIC, `arch_timer.h`, `asm/sysreg.h`).
- `xnu-ko/world.S`: 348 lines, ARM64 world switch (save/restore `TPIDR_EL1`,
  PAC keys, `TTBR0`, `TCR`, TLB flush).
- `xnu-patches/include/linux64_abi.h`: 237 lines, ABI v5, calls 210–999 + 9100.
  ARM concepts: `TPIDR_EL0`, `ESR/FAR`, NEON state, PAC (`LINUX64_CALL_USER_PAC_OP`).
- `fki-ko/fki_common.c` 546 lines, `fki_hostcall.c` 374 lines, `fki_l4h.c` 2593 lines
  are mostly arch-neutral — reuse where possible.
- Zero x86_64 support in xnulinux itself (only incidental `__x86_64__` guards
  in patches / toolchain scripts).
- kareem verified: x86_64, Ubuntu 24.04.1, 12 CPU, 46 GB RAM, 394 GB free,
  `gh` logged in as kareem-g, fork created.

## Phase 1 — Repo + plan (this file)
- [x] Fork to kareem-g/xnulinux, clone on kareem `~/xnulinux`
- [x] Branch `x86-port`
- [x] `PLAN.md` (this file) — commit 1
- [ ] `AUDIT.md` — commit 2

## Phase 2 — Upstream XNU x86_64 inventory
Task: on kareem, fetch the k27 tree (`xnu-12377.121.6`, via DroidVM
`scripts/setup-env.py`, same as `scripts/vm-xnu-build.sh` but on x86_64).
- Inventory `osfmk/i386/`, `osfmk/x86_64/`, `config/` for `ARCH_CONFIGS=X86_64`.
- List what survived in the macOS 27 tree vs what Apple removed for Intel.
- List which `LINUX64` files have an x86_64 counterpart and which are ARM-only.
- Acceptance: a written inventory + file list, committed. If the 27 tree has
  no bootable x86_64 path, fall back to the newest XNU tag that does
  (document which tag, why) — do not silently switch trees.
- Commit: `phase2: inventory upstream XNU x86_64 layer`

## Phase 3 — LINUX86 ABI design
Task: write `xnu-patches/include/linux86_abi.h` mirroring `linux64_abi.h`.
Mapping (ARM → x86):
- `TPIDR_EL1` / `TPIDR_EL0` → `GS` base / `FS` base
- `TTBR0` + `TCR.T0SZ` → `CR3` + user address-space switch
- `VBAR_EL1` → `IDT` (Linux keeps it; FKI forwards faults in XNU text)
- PAC keys → none on x86 (drop `USER_PAC_OP`; note CET as future work)
- Generic timer + GIC → LAPIC timer + LAPIC IPI, via FKI hrtimers
- `ESR/FAR` → x86 `#PF` error code + `CR2`
- NEON state → SSE/AVX (`XSAVE`) state
- EL0 user entry → ring 3 user entry, same `UTCB_RUN` shape
- Keep call numbers where semantics match, bump `LINUX86_ABI_VERSION`.
- Acceptance: header compiles standalone, ABI doc in `docs/linux86.md`.
- Commit: `phase3: LINUX86 ABI header + design doc`

## Phase 4 — FKI x86 (`fki_x86_64.c`)
Task: port `fki_arm64.c` → `fki_x86_64.c`, keep `fki_common.c` / `fki_hostcall.c`.
- Same kallsyms resolve (`set_memory_x`, `alloc_contig_pages`, CMA).
- CPU caps: report no PAC, report CET/SMAP/PCID if present.
- Fault forwarding: Linux keeps IDT; forward `#PF` / faults whose RIP is in
  XNU text to `xnu.ko`.
- Region alloc: physically contiguous carve-out, same as ARM path.
- Acceptance: `fki.ko` builds on kareem's running kernel, `insmod` loads,
  `dmesg` shows caps. No XNU yet.
- Commit: `phase4: fki_x86_64.c (FKI x86 backend)`

## Phase 5 — xnu.ko world switch, x86 (`world-x86.S`)
Task: port `xnu-ko/world.S` (348 lines) to x86_64 assembly.
- Save/restore: callee-saved regs, `GS`, `CR3` (user half), flags, FPU.
- `xnu_world_call` / `xnu_world_abort` equivalents.
- No PAC, no `TPIDR_EL1`, no `TTBR0` — use `CR3` + `GS`.
- Acceptance: `xnu.ko` builds, world-switch unit test in `tests/host`
  passes (enter/exit preserves Linux state).
- Commit: `phase5: world-x86.S world switch`

## Phase 6 — LINUX86 machine layer patch
Task: write `xnu-patches/0001-linux86-machine-layer.patch`, adapting
`0001-linux64-machine-layer.patch` (12,402 lines) to x86_64.
- Replace ARM pmap / `arm_vm_init` with x86 pmap hooks into Linux mm.
- Replace `rtclock` (generic timer) with LAPIC/hrtimer version.
- Replace ARM thread/context switch with x86_64 thread state.
- Keep BSD / IOKit / Mach layers untouched where arch-neutral.
- Acceptance: XNU `xnu-12377` + patch builds for `ARCH_CONFIGS=X86_64`
  with the DroidVM toolchain on kareem. Build log committed / linked.
- Commit: `phase6: LINUX86 machine layer patch (builds for X86_64)`

## Phase 7 — First boot attempt (kernel only, no desktop)
Task: `scripts/xnulinux-boot.sh` x86 variant, `fki.ko` + `xnu.ko`,
`insmod`, RAM-disk root first (like docs/m2.md M2e).
- Acceptance: `dmesg` shows `kprintf initialized`, `kernel_bootstrap`,
  `bsd_init` — or a filed, reproducible panic log with the exact failing
  address / call. Either outcome is a commit, with the log.
- Commit: `phase7: first x86 boot attempt + dmesg log`

## Phase 8 — Intel macOS disk boot (needs Nathan's sys image)
Blocked on: Nathan's sys image location + Intel vs ARM confirmation.
- Use his existing image — do NOT download a new one.
- If Intel: `scripts/mk-macvm-disk.sh` equivalent for Intel, boot to
  loginwindow / desktop, CPU rendering first (`GPU=off`).
- If ARM only: Phase 8 becomes the ARM-translation spike instead — do not
  pretend an ARM disk boots natively on x86.
- Acceptance: desktop or a precise blocker list.
- Commit: `phase8: Intel disk boot`

## Phase 9 — Kexts + devices (x86)
- Port `kexts/` (XnuDisk, XnuDisplay, XnuEthernet, XnuInput, keystore, GPU bridge)
  — most are arch-neutral C++; fix only arch-specific bits.
- Network + input + display via FKI host calls, as on ARM.
- Commit per kext.

## Phase 10 — GPU (last)
- CPU rendering first (Mesa lavapipe, `GPU=off`).
- `xnudrmd` today only forwards `virtio-gpu` (Venus) — a new DRM bridge
  backend is needed for kareem's NVIDIA GPU. Do not claim NVIDIA Metal
  until that backend exists and is tested.
- Commit per backend step.

## Phase 11 (optional) — ARM64 userspace translation
- Only after Phase 8 works. Evaluate FEX-Emu / QEMU-user for ARM64 Mach-O
  under the x86 XNU, or run ARM macOS 27 apps via translation.
- This is a separate research spike, not a blocker for Intel boot.

## Rules for this port
- Work on kareem only, branch `x86-port`, one task = one commit, push after
  each commit. No squashing away failures — a failed build/boot is a commit
  with its log.
- Never delete without Nathan's permission. Never download the sys image.
- Report honestly: what built, what booted, what panicked, with logs.
