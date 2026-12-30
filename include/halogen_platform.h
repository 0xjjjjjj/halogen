/*
 * Halogen platform contract v2 (v2: load_save_card/slot, engine frame count).
 *
 * The single boundary between the game core and a platform host. The core owns
 * the recompiled guest and the PS2 hardware emulation; the host owns the
 * window, the GPU renderer, audio output, input and the filesystem. Everything
 * crossing this line is plain C: no OS header and no graphics-API header may be
 * included here or in the core (tests/test_platform_contract.py enforces it).
 *
 * Life cycle:
 *   halogen_core_create()  - boot the guest; starts the EE scheduler thread.
 *   halogen_core_step()    - one host frame: hand the core pad state + time,
 *                            the core delivers presents and GS traffic through
 *                            the host ops as they happen.
 *   halogen_core_destroy() - stop the guest, free everything.
 */

#ifndef HALOGEN_PLATFORM_H
#define HALOGEN_PLATFORM_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define HALOGEN_CONTRACT_VERSION 2u

/* PS2 DualShock button bits, host order. The core inverts to the active-low
 * word the guest's pad stub expects. */
enum {
  HALOGEN_PAD_SELECT = 1u << 0,
  HALOGEN_PAD_L3 = 1u << 1,
  HALOGEN_PAD_R3 = 1u << 2,
  HALOGEN_PAD_START = 1u << 3,
  HALOGEN_PAD_DUP = 1u << 4,
  HALOGEN_PAD_DRIGHT = 1u << 5,
  HALOGEN_PAD_DDOWN = 1u << 6,
  HALOGEN_PAD_DLEFT = 1u << 7,
  HALOGEN_PAD_L2 = 1u << 8,
  HALOGEN_PAD_R2 = 1u << 9,
  HALOGEN_PAD_L1 = 1u << 10,
  HALOGEN_PAD_R1 = 1u << 11,
  HALOGEN_PAD_TRIANGLE = 1u << 12,
  HALOGEN_PAD_CIRCLE = 1u << 13,
  HALOGEN_PAD_CROSS = 1u << 14,
  HALOGEN_PAD_SQUARE = 1u << 15
};

/* Host -> core, once per step. Sticks are centred at 0x80. */
typedef struct halogen_pad_state {
  uint32_t buttons;
  uint8_t lx, ly, rx, ry;
} halogen_pad_state;

/* Guest GS display registers, as the core sees them. Hosts that drive an
 * external renderer (paraLLEl-GS) need these to build scanout state. */
typedef struct halogen_gs_regs {
  uint64_t pmode, smode1, smode2, srfsh;
  uint64_t synch1, synch2, syncv;
  uint64_t dispfb1, display1, dispfb2, display2;
  uint64_t extbuf, extdata, extwrite, bgcolor;
  uint64_t csr; /* bit 13 FIELD: the field the guest's last vblank started (interlace phase) */
} halogen_gs_regs;

/* Core -> host events. Any pointer may be NULL where a platform has no use for
 * it; the core then simply never calls it. */
typedef struct halogen_host_ops {
  /* Raw GIF traffic destined for the GS (path 0 = CPU, 1 = VU1/SVU route).
   * A GPU host feeds this to its renderer; a software host ignores it and uses
   * present(). */
  void (*gs_transfer)(void *user, uint8_t path, const uint8_t *data,
                      uint32_t size, uint64_t frame);
  /* A complete RGBA8 frame of the displayed page. Buffers stay valid only for
   * the duration of the call: copy what you need. */
  void (*present)(void *user, const uint8_t *rgba, uint32_t width,
                  uint32_t height, uint64_t frame);
  /* Interleaved signed 16-bit samples; NULL if the platform has no audio. */
  void (*audio_samples)(void *user, const int16_t *samples, uint32_t frames);
  /* File and save-data requests from the guest (memory cards, config).
   * Return 0 on success, non-zero on failure. */
  int (*read_file)(void *user, const char *path, uint8_t *dst, uint32_t cap,
                   uint32_t *bytes_read);
  int (*write_file)(void *user, const char *path, const uint8_t *src,
                    uint32_t size);
  int (*save_data)(void *user, int slot, const char *name, const uint8_t *data,
                   uint32_t size);
  /* Optional diagnostics sink; the core logs here instead of stderr. */
  void (*log)(void *user, const char *message);
} halogen_host_ops;

typedef struct halogen_core_config {
  const char *elf_path; /* game ELF (SLUS_*.65), required */
  const char *cd_root;  /* disc folder; NULL = PS2Recomp default */
  const char *mc_root;  /* memory-card container; NULL = fresh fixture copy */
  uint64_t max_frames;  /* stop after this many presents; 0 = unlimited */
  int width;            /* present size hint (0 = guest default) */
  int height;
  /* Boot straight into a save: a folder card holding mc0/ (NULL = title screen).
   * The core runs on a temp copy (it replaces mc_root) and deletes it on destroy. */
  const char *load_save_card;
  int load_save_slot;   /* slot file number 0-3 */
  /* Non-zero: present() still fires per frame, but rgba is all zero. For hosts
   * that draw the gs_transfer stream themselves; skips the VRAM copy/convert and
   * the CPU rasterizer (HALOGEN_GS_NORASTER=0 keeps it on). */
  int present_no_pixels;
} halogen_core_config;

typedef struct halogen_core halogen_core;

halogen_core *halogen_core_create(const halogen_core_config *config,
                                  const halogen_host_ops *ops, void *user);
void halogen_core_destroy(halogen_core *core);

/* One host frame. Returns 0 to continue, non-zero when the core wants the host
 * to stop (frame limit reached, guest faulted, host asked). */
int halogen_core_step(halogen_core *core, const halogen_pad_state *pad,
                      uint64_t now_ns);

uint64_t halogen_core_frame_count(const halogen_core *core);
/* Engine frames: guest drawWaitFinished calls, the game's own frame count. */
uint64_t halogen_core_engine_frames(const halogen_core *core);
/* Host steady-clock ns (time_since_epoch) of the latest engine frame; 0 before the first. */
uint64_t halogen_core_engine_frame_ns(const halogen_core *core);
/* Wall ns the EE thread spent blocked in scheduler waits; busy time = wall - this. */
uint64_t halogen_core_ee_idle_ns(const halogen_core *core);
const char *halogen_core_error(const halogen_core *core);
/* Snapshot of the guest GS display registers (safe between steps). */
void halogen_core_gs_regs(const halogen_core *core, halogen_gs_regs *out);

#ifdef __cplusplus
}
#endif

#endif /* HALOGEN_PLATFORM_H */
