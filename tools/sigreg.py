#!/usr/bin/env python3
"""Item 56 (M2): the registry of guest addresses the native layer uses, and their recipes.

Recipes hold names, offsets and 64-bit hashes only (game-data rule). Forms and the mask are
described in docs/engine-signatures.md (item 56); src/native/profile.cpp mirrors resolve().
"""
import bisect
import glob
import json
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sigdb as S  # noqa: E402

CON = "bin/disc/SLUS_205.65"
LENGTHS = (4, 5, 6, 8, 10, 12, 16, 20, 24, 32, 48, 64, 96, 128)
MIN_N = 8  # shortest window tried when the function is at least this long

IMM_OPS = frozenset((0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x1A, 0x1B, 0x1E, 0x1F,
                     0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2A,
                     0x2B, 0x2C, 0x2D, 0x2E, 0x2F, 0x31, 0x36, 0x37, 0x39, 0x3E, 0x3F))
WRITES_RT = frozenset((0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x1A, 0x1B, 0x1E, 0x20,
                       0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x37))
MEM_OPS = frozenset(o for o in IMM_OPS if o >= 0x1A)
LOW_OPS = MEM_OPS | {0x08, 0x09, 0x0D}

# (name, CoN address, kind, users[, imm anchor | "body"]); kind: func code ret data imm vu
NATIVE = [
    ("drawAddToList", 0x15EB80, "func", "engine_draw"),
    ("drawWaitFinished", 0x15FAA0, "func", "engine_draw halogen_core render"),
    ("runFrontEnd", 0x1C8098, "func", "load_save"),
    ("runBrowser", 0x253F40, "func", "load_save"),
    ("MC_LoadGameBrowser", 0x25AD38, "func", "load_save"),
    ("sceSifBindRpc", 0x2D80A0, "func", "native_iop"),
    ("sceSifCallRpc", 0x2D8270, "func", "native_iop main_gui"),
    ("engineFrameEnd", 0x190A48, "func", "fps_mode cave_prof stubs"),
    ("worldTransformFrustum", 0x177A48, "func", "draw_distance"),
    ("HUDRunFrame", 0x1C3BC0, "func", "test_godmode"),
    ("engineSetVideoMode", 0x1913A0, "func", "cave_prof (anchor)"),
    ("worldSetFrustum", 0x177810, "func", "(anchor)"),
    ("worldSetViewMatricies", 0x17B4E8, "func", "draw_distance (pgs widescreen)"),
    ("P_DrawParticles", 0x186070, "func", "draw_distance (pgs widescreen)"),
    ("worldDrawWorld", 0x17AB38, "func", "draw_distance"),
    ("drawWorldPolyset", 0x179B40, "func", "draw_distance tex_stream cave_prof"),
    ("engineGetAIStepCount", 0x1913D8, "func", "fps_mode"),
    ("texturePackDown", 0x172690, "func", "fps_mode"),
    ("fontPrintu", 0x173958, "func", "fps_mode"),
    ("subfontPrintu", 0x173408, "func", "fps_mode"),
    ("engineGetField", 0x191300, "func", "fps_mode"),
    ("frameStartPacket", 0x18FAC0, "func", "fps_mode"),
    ("smoothPatch", 0x178840, "func", "water", "body"),
    ("drawWaterPatch", 0x178AC0, "func", "water cave_prof"),
    ("worldAllocateWaterPatches", 0x17DA40, "func", "water"),
    ("texCacheData", 0x1727E0, "func", "tex_stream"),
    ("vqDecompress", 0x1712F8, "func", "tex_stream cave_prof"),
    ("texProcessDecompress", 0x172838, "func", "tex_stream"),
    ("SleepThread", 0x2D5000, "func", "tex_stream"),
    ("putBlock", 0x16F5E8, "func", "tex_stream"),
    ("sceSdRemote", 0x2E0478, "func", "native_sound"),
    ("sceSdTransToIOP", 0x2E03D0, "func", "native_sound stubs"),
    ("sceSifQueryMaxFreeMemSize", 0x2DC420, "func", "native_sound stubs"),
    ("sceSifQueryTotalFreeMemSize", 0x2DC490, "func", "stubs (halogen-headless)"),
    ("creatureDraw", 0x109808, "func", "render fplog"),
    ("engineSyncVBlank", 0x191180, "func", "cave_prof"),
    ("sceGsSyncPath", 0x2D1F38, "func", "cave_prof"),
    ("doSuperSample", 0x18FE00, "func", "cave_prof"),
    ("drawDistortionParticles", 0x181758, "func", "cave_prof"),
    ("drawParticlesTask", 0x180018, "func", "cave_prof"),
    ("drawPS", 0x185C38, "func", "cave_prof"),
    ("drawWorldDynamicLight", 0x17CB18, "func", "cave_prof"),
    ("lightAdd", 0x13D230, "func", "cave_prof"),
    ("waveMakerRun", 0x151658, "func", "cave_prof"),
    ("viPointLight", 0x10C3AA8, "func", "cave_prof"),
    ("viColorBufLock", 0x10C0728, "func", "cave_prof"),
    ("engineCheckStack", 0x191310, "func", "stubs"),
    ("listCheckAllIntegrity", 0x194158, "func", "stubs"),
    ("lgAudInit", 0x2E9098, "func", "stubs main_gui"),
    ("ReferThreadStatus", 0x2D4FE0, "func", "stubs"),
    ("PreparePowerOff", 0x2CC230, "func", "stubs"),
    ("UnpreparePowerOff", 0x2CC2C0, "func", "stubs"),
    ("InitialiseIopDriver", 0x2E8898, "func", "stubs"),
    ("lgKbMInit", 0x2E6ED0, "func", "stubs"),
    ("sceCdReadDvdDualInfo", 0x2E3D90, "func", "stubs"),
    ("_start", 0x100008, "func", "stubs boot"),
    ("textureSmoothBorder", 0x16EFD8, "func", "stubs (halogen-headless)"),
    ("engineInit", 0x1902B0, "func", "stubs boot"),
    ("main", 0x2D0818, "func", "stubs boot"),
    ("textureClear", 0x170F88, "func", "stubs (halogen-headless)"),
    ("objectClear", 0x140B68, "func", "stubs (halogen-headless)"),
    ("_InitSys", 0x2DD8E8, "func", "stubs boot"),
    ("__main", 0x2F9FA8, "func", "stubs boot (halogen-headless)"),
    ("crt0Exit", 0x2FFB08, "func", "stubs boot"),
    ("gameInit", 0x1CCF08, "func", "stubs boot (halogen-headless)"),
    ("sceGsResetGraph", 0x2D16E8, "func", "stubs engineInit (halogen-headless)"),
    ("sceGsSetDefDispEnv", 0x2D19A0, "func", "stubs engineInit (halogen-headless)"),
    ("sceGsPutDispEnv", 0x2D1D18, "func", "stubs engineInit (halogen-headless)"),
    ("initSif", 0x18E6A0, "func", "stubs engineInit (halogen-headless)"),
    ("cdInit", 0x164E58, "func", "stubs engineInit (halogen-headless)"),
    ("memInit", 0x1448E8, "func", "stubs engineInit (halogen-headless)"),
    ("retWorldPolyset", 0x17A5F4, "ret", "engine_draw"),
    ("retWorldObject", 0x179B14, "ret", "engine_draw"),
    ("retModelDraw", 0x16B5DC, "ret", "engine_draw"),
    ("retAttachment", 0x16C210, "ret", "engine_draw"),
    ("retPolysetTexMiss", 0x179C48, "ret", "tex_stream"),
    ("retPutBlockUpload", 0x16F940, "ret", "tex_stream"),
    ("gameBootGameInitRa", 0x2CF048, "code", "stubs boot (halogen-headless)"),
    ("fontPrintuEnd", 0x173C04, "code", "fps_mode"),
    ("subfontPrintuEnd", 0x173954, "code", "fps_mode"),
    ("engineGetFieldEnd", 0x19130C, "code", "fps_mode"),
    ("frameStartPacketEnd", 0x18FDFC, "code", "fps_mode"),
    ("engineCheckStackEnd", 0x19136C, "code", "stubs"),
    ("listCheckAllIntegrityEnd", 0x1942B8, "code", "stubs"),
    ("lgAudInitEnd", 0x2E9548, "code", "stubs"),
    ("_startEnd", 0x100244, "code", "stubs"),
    ("startAfterInitSys", 0x1001EC, "code", "stubs boot"),
    ("startAfterMain", 0x10023C, "code", "stubs boot"),
    ("mainAfterCtors", 0x2D085C, "ret", "stubs boot (halogen-headless)"),
    ("mainAfterEngineInit", 0x2D0868, "ret", "stubs boot (halogen-headless)"),
    ("textureSmoothBorderEnd", 0x16F594, "code", "stubs (halogen-headless)"),
    ("engineFrameEndEnd", 0x190CE8, "code", "stubs (halogen-headless)"),
    ("engineInitEnd", 0x190A44, "code", "stubs (halogen-headless)"),
    ("mainEnd", 0x2D0C8C, "code", "stubs (halogen-headless)"),
    ("textureClearEnd", 0x171134, "code", "stubs (halogen-headless)"),
    ("objectClearEnd", 0x140E0C, "code", "stubs (halogen-headless)"),
    ("drawObjectsTaskLabel", 0x13FA64, "code", "stubs (halogen-headless)"),
    ("worldClipCubeLabel", 0x177EF8, "code", "stubs (halogen-headless)"),
    ("debugMenuPatch", 0x17FA04, "code", "main_headless HALOGEN_DEBUG_MENU"),
    ("_gp", 0x4879F0, "data", "stubs boot tex_stream"),
    ("_end", 0x8EC91C, "data", "stubs boot"),
    ("_args", 0x5192C0, "data", "stubs boot"),
    ("_stack", 0x1FC0000, "data", "stubs boot"),
    ("_stack_size", 0x40000, "data", "stubs boot"),
    ("rootFunc", 0x100250, "data", "stubs boot"),
    ("engineInitArg", 0x483198, "data", "stubs boot (halogen-headless)"),
    ("engineDisable30fps", 0x48441C, "data", "fps_mode"),
    ("fullFrameMode", 0x4843E4, "data", "fps_mode halogen_core cave_prof"),
    ("trippleBufferMode", 0x4843E0, "data", "fps_mode"),
    ("videoModeMirror", 0x484474, "data", "fps_mode tex_stream"),
    ("switchToHalfCounter", 0x48446C, "data", "fps_mode cave_prof"),
    ("switchTo30Counter", 0x484470, "data", "fps_mode cave_prof"),
    ("lastFrameVBlankCount", 0x486A38, "data", "fps_mode halogen_core cave_prof"),
    ("vblankField", 0x48443C, "data", "fps_mode"),
    ("vblankCount", 0x484438, "data", "cave_prof"),
    ("player1Object", 0x40DB70, "data", "fps_mode"),
    ("menuNm", 0x484BA0, "data", "load_save"),
    ("menu", 0x484BA4, "data", "load_save"),
    ("attemptLoadGame", 0x486AF0, "data", "load_save"),
    ("browserSlot", 0x486C48, "data", "load_save"),
    ("sortedDir", 0x7F7D40, "data", "load_save"),
    ("slotInfoHeaders", 0x8D0C08, "data", "load_save"),
    ("titleMenu", 0x4286E0, "data", "load_save"),
    ("frontEndRunning", 0x483F30, "data", "load_save"),
    ("gameLevelLoading", 0x484CD4, "data", "load_save"),
    ("coreLoadingScreenRunning", 0x4866CC, "data", "load_save"),
    ("levelName", 0x34B660, "data", "load_save cave_prof render"),
    ("frustumPlanes", 0x6EB9B0, "data", "draw_distance"),
    ("viewScaleX", 0x480074, "data", "draw_distance (pgs widescreen)"),
    ("particleScaleX", 0x4800E4, "data", "draw_distance (pgs widescreen)"),
    ("drawListCap", 0x484468, "data", "draw_distance"),
    ("drawListBase", 0x4844C4, "data", "draw_distance"),
    ("drawListCur", 0x4844C8, "data", "draw_distance"),
    ("player", 0x408600, "data", "test_godmode"),
    ("texRingW", 0x486978, "data", "tex_stream"),
    ("texRingR", 0x48697C, "data", "tex_stream"),
    ("texDrawFlag", 0x48412C, "data", "tex_stream"),
    ("texThreadId", 0x486968, "data", "tex_stream"),
    ("cutsceneRunning", 0x484318, "data", "tex_stream"),
    ("texPages", 0x6E5E80, "data", "tex_stream"),
    ("engineFrameCount", 0x4844A8, "data", "tex_stream"),
    ("waterScale", 0x48004C, "data", "water"),
    ("waterBufferCount", 0x484130, "data", "water"),
    ("waterFrameCount", 0x4844A4, "data", "water"),
    ("vblankSemaA", 0x486A5C, "data", "render [tmp] r3x probe"),
    ("vblankSemaB", 0x486A60, "data", "render [tmp] r3x probe"),
    ("vblankGate", 0x486A64, "data", "render [tmp] r3x probe"),
    ("playerStride", 0x5DB0, "imm", "test_godmode", "HUDRunFrame"),
    ("playerCurHp", 0xAC, "imm", "test_godmode", 0x1BDF08),
    ("playerMaxHp", 0xB0, "imm", "test_godmode", 0x1BDF08),
    ("playerCurMp", 0xC4, "imm", "test_godmode", 0x1BDF08),
    ("playerMaxMp", 0xC8, "imm", "test_godmode", 0x1BDF08),
    ("waterBufBytes", 0x12B0, "imm", "water", "worldAllocateWaterPatches"),
    ("slotInfoSize", 0x70, "imm", "load_save", 0x256088),
    ("vuWaterProgram", 0x1C0, "vu", "vendor native-VU list (water)"),
]

