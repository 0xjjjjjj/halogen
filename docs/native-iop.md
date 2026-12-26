# Native IOP (queue item 26)

Measured 2026-12-26 in a Kelethin session (`HALOGEN_HOSTCLOCK=1 --load-save ../oracle/saves/s10:0`,
HUD at stamp ~9000), with `HALOGEN_IOPSTAT=1` (module loads, the game's own `sceSifBindRpc` /
`sceSifCallRpc` calls, IOP-side RPC dispatch, and interpreter cycles per module).

## How the game talks to the IOP here

- `sceSifBindRpc` (0x2d80a0) is recompiled guest code that calls the runtime stub
  (`ps2_syscalls::SifBindRpc`): the bind succeeds once an IOP server with that SID exists.
- `sceSifCallRpc` (0x2d8270) is the game's own sifrpc, fully recompiled. Its `sceSifSendCmd`
  only writes the packet into IOP RAM (`Stubs/SIF.cpp` `sceSifSendCmd`); nothing on the IOP side
  reads it. `IopSubsystem::handleRpc` was called **0 times** in 600 s: every game RPC to the IOP
  is silently dropped today, which is why the game runs at all with no sound.
- Memory card and pad go through runtime stubs (`Stubs/MemoryCard.cpp`, `Stubs/Pad.cpp`), not RPC.
- `lgAudInit`, `lgKbMInit`, `InitialiseIopDriver` and `sceSdTransToIOP` are no-op stubs
  (`src/main_headless_stubs.cpp`).

## Modules the game loads (all from `cdrom0:\BG\0MOD\`)

| Module | Exports | Today | Interpreter cycles (200 s) | RPC from the game |
| --- | --- | --- | --- | --- |
| SIO2MAN | sio2man | interpreted | 11 | none |
| MTAPMAN | mtapman | interpreted | 200 | binds 0x80000901-0x80000905; fn 1 x7 (dropped) |
| MCMAN, MCSERV | mcman, mcserv | interpreted | 42 | none (runtime stubs) |
| PADMAN | padman | interpreted | 66 | none (runtime stubs) |
| CDVDSTM | cdvdstm | interpreted | 0 | none |
| LIBSD | libsd | interpreted | 0 | none |
| SDRDRV | sdrdrv | interpreted | 147 | never bound (0x80000701) |
| HELLO | (none) | interpreted | 29 | 0x163a5, see below (dropped) |
| USBD | usbd | interpreted | **2,211,637,030** | none |
| LGKBM, LGAUD | lgaud | interpreted | 0 | none (EE init stubbed) |
| DEV9, NETCNF, INET, INETCTL, MSIFRPC, LIBNET, EZNETCTL, EZNETCNF | | interpreted | 0 | none |

The whole IOP interpreter cost is USBD: its thread polls USB hardware that is not there. Every
other module is idle. The sound modules cost nothing because no command ever reaches them.

## HELLO.IRX stream driver (SID 0x163a5), first 5000 game calls

| fn | calls | meaning (Open-Champions `drivers.cpp:192-236`) |
| --- | --- | --- |
| 0x20 | 1 | init: streams silent, timer on |
| 0x30 | 3 | stream, ring address in IOP RAM, ring size |
| 0x50 | 3737 | status poll: per stream write, read, volume, played |
| 0x60 | 40 | drop buffered data |
| 0x70 | 68 | target volume |
| 0x80 | 70 | stereo on/off, per-stream volume scale |
| 0xB0 / 0xC0 | 537 / 537 | timer off / on around sample uploads |

No 0x40 (data added) arrives in Kelethin, so the game streams no music yet: it waits on stream
status that nothing answers. Sound effects would go through SDRDRV (0x80000701), which the game
never binds in this session.

## Design: native protocol replacement

Chosen over Bozo-style static IRX translation. Reasons: the cost is USBD, which needs no
replacement at all, only not running it; the sound protocol is small (ten HELLO commands, libsd
calls through SDRDRV) and already documented by Open-Champions for the same driver family; a
translated R3000 host would bring back the IOP thread/timer model we want to drop, and the
codex/audio-wip attempt shows how fragile full emulation is here.

`HALOGEN_NATIVE_IOP=1` (default off):
- IOP side (`ps2xIOP/src/iop_subsystem.cpp`): USBD, LGKBM, LGAUD, LIBSD, SDRDRV and HELLO load as
  HLE records and are never interpreted. A native HELLO service (`ps2xIOP/src/modules/hello.cpp`)
  owns 0x163a5; the existing LIBSD service owns 0x80000701.
- EE side (`src/native/native_iop.cpp`): the game's `sceSifCallRpc` for 0x163a5 / 0x80000701 is
  routed to the runtime's `ps2_syscalls::sceSifCallRpc`, which reaches the native services and
  completes the call (reply copy, semaphore, end callback). Other SIDs keep the game's path.

## Measured (Kelethin, 2026-12-26)

Both builds run side by side, 340 s each, `HALOGEN_HOSTCLOCK=1 --load-save ../oracle/saves/s10:0`,
perf at t=230-270 s (`perf record -F 499 -g -p`), machine also running a det run.

| | IOP functions, share of game thread | mean efps (t > 150 s) | ef at t=336 s |
| --- | --- | --- | --- |
| baseline | 13.3% (executeInstruction 5.0%, step 2.5%, runCycles 1.5%) | 1.62 | 1662 |
| `HALOGEN_NATIVE_IOP=1` | 0.1% | 1.94 | 1768 |

IOP interpreter: 4.4e9 instructions in 600 s before, 1.4e5 after (all HELLO calls route `H`).
Kelethin frame 9000 with native IOP matches the baseline frame (mean abs diff 0.9/255).
Det character creation (QUEUE References command, frames 4800-4850) with native IOP: two runs
byte-identical, and identical to a baseline det run (all 102 files); f4825 is the wizard.

## Sound data seen so far (step 3, partial)

`HALOGEN_SND_DUMP=file` makes the `sceSdTransToIOP` stub append each upload (IOP address, size,
mode, bytes). Kelethin: 739 uploads in 150 s, up to 0x1000 bytes each, all to IOP 0xd0640 /
0xd1640 (two ring halves), each bracketed by HELLO 0xB0/0xC0. The bytes are valid SPU2 ADPCM
block headers (filter 1-3, shift 1-3, flags 0). Decoded as one mono stream at an assumed
22050 Hz the spectrogram shows tonal lines but also clicks at chunk boundaries: the ring layout
(channel interleave, which stream, the rate from HELLO) is not known yet, so this is not a
listen-check pass.

## Next steps to real sound

1. SDRDRV/libsd: implement the 0x80000701 call set (Open-Champions `sd_call`, batch and voice
   transfer) and un-stub `sceSdTransToIOP` so effect banks reach a native SPU2 RAM.
2. HELLO stream path: in CoN the rings at IOP 0xd0640/0xd1640 are filled by `sceSdTransToIOP`
   (not 0x40); copy them into IOP RAM, find the ring layout and rate (disassemble HELLO.IRX's
   timer), then answer 0x50 with advancing read/played so the game keeps streaming.
3. A 48-voice SPU2 mixer (ADPCM, ADSR) rendering into the platform audio output; WAV sink first.
