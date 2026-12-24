/* FF7Menu - see FF7Menu.h. GPL v2 (part of the Wii64/Cube64 derived emulator). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <math.h>
#include <malloc.h>
#include <dirent.h>
#include <sys/stat.h>
#include <gccore.h>
#include <ogc/lwp_watchdog.h>
#include "FF7Menu.h"
#include "MenuContext.h"
#include "../libgui/MenuBackground.h"
#include "../libgui/Gui.h"
#include "../libgui/InputManager.h"
#include "../libgui/MessageBox.h"
#include "../main/wii64config.h"
#include "../main/rom.h"
extern "C" {
#include "../fileBrowser/fileBrowser.h"
#include "../fileBrowser/fileBrowser-DVD.h"
#include "../fileBrowser/fileBrowser-libfat.h"
#include "../fileBrowser/gc_dvd.h"
#ifdef FF7_DIAG
#include "../main/ff7_diag.h"
#endif
}
#include "FF7Font.inc"

#ifdef FF7_DIAG
#define FM_LOG(...) ff7_diag_printf(__VA_ARGS__)
#else
#define FM_LOG(...) do{}while(0)
#endif

extern MenuContext* pMenuContext;
extern int loadROM(fileBrowser_file* rom);
extern void Func_PlayGame();
extern void Func_SetPlayGame();
extern "C" void control_info_init(void);
extern void handleConfigPair(char* kv);
extern char shutdown;

namespace menu {

static unsigned long long nowMs() { return ticks_to_millisecs(gettime()); }

bool ff7menu_dvd_ok()
{
	static int state = -1;   // -1 unknown, 0 none, 1 ok
	if (state < 0) state = (*(volatile u32*)0x80000000 != 0 && !init_dvd()) ? 1 : 0;
	return state == 1;
}

static const GXColor WHITE = {245, 245, 245, 255};
static const GXColor DIMTXT = {125, 135, 170, 255};
static const GXColor LABEL = {150, 215, 255, 255};
static const GXColor BLACK = {0, 0, 0, 255};

static float clamp01(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }
static float easeOut(float p) { p = clamp01(p); float q = 1 - p; return 1 - q*q*q; }
static GXColor mix(GXColor a, GXColor b, float t)
{
	GXColor c;
	c.r = (u8)(a.r + (b.r - a.r) * t); c.g = (u8)(a.g + (b.g - a.g) * t);
	c.b = (u8)(a.b + (b.b - a.b) * t); c.a = (u8)(a.a + (b.a - a.a) * t);
	return c;
}
// corners: 0 TL, 1 TR, 2 BR, 3 BL
static GXColor bilerp(const GXColor* c, float u, float v)
{
	return mix(mix(c[0], c[1], u), mix(c[3], c[2], u), v);
}
// horizontal inset of row k (0 = outermost) of a rounded corner with radius r
static int rowInset(int r, int k)
{
	if (r <= 0 || k >= r) return 0;
	float dy = r - k - 0.5f;
	float dx = sqrtf((float)r * r - dy * dy);
	int in = (int)floorf(r - dx + 0.5f);
	return in < 0 ? 0 : in;
}

// gradient strip: part [x0,x1) of row y (height hh) coloured from the window-wide corner colours
static void strip(Graphics& g, const GXColor* cc, int wx, int wy, int ww, int wh, int x0, int x1, int y, int hh)
{
	if (x1 <= x0 || hh <= 0) return;
	float u0 = (float)(x0 - wx) / ww, u1 = (float)(x1 - wx) / ww;
	float v0 = (float)(y - wy) / wh, v1 = (float)(y + hh - wy) / wh;
	GXColor q[4] = { bilerp(cc, u0, v0), bilerp(cc, u1, v0), bilerp(cc, u1, v1), bilerp(cc, u0, v1) };
	g.setColor(q);
	g.fillRect(x0, y, x1 - x0, hh);
}

// Filled rounded shape [x,y,w,h], gradient from window-relative corner colours cc over rect (wx,wy,ww,wh)
static void roundedFill(Graphics& g, const GXColor* cc, int wx, int wy, int ww, int wh, int x, int y, int w, int h, int r)
{
	if (r * 2 > h) r = h / 2;
	for (int k = 0; k < r; k++) {
		int in = rowInset(r, k);
		strip(g, cc, wx, wy, ww, wh, x + in, x + w - in, y + k, 1);
		strip(g, cc, wx, wy, ww, wh, x + in, x + w - in, y + h - 1 - k, 1);
	}
	strip(g, cc, wx, wy, ww, wh, x, x + w, y + r, h - 2 * r);
}

// Ring of thickness t between the rounded rect and its inset
static void roundedRing(Graphics& g, const GXColor* cc, int x, int y, int w, int h, int r, int t)
{
	int ri = r - t; if (ri < 0) ri = 0;
	for (int pass = 0; pass < 2; pass++) {
		for (int k = 0; k < r; k++) {
			int row = pass ? y + h - 1 - k : y + k;
			int ox = rowInset(r, k);
			if (k < t) { strip(g, cc, x, y, w, h, x + ox, x + w - ox, row, 1); continue; }
			int ix = t + rowInset(ri, k - t);
			strip(g, cc, x, y, w, h, x + ox, x + ix, row, 1);
			strip(g, cc, x, y, w, h, x + w - ix, x + w - ox, row, 1);
		}
	}
	strip(g, cc, x, y, w, h, x, x + t, y + r, h - 2 * r);
	strip(g, cc, x, y, w, h, x + w - t, x + w, y + r, h - 2 * r);
}

FF7Menu::FF7Menu()
	: mode(MODE_MAIN), scanned(false), sdOk(false), dvdOk(false), thumbsLoaded(false), fontReady(false),
	  sel(0), cmdSel(0), top(0), inCmd(false), t0(0), lastT(0), shakeT0(0), screenT0(0), holdT0(0), lastRepeat(0),
	  shakeSlot(-1), pendingLaunch(-1), launchFrames(0), frameNo(0), busy(false), memLogged(false),
	  prevA(false), prevB(false), prevU(false), prevD(false), prevL(false), prevR(false),
	  handX(0), handY(0), handInit(false), errT0(0), msgT0(0), msgUp(false)
{
	memset(slots, 0, sizeof(slots));
	errMsg[0] = 0;
}

void FF7Menu::logMem(const char* tag)
{
#ifdef FF7_DIAG
	struct mallinfo mi = mallinfo();
	unsigned arena = SYS_GetArena1Size();
	FM_LOG("ff7menu: mem %s: heap in use %u KB, heap free %u KB, arena1 unclaimed %u KB => ~%u KB free of 24 MB",
	       tag, (unsigned)mi.uordblks >> 10, (unsigned)mi.fordblks >> 10, arena >> 10,
	       ((unsigned)mi.fordblks + arena) >> 10);
#else
	(void)tag;
#endif
}

void FF7Menu::openedNow() { screenT0 = nowMs(); }

// ---------------------------------------------------------------- scanning

static const char* kExts[] = { "z64", "n64", "v64" };
static const char* kSdDirs[] = { "sd:/ff7-gc/roms/", "sd:/ff7-gc/" };
static const char* kDiscDirs[] = { "ff7/", "ff7/roms/", "" };

static bool isRomName(const char* n)
{
	size_t l = strlen(n);
	if (l < 5) return false;
	for (int i = 0; i < 3; i++) if (n[l - 4] == '.' && !strcasecmp(n + l - 3, kExts[i])) return true;
	return false;
}

void FF7Menu::scan()
{
	scanned = true;
	memset(slots, 0, sizeof(slots));
	if (!sdOk) {
		fileBrowser_file sdf; memset(&sdf, 0, sizeof(sdf)); strcpy(sdf.name, "sd:/");
		sdOk = fileBrowser_libfat_init(&sdf) != 0;
	}
	dvdOk = ff7menu_dvd_ok();
	int found = 0;
	for (int i = 0; i < MAX_SLOTS; i++) {
		Slot& s = slots[i];
		char p[96]; struct stat st;
		if (sdOk) {
			for (unsigned d = 0; d < 2 && !s.present; d++)
				for (unsigned e = 0; e < 3 && !s.present; e++) {
					snprintf(p, sizeof(p), "%spart%d.%s", kSdDirs[d], i + 1, kExts[e]);
					if (!stat(p, &st) && st.st_size > 0x1000) {
						s.present = true; s.src = 1; s.size = st.st_size; strcpy(s.path, p);
					}
				}
		}
		if (!s.present && dvdOk) {
			fileBrowser_file f;
			for (unsigned d = 0; d < 3 && !s.present; d++)
				for (unsigned e = 0; e < 3 && !s.present; e++) {
					snprintf(p, sizeof(p), "%spart%d.%s", kDiscDirs[d], i + 1, kExts[e]);
					if (!fileBrowser_DVD_fstFind(p, &f) && f.size > 0x1000) {
						s.present = true; s.src = 0; s.size = f.size; strcpy(s.path, p);
					}
				}
		}
		if (s.present) found++;
	}
	if (!found) {
		// One ROM under some other name goes into Part 1 (SD first, then disc).
		Slot& s = slots[0];
		if (sdOk) {
			for (unsigned d = 0; d < 2 && !s.present; d++) {
				DIR* dir = opendir(kSdDirs[d]);
				if (!dir) continue;
				while (struct dirent* de = readdir(dir)) {
					char p[96]; struct stat st;
					if (!isRomName(de->d_name)) continue;
					snprintf(p, sizeof(p), "%s%s", kSdDirs[d], de->d_name);
					if (!stat(p, &st) && st.st_size > 0x1000) {
						s.present = true; s.src = 1; s.size = st.st_size; strncpy(s.path, p, sizeof(s.path) - 1); break;
					}
				}
				closedir(dir);
			}
		}
		if (!s.present && dvdOk) {
			fileBrowser_file f;
			if (!fileBrowser_DVD_fstFirstRom(&f) && f.size > 0x1000) {
				s.present = true; s.src = 0; s.size = f.size; strncpy(s.path, f.name, sizeof(s.path) - 1);
			}
		}
		if (s.present) found = 1;
	}
	readNames();
	applyDiscSettings();
	FM_LOG("ff7menu: scan sd=%d dvd=%d found=%d", sdOk, dvdOk, found);
	for (int i = 0; i < MAX_SLOTS; i++)
		if (slots[i].present) FM_LOG("ff7menu:   part %d: %s(%s) '%s'", i + 1, slots[i].path, slots[i].src ? "sd" : "disc", slots[i].title);
	sel = 0; top = 0;
	for (int i = 0; i < MAX_SLOTS; i++) if (slots[i].present) { sel = i; break; }
	if (sel >= VISIBLE_ROWS) top = sel - VISIBLE_ROWS + 1;
}

// Optional disc-borne settings (ff7/settings.cfg, same "Key = value" lines as sd:/wii64/settings.cfg),
// applied once on top of the defaults/SD file. Lets a port disc ship e.g. "Core = 2" (pure interpreter).
void FF7Menu::applyDiscSettings()
{
	static bool done = false;
	if (done || !dvdOk) return;
	done = true;
	static char buf[512];
	if (fileBrowser_DVD_fstReadText("ff7/settings.cfg", buf, sizeof(buf)) < 0) return;
	int n = 0;
	for (char* line = strtok(buf, "\r\n"); line; line = strtok(NULL, "\r\n")) {
		if (line[0] == '#' || !strpbrk(line, " \t:=")) continue;
		handleConfigPair(line); n++;
	}
	FM_LOG("ff7menu: applied %d setting(s) from disc ff7/settings.cfg", n);
}

void FF7Menu::readNames()
{
	static char buf[1024];
	buf[0] = 0;
	static const char* discNames[] = { "ff7/parts.txt", "ff7/menu.cfg", "parts.txt", "menu.cfg" };
	static const char* sdNames[] = { "sd:/ff7-gc/parts.txt", "sd:/ff7-gc/menu.cfg", "sd:/ff7-gc/roms/parts.txt" };
	bool got = false;
	if (sdOk) {
		for (unsigned i = 0; i < 3 && !got; i++) {
			FILE* f = fopen(sdNames[i], "rb");
			if (!f) continue;
			size_t n = fread(buf, 1, sizeof(buf) - 1, f); fclose(f); buf[n] = 0; got = true;
		}
	}
	if (!got && dvdOk)
		for (unsigned i = 0; i < 4 && !got; i++)
			if (fileBrowser_DVD_fstReadText(discNames[i], buf, sizeof(buf)) >= 0) got = true;
	if (!got) return;
	for (char* line = strtok(buf, "\r\n"); line; line = strtok(NULL, "\r\n")) {
		if (line[0] == '#') continue;
		char* eq = strchr(line, '=');
		if (!eq) continue;
		*eq = 0;
		const char* k = line; if (!strncasecmp(k, "part", 4)) k += 4;
		int n = atoi(k);
		if (n < 1 || n > MAX_SLOTS) continue;
		char* v = eq + 1; while (*v == ' ') v++;
		size_t l = strlen(v); while (l && (v[l - 1] == ' ' || v[l - 1] == '\t')) v[--l] = 0;
		strncpy(slots[n - 1].title, v, sizeof(slots[0].title) - 1);
	}
}

bool FF7Menu::loadThumb(int i)
{
	Slot& s = slots[i];
	static const char* sdFmt[] = { "sd:/ff7-gc/ff7menu_th%02d.tpl", "sd:/menubg/ff7menu_th%02d.tpl" };
	static const char* dvdFmt[] = { "ff7menu_th%02d.tpl", "ff7/ff7menu_th%02d.tpl" };
	char p[96];
	u8* data = NULL; unsigned len = 0;
	if (sdOk) {
		for (unsigned k = 0; k < 2 && !data; k++) {
			snprintf(p, sizeof(p), sdFmt[k], i + 1);
			struct stat st;
			if (stat(p, &st) || st.st_size < 0x80 || st.st_size > 0x20000) continue;
			FILE* f = fopen(p, "rb");
			if (!f) continue;
			data = (u8*)memalign(32, (st.st_size + 31) & ~31);
			if (data && fread(data, 1, st.st_size, f) == (size_t)st.st_size) len = st.st_size; else { free(data); data = NULL; }
			fclose(f);
		}
	}
	if (!data && dvdOk) {
		fileBrowser_file f;
		for (unsigned k = 0; k < 2 && !data; k++) {
			snprintf(p, sizeof(p), dvdFmt[k], i + 1);
			if (fileBrowser_DVD_fstFind(p, &f) || f.size < 0x80 || f.size > 0x20000) continue;
			data = (u8*)memalign(32, (f.size + 31) & ~31);
			if (data && DVD_Read(data, f.discoffset, f.size) >= 0) len = f.size; else { free(data); data = NULL; }
		}
	}
	if (!data) return false;
	// TPL: magic, count, table off; image hdr: h,w,fmt,dataoff
	bool ok = false;
	if (*(u32*)data == 0x0020AF30 && len > 0x40) {
		u32 tbl = *(u32*)(data + 8);
		u32 ih = *(u32*)(data + tbl);
		if (ih + 12 <= len) {
			u16 h = *(u16*)(data + ih), w = *(u16*)(data + ih + 2);
			u32 fmt = *(u32*)(data + ih + 4), off = *(u32*)(data + ih + 8);
			if (fmt == 4 && w >= 8 && h >= 8 && w <= 128 && h <= 128 && off + (u32)w * h * 2 <= len) {
				s.thumbMem = memalign(32, (w * h * 2 + 31) & ~31);
				if (s.thumbMem) {
					memcpy(s.thumbMem, data + off, w * h * 2);
					DCFlushRange(s.thumbMem, (w * h * 2 + 31) & ~31);
					GX_InitTexObj(&s.thumb, s.thumbMem, w, h, GX_TF_RGB565, GX_CLAMP, GX_CLAMP, GX_FALSE);
					GX_InitTexObjLOD(&s.thumb, GX_LINEAR, GX_LINEAR, 0.0f, 0.0f, 0.0f, GX_FALSE, GX_FALSE, GX_ANISO_1);
					ok = true;
				}
			}
		}
	}
	free(data);
	return ok;
}

void FF7Menu::loadThumbs()
{
	thumbsLoaded = true;
	int n = 0;
	for (int i = 0; i < MAX_SLOTS; i++) { slots[i].thumbOk = slots[i].present ? loadThumb(i) : false; n += slots[i].thumbOk; }
	GX_InvalidateTexAll();
	FM_LOG("ff7menu: thumbnails loaded %d/%d", n, (int)MAX_SLOTS);
}

void FF7Menu::freeThumbs()
{
	for (int i = 0; i < MAX_SLOTS; i++) {
		if (slots[i].thumbMem) free(slots[i].thumbMem);
		slots[i].thumbMem = NULL; slots[i].thumbOk = false;
	}
	thumbsLoaded = false;
}

// ---------------------------------------------------------------- input

void FF7Menu::input(Pads& p)
{
	u16 held = 0; int sx = 0, sy = 0;
	for (int i = 0; i < 4; i++) {
		held |= PAD_ButtonsHeld(i);
		int x = PAD_StickX(i), y = PAD_StickY(i);
		if (abs(x) > abs(sx)) sx = x;
		if (abs(y) > abs(sy)) sy = y;
	}
	bool raw[6] = { (held & PAD_BUTTON_UP) || sy > 40, (held & PAD_BUTTON_DOWN) || sy < -40,
	                (held & PAD_BUTTON_LEFT) || sx < -40, (held & PAD_BUTTON_RIGHT) || sx > 40,
	                (held & PAD_BUTTON_A) != 0, (held & PAD_BUTTON_B) != 0 };
	// release debounce: a button counts as released only after 3 polls without it, so a single dropped pad
	// read while it is held cannot turn into a second press (seen as double cursor moves)
	static u8 upPolls[6] = { 3, 3, 3, 3, 3, 3 };
	bool st[6];
	for (int k = 0; k < 6; k++) {
		if (raw[k]) upPolls[k] = 0; else if (upPolls[k] < 3) upPolls[k]++;
		st[k] = raw[k] || upPolls[k] < 3;
	}
	bool u = st[0], d = st[1], l = st[2], r = st[3], a = st[4], b = st[5];
	unsigned long long t = nowMs();
	bool any = u || d || l || r;
	bool newDir = (u && !prevU) || (d && !prevD) || (l && !prevL) || (r && !prevR);
	bool rep = false;
	if (newDir) { holdT0 = t; lastRepeat = t; }
	else if (any && t - holdT0 > 500 && t - lastRepeat > 130) { rep = true; lastRepeat = t; }
	p.up = u && ((!prevU) || rep); p.down = d && ((!prevD) || rep);
	p.left = l && ((!prevL) || rep); p.right = r && ((!prevR) || rep);
	p.a = a && !prevA; p.b = b && !prevB;
	prevU = u; prevD = d; prevL = l; prevR = r; prevA = a; prevB = b;
	if (frameNo == 0) { p.up = p.down = p.left = p.right = p.a = p.b = false; }
}

// ---------------------------------------------------------------- drawing primitives

float FF7Menu::textWidth(const char* s, float size)
{
	float w = 0;
	for (; *s; s++) { int c = (unsigned char)*s; if (c < 32 || c > 126) c = '?'; w += ff7font_adv[c - 32]; }
	return w * size / FF7FONT_SIZE;
}

void FF7Menu::fitText(const char* s, float size, int maxw, char* out, int outsz)
{
	strncpy(out, s, outsz - 1); out[outsz - 1] = 0;
	size_t l = strlen(out);
	if (textWidth(out, size) <= maxw) return;
	while (l > 2) {
		out[--l] = 0;
		char tmp[96]; snprintf(tmp, sizeof(tmp), "%s..", out);
		if (textWidth(tmp, size) <= maxw) { strncpy(out, tmp, outsz - 1); out[outsz - 1] = 0; return; }
	}
}

void FF7Menu::drawText(Graphics& g, int x, int y, float size, const char* s, GXColor c, float a, bool shadow)
{
	if (!fontReady) {
		DCFlushRange((void*)ff7font_data, sizeof(ff7font_data));
		GX_InitTexObj(&fontObj, (void*)ff7font_data, FF7FONT_W, FF7FONT_H, GX_TF_I8, GX_CLAMP, GX_CLAMP, GX_FALSE);
		GX_InitTexObjLOD(&fontObj, GX_LINEAR, GX_LINEAR, 0.0f, 0.0f, 0.0f, GX_FALSE, GX_FALSE, GX_ANISO_1);
		fontReady = true;
	}
	GX_LoadTexObj(&fontObj, GX_TEXMAP0);
	g.setTEV(GX_PASSCLR);
	GX_SetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_RASC);
	GX_SetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_TEXA, GX_CA_RASA, GX_CA_ZERO);
	g.enableBlending(true);
	float sc = size / FF7FONT_SIZE;
	// pass 0..7: dark outline in 8 directions (1 px, 2 px for big text); pass 8: the text itself
	static const int DX[8] = { -1, 1, 0, 0, -1, 1, -1, 1 }, DY[8] = { 0, 0, -1, 1, -1, -1, 1, 1 };
	int o = size >= 24 ? 2 : 1;
	for (int pass = shadow ? 0 : 8; pass < 9; pass++) {
		int ox = pass < 8 ? DX[pass] * o : 0, oy = pass < 8 ? DY[pass] * o : 0;
		GXColor col = pass == 8 ? c : (GXColor){6, 8, 24, 255};
		col.a = (u8)((pass == 8 ? c.a : 235) * clamp01(a));
		g.setColor(col);
		float cx = (float)(x + ox);
		for (const char* p = s; *p; p++) {
			int ch = (unsigned char)*p; if (ch < 32 || ch > 126) ch = '?';
			int idx = ch - 32;
			if (ch != ' ') {
				float s1 = (float)((idx % FF7FONT_COLS) * FF7FONT_CW) / FF7FONT_W;
				float s2 = (float)((idx % FF7FONT_COLS) * FF7FONT_CW + FF7FONT_CW) / FF7FONT_W;
				float t1 = (float)((idx / FF7FONT_COLS) * FF7FONT_CH) / FF7FONT_H;
				float t2 = (float)((idx / FF7FONT_COLS) * FF7FONT_CH + FF7FONT_CH) / FF7FONT_H;
				g.drawImage(0, (int)(cx - 3 * sc + 0.5f), y + oy, (int)(FF7FONT_CW * sc + 0.5f), (int)(FF7FONT_CH * sc + 0.5f), s1, s2, t1, t2);
			}
			cx += ff7font_adv[idx] * sc;
		}
	}
	g.setTEV(GX_PASSCLR);
}

void FF7Menu::drawTextRight(Graphics& g, int xr, int y, float size, const char* s, GXColor c, float a)
{
	drawText(g, xr - (int)(textWidth(s, size) + 0.5f), y, size, s, c, a);
}

void FF7Menu::drawGrad(Graphics& g, int x, int y, int w, int h, GXColor top, GXColor bot)
{
	GXColor q[4] = { top, top, bot, bot };
	g.setColor(q);
	g.fillRect(x, y, w, h);
}

void FF7Menu::drawWindow(Graphics& g, int x, int y, int w, int h, float a, bool opaque)
{
	g.setTEV(GX_PASSCLR);
	g.enableBlending(true);
	const int R = 9, T = 3;
	GXColor border[4] = { {255, 255, 255, 255}, {200, 206, 224, 255}, {105, 110, 138, 255}, {200, 206, 224, 255} };
	GXColor dark[4]   = { {8, 10, 28, 255}, {8, 10, 28, 255}, {8, 10, 28, 255}, {8, 10, 28, 255} };
	const u8 FA = opaque ? 255 : 150;   // body alpha: see-through so the art shows; borders stay opaque
	GXColor fill[4]   = { {58, 92, 200, FA}, {26, 48, 148, FA}, {6, 14, 70, FA}, {22, 40, 132, FA} };
	for (int i = 0; i < 4; i++) { border[i].a = (u8)(border[i].a * a); dark[i].a = (u8)(dark[i].a * a * 0.85f); fill[i].a = (u8)(fill[i].a * a); }
	// dark 1px outer edge, then light bevelled ring, then the gradient body
	roundedRing(g, dark, x - 1, y - 1, w + 2, h + 2, R + 1, 1);
	roundedRing(g, border, x, y, w, h, R, T - 1);
	GXColor inner[4] = { {20, 24, 60, 255}, {20, 24, 60, 255}, {20, 24, 60, 255}, {20, 24, 60, 255} };
	for (int i = 0; i < 4; i++) inner[i].a = (u8)((opaque ? 255 : 110) * a);
	roundedRing(g, inner, x + T - 1, y + T - 1, w - 2 * (T - 1), h - 2 * (T - 1), R - 2, 1);
	roundedFill(g, fill, x + T, y + T, w - 2 * T, h - 2 * T, x + T, y + T, w - 2 * T, h - 2 * T, R - T + 1);
}

static void box(Graphics& g, int s, int ox, int oy, int x, int y, int w, int h, GXColor c, int grow)
{
	g.setColor(c);
	g.fillRect(ox + x * s - grow, oy + y * s - grow, w * s + 2 * grow, h * s + 2 * grow);
}

void FF7Menu::drawHand(Graphics& g, int ox, int oy, float a)
{
	g.setTEV(GX_PASSCLR);
	g.enableBlending(true);
	static const int P[][4] = { {0, 3, 3, 8}, {3, 4, 7, 8}, {10, 4, 10, 3}, {10, 7, 8, 3}, {10, 10, 7, 2}, {4, 1, 5, 3} };
	const int S = 2, N = 6;
	GXColor sh = {0, 0, 0, (u8)(100 * a)}, ol = {16, 20, 48, (u8)(255 * a)};
	GXColor wh = {252, 252, 255, (u8)(255 * a)}, gr = {165, 175, 212, (u8)(255 * a)}, cuff = {110, 140, 235, (u8)(255 * a)};
	for (int i = 0; i < N; i++) box(g, S, ox + 2, oy + 3, P[i][0], P[i][1], P[i][2], P[i][3], sh, 1);
	for (int i = 0; i < N; i++) box(g, S, ox, oy, P[i][0], P[i][1], P[i][2], P[i][3], ol, 1);
	for (int i = 0; i < N; i++) box(g, S, ox, oy, P[i][0], P[i][1], P[i][2], P[i][3], i == 0 ? cuff : wh, 0);
	g.setColor(gr);
	for (int i = 1; i < N - 1; i++) g.fillRect(ox + P[i][0] * S, oy + (P[i][1] + P[i][3]) * S - 2, P[i][2] * S, 2);
	// finger separator lines
	g.setColor(ol);
	g.fillRect(ox + 10 * S, oy + 7 * S - 1, 10 * S, 1);
	g.fillRect(ox + 10 * S, oy + 10 * S - 1, 8 * S, 1);
}

// ---------------------------------------------------------------- scene

// Shared "Loading Part N" window (menu banner and the in-game-start screen).
static char gLoadName[48] = "";
static int gLoadPart = 0;
static bool gGameStarted = false;   // set when the in-game video mode starts; menu frames drawn after that are the way back

void FF7Menu::loadingWindow(Graphics& g, float a)
{
	drawWindow(g, 150, 188, 340, 104, a);
	char buf[64];
	if (gGameStarted && busy) snprintf(buf, sizeof(buf), "Back to the menu");
	else snprintf(buf, sizeof(buf), "Loading Part %d", gLoadPart > 0 ? gLoadPart : 1);
	drawText(g, 320 - (int)(textWidth(buf, 28) / 2), 202, 28, buf, WHITE, a);
	char nm[64]; fitText(gLoadName, 20, 300, nm, sizeof(nm));
	drawText(g, 320 - (int)(textWidth(nm, 20) / 2), 245, 20, nm, LABEL, a);
}

void FF7Menu::drawLoadingScreen(Graphics& g)
{
	// GX state for 2D drawing; no texture is loaded or allocated here besides the compiled-in font atlas.
	GX_SetZTexture(GX_ZT_DISABLE, GX_TF_Z8, 0);
	GX_SetZCompLoc(GX_TRUE);
	GX_SetFog(GX_FOG_NONE, 0, 1, 0, 1, (GXColor){0, 0, 0, 255});
	GX_SetCoPlanar(GX_DISABLE);
	GX_SetClipMode(GX_CLIP_ENABLE);
	GX_SetAlphaCompare(GX_ALWAYS, 0, GX_AOP_AND, GX_ALWAYS, 0);
	GX_SetZMode(GX_ENABLE, GX_ALWAYS, GX_TRUE);
	GX_SetBlendMode(GX_BM_NONE, GX_BL_ONE, GX_BL_ZERO, GX_LO_CLEAR);
	GX_SetColorUpdate(GX_ENABLE); GX_SetAlphaUpdate(GX_ENABLE);
	GX_SetCullMode(GX_CULL_NONE);
	GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
	GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_NRM, GX_NRM_XYZ, GX_F32, 0);
	GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
	GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
	GX_ClearVtxDesc();
	GX_SetVtxDesc(GX_VA_PTNMTXIDX, GX_PNMTX0);
	GX_SetVtxDesc(GX_VA_TEX0MTXIDX, GX_TEXMTX0);
	GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
	GX_SetVtxDesc(GX_VA_CLR0, GX_DIRECT);
	GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
	GX_InvVtxCache();
	g.setTEV(GX_PASSCLR);
	g.newModelView(); g.loadModelView(); g.loadOrthographic();
	g.setDepth(0.0f);
	g.setTransparency(1.0f);
	Mtx tm; guMtxIdentity(tm); GX_LoadTexMtxImm(tm, GX_TEXMTX0, GX_MTX2x4);
	g.clearEFB((GXColor){0, 0, 0, 0xFF}, GX_MAX_Z24);
	drawFallbackBg(g);
	g.enableBlending(true);
	loadingWindow(g, 1.0f);
#ifdef FF7_DIAG
	{
		char buf[96];
		snprintf(buf, sizeof(buf), "ROM: %s CRC %08X:%08X", ROM_SETTINGS.goodname, (unsigned)ROM_HEADER.CRC1, (unsigned)ROM_HEADER.CRC2);
		drawText(g, 36, 430, 17, buf, (GXColor){150, 255, 150, 255}, 1.0f);
	}
#endif
	g.setTEV(GX_PASSCLR);
}

void ff7menu_draw_loading_screen(Graphics& g) { FF7Menu::getInstance().drawLoadingScreen(g); gGameStarted = true; }

void FF7Menu::drawScene(Graphics& g, bool customBg)
{
	(void)customBg;
	unsigned long long now = nowMs();
	if (!t0) t0 = now;
	float tt = (now - t0) / 1000.0f;
	float open = (now - screenT0) / 1000.0f;
	const float DUR = 0.35f;
	float p1 = easeOut((open - 0.00f) / DUR), p2 = easeOut((open - 0.08f) / DUR);
	float p4 = easeOut((open - 0.12f) / DUR);
	bool credits = (mode == MODE_CREDITS);

	// geometry: side columns, open middle; all inside x 32-608, y 28-452
	const int PX = 36, PY = 36, PW = 200, PH = 294;
	const int CX = 480, CY = 36, CW = 124, CH = 294;
	const int IX = 244, IY = 344, IW = 360, IH = 100;
	int ox1 = -(int)((1 - p1) * 90), ox2 = (int)((1 - p2) * 90), oy4 = (int)((1 - p4) * 70);
	int handTx = 0, handTy = 0;

	if (!credits) {
	// -- parts window
	drawWindow(g, PX + ox1, PY, PW, PH, p1);
	// rows shown: the 4 basic parts, or (when parts 5..8 exist) a scrolling window over all present-or-earlier slots
	int nRows = VISIBLE_ROWS;
	for (int i = VISIBLE_ROWS; i < MAX_SLOTS; i++) if (slots[i].present) nRows = i + 1;
	for (int i = top; i < top + VISIBLE_ROWS && i < nRows; i++) {
		Slot& s = slots[i];
		int rx = PX + ox1, ry = PY + 7 + (i - top) * 70;
		int shx = 0; float flash = 0;
		if (shakeSlot == i) {
			float el = (now - shakeT0) / 1000.0f;
			if (el < 0.4f) { shx = (int)(sinf(el * 70.0f) * 7.0f * (1 - el / 0.4f)); flash = 1 - el / 0.4f; }
			else shakeSlot = -1;
		}
		rx += shx;
		if (!inCmd && i == sel) {
			GXColor hi[4] = { {255, 255, 255, (u8)(46 * p1)}, {255, 255, 255, (u8)(12 * p1)}, {255, 255, 255, (u8)(12 * p1)}, {255, 255, 255, (u8)(46 * p1)} };
			g.setTEV(GX_PASSCLR); g.enableBlending(true); g.setColor(hi); g.fillRect(rx + 6, ry, PW - 12, 66);
		}
		if (flash > 0) {
			g.setTEV(GX_PASSCLR); g.enableBlending(true);
			g.setColor((GXColor){255, 40, 40, (u8)(120 * flash * p1)}); g.fillRect(rx + 6, ry, PW - 12, 66);
		}
		if (i - top < VISIBLE_ROWS - 1) { g.setTEV(GX_PASSCLR); g.setColor((GXColor){150, 170, 230, (u8)(70 * p1)}); g.fillRect(rx + 10, ry + 68, PW - 20, 1); }
		// thumbnail frame 40x40 (hand gutter on the left)
		int tx = rx + 36, ty = ry + 13;
		g.setTEV(GX_PASSCLR); g.enableBlending(true);
		g.setColor((GXColor){200, 206, 224, (u8)(255 * p1)}); g.fillRect(tx - 2, ty - 2, 44, 44);
		if (s.thumbOk) {
			GX_LoadTexObj(&s.thumb, GX_TEXMAP0);
			g.setTEV(GX_MODULATE);
			u8 al = (u8)((s.present ? 255 : 110) * p1);
			g.setColor((GXColor){255, 255, 255, al}); g.drawImage(0, tx, ty, 40, 40, 0, 1, 0, 1);
			g.setTEV(GX_PASSCLR);
		} else {
			GXColor q[4] = { {40, 56, 120, 255}, {30, 40, 100, 255}, {10, 16, 56, 255}, {30, 40, 100, 255} };
			for (int k = 0; k < 4; k++) q[k].a = (u8)(255 * p1);
			g.setColor(q); g.fillRect(tx, ty, 40, 40);
		}
		char nm[48];
		snprintf(nm, sizeof(nm), "Part %d", i + 1);
		drawText(g, rx + 84, ry + 11, 20, nm, s.present ? WHITE : DIMTXT, p1);
		drawText(g, rx + 84, ry + 37, 17, s.present ? "Ready" : "Empty", s.present ? LABEL : DIMTXT, p1);
		if (!inCmd && i == sel) { handTx = PX + ox1 + 4; handTy = ry + 25; }
	}
	// scroll markers (small triangles made of 1-px strips) when more rows exist above/below
	if (nRows > VISIBLE_ROWS) {
		g.setTEV(GX_PASSCLR); g.enableBlending(true);
		g.setColor((GXColor){235, 240, 255, (u8)(230 * p1)});
		int mx = PX + ox1 + PW - 22;
		if (top > 0) for (int k = 0; k < 6; k++) g.fillRect(mx - k, PY + 6 + k, 2 * k + 1, 1);
		if (top + VISIBLE_ROWS < nRows) for (int k = 0; k < 6; k++) g.fillRect(mx - k, PY + PH - 6 - k, 2 * k + 1, 1);
	}

	// -- command + storage window (right column)
	drawWindow(g, CX + ox2, CY, CW, CH, p2);
	static const char* cmdNames[CMD_COUNT] = { "Play", "Settings", "Controls", "Credits", "Quit" };
	for (int i = 0; i < CMD_COUNT; i++) {
		int cy = CY + 14 + i * 32;
		bool disabled = (i == CMD_PLAY && !slots[sel].present);
		drawText(g, CX + ox2 + 30, cy + 3, 18, cmdNames[i], disabled ? DIMTXT : WHITE, p2);
		if (inCmd && i == cmdSel) { handTx = CX + ox2 + 2; handTy = cy; }
	}
	g.setTEV(GX_PASSCLR); g.enableBlending(true);
	g.setColor((GXColor){150, 170, 230, (u8)(110 * p2)}); g.fillRect(CX + ox2 + 12, CY + 182, CW - 24, 1);
	drawText(g, CX + ox2 + 16, CY + 192, 17, "Storage", LABEL, p2);
	drawText(g, CX + ox2 + 16, CY + 218, 17, "Disc", WHITE, p2);
	drawTextRight(g, CX + ox2 + CW - 12, CY + 218, 17, dvdOk ? "OK" : "None", dvdOk ? WHITE : DIMTXT, p2);
	drawText(g, CX + ox2 + 16, CY + 244, 17, "SD", WHITE, p2);
	drawTextRight(g, CX + ox2 + CW - 12, CY + 244, 17, sdOk ? "OK" : "None", sdOk ? WHITE : DIMTXT, p2);

	// -- info window
	drawWindow(g, IX, IY + oy4, IW, IH, p4);
	{
		Slot& s = slots[sel]; char buf[128], line[160];
		if (s.title[0]) snprintf(line, sizeof(line), "Part %d - %s", sel + 1, s.title); else snprintf(line, sizeof(line), "Part %d", sel + 1);
		fitText(line, 22, IW - 40, buf, sizeof(buf));
		drawText(g, IX + 18, IY + oy4 + 9, 22, buf, s.present ? WHITE : DIMTXT, p4);
		if (s.present) {
			snprintf(line, sizeof(line), "%s: %s", s.src ? "SD" : "Disc", s.path);
			fitText(line, 17, IW - 36, buf, sizeof(buf));
			drawText(g, IX + 18, IY + oy4 + 40, 17, buf, LABEL, p4);
			drawText(g, IX + 18, IY + oy4 + 66, 17, "A: Select   B: Back", WHITE, p4);
		} else {
			drawText(g, IX + 18, IY + oy4 + 40, 17, "Empty - no ROM for this part", DIMTXT, p4);
			snprintf(line, sizeof(line), "Add part%d.z64 to ff7/", sel + 1);
			drawText(g, IX + 18, IY + oy4 + 66, 17, line, DIMTXT, p4);
		}
	}

	// -- hand cursor (slides, idles)
	if (!handInit) { handX = (float)handTx; handY = (float)handTy; handInit = true; }
	float dtf = (lastT ? (now - lastT) : 16) / 1000.0f; if (dtf > 0.1f) dtf = 0.1f;
	float k = 1 - expf(-dtf * 16.0f);
	handX += (handTx - handX) * k; handY += (handTy - handY) * k;
	drawHand(g, (int)(handX + sinf(tt * 6.0f) * 3.0f), (int)handY, p1);
	}

	// -- credits: the menu is not drawn at all; dark backdrop + opaque window
	if (credits) {
		float c = easeOut((now - screenT0) / 1000.0f / 0.3f);
		g.setTEV(GX_PASSCLR); g.enableBlending(true);
		g.setColor((GXColor){0, 0, 0, (u8)(200 * c)}); g.fillRect(0, 0, 640, 480);
		int wy = 52 + (int)((1 - c) * 30);
		drawWindow(g, 50, wy, 540, 346, c, true);
		drawText(g, 320 - (int)(textWidth("Credits", 28) / 2), wy + 14, 28, "Credits", WHITE, c);
		static const char* L[] = {
			"Launcher menu for the FF7 N64 port disc.",
			"N64 port of FF7 by pepa (@pepasjc),",
			"github.com/pepasjc/ff7-n64",
			"Emulator core: Wii64 / Cube64 by Team Wii64",
			"(tehpola, sepp256, emu_kidid, contributors)",
			"Released under the GNU GPL v2, source available.",
			"Menu font: DejaVu Sans Bold (Bitstream Vera).",
			"Windows and cursor are drawn in code.",
			"This build contains no game data." };
		for (unsigned i = 0; i < sizeof(L) / sizeof(L[0]); i++) {
			char buf[96]; fitText(L[i], 17, 490, buf, sizeof(buf));
			drawText(g, 78, wy + 60 + i * 26 + (i >= 1 ? 6 : 0) + (i >= 3 ? 6 : 0) + (i >= 5 ? 6 : 0), 17, buf, (i == 1 || i == 2) ? LABEL : WHITE, c);
		}
		drawTextRight(g, 566, wy + 346 - 30, 17, "B: Back", WHITE, c);
	}

	// -- loading / error banner
	if (pendingLaunch >= 0 || busy) {
		g.setTEV(GX_PASSCLR); g.enableBlending(true);
		g.setColor((GXColor){0, 0, 0, 140}); g.fillRect(0, 0, 640, 480);
		int part = (pendingLaunch >= 0 ? pendingLaunch : sel);
		setLoadingInfo(part);
		loadingWindow(g, 1.0f);
	} else if (errMsg[0] && now - errT0 < 3000) {
		g.setTEV(GX_PASSCLR); g.enableBlending(true);
		g.setColor((GXColor){0, 0, 0, 120}); g.fillRect(0, 0, 640, 480);
		drawWindow(g, 120, 190, 400, 80, 1.0f);
		drawText(g, 320 - (int)(textWidth(errMsg, 20) / 2), 218, 20, errMsg, WHITE, 1.0f);
	}
	g.setTEV(GX_PASSCLR);
}

void FF7Menu::setLoadingInfo(int part)
{
	const Slot& s = slots[part];
	gLoadPart = part + 1;
	if (s.title[0]) snprintf(gLoadName, sizeof(gLoadName), "%s", s.title);
	else { const char* fn = strrchr(s.path, '/'); snprintf(gLoadName, sizeof(gLoadName), "%s", fn ? fn + 1 : s.path); }
}

void FF7Menu::drawFallbackBg(Graphics& g)
{
	g.setTEV(GX_PASSCLR);
	g.enableBlending(false);
	g.setDepth(0.0f);
	GXColor q[4] = { {4, 6, 22, 255}, {4, 6, 22, 255}, {20, 32, 78, 255}, {20, 32, 78, 255} };
	g.setColor(q);
	if (screenMode) g.fillRect(-104, 0, 848, 480); else g.fillRect(0, 0, 640, 480);
}

void FF7Menu::draw(Graphics& g, bool customBg)
{
	if (!scanned) { scan(); openedNow(); }
	if (!thumbsLoaded && !busy && pendingLaunch < 0) loadThumbs();
	if (!memLogged && customBg && frameNo > 20) { memLogged = true; logMem("in menu (backgrounds+thumbs resident)"); }
	Pads p; input(p);
	frameNo++;
	g.setDepth(0.0f);
	bool msg = stockMessage(p);
	if (!msg && !busy && pendingLaunch < 0) {
		unsigned long long now = nowMs();
		bool moved = false;
		if (mode == MODE_CREDITS) {
			if (p.b || p.a) { mode = MODE_MAIN; openedNow(); screenT0 = now - 400; }
		} else if (!inCmd) {
			int nRows = VISIBLE_ROWS;
			for (int i = VISIBLE_ROWS; i < MAX_SLOTS; i++) if (slots[i].present) nRows = i + 1;
			if (p.up) { sel = (sel + nRows - 1) % nRows; moved = true; }
			if (p.down) { sel = (sel + 1) % nRows; moved = true; }
			if (sel < top) top = sel;
			if (sel >= top + VISIBLE_ROWS) top = sel - VISIBLE_ROWS + 1;
			if (p.right) { inCmd = true; moved = true; }
			if (p.left) { /* nothing left of the parts window */ }
			if (p.a) {
				if (slots[sel].present) requestLaunch(sel);
				else { shakeSlot = sel; shakeT0 = now; FM_LOG("ff7menu: slot %d empty - refused", sel + 1); }
			}
		} else {
			if (p.up) { cmdSel = (cmdSel + CMD_COUNT - 1) % CMD_COUNT; moved = true; }
			if (p.down) { cmdSel = (cmdSel + 1) % CMD_COUNT; moved = true; }
			if (p.left || p.b) { if (inCmd) moved = true; inCmd = false; }
			if (p.a) activate(cmdSel);
		}
		if (moved) menuSoundPlay();
	}
	drawScene(g, customBg);
	if (msg) drawStockMessage(g);
	lastT = nowMs();
}

