# Audit — xnulinux ARM-only surface (2026-11-27, kareem)

Source: `AFK-surf/xnulinux` @ e083534, cloned on kareem, inspected directly.
Host checked: kareem, Ubuntu 24.04.1 LTS, x86_64, 12 CPUs, 46 GB RAM, 394 GB free.

## Counts (verified with wc/grep on kareem + local clone)
- Repo files: 283, 7.1 MB
- `xnu-patches/0001-linux64-machine-layer.patch`: 12,402 lines — ARM64 machine layer
- `xnu-patches/` total: 15 patches (0001–0015) + `corecrypto/` + `include/linux64.h` (143 lines) + `include/linux64_abi.h` (237 lines, ABI v5)
- `fki-ko/fki_arm64.c`: 649 lines — ARM64 FKI backend
- `fki-ko/fki_common.c`: 546 lines, `fki_hostcall.c`: 374 lines, `fki_l4h.c`: 2593 lines — mostly arch-neutral
- `fki-ko/fki.h`: 217 lines
- `xnu-ko/world.S`: 348 lines — ARM64 world switch
- `xnu-ko/xnu_main.c`: 2464 lines, `macho.c`: 279 lines, `adt.c`: 38 lines
- `linux/` (in-tree FKI driver) and `kexts/` — mostly arch-neutral, to be checked per-file in Phase 9

## ARM-only mechanisms (why a lib swap cannot work)
- `TPIDR_EL1` / `TPIDR_EL0` for current thread, `VBAR_EL1` for vectors,
  `TTBR0`/`TTBR1` + `TCR`/`MAIR`/`SCTLR` for page tables, PAC keys swapped on
  every world entry/exit, generic timer (`CNTV_*`) + GIC for timers/IPIs,
  `SP_EL0`/`SPSel` stack model, EL0/EL1 exception levels.
  See `docs/m2.md` in the repo for the full register table.
- x86_64 equivalents are completely different: `GS`/`FS`, `CR3`, `IDT`,
  LAPIC timer/IPI, `#PF` error code + `CR2`, `XSAVE` for FPU, ring 0/3.
- No PAC on x86 — `LINUX64_CALL_USER_PAC_OP` has no x86 counterpart.

## x86_64 in upstream XNU (checked 2026-11-27)
- Upstream `apple-oss-distributions/xnu` README: "XNU runs on x86_64 and ARM64
  for both single processor and multi-processor configurations."
  `ARCH_CONFIGS=X86_64` is a documented build (`make SDKROOT=... ARCH_CONFIGS=X86_64 KERNEL_CONFIGS=DEVELOPMENT`).
- xnulinux docs: "XNU + collection build (x86_64 Linux works with the DroidVM toolchain)".
- Whether the macOS 27 tree (`xnu-12377.121.6`, k27) still has a *bootable*
  x86_64 path is NOT yet proven — that is Phase 2. If it does not, the plan
  falls back to the newest XNU tag that does, documented in Phase 2.

## Requirements from upstream README (ARM, for contrast)
- arm64 Linux host with PAC (`FEAT_PAuth`), 4K pages, >=16 GB RAM (8 GB reserved)
- Tested: DGX Spark bare-metal Ubuntu 24.04.5 LTS aarch64, and Apple Silicon Mac
  in an arm64 Linux VM (krunkit/tart)
- A Mac with Xcode to make the system disk + build GPU parts
- A macOS 27 installation of your own; no Apple binaries in the repo
- Bare-metal: `GPU=off`, CPU rendering (Mesa lavapipe); `xnudrmd` only forwards
  virtio-gpu (Venus) today

## kareem — what we have / do not have
- Have: x86_64 Ubuntu 24.04.1, 12 CPU, 46 GB RAM, 394 GB free, git 2.43, gh 2.57
  logged in as kareem-g, fork `kareem-g/xnulinux` created, cloned to `~/xnulinux`.
- Have on disk (found, not downloaded): Hackintosh EFI zips
  (`~/Documents/macOS/ASUS-TUF-A15-RYZEN-5-4600H-EFI-main.zip`,
  `~/Documents/EFI-Lenovo-Ideapad-Gaming-3-Tahoe-main.zip`,
  `~/Documents/macOS/OpenCore-1.0.6-RELEASE.zip`) and `~/Downloads/Xcode_27.3_beta.xip` (2.0 GB).
  These are EFI / Xcode, NOT a macOS system disk image.
- Do NOT have (yet): Nathan's sys image location. Asked 2026-11-27 19:03 EET.
  No download will be started until he guides us to it.

## Blockers / open questions
1. Sys image: location + Intel vs ARM? — blocks Phase 8 only.
2. Phase 2: does xnu-12377 still boot on x86_64? — to be answered by inventory + build.
3. GPU: NVIDIA backend for `xnudrmd` does not exist yet — Phase 10, after boot works.
