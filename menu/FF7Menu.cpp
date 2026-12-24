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
	  sel(0), cmdSel(0), inCmd(false), t0(0), lastT(0), shakeT0(0), screenT0(0), holdT0(0), lastRepeat(0),
	  shakeSlot(-1), pendingLaunch(-1), launchFrames(0), frameNo(0), busy(false), memLogged(false),
	  prevA(false), prevB(false), prevU(false), prevD(false), prevL(false), prevR(false),
	  handX(0), handY(0), handInit(false), errT0(0)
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
	for (int i = 0; i < 4; i++) {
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
	FM_LOG("ff7menu: scan sd=%d dvd=%d found=%d: %s%s %s%s %s%s %s%s", sdOk, dvdOk, found,
	       slots[0].present ? slots[0].path : "-", slots[0].present ? (slots[0].src ? "(sd)" : "(disc)") : "",
	       slots[1].present ? slots[1].path : "-", slots[1].present ? (slots[1].src ? "(sd)" : "(disc)") : "",
	       slots[2].present ? slots[2].path : "-", slots[2].present ? (slots[2].src ? "(sd)" : "(disc)") : "",
	       slots[3].present ? slots[3].path : "-", slots[3].present ? (slots[3].src ? "(sd)" : "(disc)") : "");
	sel = 0;
	for (int i = 0; i < 4; i++) if (slots[i].present) { sel = i; break; }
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
		if (n < 1 || n > 4) continue;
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
	for (int i = 0; i < 4; i++) { slots[i].thumbOk = loadThumb(i); n += slots[i].thumbOk; }
	GX_InvalidateTexAll();
	FM_LOG("ff7menu: thumbnails loaded %d/4", n);
}

