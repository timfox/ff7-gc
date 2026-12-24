/* MenuBackground - optional full-screen menu backgrounds loaded at runtime from
 * disc (menubg_bgNN.tpl / menubg/bgNN.tpl) or SD (sd:/menubg/bgNN.tpl,
 * sd:/wii64/menubg/bgNN.tpl), NN = 01..10. Nothing is compiled into the DOL.
 * Textures are GX TPL files (RGB565 or CMPR, 640x480). At most two are resident. */
#ifndef MENUBACKGROUND_H
#define MENUBACKGROUND_H

#include <stdio.h>
#include "GraphicsGX.h"

namespace menu {

class MenuBackground
{
public:
	static MenuBackground& getInstance() { static MenuBackground o; return o; }
	// Per-frame update + draw. Returns true if a custom background was drawn
	// (caller must then skip the original backdrop and logo).
	bool draw(Graphics& gfx);
	// Free every texture/file and forget state; menu reloads lazily on next draw().
	void freeAll();
	bool isActive() const { return active; }

private:
	MenuBackground();
	struct Slot {
		void* mem; GXTexObj obj; bool ready; int idx; // idx: file number 1..10
		unsigned int fmt, size, got, dataOff; FILE* fp; unsigned long long dvdOff; unsigned long long t0;
	};
	bool scan();
	bool beginLoad(Slot& s, int idx);
	bool stepLoad(Slot& s, int maxBytes);
	void freeSlot(Slot& s);
	void drawTex(Graphics& gfx, Slot& s, int alpha);

	bool scanned, active;
	int count, avail[10];      // available file numbers in order
	int curPos;                // position within avail[] of cur
	Slot cur, nxt;
	int state;                 // 0 hold, 1 fade
	unsigned long long stateT0;
	bool sdTried, dvdTried, dvdOk, sdOk;
};

} //namespace menu
#endif