// The stock code still raises its own MessageBox (e.g. "Failed to Save" from the autosave after a ROM returns, with
// no SD card). Its setMessage()/askMessage() block in a Gui::draw() loop until the box is closed, but while this menu
// owns the screen the stock box is neither drawn nor focusable: draw it here and close it with A (OK) / B (Cancel).
bool FF7Menu::stockMessage(const Pads& p)
{
	MessageBox& mb = MessageBox::getInstance();
	if (!mb.getActive()) { msgUp = false; return false; }
	unsigned long long now = nowMs();
	if (!msgUp) { msgUp = true; msgT0 = now; FM_LOG("ff7menu: stock message '%s' (kind %d)", mb.getText(), mb.getKind()); }
	int kind = mb.getKind();
	if (kind == 2) { if (now - msgT0 > 2500) { mb.deactivate(); msgUp = false; } return msgUp; }
	if (now - msgT0 < 300) return true;   // ignore a button still held from the game
	if (p.a || p.b) {
		mb.setReturnValue((p.a && kind == 1) ? 1 : 0);
		mb.deactivate();
		msgUp = false;
		FM_LOG("ff7menu: stock message closed with %s", p.a ? "A" : "B");
		menuSoundPlay();
		return false;
	}
	return true;
}

void FF7Menu::drawStockMessage(Graphics& g)
{
	MessageBox& mb = MessageBox::getInstance();
	int kind = mb.getKind();
	g.setTEV(GX_PASSCLR); g.enableBlending(true);
	g.setColor((GXColor){0, 0, 0, 120}); g.fillRect(0, 0, 640, 480);
	drawWindow(g, 110, 176, 420, kind == 2 ? 80 : 120, 1.0f);
	// up to two lines: split at the first newline, else fit
	char l1[96], l2[96]; l2[0] = 0;
	const char* t = mb.getText();
	const char* nl = strchr(t, '\n');
	if (nl) { snprintf(l1, sizeof(l1), "%.*s", (int)(nl - t), t); fitText(nl + 1, 18, 380, l2, sizeof(l2)); char tmp[96]; fitText(l1, 20, 380, tmp, sizeof(tmp)); strcpy(l1, tmp); }
	else fitText(t, 20, 380, l1, sizeof(l1));
	drawText(g, 320 - (int)(textWidth(l1, 20) / 2), 196, 20, l1, WHITE, 1.0f);
	if (l2[0]) drawText(g, 320 - (int)(textWidth(l2, 18) / 2), 224, 18, l2, LABEL, 1.0f);
	if (kind != 2) {
		const char* hint = kind == 1 ? "A: Yes   B: No" : "A: OK";
		drawText(g, 320 - (int)(textWidth(hint, 18) / 2), 258, 18, hint, LABEL, 1.0f);
	}
	g.setTEV(GX_PASSCLR);
}

