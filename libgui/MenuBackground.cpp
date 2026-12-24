#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <sys/stat.h>
#include <gccore.h>
#include <ogc/lwp_watchdog.h>
#include "MenuBackground.h"
#include "../menu/FF7Menu.h"
#include "../main/wii64config.h"
extern "C" {
#include "../fileBrowser/fileBrowser.h"
#include "../fileBrowser/fileBrowser-DVD.h"
#include "../fileBrowser/fileBrowser-libfat.h"
#include "../fileBrowser/gc_dvd.h"
#ifdef FF7_DIAG
#include "../main/ff7_diag.h"
#endif
}

#ifdef FF7_DIAG
#define MBG_LOG(...) ff7_diag_printf(__VA_ARGS__)
#else
#define MBG_LOG(...) do{}while(0)
#endif

namespace menu {

enum { HOLD_MS = 7000, FADE_MS = 1750, PRELOAD_MS = 1000, CHUNK = 64*1024, DIM_ALPHA = 0, DIM_FULL = 22 };

// Per-background framing (numbers only). Index = file number 1..10.
// scale: enlargement of the 640x480 picture; shiftL: pixels the picture moves LEFT (0..640*(scale-1));
// vy: vertical position inside the enlarged picture, 0 = top edge aligned, 1 = bottom edge aligned.
// Values are clamped so the enlarged picture always covers the whole screen (no borders).
struct Framing { float scale, shiftL, vy; };
static const Framing kFrame[11] = {
	{1.00f,   0, 0.5f},                 // unused
	{1.20f, 120, 0.5f},                 // 01 Cloud (subject on the right)
	{1.00f,   0, 0.5f},                 // 02
	{1.00f,   0, 0.5f},                 // 03 Barrett (reframed in art rgb565-reframe-v003)
	{1.00f,   0, 0.5f},                 // 04
	{1.10f,  40, 0.5f},                 // 05 Tifa
	{1.00f,   0, 0.5f},                 // 06 Cid (reframed in art rgb565-reframe-v003; was 1.20 bottom)
	{1.00f,   0, 0.5f},                 // 07
	{1.00f,   0, 0.5f},                 // 08
	{1.00f,   0, 0.5f},                 // 09 Yuffie (reframed in art rgb565-reframe-v003)
	{1.00f,   0, 0.5f},                 // 10
};

static unsigned long long nowMs() { return ticks_to_millisecs(gettime()); }

static const char* kSdPaths[] = { "sd:/menubg/bg%02d.tpl", "sd:/wii64/menubg/bg%02d.tpl" };
static const char* kDvdNames[] = { "menubg_bg%02d.tpl", "menubg/bg%02d.tpl" };

static bool findSd(int n, char* out, size_t sz)
{
	for (unsigned i = 0; i < 2; i++) {
		snprintf(out, sz, kSdPaths[i], n);
		struct stat st;
		if (!stat(out, &st) && st.st_size > 0x40) return true;
	}
	return false;
}

static bool findDvd(int n, fileBrowser_file* f)
{
	char nm[64];
	for (unsigned i = 0; i < 2; i++) {
		snprintf(nm, sizeof(nm), kDvdNames[i], n);
		if (!fileBrowser_DVD_fstFind(nm, f) && f->size > 0x40) return true;
	}
	return false;
}

MenuBackground::MenuBackground()
	: scanned(false), active(false), count(0), curPos(0), state(0), stateT0(0),
	  sdTried(false), dvdTried(false), dvdOk(false), sdOk(false)
{
	memset(&cur, 0, sizeof(cur)); memset(&nxt, 0, sizeof(nxt));
}

bool MenuBackground::scan()
{
	count = 0;
	const char* src = "none";
	// SD first (cheap when no card), then the boot disc.
	if (!sdTried) {
		sdTried = true;
		fileBrowser_file sdf; memset(&sdf, 0, sizeof(sdf)); strcpy(sdf.name, "sd:/");
		sdOk = fileBrowser_libfat_init(&sdf) != 0;
	}
	char p[96];
	if (sdOk) {
		for (int n = 1; n <= 10; n++) if (findSd(n, p, sizeof(p))) avail[count++] = n;
		if (count) src = "sd";
	}
	if (!count && !dvdTried) {
		dvdTried = true;
		// Only touch the drive if the boot header looks like a real disc ID.
		if (ff7menu_dvd_ok()) dvdOk = true;
	}
	if (!count && dvdOk) {
		fileBrowser_file f;
		for (int n = 1; n <= 10; n++) if (findDvd(n, &f)) avail[count++] = n;
		if (count) src = "dvd";
	}
	MBG_LOG("menubg: scan found %d backgrounds (%s)", count, src);
	scanned = true;
	return count > 0;
}

void MenuBackground::freeSlot(Slot& s)
{
	if (s.fp) fclose(s.fp);
	if (s.mem) free(s.mem);
	memset(&s, 0, sizeof(s));
}

bool MenuBackground::beginLoad(Slot& s, int idx)
{
	freeSlot(s);
	s.idx = idx;
	s.t0 = nowMs();
	char p[96];
	u8 hdr[0x40];
	bool fromSd = false;
	u32 fileSize = 0;
	if (sdOk && findSd(idx, p, sizeof(p))) {
		s.fp = fopen(p, "rb");
		if (!s.fp || fread(hdr, 1, 0x40, s.fp) != 0x40) { freeSlot(s); return false; }
		struct stat st; stat(p, &st); fileSize = st.st_size;
		fromSd = true;
	} else {
		fileBrowser_file f;
		if (!dvdOk || !findDvd(idx, &f)) return false;
		if (DVD_Read(hdr, f.discoffset, 0x40) < 0) return false;
		s.dvdOff = f.discoffset; fileSize = f.size;
	}
	// TPL: magic, count, table offset @0x08; table entry = image hdr offset; tex header: h,w (u16), fmt (u32), data off (u32)
	u32 tbl = *(u32*)(hdr + 0x08);
	if (*(u32*)hdr != 0x0020AF30 || tbl + 4 > 0x40) { MBG_LOG("menubg: bad TPL %d", idx); freeSlot(s); return false; }
	u32 imgHdr = *(u32*)(hdr + tbl);
	if (imgHdr + 12 > 0x40) { MBG_LOG("menubg: bad TPL hdr %d", idx); freeSlot(s); return false; }
	u16 h = *(u16*)(hdr + imgHdr), w = *(u16*)(hdr + imgHdr + 2);
	s.fmt = *(u32*)(hdr + imgHdr + 4);
	s.dataOff = *(u32*)(hdr + imgHdr + 8);
	u8 fmt = s.fmt == 4 ? GX_TF_RGB565 : (s.fmt == 14 ? GX_TF_CMPR : 0xFF);
	u32 bytes = fmt == GX_TF_RGB565 ? (u32)w*h*2 : (fmt == GX_TF_CMPR ? (u32)w*h/2 : 0);
	if (fmt == 0xFF || w != 640 || h != 480 || s.dataOff + bytes > fileSize) {
		MBG_LOG("menubg: unsupported TPL %d fmt=%u %ux%u", idx, (unsigned)s.fmt, w, h);
		freeSlot(s); return false;
	}
	s.mem = memalign(32, (bytes + 31) & ~31);
	if (!s.mem) { MBG_LOG("menubg: out of memory for %d", idx); freeSlot(s); return false; }
	s.got = 0; s.size = bytes; // payload bytes
	if (fromSd) fseek(s.fp, s.dataOff, SEEK_SET); else s.dvdOff += s.dataOff;
	GX_InitTexObj(&s.obj, s.mem, w, h, fmt, GX_CLAMP, GX_CLAMP, GX_FALSE);
	GX_InitTexObjLOD(&s.obj, GX_LINEAR, GX_LINEAR, 0.0f, 0.0f, 0.0f, GX_FALSE, GX_FALSE, GX_ANISO_1);
	return true;
}

// Reads up to maxBytes; sets ready when complete. Returns false on I/O error.
bool MenuBackground::stepLoad(Slot& s, int maxBytes)
{
	unsigned want = s.size - s.got;
	if ((int)want > maxBytes) want = maxBytes;
	if (s.fp) {
		if (fread((u8*)s.mem + s.got, 1, want, s.fp) != want) return false;
	} else {
		if (DVD_Read((u8*)s.mem + s.got, s.dvdOff + s.got, want) < 0) return false;
	}
	s.got += want;
	if (s.got == s.size) {
		DCFlushRange(s.mem, (s.size + 31) & ~31);
		GX_InvalidateTexAll();
		if (s.fp) { fclose(s.fp); s.fp = NULL; }
		s.ready = true;
		MBG_LOG("menubg: loaded #%d fmt=%s %u KB in %llu ms", s.idx, s.fmt == 4 ? "RGB565" : "CMPR",
		        s.size >> 10, nowMs() - s.t0);
	}
	return true;
}

void MenuBackground::freeAll()
{
	unsigned kb = ((cur.mem ? cur.size : 0) + (nxt.mem ? nxt.size : 0)) >> 10;
	if (cur.mem || nxt.mem) MBG_LOG("menubg: freed %u KB", kb);
	freeSlot(cur); freeSlot(nxt);
	active = false; scanned = false; count = 0; state = 0;
	// Re-probe card/disc (media may have changed) on next menu entry.
	sdTried = dvdTried = false; sdOk = dvdOk = false;
}

void MenuBackground::drawTex(Graphics& gfx, Slot& s, int alpha)
{
	GX_LoadTexObj(&s.obj, GX_TEXMAP0);
	gfx.setTEV(GX_MODULATE);
	gfx.setColor((GXColor){255, 255, 255, (u8)alpha});
	gfx.enableBlending(alpha < 255);
	// Base geometry as the stock backdrop: 4:3 fills 640x480, widescreen fills the 848 wide logical area.
	int bx = screenMode ? -104 : 0, bw = screenMode ? 848 : 640, bh = 480;
	const Framing& f = kFrame[(s.idx >= 1 && s.idx <= 10) ? s.idx : 0];
	float sc = f.scale < 1.0f ? 1.0f : f.scale;
	int w = (int)(bw * sc + 0.5f), h = (int)(bh * sc + 0.5f);
	int sl = (int)f.shiftL; if (sl < 0) sl = 0; if (sl > w - bw) sl = w - bw;
	float vy = f.vy < 0 ? 0 : (f.vy > 1 ? 1 : f.vy);
	int up = (int)((h - bh) * vy + 0.5f);
	gfx.drawImage(0, bx - sl, -up, w, h, 0, 1, 0, 1);
}

bool MenuBackground::draw(Graphics& gfx)
{
	if (!scanned && !scan()) { active = false; return false; }
	if (!count) { active = false; return false; }
	unsigned long long t = nowMs();

	if (!cur.ready) {            // first image: load synchronously so the first frame has art
		if (!beginLoad(cur, avail[curPos])) { MBG_LOG("menubg: first load failed, disabling"); count = 0; active = false; return false; }
		while (!cur.ready) if (!stepLoad(cur, CHUNK)) { freeSlot(cur); count = 0; active = false; return false; }
		state = 0; stateT0 = nowMs(); t = stateT0;
	}
	active = true;

	int nextPos = (curPos + 1) % count;
	bool multi = count > 1;
	if (multi) {
		unsigned long long el = t - stateT0;
		if (state == 0) {
			// Spread the next load over frames during the hold, never during the fade.
			if (el >= PRELOAD_MS && !nxt.ready) {
				if (!nxt.mem && !beginLoad(nxt, avail[nextPos])) { multi = false; count = 1; }
				else if (nxt.mem && !stepLoad(nxt, CHUNK)) { freeSlot(nxt); multi = false; count = 1; }
			}
			if (multi && el >= HOLD_MS && nxt.ready) {
				state = 1; stateT0 = t; el = 0;
				MBG_LOG("menubg: fade start cur=#%d next=#%d emu_ms=%llu retrace=%u", avail[curPos], avail[nextPos], t, (unsigned)VIDEO_GetRetraceCount());
			}
		}
		if (state == 1 && el >= FADE_MS) {
			freeSlot(cur); cur = nxt; memset(&nxt, 0, sizeof(nxt));
			curPos = nextPos; state = 0; stateT0 = t;
			MBG_LOG("menubg: now showing #%d emu_ms=%llu retrace=%u", avail[curPos], nowMs(), (unsigned)VIDEO_GetRetraceCount());
		}
	}

	gfx.setDepth(0.0f);
	drawTex(gfx, cur, 255);
	if (state == 1) {
		unsigned long long el = t - stateT0;
		int a = (int)(el * 255 / FADE_MS); if (a > 255) a = 255;
		drawTex(gfx, nxt, a);
	}
	// Readability: subtle dark dimming over the whole picture, a bit more behind the menu area.
	gfx.setTEV(GX_PASSCLR);
	gfx.enableBlending(true);
	gfx.setColor((GXColor){0, 0, 0, DIM_FULL});
	if (screenMode) gfx.fillRect(-104, 0, 848, 480); else gfx.fillRect(0, 0, 640, 480);
	if (DIM_ALPHA) { gfx.setColor((GXColor){0, 0, 0, DIM_ALPHA}); gfx.fillRect(40, 50, 560, 380); }
	gfx.setTEV(GX_PASSCLR);
	return true;
}

} //namespace menu
