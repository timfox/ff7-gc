/* FF7Menu - front menu styled like an RPG main menu: up to eight ROM slots (Part 1..8, four rows visible, scrolls),
 * a command window, blue gradient windows, hand cursor. Everything is drawn
 * procedurally; the only compiled-in asset is the DejaVu Sans Bold font atlas
 * (FF7Font.inc, Bitstream Vera licence). Art (backgrounds, thumbnails) is loaded
 * at runtime from disc/SD. Hooks: Gui::draw() calls draw()/afterFrame().
 *
 * Disc / SD layout (see docs in the report):
 *   disc:  ff7/part1.z64 .. part8.z64 (.n64/.v64 ok), ff7/parts.txt, ff7menu_th01.tpl ..
 *   SD:    sd:/ff7-gc/roms/part1.z64 .. (or sd:/ff7-gc/part1.z64), sd:/ff7-gc/parts.txt
 */
#ifndef FF7MENU_H
#define FF7MENU_H

#include "../libgui/GraphicsGX.h"

namespace menu { class Frame; }

namespace menu {

// Shared one-time DVD drive init (cached): the drive is reset at most once per boot.
bool ff7menu_dvd_ok();
// Called from Graphics::setInGameVMode() when a ROM starts.
void ff7menu_draw_loading_screen(Graphics& gfx);

class FF7Menu
{
public:
	static FF7Menu& getInstance() { static FF7Menu o; return o; }
	// true while the FF7-style screens own the display (not in stock Settings)
	bool isActive() const { return mode != MODE_STOCK; }
	// Per-frame: input + draw everything (background already drawn). Called between drawInit and swapBuffers.
	void draw(Graphics& gfx, bool customBg);
	bool isBusy() const { return busy; } // a ROM is loading/running: do not (re)load menu art
	void drawFallbackBg(Graphics& gfx);   // plain dark gradient when no background art exists
	// While the stock settings are shown: B on its main screen returns here; also draws a hint.
	void stockFrame(Graphics& gfx);
	// Before a stock frame is drawn: if the stock code went back to its own main screen, return to the parts menu
	// instead (the stock main screen carries the old emulator logo and must never be shown).
	void stockPoll();
	// After swapBuffers: runs a pending ROM launch outside of the frame.
	void afterFrame();
	// Replaces the old black "Starting ROM" screen: sets its own GX state, clears and draws the loading window.
	void drawLoadingScreen(Graphics& gfx);

private:
	FF7Menu();
	enum Mode { MODE_MAIN, MODE_CREDITS, MODE_STOCK };
	enum { MAX_SLOTS = 8, VISIBLE_ROWS = 4 };
	enum Cmd { CMD_PLAY, CMD_SETTINGS, CMD_CONTROLS, CMD_CREDITS, CMD_QUIT, CMD_COUNT };
	struct Slot {
		bool present; int src;            // src 0 = disc, 1 = SD
		char path[96];                    // SD path or disc FST name
		unsigned size; char title[40];
		void* thumbMem; GXTexObj thumb; bool thumbOk;
	};
	struct Pads { bool up, down, left, right, a, b; };

	void scan();
	void loadThumbs();
	void freeThumbs();
	bool loadThumb(int i);
	void readNames();
	void applyDiscSettings();
	void input(Pads& p);
	void drawScene(Graphics& gfx, bool customBg);
	void drawWindow(Graphics& gfx, int x, int y, int w, int h, float a, bool opaque = false);
	void drawText(Graphics& gfx, int x, int y, float size, const char* s, GXColor c, float a, bool shadow = true);
	void drawTextRight(Graphics& gfx, int xr, int y, float size, const char* s, GXColor c, float a);
	float textWidth(const char* s, float size);
	void drawHand(Graphics& gfx, int x, int y, float a);
	void drawGrad(Graphics& gfx, int x, int y, int w, int h, GXColor top, GXColor bot);
	void fitText(const char* s, float size, int maxw, char* out, int outsz);
	void activate(int cmd);
	void requestLaunch(int slot);
	void doLaunch();
	void logMem(const char* tag);
	void enterStock(int frameIndex);
	void openedNow();
	void loadingWindow(Graphics& gfx, float a);
	void setLoadingInfo(int part);
	void menuSoundPlay();
	void menuSoundSuspend();
	void menuSoundResume();
	bool stockMessage(const Pads& p);       // stock MessageBox active: handle A/B, true while it is up
	void drawStockMessage(Graphics& gfx);

	Mode mode;
	bool scanned, sdOk, dvdOk, thumbsLoaded, fontReady;
	Slot slots[MAX_SLOTS];
	int sel, cmdSel, top; bool inCmd;
	unsigned long long t0, lastT, shakeT0, screenT0, holdT0, lastRepeat;
	int shakeSlot, pendingLaunch, launchFrames, frameNo;
	bool busy, memLogged, prevA, prevB, prevU, prevD, prevL, prevR;
	float handX, handY; bool handInit;
	char errMsg[64]; unsigned long long errT0, msgT0;
	bool msgUp;
	GXTexObj fontObj;
};

} //namespace menu
#endif