void FF7Menu::activate(int cmd)
{
	unsigned long long now = nowMs();
	switch (cmd) {
	case CMD_PLAY:
		if (slots[sel].present) requestLaunch(sel);
		else { shakeSlot = sel; shakeT0 = now; inCmd = false; FM_LOG("ff7menu: slot %d empty - refused", sel + 1); }
		break;
	case CMD_SETTINGS: enterStock(MenuContext::FRAME_SETTINGS); break;
	case CMD_CONTROLS: enterStock(MenuContext::FRAME_CONFIGUREINPUT); break;
	case CMD_CREDITS: mode = MODE_CREDITS; screenT0 = now; break;
	case CMD_QUIT: shutdown = 2; break;
	}
}

void FF7Menu::enterStock(int frameIndex)
{
	FM_LOG("ff7menu: entering stock menu frame %d", frameIndex);
	mode = MODE_STOCK;
	menu::Input::getInstance().clearInputData();
	if (pMenuContext) { pMenuContext->setUseMiniMenu(false); pMenuContext->setActiveFrame(frameIndex); }
}

void FF7Menu::stockPoll()
{
	if (mode != MODE_STOCK || !pMenuContext) return;
	if (pMenuContext->getActiveFrame() != pMenuContext->getFrame(MenuContext::FRAME_MAIN)) return;
	FM_LOG("ff7menu: stock code went to its main screen - back to parts menu");
	mode = MODE_MAIN; inCmd = true; handInit = false; openedNow();
	menu::Input::getInstance().clearInputData();
	thumbsLoaded = false; // MenuBackground/thumbs reload lazily
}