void FF7Menu::freeThumbs()
{
	for (int i = 0; i < 4; i++) {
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
	bool u = (held & PAD_BUTTON_UP) || sy > 40, d = (held & PAD_BUTTON_DOWN) || sy < -40;
	bool l = (held & PAD_BUTTON_LEFT) || sx < -40, r = (held & PAD_BUTTON_RIGHT) || sx > 40;
	bool a = held & PAD_BUTTON_A, b = held & PAD_BUTTON_B;
	unsigned long long t = nowMs();
	bool any = u || d || l || r;
	bool newDir = (u && !prevU) || (d && !prevD) || (l && !prevL) || (r && !prevR);
	bool rep = false;
	if (newDir) { holdT0 = t; lastRepeat = t; }
	else if (any && t - holdT0 > 420 && t - lastRepeat > 130) { rep = true; lastRepeat = t; }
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
	for (int pass = shadow ? 0 : 1; pass < 2; pass++) {
		int ox = pass ? 0 : (size >= 22 ? 2 : 1), oy = ox;
		GXColor col = pass ? c : BLACK;
		col.a = (u8)((pass ? c.a : 210) * clamp01(a));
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

void FF7Menu::drawWindow(Graphics& g, int x, int y, int w, int h, float a)
{
	g.setTEV(GX_PASSCLR);
	g.enableBlending(true);
	const int R = 9, T = 3;
	GXColor border[4] = { {255, 255, 255, 255}, {200, 206, 224, 255}, {105, 110, 138, 255}, {200, 206, 224, 255} };
	GXColor dark[4]   = { {8, 10, 28, 255}, {8, 10, 28, 255}, {8, 10, 28, 255}, {8, 10, 28, 255} };
	GXColor fill[4]   = { {58, 92, 200, 224}, {26, 48, 148, 224}, {6, 14, 70, 226}, {22, 40, 132, 224} };
	for (int i = 0; i < 4; i++) { border[i].a = (u8)(border[i].a * a); dark[i].a = (u8)(dark[i].a * a * 0.85f); fill[i].a = (u8)(fill[i].a * a); }
	// dark 1px outer edge, then light bevelled ring, then the gradient body
	roundedRing(g, dark, x - 1, y - 1, w + 2, h + 2, R + 1, 1);
	roundedRing(g, border, x, y, w, h, R, T - 1);
	GXColor inner[4] = { {20, 24, 60, 255}, {20, 24, 60, 255}, {20, 24, 60, 255}, {20, 24, 60, 255} };
	for (int i = 0; i < 4; i++) inner[i].a = (u8)(110 * a);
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

void FF7Menu::drawScene(Graphics& g, bool customBg)
{
	(void)customBg;
	unsigned long long now = nowMs();
	if (!t0) t0 = now;
	float tt = (now - t0) / 1000.0f;
	float open = (now - screenT0) / 1000.0f;
	const float DUR = 0.35f;
	float p1 = easeOut((open - 0.00f) / DUR), p2 = easeOut((open - 0.08f) / DUR);
	float p3 = easeOut((open - 0.16f) / DUR), p4 = easeOut((open - 0.12f) / DUR);

	// geometry
	const int PX = 40, PY = 34, PW = 390, PH = 292;
	const int CX = 440, CY = 34, CW = 160, CH = 198;
	const int SX = 440, SY = 244, SW = 160, SH = 82;
	const int IX = 40, IY = 338, IW = 560, IH = 96;
	int ox1 = -(int)((1 - p1) * 90), ox2 = (int)((1 - p2) * 90), ox3 = (int)((1 - p3) * 90), oy4 = (int)((1 - p4) * 70);

	// -- parts window
	drawWindow(g, PX + ox1, PY, PW, PH, p1);
	int handTx = 0, handTy = 0;
	for (int i = 0; i < 4; i++) {
		Slot& s = slots[i];
		int rx = PX + ox1, ry = PY + 12 + i * 68;
		float dim = s.present ? 1.0f : 0.55f;
		int shx = 0; float flash = 0;
		if (shakeSlot == i) {
			float el = (now - shakeT0) / 1000.0f;
			if (el < 0.4f) { shx = (int)(sinf(el * 70.0f) * 7.0f * (1 - el / 0.4f)); flash = 1 - el / 0.4f; }
			else shakeSlot = -1;
		}
		rx += shx;
		if (!inCmd && i == sel) {
			GXColor hi[4] = { {255, 255, 255, (u8)(46 * p1)}, {255, 255, 255, (u8)(12 * p1)}, {255, 255, 255, (u8)(12 * p1)}, {255, 255, 255, (u8)(46 * p1)} };
			g.setTEV(GX_PASSCLR); g.enableBlending(true); g.setColor(hi); g.fillRect(rx + 8, ry, PW - 16, 64);
		}
		if (flash > 0) {
			g.setTEV(GX_PASSCLR); g.enableBlending(true);
			g.setColor((GXColor){255, 40, 40, (u8)(120 * flash * p1)}); g.fillRect(rx + 8, ry, PW - 16, 64);
		}
		if (i < 3) { g.setTEV(GX_PASSCLR); g.setColor((GXColor){150, 170, 230, (u8)(70 * p1)}); g.fillRect(rx + 12, ry + 66, PW - 24, 1); }
		// thumbnail frame
		int tx = rx + 54, ty = ry + 4;
		g.setTEV(GX_PASSCLR); g.enableBlending(true);
		g.setColor((GXColor){200, 206, 224, (u8)(255 * p1)}); g.fillRect(tx - 2, ty - 2, 60, 60);
		if (s.thumbOk) {
			GX_LoadTexObj(&s.thumb, GX_TEXMAP0);
			g.setTEV(GX_MODULATE);
			u8 al = (u8)((s.present ? 255 : 110) * p1);
			g.setColor((GXColor){255, 255, 255, al}); g.drawImage(0, tx, ty, 56, 56, 0, 1, 0, 1);
			g.setTEV(GX_PASSCLR);
		} else {
			GXColor q[4] = { {40, 56, 120, 255}, {30, 40, 100, 255}, {10, 16, 56, 255}, {30, 40, 100, 255} };
			for (int k = 0; k < 4; k++) q[k].a = (u8)(255 * p1);
			g.setColor(q); g.fillRect(tx, ty, 56, 56);
		}
		// text
		char nm[48], buf[64];
		if (s.title[0]) snprintf(nm, sizeof(nm), "%s", s.title); else snprintf(nm, sizeof(nm), "Part %d", i + 1);
		fitText(nm, 23, 190, buf, sizeof(buf));
		drawText(g, rx + 124, ry + 6, 23, buf, s.present ? WHITE : DIMTXT, p1 * dim + (s.present ? 0 : 0.25f));
		if (s.present) {
			const char* fn = strrchr(s.path, '/'); fn = fn ? fn + 1 : s.path;
			fitText(fn, 17, 190, buf, sizeof(buf));
			drawText(g, rx + 124, ry + 37, 17, buf, DIMTXT, p1);
			drawTextRight(g, rx + PW - 16, ry + 6, 17, "Ready", LABEL, p1);
			if (s.size >= (1u << 20)) snprintf(buf, sizeof(buf), "%u MB", (s.size + (1u << 19)) >> 20);
			else snprintf(buf, sizeof(buf), "%u KB", s.size >> 10);
			drawTextRight(g, rx + PW - 16, ry + 37, 17, buf, WHITE, p1);
		} else {
			drawText(g, rx + 124, ry + 37, 17, "Empty", DIMTXT, p1);
		}
		if (!inCmd && i == sel) { handTx = PX + ox1 + 8; handTy = ry + 20; }
	}

	// -- command window
	drawWindow(g, CX + ox2, CY, CW, CH, p2);
	static const char* cmdNames[CMD_COUNT] = { "Play", "Settings", "Controls", "Credits", "Quit" };
	for (int i = 0; i < CMD_COUNT; i++) {
		int cy = CY + 18 + i * 34;
		bool disabled = (i == CMD_PLAY && !slots[sel].present);
		drawText(g, CX + ox2 + 56, cy + 3, 20, cmdNames[i], disabled ? DIMTXT : WHITE, p2);
		if (inCmd && i == cmdSel) { handTx = CX + ox2 + 6; handTy = cy + 1; }
	}

	// -- storage window
	drawWindow(g, SX + ox3, SY, SW, SH, p3);
	drawText(g, SX + ox3 + 14, SY + 8, 17, "Storage", LABEL, p3);
	drawText(g, SX + ox3 + 14, SY + 30, 16, "Disc", WHITE, p3);
	drawTextRight(g, SX + ox3 + SW - 14, SY + 30, 16, dvdOk ? "ready" : "none", dvdOk ? WHITE : DIMTXT, p3);
	drawText(g, SX + ox3 + 14, SY + 52, 16, "SD", WHITE, p3);
	drawTextRight(g, SX + ox3 + SW - 14, SY + 52, 16, sdOk ? "ready" : "none", sdOk ? WHITE : DIMTXT, p3);

	// -- info window
	drawWindow(g, IX, IY + oy4, IW, IH, p4);
	{
		Slot& s = slots[sel]; char buf[128], line[160];
		if (s.title[0]) snprintf(line, sizeof(line), "Part %d - %s", sel + 1, s.title); else snprintf(line, sizeof(line), "Part %d", sel + 1);
		drawText(g, IX + 20, IY + oy4 + 8, 25, line, s.present ? WHITE : DIMTXT, p4);
		if (s.present) {
			snprintf(line, sizeof(line), "%s: %s", s.src ? "SD card" : "Disc", s.path);
			fitText(line, 16, IW - 40, buf, sizeof(buf));
			drawText(g, IX + 20, IY + oy4 + 42, 16, buf, LABEL, p4);
			drawText(g, IX + 20, IY + oy4 + 66, 16, "Press A to start this part", DIMTXT, p4);
		} else {
			drawText(g, IX + 20, IY + oy4 + 42, 16, "Empty - no ROM file for this part", DIMTXT, p4);
			snprintf(line, sizeof(line), "Add part%d.z64 to ff7/ (disc) or the SD card", sel + 1);
			fitText(line, 15, IW - 190, buf, sizeof(buf));
			drawText(g, IX + 20, IY + oy4 + 66, 15, buf, DIMTXT, p4);
		}
		drawTextRight(g, IX + IW - 20, IY + oy4 + 66, 15, "A: Select   B: Back", WHITE, p4 * 0.8f);
	}

	// -- hand cursor (slides, idles)
	if (!handInit) { handX = (float)handTx; handY = (float)handTy; handInit = true; }
	float dtf = (lastT ? (now - lastT) : 16) / 1000.0f; if (dtf > 0.1f) dtf = 0.1f;
	float k = 1 - expf(-dtf * 16.0f);
	handX += (handTx - handX) * k; handY += (handTy - handY) * k;
	drawHand(g, (int)(handX + sinf(tt * 6.0f) * 3.0f), (int)handY, p1);

	// -- credits overlay
	if (mode == MODE_CREDITS) {
		float c = easeOut((now - screenT0) / 1000.0f / 0.3f);
		g.setTEV(GX_PASSCLR); g.enableBlending(true);
		g.setColor((GXColor){0, 0, 0, (u8)(190 * c)}); g.fillRect(0, 0, 640, 480);
		int wy = 52 + (int)((1 - c) * 30);
		drawWindow(g, 50, wy, 540, 346, c);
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
			char buf[96]; fitText(L[i], 16, 490, buf, sizeof(buf));
			drawText(g, 78, wy + 60 + i * 26 + (i >= 1 ? 6 : 0) + (i >= 3 ? 6 : 0) + (i >= 5 ? 6 : 0), 16, buf, (i == 1 || i == 2) ? LABEL : WHITE, c);
		}
		drawTextRight(g, 566, wy + 346 - 30, 15, "B: Back", WHITE, c * 0.8f);
	}

	// -- loading / error banner
	if (pendingLaunch >= 0 || busy) {
		g.setTEV(GX_PASSCLR); g.enableBlending(true);
		g.setColor((GXColor){0, 0, 0, 140}); g.fillRect(0, 0, 640, 480);
		drawWindow(g, 170, 190, 300, 90, 1.0f);
		const char* m = "Loading...";
		drawText(g, 320 - (int)(textWidth(m, 28) / 2), 204, 28, m, WHITE, 1.0f);
		char buf[64]; snprintf(buf, sizeof(buf), "Part %d", (pendingLaunch >= 0 ? pendingLaunch : sel) + 1);
		drawText(g, 320 - (int)(textWidth(buf, 18) / 2), 242, 18, buf, LABEL, 1.0f);
	} else if (errMsg[0] && now - errT0 < 3000) {
		g.setTEV(GX_PASSCLR); g.enableBlending(true);
		g.setColor((GXColor){0, 0, 0, 120}); g.fillRect(0, 0, 640, 480);
		drawWindow(g, 120, 190, 400, 80, 1.0f);
		drawText(g, 320 - (int)(textWidth(errMsg, 20) / 2), 218, 20, errMsg, WHITE, 1.0f);
	}
	g.setTEV(GX_PASSCLR);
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
	if (!busy && pendingLaunch < 0) {
		unsigned long long now = nowMs();
		if (mode == MODE_CREDITS) {
			if (p.b || p.a) { mode = MODE_MAIN; openedNow(); screenT0 = now - 400; }
		} else if (!inCmd) {
			if (p.up) sel = (sel + 3) % 4;
			if (p.down) sel = (sel + 1) % 4;
			if (p.right) inCmd = true;
			if (p.left) { /* nothing left of the parts window */ }
			if (p.a) {
				if (slots[sel].present) requestLaunch(sel);
				else { shakeSlot = sel; shakeT0 = now; FM_LOG("ff7menu: slot %d empty - refused", sel + 1); }
			}
		} else {
			if (p.up) cmdSel = (cmdSel + CMD_COUNT - 1) % CMD_COUNT;
			if (p.down) cmdSel = (cmdSel + 1) % CMD_COUNT;
			if (p.left || p.b) inCmd = false;
			if (p.a) activate(cmdSel);
		}
	}
	drawScene(g, customBg);
	lastT = nowMs();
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

void FF7Menu::stockFrame(Graphics& g)
{
	if (!pMenuContext || pMenuContext->getActiveFrame() != pMenuContext->getFrame(MenuContext::FRAME_MAIN)) { Pads p; input(p); return; }
	Pads p; input(p);
	drawText(g, 48, 420, 17, "B: back to the Parts menu", WHITE, 0.9f);
	g.setTEV(GX_PASSCLR);
	if (p.b) {
		FM_LOG("ff7menu: back to parts menu");
		mode = MODE_MAIN; inCmd = false; handInit = false; openedNow();
		menu::Input::getInstance().clearInputData();
		thumbsLoaded = false; // MenuBackground/thumbs reload lazily
	}
}

// ---------------------------------------------------------------- launching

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
		FM_LOG("ff7menu: returned from part %d to the parts menu", idx + 1);
	}
	busy = false; mode = MODE_MAIN; inCmd = false; handInit = false; thumbsLoaded = false; memLogged = false; frameNo = 0;
	openedNow();
	menu::Input::getInstance().clearInputData();
	return;
fail:
	busy = false; pendingLaunch = -1; errT0 = nowMs(); thumbsLoaded = false;
	openedNow();
}

} //namespace menu
