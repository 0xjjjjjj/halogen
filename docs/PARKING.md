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