void FF7Menu::stockFrame(Graphics& g)
{
	Pads p; input(p);   // keeps the edge detectors current so the B that left Settings does not act again
	drawText(g, 48, 452, 17, "B: back to the Parts menu", WHITE, 0.9f);
	g.setTEV(GX_PASSCLR);
}

// ---------------------------------------------------------------- launching


// ---------------------------------------------------------------- menu select sound (cursor moves)
// External file "ff7menu_select.pcm": 16-byte header 'F','7','S','1', u16 rate, u16 channels(1|2), u32 frames, u32 reserved,
// then 16-bit big-endian PCM. SD first (next to the menu art), then the disc. Missing file = silent, no error.
#include <aesndlib.h>
namespace {
	AESNDPB* msVoice = NULL;
	u8* msData = NULL;          // sample buffer (32-byte aligned), kept while in the menu
	u32 msLen = 0, msRate = 32000, msFmt = VOICE_STEREO16;
	int msState = 0;            // 0 not tried, 1 loaded, 2 missing
	bool msSuspended = false;   // true between a ROM launch and the return to the menu

	bool msValid(const u8* d, u32 len)
	{
		if (len < 16 || memcmp(d, "F7S1", 4)) return false;
		u16 rate = *(const u16*)(d + 4), ch = *(const u16*)(d + 6);
		u32 frames = *(const u32*)(d + 8);
		if (rate < 8000 || rate > 48000 || (ch != 1 && ch != 2)) return false;
		if (frames == 0 || 16 + frames * ch * 2 > len) return false;
		return true;
	}
	void msLoad()
	{
		msState = 2;
		static const char* sdPaths[] = { "sd:/ff7-gc/ff7menu_select.pcm", "sd:/menubg/ff7menu_select.pcm", "sd:/wii64/menubg/ff7menu_select.pcm" };
		static const char* dvdNames[] = { "ff7menu_select.pcm", "menubg/ff7menu_select.pcm", "ff7/ff7menu_select.pcm" };
		u8* data = NULL; u32 len = 0;
		for (unsigned k = 0; k < 3 && !data; k++) {
			struct stat st;
			if (stat(sdPaths[k], &st) || st.st_size < 16 || st.st_size > 512 * 1024) continue;
			FILE* f = fopen(sdPaths[k], "rb");
			if (!f) continue;
			data = (u8*)memalign(32, (st.st_size + 63) & ~31);
			if (data && fread(data, 1, st.st_size, f) == (size_t)st.st_size) len = st.st_size; else { free(data); data = NULL; }
			fclose(f);
			if (data && !msValid(data, len)) { free(data); data = NULL; }
		}
		if (!data && ff7menu_dvd_ok()) {
			for (unsigned k = 0; k < 3 && !data; k++) {
				fileBrowser_file f;
				if (fileBrowser_DVD_fstFind(dvdNames[k], &f) || f.size < 16 || f.size > 512 * 1024) continue;
				data = (u8*)memalign(32, (f.size + 63) & ~31);
				if (data && DVD_Read(data, f.discoffset, f.size) >= 0) len = f.size; else { free(data); data = NULL; }
				if (data && !msValid(data, len)) { free(data); data = NULL; }
			}
		}
		if (!data) { FM_LOG("ff7menu: select sound not found - silent"); return; }
		u16 rate = *(u16*)(data + 4), ch = *(u16*)(data + 6);
		u32 frames = *(u32*)(data + 8);
		msLen = frames * ch * 2;
		msRate = rate;
		msFmt = (ch == 2) ? VOICE_STEREO16 : VOICE_MONO16;
		memmove(data, data + 16, msLen);
		memset(data + msLen, 0, 32);
		DCFlushRange(data, (msLen + 31) & ~31);
		msData = data; msState = 1;
		FM_LOG("ff7menu: select sound loaded, %u Hz %u ch, %u frames", (unsigned)rate, (unsigned)ch, (unsigned)frames);
	}
}
void FF7Menu::menuSoundPlay()
{
	if (msSuspended) return;
	if (msState == 0) msLoad();
	if (msState != 1) return;
	if (!msVoice) {
		msVoice = AESND_AllocateVoice(NULL);
		if (!msVoice) { msState = 2; return; }
	}
	AESND_SetVoiceStop(msVoice, true);            // restart cleanly on fast moves
	AESND_SetVoiceMute(msVoice, false);
	AESND_SetVoiceVolume(msVoice, 255, 255);
	u32 len = (msLen + 31) & ~31;                  // DSP reads in 32-byte blocks
	AESND_PlayVoice(msVoice, msFmt, msData, len, msRate, 0, false);
	AESND_SetVoiceStop(msVoice, false);
	FM_LOG("ff7menu: select sound play len=%u rate=%u", (unsigned)len, (unsigned)msRate);
}
void FF7Menu::menuSoundSuspend()
{
	if (msVoice) {
		AESND_SetVoiceStop(msVoice, true);
		AESND_FreeVoice(msVoice);
		msVoice = NULL;
	}
	if (msData) { free(msData); msData = NULL; msLen = 0; }
	msState = 0;
	msSuspended = true;
	FM_LOG("ff7menu: select sound released before ROM launch");
}
void FF7Menu::menuSoundResume()
{
	msSuspended = false;   // reloaded lazily on the next cursor move
	FM_LOG("ff7menu: select sound re-armed after return to menu");
}

