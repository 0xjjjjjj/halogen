# Parking lot

One line per lead. Work a parked item only when it blocks the current queue item's gate (`docs/QUEUE.md`).
Add the date and where the evidence is.

- Garbled/noisy textures on the title and menu backgrounds (pre-existing; /tmp/t2d_2200.png). Possibly same cause as the 3D spikes.
- The game switches to a 640x512 display around frame 9915 (/tmp/t2b_9931.png). Not a capture bug.
- Intro cinematic text crawl is very slow (~2400 frames/phrase); START skips it. Possibly the audio clock (`lgAudInit` is stubbed).
- VIF1 MPG lacks the VIF0-style `imm & 0x1FF` mask (ps2_vif1_interpreter.cpp:496 vs 179). Not triggered.
- Run-to-run non-determinism: kick-site sets, boot frame (73 vs 74) and panel timing differ between runs. Conclusions need 2 agreeing runs.
- IPU (FMV) frames look warped.
- Headless build runs ~27.5 fps with runtime logs on; not measured with logs off.
- PCSX2 has a GS dump from 2026-02-22 (`J:\Documents\PCSX2\snaps\...20260222084628.gs.zst`); `tools/parse-gs-dump.py` reads these.

- GS backend vertex-to-raster (spikes): the 3 decoded charcreate packets (kick site 0x2fd8 only) give sane 4096-space vertices (2 runs) yet output is spikes, so the GS backend is the main suspect. Not proven: the 0x0520 site and the 0x210-dominant microprogram mix in charcreate are undecoded and could carry the bad meshes. Item 0 conclusion. (2026-12-14; /tmp/run_t3i.log, /tmp/run_t3h1.log, /tmp/t1b_005180.png, progress.md "Item 0 close-out")
- Spikes are scene/mesh-type-specific: intro conifers coherent (/tmp/ours_f5150.png) vs charcreate spikes; identical microprogram + kick-site sets in both scenes -> suspect skinned character (vu1skin) path vs world meshes. (2026-12-14; /tmp/run_t3f.log, /tmp/run_t3g.log)
- Stale 0x33f8 -> 0x3f60 XGKICK: vi16 = 0x3f6 = (0-10) & 0x3ff, a base register reading 0 where it should not; slot holds a vertex stream, not a tag; fires in both scenes (2538/1134x). Which register: unknown. (2026-12-14; /tmp/run_t3i.log, /tmp/run_t3g.log)
- 0x0520 kick site packets (buffers 0x1090/0x2c90) undecoded; PAYLOAD log capped at 3 entries. (2026-12-14; /tmp/run_t3g.log)
- Tag slot 0x3f60 is continuously rewritten (21/3657 issue/parse mismatches in t3g). (2026-12-14; /tmp/run_t3g.log)
- Intro cinematic: small central conifer renders as a dark magenta smudge while the larger conifers are coherent. (2026-12-14; /tmp/ours_f5150.png)
- Spike colours match skinned/attached objects: salmon = character skin, white = axe blade, green = grass tufts; fans converge near the character; static walkway/hut (and intro trees) render. Suspect skinning (bone matrices or the vu1skin path, 0x210-dominant), not the GS backend. Check this before any GS work. (2026-12-14; side by side of docs/reference/pcsx2-charcreate-640x448.png vs /tmp/t1b_005180.png)
