# Loading a saved game (downloaded cards in oracle/saves)

Needs the PS2Recomp MemoryCard fix on `agent/saves` (sceMcOpen hands out fd 0; without it
"Load Saved Game" shows "memory card ... was removed" and never lists the saves).

Always run on a copy: the game writes to the card. `cp -p` keeps the file times the browser shows.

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