void FF7Menu::requestLaunch(int slot)
{
	pendingLaunch = slot; launchFrames = 0;
}

void FF7Menu::afterFrame()
{
	if (pendingLaunch < 0) return;
	if (++launchFrames < 3) return;   // let the "Loading..." frame reach the screen first
	doLaunch();
}

void FF7Menu::doLaunch()
{
	int idx = pendingLaunch;
	Slot s = slots[idx]; // copy: thumbs are freed below
	setLoadingInfo(idx);
	menuSoundSuspend();
	logMem("before releasing menu art");
	freeThumbs();
	MenuBackground::getInstance().freeAll();
	logMem("before launch (menu art released)");
	static fileBrowser_file rom; // must outlive loadROM: the ROM cache streams from it
	memset(&rom, 0, sizeof(rom));
	if (s.src == 1) {
		if (romFile_deinit) romFile_deinit(romFile_topLevel);
		romFile_topLevel = &topLevel_libfat_Default;
		romFile_readDir  = fileBrowser_libfat_readDir;
		romFile_readFile = fileBrowser_libfatROM_readFile;
		romFile_seekFile = fileBrowser_libfat_seekFile;
		romFile_init     = fileBrowser_libfat_init;
		romFile_deinit   = fileBrowser_libfatROM_deinit;
		romFile_init(romFile_topLevel);
		strncpy(rom.name, s.path, sizeof(rom.name) - 1);
	} else {
		if (fileBrowser_DVD_fstFind(s.path, &rom)) { snprintf(errMsg, sizeof(errMsg), "Part %d: file not found", idx + 1); goto fail; }
		if (romFile_deinit) romFile_deinit(romFile_topLevel);
		romFile_topLevel = &topLevel_DVD;
		romFile_readDir  = fileBrowser_DVD_readDir;
		romFile_readFile = fileBrowser_DVD_readFile;
		romFile_seekFile = fileBrowser_DVD_seekFile;
		romFile_init     = fileBrowser_DVD_init;
		romFile_deinit   = fileBrowser_DVD_deinit;
	}
	FM_LOG("ff7menu: LAUNCH part %d file '%s' source=%s size=%u", idx + 1, s.path, s.src ? "sd" : "disc", s.size);
	{
		busy = true; pendingLaunch = -1;
		int ret = loadROM(&rom);
		logMem("after loadROM");
		if (ret) {
			FM_LOG("ff7menu: loadROM failed (%d) for part %d", ret, idx + 1);
			snprintf(errMsg, sizeof(errMsg), "Part %d could not be loaded", idx + 1);
			goto fail;
		}
		Func_SetPlayGame();
		control_info_init();
#ifdef FF7_TEST_AUTORETURN
		// test build only: the stub test ROMs hang the CPU core, so do not enter go();
		// behave as if the return combo fired after ~3 s (exercises the menu return and the next loadROM teardown)
		FM_LOG("ff7menu: TEST fake play (go() not entered)");
		for (unsigned long long t = nowMs(); nowMs() - t < 3000; ) Gui::getInstance().draw();
#else
		Func_PlayGame();     // returns when the in-game combo opens the menu again
#endif
		gGameStarted = false;
		FM_LOG("ff7menu: returned from part %d to the parts menu", idx + 1);
	menuSoundResume();
	}
	busy = false; mode = MODE_MAIN; inCmd = false; handInit = false; thumbsLoaded = false; memLogged = false; frameNo = 0;
	openedNow();
	menu::Input::getInstance().clearInputData();
	return;
fail:
	menuSoundResume();
	busy = false; pendingLaunch = -1; errT0 = nowMs(); thumbsLoaded = false;
	openedNow();
}

} //namespace menu
