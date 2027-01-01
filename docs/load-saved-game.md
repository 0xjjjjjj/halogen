# Loading a saved game (downloaded cards in oracle/saves)

Needs the PS2Recomp MemoryCard fix on `agent/saves` (sceMcOpen hands out fd 0; without it
"Load Saved Game" shows "memory card ... was removed" and never lists the saves).

Always run on a copy: the game writes to the card. `cp -p` keeps the file times the browser shows.

## --load-save CARD:SLOT (no menu driving)

```
cd build-render && HALOGEN_HOSTCLOCK=1 timeout 300 ./halogen-render ../bin/disc/SLUS_205.65 \
  --max-calls 400000000 --load-save ../oracle/saves/s10:0 --dump-frames /tmp/frames_X \
  --dump-frames-ranges "2400-2400" 2>&1 | grep --line-buffered -aE "^\[load-save\]|levelName" > /tmp/run_X.log
```

- CARD is a folder card (holds mc0/); the host runs on a fresh temp copy (`/tmp/halogen-ls-*`),
  so the downloaded card is never written. SLOT is the slot file number (0-3), not the browser entry.
- No pad script and no HOSTCLOCK_FROM needed. HUD by present frame ~2100-2500 (s10:0 ~2100, s10:3 ~2300),
  against ~4800 for the pad route below (frame numbers vary a little run to run).
- How: once runFrontEnd shows the title main menu (menuNm 0, menu 0x4286e0) for 30 calls, the hook
  at runFrontEnd's entry sends the guest into the game's MC_LoadGameBrowser(0, 1) in place of that
  frame's runFrontEnd, with $ra pointing back at runFrontEnd's entry; the return lands in the hook
  again, which restores the caller's $ra, sets attemptLoadGame and runs the frame, as the title's
  Load Saved Game entry does (runFrontEnd 0x1c8ed8). asyncLoadGame then checks the card, reads the
  slot into the save buffer (0x81e240), runs loadRamSlot and leaves the front end as usual; the only
  stand-in is the browser: once the slot file lists, runBrowser's entry returns 1 with browserSlot
  set to its sortedDir index (CROSS) without running that frame.
- Both hooks act at entry only (item 54): generated code yields at calls and backedges and returns
  early with the resume pc inside, so "after g_runFrontEnd" was mid-function. On the guest clock
  every call yielded, the host's nested MC_LoadGameBrowser call yielded too, and the restored pc
  left its frame on the stack: the game later returned to 0x19c (missing target at ef ~851).
- Two-player saves load both players (s11 slot0 Nick and Tapeworm, s12 slot0 LUCIFER and KANE).
- Checked: s10:0 Kelethin, s10:3 faydark1, s11:0 faydark1, s12:0 gnomehub, all with HUD; s10:0 walks
  with `--pad-script` SDOWN presses from 2900.

## Second disc layer (levels after act 1)

The retail ISO is a DVD-9. `bin/disc` (a 7z extraction) holds only layer 0, which lacks 103
files, among them most later-act level GOBs (cloudt, desert, beachhub, elfhub, airhub, ...); such
saves sat on LOADING with `'cloudt.gob' not found` in the log. Extract layer 1 once:

```
python3 tools/extract_layer1.py "bin/Champions of Norrath (USA).iso" bin/disc-layer1
```

The virtual disc (vendor `virtual_disc.h`) merges `<cd root>-layer1` (or `$PS2X_CD_LAYER1`)
under the cd root: one directory per path, layer 0 wins on the 427 names in both (byte-identical).
`[virtual-disc] layer 1 merged from ...` in the log confirms it. Windows host: copy the folder
next to its disc folder. Game-side: cdInit asks sceCdReadDvdDualInfo (stubbed: single layer), so
cdDirectoryLookup never needs its layer-1 path; the merged `\BG\DATA` lists 573 entries (the
table holds 768).

Play mode: after the pick `[load-save] v=N frontEnd=.. levelLoading=.. loadScreen=..` lines
follow the three flags; `[load-save] play mode v=N` once all stay clear for 120 vblanks.
`tools/all_slots.sh OUT [SECONDS] [JOBS]` runs every slot and prints a table.

End-of-game saves (level `gameComplete`) are not loadable: the game's browser ignores CROSS on
them (runBrowser 0x254668), and `--load-save` now refuses them the same way.

## Platform hosts (halogen_core_config.load_save_card / load_save_slot)

- `halogen-reference-host ... --load-save CARD:SLOT` and `halogen-windows-host ... --load-save CARD:SLOT`
  go through the contract: the core copies CARD to a temp `halogen-ls-*` folder and removes it on
  `halogen_core_destroy`. From WSL: `winbridge run-host --load-save oracle/saves/s10:0 --env HALOGEN_FPLOG=1`.
- The core used to set mc_root/cd_root before loadELF, which resets both to the ELF's folder: core
  hosts ran on `<elf dir>/mc0` until the paths moved after loadELF.

## Boot to the s10 slot0 character (OUIJI, Erudite, Champion) in Kelethin, normal mode

```
rm -rf /tmp/run_X_card && cp -rp ../oracle/saves/s10 /tmp/run_X_card
cd build-render && HALOGEN_HOSTCLOCK=1 HALOGEN_HOSTCLOCK_FROM=4500 timeout 700 ./halogen-render \
  ../bin/disc/SLUS_205.65 --max-calls 200000000 --mc-root /tmp/run_X_card \
  --pad-script "1000:DOWN,1300:CROSS,2700:DOWN,3000:DOWN,3300:DOWN,3600:CROSS" \
  --dump-frames /tmp/frames_X --dump-frames-ranges "2600-2600,3500-3500,5000-5000" > /tmp/run_X.log 2>&1
```

- 1000 DOWN, 1300 CROSS: title menu "Load Saved Game" (the first entry is "Start New Game").
- ~2300: the save browser. It lists the slots in reverse: entry 1 = slot3, ..., entry 4 = slot0.
  s10: 1 Lesser Faydark (slot3), 2-4 Kelethin (slot2, slot1, slot0).
- 2700/3000/3300 DOWN: highlight entry 4 (panel shows "1 (Erudite Male)", "Champion").
- 3600 CROSS: "Loading data from memory card", then LOADING PLEASE WAIT.
- ~4800 onward: OUIJI on the Kelethin save point with the HUD ("Save Game" prompt); control from here.
  Walk check: `5100:SDOWN` and every 40 frames to `5660:SDOWN` moves him south off the save point (f5800).

Other cards: the browser has one entry per slot file, slot0 last. s12 slot0 (Blackdelve Reach, gnomehub)
is a two-player save: 3 slots, so `1000:DOWN,1300:CROSS,2700:DOWN,3000:DOWN,3300:CROSS`; it loads with
both HUDs (LUCIFER, KANE) by ~4400.
