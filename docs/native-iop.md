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

## Native sound (item 33, 2026-12-28, agent/sound)

`HALOGEN_AUDIO=1` (Windows: also an `audio` token in `HALOGEN_FPLOG`; halogen-render:
`HALOGEN_AUDIO_WAV=path`) turns it on; off by default, and off installs nothing.
Code: `src/native/snd/` (SPU2 mixer `spu2.cpp`, sdremote + HELLO + clock `native_sound.cpp`),
vendor hook `ps2x/iop/hello_hook.h`.

What the game sends (read from the recompiled EE code and HELLO.IRX, which has symbols):
- Sound effects use the EE `sdremote` library directly, not an RPC we answer: `sceSdRemote`
  (0x2e0478, a runtime stub) with libsd commands 0x8010 SetParam, 0x8030 SetSwitch, 0x8040
  GetSwitch (ENDX every 8 frames, soundFrame), 0x8050 SetAddr, 0x80B0 ProcBatch (the per-frame
  command buffer at EE 0x7dc280: 8-byte {u16 func, u16 entry, u32 value}, KON/KOFF masks;
  soundFlushCommandBuffer), 0x80D0/0x80F0 VoiceTrans (transferVAG: bank data staged in IOP RAM at
  0xd1640 with `sceSdTransToIOP`, then copied to SPU2 RAM in 0x1000-byte pieces). 0x80E0 BlockTrans
  (PSS movie audio, audioDec) is never called in CoN: see "Cutscene audio" below.
- Streams: HELLO.IRX owns core 1 voices 19-23 (stream 0 = 19+20, 1 = 21, 2 = 22+23), each with a
  4 KB SPU2 buffer at 0x5010 + s*0x1000 played as two 0x800 halves. Pitch 0x1000 (48 kHz) for
  stream 0, 0x7fe for 1 and 2. Its alarm (10 ms first, then 6 ms) refills one half per tick from
  the IOP ring when the voice's NAX has moved on. Stereo streams: each 0x800 ring chunk is 0x400 L
  blocks then 0x400 R blocks; a mono source on a stereo stream is duplicated (0x400 per tick).
- The EE fills the rings itself: `runScreaming` (0x24b090) reads the .VAT file with
  `cdLoadAsyncIOP` (sceCdReadIOPm straight into IOP RAM), then HELLO 0x40 {stream, bytes, rate
  (0xbb80 = 48000), u16 stereo | u16 reset-played}. Status 0x50 = per stream {write, read, volume,
  played}. Kelethin: stream 0 ring at IOP 0xd2e40 size 0x4b000, true stereo at 48 kHz.
- Why there was never a 0x40 before: the rings are sized from `sceSifQueryMaxFreeMemSize`
  (0x2dc420, a sysmem RPC that is dropped), which answered 0, so "made 0 allocations". With sound
  on it is answered from the IOP heap (largest block that allocates, ~1.1 MB).

The mixer runs on the EE thread, 800.8 frames per guest vblank (NTSC), so a capture is guest time.

## Sound RPC freeze (fixed 2026-12-28, agent/sndfix)

- Symptom: engine frames stop, EE busy, dispatch PC stays 0x2d8270 with ra 0x24ae04 / 0x24a844
  (soundGetStreamPlayStatus / runStreamQueing HELLO status calls from soundFrame). Faydark1 and Kelethin.
- Cause: generated code calls `jal sceSifCallRpc` through `dispatchGuestBranch`, which first checks
  for an EE checkpoint; when one is due it returns to the scheduler with pc = 0x2d8270 and the
  scheduler runs the replacement directly. `callWrap`'s native path (and five headless stubs:
  lgAudInit, sceSdTransToIOP, _engineCheckStack, _listCheckAllIntegrity, ReferThreadStatus) never
  set pc = $ra, so the scheduler ran the same call again forever. A checkpoint lands on that
  exact jal only rarely, hence the load dependence (more checkpoints when the EE falls behind).
- Fix: replacements set `ctx->pc = $ra` (before the native RPC, so a callback transfer also returns).
- Proof (fast config, 150 s load-save runs alternating s10:0 / s10:3, 12 at once on 6 pinned cores;
  freeze = fplog ef unchanged for 10 s): before 8 of 24 frozen (5 faydark1, 3 Kelethin), after 0 of 24.
  Unpinned 12 at once: 0 of 12 before, so the squeeze is what reproduces it.

## Sound effects (2026-12-28, agent/sndfix)

- No effect ever keyed on: soundPlaySound takes a channel (findChannel, 43 records at 0x7d8f20) and
  the game frees it only when soundFrame's ENDX poll (every 8 frames) shows the voice's bit. Our
  ENDX started at 0 and released voices never set it, so distant (inaudible, pan() -> 0) sounds
  leaked every channel within seconds and findChannel returned -1 for everything after.
- Fix: ENDX starts at 0xFFFFFF and a voice that releases to silence sets its bit (hardware keeps
  decoding to an end flag). Listener is worldCameraPos (0x37ee80), falloff per group (min/max
  360/840 for group 31).
- Evidence: Kelethin s10:0, walk 3 s then CROSS at vb 3300/3540/3780: footsteps key on every ~20
  vblanks while walking, each attack keys on 8-10 vblanks after the press (swing) and the WAV has an
  onset 12-88 ms after each attack key-on (/tmp/sound_out/fx8.wav, /tmp/vk_out/sound_fx_kelethin_attack.png).
  SQUARE gives no sound there. `HALOGEN_SND_TRACE=1` prints `[snd] kon/koff vb=.. core=.. mask=..`.
- Windows host: sound on by default (HALOGEN_AUDIO=0 off; HALOGEN_DET runs stay silent).


## Cutscene audio (item 41, 2026-12-30, agent/m1extras)

- CoN has no PSS movies: no .pss/.ipu file on the disc, and playPss / VIMoviePlay / audioDec (the
  0x80E0 BlockTrans + 0x8100 status path) have no callers (item 21). The "intro movie" is an
  in-engine `.cut` cutscene whose sound goes through the HELLO streams, which are routed.
- Evidence: det charcreate command with `HALOGEN_AUDIO_WAV` + `HALOGEN_SND_TRACE=1` (trace lines now
  carry `vb=`), log `/tmp/m1extras/run_detcc2.log`. At vb 4005 (kelsel load) the game drops the
  streams and fades them to 0; the cutscene picture runs from ~vb 4050 (f4100 viewed); at vb 4195
  HELLO 0x40 queues the cutscene track on stream 0 (48 kHz stereo, reset-played) and the volume goes
  back to 0x3fff; further adds at 4203/4371/4539 (one per ~2.8 s, the real-time rate). At vb 4599
  the first dialogue line starts on stream 2 (0x1d800 bytes at 24 kHz, mono); the scripted START at
  4600 skips the cutscene (0x60 drops at 4605). WAV RMS per 25 vblanks: 0 for 4050-4175 (load),
  44-669 from 4200 (track), 2203 at 4600 (dialogue). Slice: `/tmp/m1extras/intro_cutscene_vb4000_4800.wav`,
  spectrogram `/tmp/m1extras/spec_cut_3700_4555.png`. 0x80E0 / 0x8100 never appear in the trace.