# Anchors chosen by hand where the automatic choice is ambiguous: name -> (anchor, off)
PINNED = {}


def grind_entries(root="src/game"):
    """(name, CoN address, 'func', user) for every HALOGEN_GAME_FUNC override."""
    rx = re.compile(r"^HALOGEN_GAME_FUNC\((0x[0-9a-fA-F]+),\s*(\w+)", re.M)
    seen = {}
    for path in sorted(glob.glob(os.path.join(root, "*.cpp"))):
        with open(path) as fh:
            for m in rx.finditer(fh.read()):
                seen.setdefault(int(m.group(1), 16), (m.group(2), os.path.basename(path)))
    return [("g_%x" % a, a, "func", "grind %s %s" % seen[a]) for a in sorted(seen)]


def mask_v2(words):
    """Window-local profile mask; must match maskWindow() in src/native/profile.cpp."""
    out = []
    pending = 0
    for w in words:
        op = w >> 26
        if op in (2, 3):
            out.append(w & 0xFC000000)
            if op == 3:
                pending &= ~(1 << 31)
            continue
        if op == 0x0F:
            out.append(w & 0xFFFF0000)
            pending |= 1 << ((w >> 16) & 31)
            continue
        if op in IMM_OPS:
            rs = (w >> 21) & 31
            if rs == 28 or (pending >> rs) & 1:
                w &= 0xFFFF0000
            if op in WRITES_RT:
                pending &= ~(1 << ((w >> 16) & 31))
            out.append(w)
            continue
        if op == 0:
            pending &= ~(1 << ((w >> 11) & 31))
        out.append(w)
    return out


