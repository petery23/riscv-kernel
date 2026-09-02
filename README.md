# Tiny RISC-V Kernel

A from-scratch 64-bit RISC-V kernel, built up one milestone at a time. It boots on QEMU's `virt` machine with no BIOS/firmware/SBI, brings up UART output, handles CLINT timer interrupts, manages physical memory with a bitmap page-frame allocator, switches into supervisor mode with Sv39 paging enabled, and preemptively context-switches between multiple kernel tasks on the timer tick — including creating and tearing down tasks at runtime.

The goal was a correct, readable, from-scratch implementation rather than a large feature set: no filesystem, no user-mode processes, no ELF loading, no shell. Every milestone below is backed by an automated test (`tests/test_mN.sh`) that inspects the kernel's actual serial output.

## Build / run / test

```bash
make check-env   # prints the cross-compiler and QEMU versions
make             # builds build/kernel.elf
make test        # runs every milestone's test in order, stops at the first failure
```

`make run` boots the kernel interactively under QEMU (`Ctrl-A X` to quit). Everything here was built and tested inside WSL (Ubuntu) on Windows — `riscv64-unknown-elf-gcc` and `qemu-system-riscv` aren't native Windows tools, so on Windows this needs a WSL Ubuntu install (`apt install qemu-system-riscv gcc-riscv64-unknown-elf make`); on Linux/macOS install the same tools with apt or Homebrew.

## Architecture

`kmain()` (boot.S's entry point, running in M-mode) is a single, cumulative sequence: each milestone's demo runs in order, all in one boot, ending in one final `KERNEL DONE`. That's a direct consequence of the test harness — `make test` has to validate *every completed milestone* against one kernel build, so each milestone's markers just need to show up somewhere in the transcript, not be the last thing printed.

**Boot → UART.** `boot.S` sets up a stack (from a linker-defined symbol) and jumps into C. `uart.c` is a polling NS16550 driver (QEMU's UART model needs no baud/LCR setup); `kprintf()` is hand-rolled on top of it (`%s %d %x %p` only — no libc, `-nostdlib -ffreestanding`).

**Traps → timer.** `trap.S` saves the full integer register file into a stack frame, calls into C, restores, and returns (`mret`/`sret`). The CLINT timer (`mtime`/`mtimecmp`, memory-mapped, no interrupt line to ack — just reprogram the deadline) fires every ~100ms; `trap.c` routes it to whatever's currently registered.

**PMM.** `pmm.c` is a bitmap allocator (one bit per 4KiB page) over RAM from the end of the kernel image (`_end`, from `linker.ld`) to the top of the locked-in 128MB. With only 32768 pages total the whole bitmap is a fixed 4KiB and a linear scan for a free bit is cheap — no need for a free-list's extra bookkeeping, and it keeps `pmm_alloc_page()` able to hand back an already-zeroed page.

**Paging.** `vm.c` builds a standard 3-level Sv39 page table (identity-mapping RAM, UART, and CLINT), always to 4KiB leaves. `kmain()` builds the tables, writes `satp` (harmless while still in M-mode — M-mode ignores it), then `trap.c`'s `enter_smode()` sets `mstatus.MPP=S` and `mret`s into a new S-mode entry point (`smain()`), which never returns to M-mode. Getting there took real debugging: RISC-V's Physical Memory Protection defaults to *denying* all S/U-mode memory access until at least one PMP region is explicitly opened up — a classic bare-metal gotcha with no error message beyond "instruction access fault" until you know to look for it.

**Scheduler.** `task.c` + `switch.S` implement the textbook (xv6-style) context switch: `swtch()` saves/restores only the callee-saved registers (`ra`, `sp`, `s0`–`s11`) of the current flow, not a full trap frame — it relies on ordinary C-ABI call-site behavior for everything else. The interesting part is getting the timer tick from where it fires (M-mode; machine timer interrupts can never be delegated to S-mode) to where the scheduler lives (S-mode): `trap_handler_m` reprograms `mtimecmp` and injects a fake supervisor software interrupt (`sip.SSIP`, M-mode-writable) instead of calling back directly; that's pre-delegated to S-mode via `mideleg`, so it immediately re-traps into S-mode's own trap vector — this time with S-mode's own `sepc`/`sstatus`, correctly reflecting whichever task instruction was actually interrupted. `task_yield()`/`task_exit()` (Milestone 6) do the same kind of switch voluntarily; a task that exits has its stack reclaimed lazily, once it's actually safe to.

## What's implemented (all 6 core milestones + the stretch goal)

| Milestone | What it demonstrates |
|---|---|
| 1 — Boot and print | `Hello from kernel` over UART, hand-rolled `kprintf` |
| 2 — Traps and timer | M-mode trap vector, CLINT timer firing every ~100ms, 10 ticks counted |
| 3 — Physical memory | Bitmap allocator: alloc/free/alloc-until-NULL, all pages verified page-aligned |
| 4 — Sv39 paging | M-mode → S-mode switch, identity+extra mapping verified by write/readback, a deliberate page fault caught and recovered from in the S-mode trap handler |
| 5 — Preemptive scheduling | 3 tasks, round-robin, genuinely preempted by the timer (not cooperative) |
| 6 — Task lifecycle (stretch) | 5 short-lived tasks spawn, `task_yield()`, exit; stacks reclaimed back to the allocator with the free count proven equal before/after |

## A real test run

```
$ make test
== tests/test_m1.sh ==
PASS m1
== tests/test_m2.sh ==
PASS m2
== tests/test_m3.sh ==
PASS m3
== tests/test_m4.sh ==
PASS m4
== tests/test_m5.sh ==
PASS m5
== tests/test_m6.sh ==
PASS m6
```

Milestones 5 and 6 in particular took real debugging to get *reliably* green, not just green once (a few of the more interesting bugs: PMP defaulting to deny-all for S-mode; a freshly-started task never getting `sstatus.SIE` restored since it starts via a plain `ret`, not a trap return; `sepc`/`sstatus` being single shared CSRs that a suspended-and-later-resumed S-mode trap handler can't just trust to still hold its own values; and `kprintf()` not being atomic w.r.t. preemption, which showed up as literally torn console output — the *scheduling* was correct even on the run where that last bug fired, only the text was garbled). Milestone 6's test was rerun 20+ times in a row after the fixes to confirm it wasn't just passing by luck.

## What I'd do next

- **SMP.** Everything here is single-hart by design — multi-hart would need real locking around the scheduler and pmm bitmap, not just interrupt-disable.
- **A real free-list or buddy allocator** for pmm, if larger variable-size allocations were ever needed — the bitmap is the right choice for "always exactly one 4KiB page at a time," not for anything more general.
- **U-mode processes and a syscall path.** Everything here runs in S-mode as trusted kernel code; there's no user/kernel boundary, no ELF loader, no syscall ABI.
- **A real console driver** — polling UART with a busy-wait on the line-status register works, but IRQ-driven UART I/O would be the honest next step for anything less toy.
- **Priority or CFS-style scheduling.** The round-robin scheduler has no notion of priority, fairness beyond strict rotation, or blocking/waiting queues — a task can only ever be "runnable" or "gone."
