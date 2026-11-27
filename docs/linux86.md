# docs/linux86.md — LINUX86 design (Phase 3)

## World switch (x86)
Linux keeps the IDT, its own CR3 for the current task, and its own GS.
`xnu_world_call` (world-x86.S, Phase 5) saves Linux callee-saved regs,
GS base, CR3, RFLAGS and FPU state, loads XNU's GS / user CR3, calls the
XNU function, then restores everything on return. Upcalls from XNU into
FKI go through a stub that does the reverse switch, so Linux code always
runs with Linux state — same shape as ARM `world.S`, different registers.

## VM
XNU's pmap stays the bookkeeping layer (pv lists, `pmap_enter` semantics).
Its tables are never installed in hardware directly; the KMAP hook mirrors
kernel mappings into Linux (`fki_kmap`), and user mappings go into the
task's Linux mm (single-VMA design, as in LINUX64). Kernel VA window is
in the high half; exact aperture VA is TBD in Phase 6 against Linux
6.8.0-51-generic's vmalloc/fixmap layout — the placeholder in the header
(`0xffffc00000000000`) must be validated before first boot, not assumed.

## Timers / IPIs
XNU `rtclock` deadlines become FKI hrtimers; IPIs become FKI calls that
send a LAPIC IPI (or, on the hosted path, set the target CPU's
`linux86_ipi_pending` slot). XNU never touches the LAPIC directly.

## Faults
Linux keeps the IDT. FKI forwards faults whose RIP is in XNU text, and
user exceptions of XNU tasks, to `xnu.ko`, which enters XNU's fault
handler with a synthesized x86 saved state (`CR2` + error code + RIP).

## What is deliberately NOT in v1
- PAC / CET: dropped. No CET on kareem's Ryzen 4600H.
- GPU: CPU rendering first (`GPU=off`, Mesa lavapipe). NVIDIA DRM bridge
  backend is Phase 10.
- ARM64 userspace: not in v1. Milestone 1 boots Intel macOS only.