def weak(w):
    op = w >> 26
    if op in (2, 3):
        return w & 0xFC000000
    if op == 0x0F or op in IMM_OPS:
        return w & 0xFFFF0000
    return w


def fnv64(words):
    h = 0xCBF29CE484222325
    for w in words:
        for b in (w & 0xFF, (w >> 8) & 0xFF, (w >> 16) & 0xFF, w >> 24):
            h = ((h ^ b) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


def context_hash(words, cs):
    """Hash of words[cs/4:], masked with the state primed from the function start."""
    return fnv64(mask_v2(words)[cs // 4:])


def sx16(i):
    return i - 0x10000 if i & 0x8000 else i


def is_call(w):
    return w is not None and ((w >> 26) == 3 or ((w >> 26) == 0 and w & 63 == 9))


def jump_target(site, w):
    return ((site + 4) & 0xF0000000) | ((w & 0x03FFFFFF) << 2)


class Elf:
    """Executable segments as words, plus the symtab functions when present."""

    def __init__(self, path, segs=None):
        self.path = path
        with open(path, "rb") as fh:
            self.blob = fh.read()
        if segs is None:
            segs = S.parse_elf(path)
        self.segs = [(v, struct.unpack_from("<%dI" % (len(d) // 4), d, 0)) for v, d in segs]
        try:
            funcs = S.read_func_symbols(self.blob)
        except StopIteration:
            funcs = []
        self.size_at, self.name_at = {}, {}
        for a, s, n in funcs:
            if s > self.size_at.get(a, 0):
                self.size_at[a], self.name_at[a] = s, n
        self._starts = sorted(self.size_at)
        self._weak = None
        self._calls = None

    def words(self, addr, n):
        for vaddr, words in self.segs:
            o = (addr - vaddr) // 4
            if 0 <= o and o + n <= len(words) and addr >= vaddr:
                return list(words[o:o + n])
        return None

    def word(self, addr):
        w = self.words(addr, 1)
        return None if w is None else w[0]

    def containing(self, addr):
        i = bisect.bisect_right(self._starts, addr) - 1
        while i >= 0 and addr - self._starts[i] <= 0x10000:
            a = self._starts[i]
            if a <= addr < a + self.size_at[a]:
                return a, self.size_at[a]
            i -= 1
        return None

    def weak_index(self):
        if self._weak is None:
            idx = {}
            for vaddr, words in self.segs:
                wk = [weak(w) for w in words]
                for i in range(len(wk) - 3):
                    idx.setdefault((wk[i], wk[i + 1], wk[i + 2], wk[i + 3]), []).append(vaddr + 4 * i)
            self._weak = idx
        return self._weak

    def find(self, pattern, raw=False):
        """Addresses whose window equals pattern (mask_v2 applied unless raw)."""
        n = len(pattern)
        if n >= 4:
            cands = self.weak_index().get(tuple(weak(w) for w in pattern[:4]), ())
        else:
            cands = [v + 4 * i for v, ws in self.segs for i in range(len(ws) - n + 1)
                     if all(weak(ws[i + k]) == weak(pattern[k]) for k in range(n))]
        hits = []
        for a in cands:
            w = self.words(a, n)
            if w is not None and (w if raw else mask_v2(w)) == pattern:
                hits.append(a)
        return hits

    def calls(self):
        if self._calls is None:
            c = {}
            for vaddr, words in self.segs:
                for i, w in enumerate(words):
                    if (w >> 26) in (2, 3):
                        site = vaddr + 4 * i
                        c.setdefault(jump_target(site, w), []).append((site, w >> 26))
            self._calls = c
        return self._calls


def sig_recipe(elf, addr, n, raw=False, span=False):
    w = elf.words(addr, n)
    return dict(how="raw" if raw else "sig", n=n, k=fnv64([weak(x) for x in w[:4]]),
                h=fnv64(w if raw else mask_v2(w)), span=span)


class Deriver:
    """Builds a recipe for every registry entry on the reference ELF (CoN)."""

    def __init__(self, con_path=CON, entries=None):
        self.con = Elf(con_path)
        self.entries = entries if entries is not None else NATIVE + grind_entries()
        self.recipes = {}
        self.anchor_of = {}
        self.auto = []
        self.problems = []
        self._sig = {}

    def inside_sig(self, addr):
        """Shortest window inside the function that is unique, or None."""
        if addr not in self._sig:
            size = self.con.size_at.get(addr, 0) // 4
            best = None
            for n in LENGTHS:
                if n < min(MIN_N, size or MIN_N) or (size and n > size):
                    continue
                w = self.con.words(addr, n)
                if w is None:
                    break
                if self.con.find(mask_v2(w)) == [addr]:
                    best = n
                    break
            self._sig[addr] = best
        return self._sig[addr]

    def func_recipe(self, addr, allow_call=True):
        con = self.con
        n = self.inside_sig(addr)
        if n:
            return sig_recipe(con, addr, n)
        if allow_call:
            for site, op in sorted(con.calls().get(addr, ()), key=lambda s: (s[1] != 3, s[0])):
                f = con.containing(site)
                if f and f[0] != addr and self.inside_sig(f[0]):
                    return dict(how="call", anchor=self.anchor_name(f[0]), off=site - f[0])
        size = con.size_at.get(addr, 0)
        for raw in (False, True):
            for n in LENGTHS:
                w = con.words(addr, n)
                if w is None:
                    break
                if con.find(w if raw else mask_v2(w), raw=raw) == [addr]:
                    return sig_recipe(con, addr, n, raw=raw, span=4 * n > size)
        return None

    def anchor_name(self, faddr):
        if faddr not in self.anchor_of:
            nm = next((e[0] for e in self.entries if e[2] == "func" and e[1] == faddr), None)
            if nm is None:
                base = self.con.name_at.get(faddr, "f").split("__")[0]
                nm = "@%s_%x" % (base, faddr)
                self.auto.append((nm, faddr))
            self.anchor_of[faddr] = nm
        return self.anchor_of[faddr]

    def data_sites(self, addr, gp):
        """(function, recipe) for every instruction sequence that materialises addr."""
        con = self.con
        out = []
        for fa in con._starts:
            ws = con.words(fa, con.size_at[fa] // 4) or []
            base = {}
            for i, w in enumerate(ws):
                op, rs, rt, off = w >> 26, (w >> 21) & 31, (w >> 16) & 31, 4 * i
                if op == 0x0F:
                    base[rt] = ((w & 0xFFFF) << 16, off, "abs")
                    continue
                if op in IMM_OPS:
                    imm = w & 0xFFFF
                    if rs == 28 and op in LOW_OPS:
                        if (gp + sx16(imm)) & 0xFFFFFFFF == addr:
                            out.append((fa, dict(how="gp", off=off)))
                        if op == 0x09 and rt != 28:
                            base[rt] = ((gp + sx16(imm)) & 0xFFFFFFFF, off, "gpadd")
                            continue
                    elif rs in base and op in LOW_OPS:
                        val, o1, form = base[rs]
                        if form == "abs":
                            full = (val | imm) if op == 0x0D else (val + sx16(imm)) & 0xFFFFFFFF
                            if full == addr:
                                out.append((fa, dict(how="abs", off=o1, off2=off)))
                        elif form == "gpadd" and op in MEM_OPS:
                            if (val + sx16(imm)) & 0xFFFFFFFF == addr:
                                out.append((fa, dict(how="gpadd", off=o1, off2=off)))
                    if op in WRITES_RT:
                        base.pop(rt, None)
                    continue
                if op == 0:
                    base.pop((w >> 11) & 31, None)
                elif op == 3:
                    base.pop(31, None)
        return out

    def data_recipe(self, addr, gp, prefer):
        best = None
        sites = self.data_sites(addr, gp)
        for fa, r in sites:
            n = self.inside_sig(fa)
            if not n:
                continue
            score = (fa not in prefer, {"gp": 0, "abs": 1, "gpadd": 2}[r["how"]], n, fa)
            if best is None or score < best[0]:
                best = (score, fa, r)
        if best is None:
            return None, len(sites)
        r = dict(best[2], anchor=self.anchor_name(best[1]))
        return r, len(sites)

    def imm_recipe(self, value, faddr):
        ws = self.con.words(faddr, self.con.size_at.get(faddr, 0) // 4) or []
        offs = [4 * i for i, w in enumerate(ws) if (w >> 26) in IMM_OPS and (w & 0xFFFF) == value]
        if not offs:
            return None
        return dict(how="imm", anchor=self.anchor_name(faddr), off=offs[0])

    def rel_data(self, addr):
        best = None
        for n, r in self.recipes.items():
            if r["kind"] == "data" and r["how"] in ("gp", "abs", "gpadd"):
                d = addr - r["addr"]
                if abs(d) <= 0x40 and (best is None or abs(d) < abs(best[1])):
                    best = (n, d)
        return dict(how="rel", base=best[0], off=best[1]) if best else None

    def run(self):
        con = self.con
        gp = S.read_symbol(con.blob, "_gp")
        prefer = {e[1] for e in self.entries if e[2] == "func"}
        addr_of = {e[0]: e[1] for e in self.entries}
        late = []
        for e in self.entries:
            name, addr, kind, user = e[0], e[1], e[2], e[3]
            r = None
            if name in PINNED:
                anc, off = PINNED[name]
                r = dict(how="imm" if kind == "imm" else "rel", anchor=self.anchor_name(anc), off=off)
            elif kind == "func":
                r = self.func_recipe(addr)
                why = "no unique signature"
            elif kind in ("code", "ret"):
                f = con.containing(addr) or (con.containing(addr - 4) if kind == "code" else None)
                why = "not inside a symbol function"
                if f and (kind == "code" or is_call(con.word(addr - 8))):
                    r = dict(how="rel", anchor=self.anchor_name(f[0]), off=addr - f[0],
                             ret=kind == "ret")
                elif f:
                    why = "word at -8 is not jal/jalr"
            elif kind == "data":
                r, nsites = self.data_recipe(addr, gp, prefer)
                why = "no code reference in a signed function (%d sites)" % nsites
                if r is None:
                    late.append(e)
                    continue
            elif kind == "imm":
                anchor = e[4] if len(e) > 4 else None
                fa = anchor if isinstance(anchor, int) else addr_of.get(anchor)
                r = self.imm_recipe(addr, fa) if fa else None
                why = "no anchor instruction"
            elif kind == "vu":
                r = dict(how="slot")
            if r is None:
                self.problems.append((name, why))
                continue
            r.update(kind=kind, addr=addr, user=user)
            if kind == "func" and len(e) > 4 and e[4] == "body":
                r["body"] = True
            self.recipes[name] = r
        for e in late:
            r = self.rel_data(e[1])
            if r is None:
                self.problems.append((e[0], "no code reference and no data neighbour"))
                continue
            r.update(kind="data", addr=e[1], user=e[3])
            self.recipes[e[0]] = r
        i = 0
        while i < len(self.auto):
            nm, fa = self.auto[i]
            i += 1
            if nm not in self.recipes:
                r = self.func_recipe(fa, allow_call=False)
                if r is None:
                    self.problems.append((nm, "anchor has no signature"))
                    continue
                r.update(kind="func", addr=fa, user="(anchor)")
                self.recipes[nm] = r
        for r in self.recipes.values():
            self.add_context(r)
            if r["kind"] == "func" and (r.get("user", "").startswith("grind") or r.get("body")):
                size = con.size_at.get(r["addr"], 0) // 4
                w = con.words(r["addr"], size) if size else None
                if w:
                    r["b"], r["bn"] = fnv64(w), size
        return self

    def add_context(self, r):
        """Hash of the code an anchored recipe decodes from (c, cs, cn), checked before use."""
        if "anchor" not in r or r["kind"] == "func":
            return
        fa = next(v["addr"] for n, v in self.recipes.items() if n == r["anchor"])
        size = self.con.size_at.get(fa, 0)
        if r["kind"] == "code":
            cs, ce = 0, min(r["off"] + 4, size)
        elif r["kind"] == "ret":
            cs, ce = max(0, r["off"] - 16), min(r["off"] + 8, size)
        else:
            lo_, hi_ = r["off"], r.get("off2", r["off"])
            cs, ce = max(0, lo_ - 8), min(hi_ + 12, size)
        if ce <= cs:
            return
        r["cs"], r["cn"] = cs, (ce - cs) // 4
        r["c"] = context_hash(self.con.words(fa, ce // 4), cs)


def decode_at(elf, r, anchors, gp, no_context=False):
    """(value, why) for one anchored non-func recipe in elf.

    no_context skips the context-hash gate; cross_match uses it for recipes
    whose anchor resolved only fuzzily (the surrounding code may have drifted
    while the anchor itself is sound)."""
    base = anchors.get(r.get("anchor"))
    if base is None:
        return None, "anchor %s unresolved" % r.get("anchor")
    if "c" in r and not no_context:
        w = elf.words(base, r["cs"] // 4 + r["cn"])
        if w is None or context_hash(w, r["cs"]) != r["c"]:
            return None, "context differs at %s+0x%x" % (r["anchor"], r["cs"])
    how = r["how"]
    if how == "rel":
        a = base + r["off"]
        if r.get("ret") and not is_call(elf.word(a - 8)):
            return None, "no jal before the return address"
        return a, None
    w1 = elf.word(base + r["off"])
    if w1 is None:
        return None, "outside code"
    if how == "imm":
        if (w1 >> 26) not in IMM_OPS:
            return None, "not an immediate op"
        return w1 & 0xFFFF, None
    if how == "gp":
        if gp is None or (w1 >> 21) & 31 != 28:
            return None, "not gp-based"
        return (gp + sx16(w1 & 0xFFFF)) & 0xFFFFFFFF, None
    w2 = elf.word(base + r["off2"])
    if w2 is None:
        return None, "outside code"
    if how == "abs":
        if w1 >> 26 != 0x0F or (w2 >> 21) & 31 != (w1 >> 16) & 31:
            return None, "lui pair broken"
        hi = (w1 & 0xFFFF) << 16
        v = (hi | (w2 & 0xFFFF)) if w2 >> 26 == 0x0D else hi + sx16(w2 & 0xFFFF)
        return v & 0xFFFFFFFF, None
    if how == "gpadd":
        if gp is None or (w1 >> 21) & 31 != 28 or (w2 >> 21) & 31 != (w1 >> 16) & 31:
            return None, "gp base pair broken"
        return (gp + sx16(w1 & 0xFFFF) + sx16(w2 & 0xFFFF)) & 0xFFFFFFFF, None
    return None, "unsupported %s" % how


def scan(elf, recipes):
    """name -> [hits] for every sig/raw func recipe (weak-key filter, then full hash)."""
    want = {}
    for n, r in recipes.items():
        if r["kind"] == "func" and r["how"] in ("sig", "raw"):
            want.setdefault(r["k"], []).append(n)
    hits = {n: [] for ns in want.values() for n in ns}
    for key, poss in elf.weak_index().items():
        names = want.get(fnv64(list(key)))
        for n in names or ():
            r = recipes[n]
            for a in poss:
                w = elf.words(a, r["n"])
                if w is not None and fnv64(w if r["how"] == "raw" else mask_v2(w)) == r["h"]:
                    hits[n].append(a)
    return hits


def resolve(elf, recipes, body=True):
    """name -> (value or None, how, why), in profile.cpp's order; body=False skips the body gate."""
    out = {}
    for n, h in scan(elf, recipes).items():
        out[n] = (h[0], recipes[n]["how"], None) if len(h) == 1 else \
            (None, recipes[n]["how"], "%d hits" % len(h))
    anchors = {n: v[0] for n, v in out.items() if v[0] is not None}
    for n, r in recipes.items():
        if r["kind"] == "func" and r["how"] == "call":
            base = anchors.get(r["anchor"])
            w = elf.word(base + r["off"]) if base is not None else None
            if w is None or (w >> 26) not in (2, 3):
                out[n] = (None, "call", "anchor %s unresolved or no jump" % r["anchor"])
            else:
                out[n] = (jump_target(base + r["off"], w), "call", None)
                anchors[n] = out[n][0]
    gp = None
    if "_gp" in recipes:
        gp, why = decode_at(elf, recipes["_gp"], anchors, None)
        out["_gp"] = (gp, recipes["_gp"]["how"], why)
    for n, r in recipes.items():
        if r["kind"] == "func" or n == "_gp" or "base" in r:
            continue
        if r["how"] == "slot":
            out[n] = (r["addr"], "slot", None)
            continue
        v, why = decode_at(elf, r, anchors, gp)
        out[n] = (v, r["how"], why)
    for n, r in recipes.items():
        if "base" in r:
            b = out.get(r["base"], (None,))[0]
            out[n] = (None if b is None else b + r["off"], "rel", None if b is not None else "base unresolved")
    for n, r in recipes.items():
        v = out[n][0]
        if body and "b" in r and v is not None:
            w = elf.words(v, r["bn"])
            if w is None or fnv64(w) != r["b"]:
                out[n] = (None, out[n][1], "function body differs")
    return out


JSON_KEYS = ("kind", "how", "addr", "n", "k", "h", "b", "bn", "anchor", "off", "off2", "base", "ret",
             "span", "c", "cs", "cn")


def write_profile(recipes, out_path, elf_name):
    """profiles/<ELF>.json: one entry per line; names, offsets, addresses and hashes."""
    lines = []
    for name, r in recipes.items():
        e = {"name": name}
        for k in JSON_KEYS:
            v = r.get(k)
            if v is None or v is False:
                continue
            e[k] = "%016x" % v if k in ("k", "h", "b", "c") else (1 if v is True else v)
        lines.append("    " + json.dumps(e, separators=(", ", ": ")))
    head = '  "elf": "%s",\n  "format": 2,\n' % elf_name
    head += '  "generated_by": "tools/sigdb.py profile (names, offsets, addresses, 64-bit hashes)",\n'
    with open(out_path, "w") as fh:
        fh.write("{\n" + head + '  "entries": [\n' + ",\n".join(lines) + "\n  ]\n}\n")


def load_recipes(path):
    with open(path) as fh:
        doc = json.load(fh)
    out = {}
    for e in doc["entries"]:
        r = dict(e)
        for k in ("k", "h", "b", "c"):
            if k in r:
                r[k] = int(r[k], 16)
        out[r.pop("name")] = r
    return out


def _pairs(elf, lo, hi):
    """(lui addr, low addr, value) for register-tracked lui pairs in [lo, hi)."""
    out = []
    for vaddr, words in elf.segs:
        base = {}
        for i, w in enumerate(words):
            a = vaddr + 4 * i
            if not lo <= a < hi:
                continue
            op, rs, rt = w >> 26, (w >> 21) & 31, (w >> 16) & 31
            if op == 0x0F:
                base[rt] = (a, (w & 0xFFFF) << 16)
                continue
            if op in LOW_OPS and rs in base:
                la, hv = base[rs]
                imm = w & 0xFFFF
                out.append((la, a, ((hv | imm) if op == 0x0D else hv + sx16(imm)) & 0xFFFFFFFF, op))
            if op in WRITES_RT:
                base.pop(rt, None)
            elif op == 0:
                base.pop((w >> 11) & 31, None)
            if op == 0 and w & 63 == 8:
                base.clear()
    return out


def _patch_pairs(words_of, pairs, fmap):
    """Rewrite lui/low pairs whose value fmap moves; returns the count left unpatched."""
    bad = 0
    hi_new = {}
    for la, a, v, op in pairs:
        nv = fmap(v)
        if nv == v:
            continue
        if la not in hi_new:
            hi_new[la] = (nv >> 16) if op == 0x0D else ((nv + 0x8000) >> 16) & 0xFFFF
        h = hi_new[la]
        lo = nv - (h << 16)
        if op == 0x0D and 0 <= lo <= 0xFFFF or op != 0x0D and -0x8000 <= lo <= 0x7FFF:
            words_of[la] = (words_of[la] & 0xFFFF0000) | h
            words_of[a] = (words_of[a] & 0xFFFF0000) | (lo & 0xFFFF)
        else:
            bad += 1
    return bad


def synth(con, mode, seed=1):
    """A transformed copy of con's code (shift | datashift | gpoff | relink) and its address map."""
    import random
    (vaddr, words), rest = con.segs[0], con.segs[1:]
    end = vaddr + 4 * len(words)
    cur = {vaddr + 4 * i: w for i, w in enumerate(words)}
    pairs = _pairs(con, vaddr, end)
    delta, fmap, newbase = 0, (lambda x: x), vaddr
    if mode == "shift":
        delta = 0x1000
        fmap = lambda x: x + delta if vaddr <= x < end else x  # noqa: E731
        newbase = vaddr + delta
    elif mode == "datashift":
        fmap = lambda x: x + 0x10000 if end <= x < 0x1000000 else x  # noqa: E731
    elif mode == "relink":
        starts = [a for a in con._starts if vaddr <= a < end]
        blocks, prev = [], None
        for a in starts:
            if prev is not None and a < prev:
                continue
            blocks.append(a)
            prev = a + con.size_at[a]
        first = blocks[0]
        bounds = blocks + [end]
        spans = [(bounds[i], bounds[i + 1]) for i in range(len(blocks))]
        order = spans[:]
        random.Random(seed).shuffle(order)
        new_of, p = {}, first
        for s, e in order:
            new_of[s] = p
            p += e - s
        import bisect as _b

        def fmap(x):
            if not first <= x < end:
                return x
            s = blocks[_b.bisect_right(blocks, x) - 1]
            return new_of[s] + (x - s)
    moved = {}
    for a, w in cur.items():
        na = fmap(a) if mode in ("shift", "relink") else a
        op = w >> 26
        if op in (2, 3):
            t = jump_target(a, w)
            if vaddr <= t < end and mode in ("shift", "relink"):
                t = fmap(t)
            w = (w & 0xFC000000) | ((t >> 2) & 0x03FFFFFF)
        if mode == "gpoff" and op in IMM_OPS and (w >> 21) & 31 == 28:
            w = (w & 0xFFFF0000) | ((w - 0x10) & 0xFFFF)
        moved[na] = w
    words_of = moved
    remap = {}
    if mode in ("shift", "relink"):
        remap = {fmap(la): la for la, _a, _v, _o in pairs}
        pairs = [(fmap(la), fmap(a), v, op) for la, a, v, op in pairs]
    bad = _patch_pairs(words_of, pairs, fmap)
    if mode == "gpoff":
        gp_lui = next((la for la, a, v, op in pairs if v == S.read_symbol(con.blob, "_gp")), None)
        if gp_lui is not None:
            a2 = next(a for la, a, v, op in pairs if la == gp_lui)
            words_of[a2] = (words_of[a2] & 0xFFFF0000) | ((words_of[a2] + 0x10) & 0xFFFF)
    lo = min(words_of)
    arr = [words_of.get(lo + 4 * i, 0) for i in range((max(words_of) - lo) // 4 + 1)]
    segs = [(newbase if mode == "shift" else lo, struct.pack("<%dI" % len(arr), *arr))]
    for v, ws in rest:
        ws = [(w & 0xFC000000) | ((fmap(jump_target(v + 4 * i, w)) >> 2) & 0x03FFFFFF)
              if (w >> 26) in (2, 3) else w for i, w in enumerate(ws)]
        segs.append((v, struct.pack("<%dI" % len(ws), *ws)))
    elf = Elf(con.path, segs=segs)
    gpmap = {"gpoff": 0x10, "datashift": 0x10000}.get(mode, 0)
    return elf, fmap, bad, gpmap


def expected(recipes, fmap, gpmap):
    """Where each entry should land in a synth() image."""
    out = {}
    for n, r in recipes.items():
        a = r["addr"]
        if r["kind"] in ("func", "code", "ret"):
            out[n] = fmap(a)
        elif r["kind"] == "data":
            out[n] = fmap(a)
            if gpmap == 0x10 and n == "_gp":
                out[n] = a + 0x10
        else:
            out[n] = a
    return out


# ---------------------------------------------------------------------------
# Item 39o: cross-build fuzzy matching. The exact layer (resolve above) needs
# a mask_v2-identical window; across engine builds struct strides and stack
# offsets drift, so the window misses even when the function is unchanged in
# every other respect. The fuzzy layer matches unresolved func recipes by
# loose word comparison plus two anchors that survive recompilation: string
# references the body materialises, and call-graph edges to functions already
# resolved in this build (exact or an earlier fuzzy round). A candidate is
# accepted only when it is the strict best, has zero call-graph mismatches,
# stays within the structural-drift budget (2 + window/20 words), and scores
# at least FUZZY_MIN_SCORE. Rounds repeat so a newly resolved
# func becomes an anchor for the anchored (data/code/ret) recipes, which are
# re-decoded from the enlarged anchor set each round.
# ---------------------------------------------------------------------------

FUZZY_MIN_SCORE = 16      # ~ one string anchor plus a few words, or 3+ call edges
FUZZY_IMM_DRIFT = 0x80    # largest stack/struct offset drift still counted as a match
FUZZY_CMP_WORDS = 160     # word-by-word comparison window


def _string_ranges(elf):
    r = S.read_data_ranges(elf.blob)
    if r:
        return r
    return [(v, v + 4 * len(ws), b"".join(struct.pack("<I", w) for w in ws))
            for v, ws in elf.segs]


def abs_strings(elf, ranges, words):
    """Strings the word list materialises via lui/ori|addiu absolute pairs."""
    out = set()
    for i in range(len(words) - 1):
        val, _why = S.decode_data(words[i], words[i + 1], "abs", 0)
        if val is None:
            continue
        st = S.string_at(ranges, val)
        if st:
            out.add(st)
    return out


def func_facts(con, recipes):
    """name -> body words, jal sites and string refs for every func recipe.

    Also returns (facts, callers): callers maps a CoN func address to
    [(caller recipe name, site offset)] from every other recipe body's j/jal
    sites - the caller-side half of the call-graph anchor."""
    ranges = _string_ranges(con)
    facts = {}
    for n, r in recipes.items():
        if r["kind"] != "func":
            continue
        a = r["addr"]
        size = con.size_at.get(a, 0)
        nw = max(1, min(size // 4 if size else 64, 8192))
        words = con.words(a, nw) or []
        if not words:
            continue
        callees = {}
        for i, w in enumerate(words):
            if (w >> 26) == 3:
                callees[4 * i] = jump_target(a + 4 * i, w)
        facts[n] = dict(addr=a, size=size, words=words, callees=callees,
                        strs=abs_strings(con, ranges, words))
    callers = {}
    for n, f in facts.items():
        for off, t in f["callees"].items():
            if t != f["addr"]:
                callers.setdefault(t, []).append((n, off))
    return facts, callers


def fuzzy_candidate_bases(elf, con, fact, loose_after=0):
    """Body-base addresses where this func's distinctive windows land.

    Key windows are the 4-word weak patterns of the body that are rarest in
    CoN itself (prologues are everywhere, so they sort last). `loose_after`
    allows keys seen up to that many times in CoN once the strict pass finds
    nothing.
    """
    ci = con.weak_index()
    keyed = []
    seen = set()
    ws = fact["words"]
    for i in range(max(1, len(ws) - 3)):
        key = tuple(weak(w) for w in ws[i:i + 4])
        if key in seen:
            continue
        seen.add(key)
        keyed.append((len(ci.get(key, ())), i, key))
    keyed.sort()
    ti = elf.weak_index()
    bases = set()
    for cap in (8, 64):
        for _cnt, i, key in keyed:
            if _cnt > cap:
                break
            for p in ti.get(key, ()):
                bases.add(p - 4 * i)
        if bases:
            break
    return bases


def score_fuzzy(fact, elf, base, ranges_t, res_addr, callers_of=None, val=None):
    """(score, struct_mism, call_mism, n_str_shared) of one candidate base.

    struct_mism counts word-level disagreements (register/scheduling drift
    between builds); call_mism counts jal sites landing on a resolved
    function other than the CoN callee's resolution. Caller-side anchors: a
    resolved recipe caller whose CoN body calls this func should jal to the
    candidate at the same site offset (+3 each; a different resolved target
    there is a mismatch). res_addr maps CoN func addresses resolved in this
    build to their target addresses; val maps recipe names to values."""
    size_words = max(1, min(fact["size"] // 4 if fact["size"] else len(fact["words"]),
                            FUZZY_CMP_WORDS))
    tw = elf.words(base, size_words)
    if tw is None:
        return None
    score = smism = cmism = 0
    ws = fact["words"]
    n = min(len(ws), len(tw))
    for j in range(n):
        a, b = ws[j], tw[j]
        if a == b:
            score += 2
            continue
        oa, ob = a >> 26, b >> 26
        if oa != ob or oa == 0:
            smism += 1
            continue
        if oa in (2, 3):
            continue                      # jump: scored through the callee anchors
        if oa == 0x0F:
            continue                      # lui imm: an absolute address, moves per build
        if oa in IMM_OPS:
            if ((a >> 21) & 31) == ((b >> 21) & 31) and ((a >> 16) & 31) == ((b >> 16) & 31):
                if abs(sx16(a & 0xFFFF) - sx16(b & 0xFFFF)) <= FUZZY_IMM_DRIFT:
                    score += 1            # re-derived stack/struct offset
                else:
                    smism += 1
            else:
                smism += 1
            continue
        smism += 1
    for off, t in fact["callees"].items():
        ta = res_addr.get(t)
        if ta is None or off // 4 >= len(tw):
            continue
        w = tw[off // 4]
        if (w >> 26) != 3:
            continue
        t2 = jump_target(base + off, w)
        if t2 == ta:
            score += 3
        else:
            # The CoN callee is resolved here; a different target at this site
            # contradicts the call graph whether or not that target is known.
            cmism += 1
    n_str = 0
    if len(fact["strs"]) >= 2:
        full = elf.words(base, max(1, min(fact["size"] // 4 if fact["size"] else 256, 4096))) or []
        n_str = len(fact["strs"] & abs_strings(elf, ranges_t, full))
        score += 4 * min(n_str, 5)
    if callers_of and val:
        for cname, coff in callers_of.get(fact["addr"], ()):
            cv = val.get(cname)
            if cv is None or coff // 4 >= len(tw):
                continue
            w = elf.word(cv + coff)
            if w is None or (w >> 26) != 3:
                continue
            t2 = jump_target(cv + coff, w)
            if t2 == base:
                score += 3
            else:
                cmism += 1
    return score, smism, cmism, n_str


def _redecode_anchored(elf, recipes, anchors, gp, no_context=False):
    """Anchored non-func recipes and rel entries against the current anchors."""
    out = {}
    for n, r in recipes.items():
        if r["kind"] == "func" or n == "_gp" or "base" in r or r["how"] == "slot":
            continue
        v, why = decode_at(elf, r, anchors, gp, no_context=no_context)
        out[n] = (v, why)
    for n, r in recipes.items():
        if "base" not in r:
            continue
        b = anchors.get(r["base"])
        out[n] = ((b + r["off"]) if b is not None else None,
                  None if b is not None else "base unresolved")
    return out


def cross_match(elf, recipes, con=None, min_score=FUZZY_MIN_SCORE, max_rounds=8):
    """name -> (value, status, why) with status in exact|fuzzy|refused|wrong.

    `wrong` is set by the closing call-graph consistency pass: a resolved func
    whose jal sites disagree with the resolved callees of its CoN body. Those
    are refused and removed from the resolved set.
    """
    con = con or Elf(CON)
    ranges_t = _string_ranges(elf)
    facts, callers_of = func_facts(con, recipes)
    base = resolve(elf, recipes, body=False)
    val = {n: base[n][0] for n in recipes}
    status = {n: ("exact" if base[n][0] is not None else "refused") for n in recipes}
    why = {n: base[n][2] or "" for n in recipes}
    gp = None
    if "_gp" in recipes and val.get("_gp") is None:
        gp, gwhy = decode_at(elf, recipes["_gp"], {}, None)
        if gp is not None:
            val["_gp"], status["_gp"], why["_gp"] = gp, "exact", ""
    for _round in range(max_rounds):
        anchors = {n: val[n] for n in recipes if val[n] is not None}
        res_addr = {recipes[n]["addr"]: val[n] for n in recipes
                    if recipes[n]["kind"] == "func" and val[n] is not None}
        pending = [n for n, f in facts.items() if val.get(n) is None]
        scored = []
        for n in pending:
            fact = facts[n]
            cands = []
            for b in sorted(fuzzy_candidate_bases(elf, con, fact)):
                s = score_fuzzy(fact, elf, b, ranges_t, res_addr, callers_of, val)
                if s is not None:
                    cands.append((s[0], -s[1] - 100 * s[2], b, s))
            if not cands:
                continue
            cands.sort(reverse=True)
            scored.append((n, cands[0], cands[1] if len(cands) > 1 else None))
        gained = 0
        for n, best, second in scored:
            score, _neg, b, (sc, smism, cmism, _nstr) = best
            budget = 2 + min(len(facts[n]["words"]), FUZZY_CMP_WORDS) // 20
            if cmism or sc < min_score or smism > budget:
                why[n] = "no unique consistent candidate"
                continue
            if second is not None and second[0] >= score:
                # Tie-break on the anchors that survive recompilation: shared
                # strings first, then fewer structural mismatches.
                if second[0] == score and best[3][3] > second[3][3] and best[3][1] <= second[3][1]:
                    pass
                else:
                    why[n] = "ambiguous (%d vs %d)" % (score, second[0])
                    continue
            val[n], status[n] = b, "fuzzy"
            why[n] = "score %d smism %d" % (sc, smism)
            gained += 1
        if not gained:
            break
        anchors = {n: val[n] for n in recipes if val[n] is not None}
        red = _redecode_anchored(elf, recipes, anchors, gp)
        loose = {n for n in recipes if status.get(n) == "fuzzy"}
        relaxed = set()
        if any(recipes[n].get("anchor") in loose for n in recipes
               if recipes[n].get("kind") != "func"):
            red2 = _redecode_anchored(elf, recipes, anchors, gp, no_context=True)
            for n in red:
                if red[n][0] is None and red2[n][0] is not None:
                    red[n] = (red2[n][0], None)
                    relaxed.add(n)
        for n, (v, _rwhy) in red.items():
            if v is not None and val.get(n) is None:
                r = recipes[n]
                val[n], status[n] = v, "fuzzy"
                anc = r.get("anchor") or r.get("base") or "?"
                why[n] = "context relaxed, anchor %s" % anc if n in relaxed \
                    else "anchor %s" % anc
    # Closing check (window-scoped, like _xcheck): inside the matched window a
    # jal to a resolved CoN callee must land on that callee's resolution. A
    # disagreement means the match is at the wrong function: refuse it.
    by_con_addr = {rr["addr"]: m for m, rr in recipes.items() if rr["kind"] == "func"}
    wrong = []
    for n in recipes:
        r = recipes[n]
        if r["kind"] != "func" or val.get(n) is None or status[n] not in ("exact", "fuzzy"):
            continue
        fact = facts.get(n)
        if not fact:
            continue
        nw = r["n"] if status[n] == "exact" and r.get("n") else \
            max(1, min(fact["size"] // 4 if fact["size"] else 64, FUZZY_CMP_WORDS))
        tw = elf.words(val[n], nw) or []
        for off, t in fact["callees"].items():
            g = by_con_addr.get(t)
            if g is None or val.get(g) is None or off // 4 >= len(tw):
                continue
            w = tw[off // 4]
            if (w >> 26) != 3:
                continue
            if jump_target(val[n] + off, w) != val[g]:
                wrong.append(n)
                break
    for n in wrong:
        status[n], why[n] = "wrong", "call-graph disagreement"
        val[n] = None
    return val, status, why
