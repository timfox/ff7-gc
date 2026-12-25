#ifdef FF7_DIAG
extern "C" void ff7_diag_printf(const char* fmt, ...);
#endif
#include <ogc/system.h>
#include <malloc.h>
/**
 * glN64_GX - VI.cpp
 * Copyright (C) 2003 Orkin
 * Copyright (C) 2008, 2009 sepp256 (Port to Wii/Gamecube/PS3)
 *
 * glN64 homepage: http://gln64.emulation64.com
 * Wii64 homepage: http://www.emulatemii.com
 * email address: sepp256@gmail.com
 *
**/

#ifdef __GX__
#include <stdio.h>
#include <gccore.h>
#include <malloc.h>
#include <ogc/lwp_heap.h>
#include "../libgui/IPLFont.h"
#include "../menu/MenuResources.h"
#include "../gui/DEBUG.h"
#include "../main/timers.h"
#include "../main/wii64config.h"
//#include "Textures.h"
#endif // __GX__

#include <math.h>
#include "glN64.h"
#include "Types.h"
#include "VI.h"
#include "RDP.h"
#include "OpenGL.h"
#include "N64.h"
#include "gSP.h"
#include "gDP.h"
#include "RSP.h"
#include "FrameBuffer.h"
#include "Debug.h"
#include "F3D.h"
#ifdef __GX__
#include "Textures.h"
#endif // __GX__

VIInfo VI;

extern GXRModeObj *vmode, *rmode;
extern int GX_xfb_offset;

#ifdef __GX__
char printToScreen;
char showFPSonScreen;
char renderCpuFramebuffer;

/*bool updateDEBUGflag;
bool new_fb;
unsigned int* xfb[2];
int which_fb;*/
#endif // __GX__

static u32 widthPrev = 0;

void VI_UpdateSize()
{
	f32 xScale = _FIXED2FLOAT( _SHIFTR( *REG.VI_X_SCALE, 0, 12 ), 10 );
	//f32 xOffset = _FIXED2FLOAT( _SHIFTR( *REG.VI_X_SCALE, 16, 12 ), 10 );

	f32 yScale = _FIXED2FLOAT( _SHIFTR( *REG.VI_Y_SCALE, 0, 12 ), 10 );
	//f32 yOffset = _FIXED2FLOAT( _SHIFTR( *REG.VI_Y_SCALE, 16, 12 ), 10 );

	u32 hEnd = _SHIFTR( *REG.VI_H_START, 0, 10 );
	u32 hStart = _SHIFTR( *REG.VI_H_START, 16, 10 );

	u32 vEnd = _SHIFTR( *REG.VI_V_START, 0, 10 );
	u32 vStart = _SHIFTR( *REG.VI_V_START, 16, 10 );

	u32 width = _SHIFTR( *REG.VI_WIDTH, 0, 12 );
	VI.width = hEnd == hStart ? width : lrint(abs((long)(hEnd - hStart)) * xScale / 2) * 2;
	
	yScale *= width  / VI.width;
	vEnd   += vStart % 2;
	vStart += vEnd   % 2;
	vStart  = vStart / 2 - 1;
	vEnd    = vEnd   / 2 + 1;

	VI.height = lrint(abs((long)(vEnd - vStart)) * yScale / 2) * 2;

	if (VI.width == 0) VI.width = 320;
	if (VI.height == 0) VI.height = 240;

	{	// the video mode changed: forget the drawn height (RDP.cpp), it is learnt again from the scissors
		extern float RDP_lleScissorMax;
		static u32 vStartPrev, yScalePrev, widthRegPrev;
		const u32 vs = *REG.VI_V_START, ys = *REG.VI_Y_SCALE, wr = *REG.VI_WIDTH;
		if (vs != vStartPrev || ys != yScalePrev || wr != widthRegPrev) RDP_lleScissorMax = 0.0f;
		vStartPrev = vs; yScalePrev = ys; widthRegPrev = wr;
	}
	if (VI.width != widthPrev)
	{
		if (widthPrev != 0)
		{
			FrameBuffer_RemoveBuffersOfWidth( widthPrev );
			FrameBuffer_RemoveBuffersOfWidth( VI.width );
		}

		widthPrev = VI.width;
	}
}


static char using_240p = 0;
static char oldNativeOutputSetting = NATIVEOUT_DISABLE;
extern "C" void switchTo240p(bool is_pal);
extern "C" void switchToNormalVideo();
extern "C" int getEfbHeight();
extern void gfx_set_window(int x, int y, int width, int height);
extern void OGL_UpdateScale();

void GX_CheckResChange() {
	// Detect resolution change (if we'd gone back to the menu)
	int efbHeight = getEfbHeight(), dims_changed = 0;
	if((using_240p && efbHeight > 264) || (!using_240p && efbHeight <= 264)) {
		using_240p = efbHeight <= 264;
		dims_changed = 1;
	}
	// 
	// Detect internal res change or setting change.
	if (dims_changed || (oldNativeOutputSetting != nativeOutput)) {
		int new_h = _SHIFTR( *REG.VI_V_SYNC, 0, 10 );

		// Decide if we should be in 240p
		bool want_240p = (nativeOutput == NATIVEOUT_ENABLE) && (new_h % 2);

		if (want_240p && !using_240p) {
			switchTo240p(new_h > 525);
			using_240p = true;
			gfx_set_window(0, 0, 640, 240);
			OGL_UpdateScale();
		}
		else if (!want_240p && using_240p || (oldNativeOutputSetting == NATIVEOUT_ENABLE)) {
			switchToNormalVideo();
			using_240p = false;
			if (screenMode == SCREENMODE_16x9_PILLARBOX)
				gfx_set_window( 80, 0, 480, 480);
			else
				gfx_set_window( 0, 0, 640, 480);
			OGL_UpdateScale();
		}
		oldNativeOutputSetting = nativeOutput;
	}
}

extern void RDP_LLEFlushTris();
#ifdef __GX__
// Low-level RDP games (libdragon rdpq) render one displayed frame as several SYNC_FULL lists (pepa's battle: scene,
// overlay, UI) into the same colour image, and keep rendering the next frame into another buffer while the VI still
// shows this one. The EFB is the only framebuffer here, so copying it at VI time can catch it half-way through the
// next frame. Present it when the game flips the VI origin instead: at that point the buffer is complete.
void RDP_lleNoteOrigin(u32 origin);	// RDP.cpp
static unsigned int viSinceOrigin = 0, viOriginPeriod = 0, viOriginCount = 0;
// Frame completion: the game finished a screen buffer when it starts drawing into a different one. Present then,
// from the EFB, which holds exactly that finished frame. viSinceBoundary counts VIs since the last such present.
static unsigned int viSinceBoundary = 0, viBoundaryCount = 0;
static BOOL VI_GX_boundaryActive()
{
	return (viBoundaryCount >= 4 && viSinceBoundary < 40) ? TRUE : FALSE;
}
void VI_GX_frameDone()
{
	extern unsigned int RDP_lleFrames;
	if (RDP_lleFrames == 0 || OGL.frameBufferTextures) return;
	viBoundaryCount++;
	viSinceBoundary = 0;
	if (gSP.changed & CHANGED_COLORBUFFER)
		VI_GX_presentEFB();
}

extern "C" void VI_GX_originWritten(unsigned int newOrigin)
{
	extern unsigned int RDP_lleFrames;
	if (RDP_lleFrames == 0 || OGL.frameBufferTextures)
		return;
	RDP_lleNoteOrigin( newOrigin );
	if (viOriginCount < 4 && ++viOriginCount > 1)
		viOriginPeriod = viSinceOrigin;
	else if (viOriginCount >= 4)
		viOriginPeriod = (viOriginPeriod * 3 + viSinceOrigin) / 4;
	viSinceOrigin = 0;
	// Once frame completion is tracked (see VI_GX_frameDone), a flip must not present: the EFB may already hold the
	// first part of the NEXT frame (a half-drawn picture, missing panel / characters).
	if (VI_GX_boundaryActive())
		return;
	if (gSP.changed & CHANGED_COLORBUFFER)
		VI_GX_presentEFB();
}

// VI-time fallback for games that never flip the origin (single buffered): present as before
static BOOL VI_GX_presentAtVI()
{
	extern unsigned int RDP_lleFrames;
	if (RDP_lleFrames == 0 || OGL.frameBufferTextures || viOriginCount < 2)
		return TRUE;
	if (VI_GX_boundaryActive())
		return FALSE;
	return (++viSinceOrigin > 2 * viOriginPeriod + 4) ? TRUE : FALSE;
}

// Copy the finished EFB to the XFB (and clear the EFB).
void VI_GX_presentEFB()
{
	VI_GX_cleanUp();
#ifdef HW_DOL
	VI_GX_showLoadIcon();
#endif
	VI_GX_showFPS();
	VI_GX_showDEBUG();
	{	// A low-level RDP game owns its colour images: frames that only redraw part of the screen (pepa's battle
		// UI on top of a scene drawn earlier) rely on the rest of the buffer still being there, so do not clear.
		extern unsigned int RDP_lleFrames;
		extern float RDP_lleScissorMax;
		// Rows below the game's own image (it draws RDP_lleScissorMax game rows; VI.height may be a few rows more) hold
		// whatever the EFB had there: copy only the image rows to the XFB and keep the rest of the XFB black.
		// Display copy only: neither the EFB nor RDRAM is written. A game that draws every row gets the full copy.
		u32 xr = vmode->xfbHeight;
		if (RDP_lleFrames && RDP_lleScissorMax >= 16.0f && VI.height > 0 && vmode->efbHeight > 0)
		{
			const float efbY = OGL.GXorigY + RDP_lleScissorMax * OGL.GXscaleY;
			const u32 r = ((u32)(efbY * (float)vmode->xfbHeight / (float)vmode->efbHeight + 0.5f)) & ~1u;
			if (r >= 16 && r < xr) xr = r;
		}
		if (xr < vmode->xfbHeight)
		{
			static u32 blanked[4] = { 0, 0, 0, 0 };
			const u32 w = VI.which_fb & 3;
			if (blanked[w] != xr)
			{	// first reduced copy into this XFB (or a new height): black out the rows the copy will not write
				GX_DrawDone();
				u32 *p = (u32*)VI.xfb[VI.which_fb] + (xr * vmode->fbWidth) / 2;
				const u32 n = ((u32)vmode->xfbHeight - xr) * vmode->fbWidth / 2;
				for (u32 i = 0; i < n; i++) p[i] = 0x10801080;	// YUY2 black
				DCFlushRange(p, n * 4);
				blanked[w] = xr;
			}
			const u32 er = (u32)((float)xr * (float)vmode->efbHeight / (float)vmode->xfbHeight + 0.5f);
			GX_SetDispCopySrc( 0, 0, vmode->fbWidth, er );
			GX_SetDispCopyDst( vmode->fbWidth, xr );
			GX_SetDispCopyYScale( GX_GetYScaleFactor( er, xr ) );
			GX_CopyDisp(VI.xfb[VI.which_fb], GX_FALSE);
			GX_SetDispCopySrc( 0, 0, vmode->fbWidth, vmode->efbHeight );
			GX_SetDispCopyDst( vmode->fbWidth, vmode->xfbHeight );
			GX_SetDispCopyYScale( GX_GetYScaleFactor( vmode->efbHeight, vmode->xfbHeight ) );
		}
		else
		{
			GX_CopyDisp(VI.xfb[VI.which_fb], RDP_lleFrames ? GX_FALSE : GX_TRUE);
		}
	}
	GX_SetDrawSync(VI.which_fb);
	gSP.changed &= ~CHANGED_COLORBUFFER;
}
#endif // __GX__

void VI_UpdateScreen()
{
	RDP_LLEFlushTris();
#ifdef __GX__
	if (viSinceBoundary < 1000000) viSinceBoundary++;
#endif
	if (GBI.current && GBI.current->type == F3DGOLDEN) {
		F3DGOLDEN_NewFrame();
	}

#ifndef __GX__
	glFinish();

	if (OGL.frameBufferTextures)
	{
		FrameBuffer *current = FrameBuffer_FindBuffer( *REG.VI_ORIGIN );

		if ((*REG.VI_ORIGIN != VI.lastOrigin) || ((current) && current->changed))
		{
			if (gDP.colorImage.changed)
			{
				FrameBuffer_SaveBuffer( gDP.colorImage.address, gDP.colorImage.size, gDP.colorImage.width, gDP.colorImage.height );
				gDP.colorImage.changed = FALSE;
			}

			FrameBuffer_RenderBuffer( *REG.VI_ORIGIN );

			gDP.colorImage.changed = FALSE;
			VI.lastOrigin = *REG.VI_ORIGIN;
#ifdef DEBUG
			while (Debug.paused && !Debug.step);
			Debug.step = FALSE;
#endif
		}
	}
	else
	{
		if (gSP.changed & CHANGED_COLORBUFFER)
		{
#ifndef __LINUX__
			SwapBuffers( OGL.hDC );
#else
			OGL_SwapBuffers();
#endif
			gSP.changed &= ~CHANGED_COLORBUFFER;
#ifdef DEBUG
			while (Debug.paused && !Debug.step);
			Debug.step = FALSE;
#endif
		}
	}
	glFinish();
#else // !__GX__
	// Once the ROM has run low-level RDP frames (SYNC_FULL), the EFB is the truth, not the RDRAM framebuffer
	if ((renderCpuFramebuffer && RDP_lleFrames == 0) || (RSP.DList == 0))
	{
		//Only render N64 framebuffer in RDRAM and not EFB
		VI_GX_cleanUp();
		VI_GX_renderCpuFramebuffer();
#ifdef HW_DOL
		VI_GX_showLoadIcon();
#endif
		VI_GX_showFPS();
		VI_GX_showDEBUG();
		GX_CopyDisp(VI.xfb[VI.which_fb], GX_TRUE);
		GX_SetDrawSync(VI.which_fb);
	}
	else if (OGL.frameBufferTextures)
	{
		FrameBuffer *current = FrameBuffer_FindBuffer( *REG.VI_ORIGIN );

		if ((*REG.VI_ORIGIN != VI.lastOrigin) || ((current) && current->changed))
		{
			FrameBuffer_IncrementVIcount();
			if (gDP.colorImage.changed)
			{
				FrameBuffer_SaveBuffer( gDP.colorImage.address, gDP.colorImage.size, gDP.colorImage.width, gDP.colorImage.height );
				gDP.colorImage.changed = FALSE;
			}

			FrameBuffer_RenderBuffer( *REG.VI_ORIGIN );

			//Draw DEBUG to screen
			VI_GX_cleanUp();
#ifdef HW_DOL
			VI_GX_showLoadIcon();
#endif
			VI_GX_showFPS();
			VI_GX_showDEBUG();
			//Copy EFB->XFB
			GX_CopyDisp(VI.xfb[VI.which_fb], GX_TRUE);
			GX_SetDrawSync(VI.which_fb);

			//Restore current EFB
			FrameBuffer_RestoreBuffer( gDP.colorImage.address, gDP.colorImage.size, gDP.colorImage.width );

			gDP.colorImage.changed = FALSE;
			VI.lastOrigin = *REG.VI_ORIGIN;
		}
	}
	else
	{
		if ((gSP.changed & CHANGED_COLORBUFFER) && VI_GX_presentAtVI())
			VI_GX_presentEFB();
	}
#endif // __GX__

}

#ifdef __GX__
extern "C" {
extern int enableLoadIcon;
extern long long gettime();
extern unsigned int diff_sec(long long start,long long end);
extern unsigned int diff_usec(long long start,long long end);
};

void VI_GX_init() {
	//init_font();
/*	updateDEBUGflag = true;
	new_fb = false;
	which_fb = 1;*/
	VI.updateOSD = true;
	VI.EFBcleared = true;
	VI.copy_fb = false;
	VI.which_fb = 1;
}

void VI_GX_setFB(unsigned int* fb1, unsigned int* fb2){
	VI.xfb[0] = fb1;
	VI.xfb[1] = fb2;
}

unsigned int* VI_GX_getScreenPointer(){ return VI.xfb[VI.which_fb]; }

void VI_GX_clearEFB(){
	GX_SetZMode(GX_ENABLE,GX_ALWAYS,GX_TRUE);
	GX_SetCopyClear ((GXColor){0,0,0,255}, 0xFFFFFF);
	GX_CopyDisp (VI.xfb[VI.which_fb]+GX_xfb_offset, GX_TRUE);	//clear the EFB before executing new Dlist
	GX_DrawDone(); //Wait until EFB->XFB copy is complete
}

extern timers Timers;
extern float VILimit;

extern "C" { extern char t3d_osd[64], t3d_osd_tag[16]; extern unsigned int t3d_osd_frames; } /* rsp_hle/t3d_match.h */
// On-screen counter (Settings "FPS", disc ff7/settings.cfg "FPS = 1", or build with FF7_SHOWFPS=1).
// FPS = frames this plugin actually presented per second (every path below that copies the EFB to the XFB
// calls this once), so it also counts low-level RDP frames, which never reach new_frame()/DL/s.
// VI = N64 vertical interrupts per second of emulated time (60 = full speed NTSC).
void VI_GX_showFPS(){
	static unsigned presented = 0;
	static long long t0 = 0;
	static float fps = 0.0f;
	long long now = gettime();
	presented++;
	if (!t0) t0 = now;
	unsigned el = diff_usec(t0, now);
	if (el >= 500000) { fps = presented * 1000000.0f / el; presented = 0; t0 = now; }
#ifdef FF7_DIAG
	const bool t3dOsd = true;
#else
	const bool t3dOsd = showFPSonScreen;	// the tiny3d variant report is a debug aid: not in the clean (no-FPS) build
#endif
	if (t3d_osd_frames && !t3dOsd) t3d_osd_frames = 0;
	if (t3d_osd_frames) { /* tiny3d variant report: shown for ~5 s after the microcode set changes */
		GXColor c = {255,255,150,255};
		t3d_osd_frames--;
		menu::IplFont::getInstance().drawInit(c);
		menu::IplFont::getInstance().drawString(15,showFPSonScreen ? 55 : 35,t3d_osd, 0.8, false);
		GX_SetTevSwapMode(GX_TEVSTAGE0, GX_TEV_SWAP0, GX_TEV_SWAP0);
	}
#ifdef FF7_FRSUM
	{	// battle diagnosis: which RDP frame is presented, and how many frames completed since the last present
		extern unsigned int RDP_lleFrames; static unsigned int lastF; char cap[48];
		sprintf(cap, "f=%u d=%u", RDP_lleFrames, RDP_lleFrames - lastF); lastF = RDP_lleFrames;
		GXColor c = {255,255,255,255};
		menu::IplFont::getInstance().drawInit(c);
		menu::IplFont::getInstance().drawString(15,75,cap, 0.8, false);
		GX_SetTevSwapMode(GX_TEVSTAGE0, GX_TEV_SWAP0, GX_TEV_SWAP0);
	}
#endif
	if(showFPSonScreen) {
		char caption[72];

		sprintf(caption, "FPS %4.1f   VI %4.1f/s%s", fps, Timers.vis, t3d_osd_tag);

		GXColor fontColor = {150,255,150,255};
		menu::IplFont::getInstance().drawInit(fontColor);

		menu::IplFont::getInstance().drawString(40,428,caption, 1.0, false); // bottom-left, inside the overscan-safe area

		//reset swap table from GUI/DEBUG
		GX_SetTevSwapMode(GX_TEVSTAGE0, GX_TEV_SWAP0, GX_TEV_SWAP0);
	}
}

#ifdef HW_DOL
void VI_GX_showLoadIcon()
{
	if (enableLoadIcon == 0) return;
	enableLoadIcon = 0;
	float x = 530;
	float y = 30;
	float width = 80;
	float height = 56;

	Mtx44 GXprojection2D;
	Mtx GXmodelView2D;

	GXTexObj texObj;
//	GX_InitTexObj(&texObj, LoadingTexture, width, height, GX_TF_RGBA8, GX_CLAMP, GX_CLAMP, GX_FALSE);
	GX_InitTexObj(&texObj, LoadingTexture, width, height, GX_TF_RGB5A3, GX_CLAMP, GX_CLAMP, GX_FALSE);
	GX_LoadTexObj(&texObj, GX_TEXMAP0);

	guMtxIdentity(GXmodelView2D);
	GX_LoadPosMtxImm(GXmodelView2D,GX_PNMTX2);
	guOrtho(GXprojection2D, 0, 480, 0, 640, 0, 1);
	GX_LoadProjectionMtx(GXprojection2D, GX_ORTHOGRAPHIC); //load current 2D projection matrix
//	GX_SetViewport((f32) 0,(f32) 0,(f32) 640,(f32) 480, 0.0f, 1.0f);
	GX_SetViewport((f32) OGL.GXorigX,(f32) OGL.GXorigY,(f32) OGL.GXwidth,(f32) OGL.GXheight, 0.0f, 1.0f);
	GX_SetScissor((u32) 0,(u32) 0,(u32) OGL.width,(u32) OGL.height);	//Set to the same size as the viewport.

	GX_ClearVtxDesc();
	GX_SetVtxDesc(GX_VA_PTNMTXIDX, GX_PNMTX2);
	GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
	GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
	//set vertex attribute formats here
	GX_SetVtxAttrFmt(GX_VTXFMT1, GX_VA_POS, GX_POS_XY, GX_F32, 0);
	GX_SetVtxAttrFmt(GX_VTXFMT1, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);

	//disable textures
	GX_SetNumChans (0);
	GX_SetNumTexGens (1);
	GX_SetTevOrder (GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLORNULL);
	GX_SetTevOp (GX_TEVSTAGE0, GX_REPLACE);
	//set blend mode
	GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR); //Fix src alpha
	GX_SetColorUpdate(GX_ENABLE);
	GX_SetAlphaUpdate(GX_ENABLE);
	GX_SetDstAlpha(GX_DISABLE, 0xFF);
	GX_SetZMode(GX_DISABLE,GX_ALWAYS,GX_FALSE);
	GX_SetZTexture(GX_ZT_DISABLE,GX_TF_Z8,0);
	GX_SetZCompLoc(GX_TRUE);	// Do Z-compare before texturing.
	//set cull mode
	GX_SetCullMode (GX_CULL_NONE);

	GX_Begin(GX_QUADS, GX_VTXFMT1, 4);
		GX_Position2f32(x, y);
		GX_TexCoord2f32(0,0);
		GX_Position2f32(x+width, y);
		GX_TexCoord2f32(1,0);
		GX_Position2f32(x+width, y+height);
		GX_TexCoord2f32(1,1);
		GX_Position2f32(x, y+height);
		GX_TexCoord2f32(0,1);
	GX_End();
}
#endif

void VI_GX_updateDEBUG()
{
	VI.updateOSD = true;
}

extern char text[DEBUG_TEXT_HEIGHT][DEBUG_TEXT_WIDTH];

void VI_GX_showDEBUG()
{
#ifdef SHOW_DEBUG
	int i = 0;
	GXColor fontColor = {150, 255, 150, 255};
//	VI_GX_showStats();
	DEBUG_update();
	menu::IplFont::getInstance().drawInit(fontColor);
	if(printToScreen)
		for (i=0;i<DEBUG_TEXT_HEIGHT;i++)
			menu::IplFont::getInstance().drawString(10,(10*i+60),text[i], 0.5, false); 
	GX_SetTevSwapMode(GX_TEVSTAGE0, GX_TEV_SWAP0, GX_TEV_SWAP0);
#endif
}

#ifdef SHOW_DEBUG
	extern int CntTriProj, CntTriProjW, CntTriOther, CntTriNear, CntTriPolyOffset;
#endif

void VI_GX_showStats()
{
#ifdef SHOW_DEBUG
	sprintf(txtbuffer,"texCache: %d bytes in %d cached textures; %d FB textures; %d max textures",cache.cachedBytes,cache.numCached,frameBuffer.numBuffers, GX_MAX_TEXTURES);
	DEBUG_print(txtbuffer,DBG_CACHEINFO); 

	sprintf(txtbuffer,"TriMatr: %d Proj; %d ProjW; %d Other; %d ProjWnear; %d PolyOff",CntTriProj,CntTriProjW,CntTriOther,CntTriNear,CntTriPolyOffset);
	DEBUG_print(txtbuffer,DBG_CACHEINFO+1); 
	CntTriProj = 0;
	CntTriProjW = 0;
	CntTriOther = 0;
	CntTriNear = 0;
	CntTriPolyOffset = 0;

#endif
}

void VI_GX_cleanUp()
{
	GX_CheckResChange();
	
	GX_SetNumTevStages(1);
	GX_SetTevOp(GX_TEVSTAGE0,GX_MODULATE);

	GX_SetFog(GX_FOG_NONE,0,1,0,1,(GXColor){0,0,0,255});
	GX_SetViewport((f32) OGL.GXorigX,(f32) OGL.GXorigY,(f32) OGL.GXwidth,(f32) OGL.GXheight, 0.0f, 1.0f);
	GX_SetCoPlanar(GX_DISABLE);
	GX_SetClipMode(GX_CLIP_ENABLE);
	GX_SetScissor((u32) 0,(u32) 0,(u32) OGL.width,(u32) OGL.height);
	GX_SetAlphaCompare(GX_ALWAYS,0,GX_AOP_AND,GX_ALWAYS,0);
	GX_SetZCompLoc(GX_TRUE);	// Do Z-compare before texturing.
}

extern heap_cntrl* GXtexCache;

void VI_GX_renderCpuFramebuffer()
{
	//Only render N64 framebuffer in RDRAM and not EFB drawn by glN64
	if (!(*REG.VI_STATUS & 3)) //bpp != 16 or 32
	{
#ifdef SHOW_DEBUG
		sprintf(txtbuffer,"VI (CpuFramebuffer): No bits per pixel specified");
		DEBUG_print(txtbuffer,DBG_VIINFO); 
#endif
		return; 
	}
	if (!*REG.VI_H_START)
	{
#ifdef SHOW_DEBUG
		sprintf(txtbuffer,"VI (CpuFramebuffer): VI_H_START_REG is NULL");
		DEBUG_print(txtbuffer,DBG_VIINFO); 
#endif
		return; 
	}
	VI_UpdateSize();
	u32 FBtexW = (VI.width + 3) & ~3;
	u32 FBtexH = (VI.height + 3) & ~3;

	//Init texture cache heap if not yet inited
	if(!GXtexCache)
	{
		GXtexCache = (heap_cntrl*)malloc(sizeof(heap_cntrl));
#ifdef HW_RVL
		__lwp_heap_init(GXtexCache, TEXCACHE_LO,GX_TEXTURE_CACHE_SIZE, 32);
#else //HW_RVL
		void* ff7_tc = memalign(32,GX_TEXTURE_CACHE_SIZE);
#ifdef FF7_DIAG
		ff7_diag_printf("CPUFB texcache memalign(%u)=%p a1free=%u", (unsigned)GX_TEXTURE_CACHE_SIZE, ff7_tc, (unsigned)SYS_GetArena1Size());
#endif
		__lwp_heap_init(GXtexCache, ff7_tc,GX_TEXTURE_CACHE_SIZE, 32);
#endif //!HW_RVL
#ifdef SHOW_DEBUG
		DEBUG_registerHeap(GXtexCache, "TEX");
#endif
	}
	u16* FBtex = (u16*) __lwp_heap_allocate(GXtexCache,FBtexW*FBtexH*2+32);
	while (!FBtex && TextureCache_FreeOneTexture())
		FBtex = (u16*) __lwp_heap_allocate(GXtexCache,FBtexW*FBtexH*2+32);

	if (!FBtex)
	{
#ifdef SHOW_DEBUG
		sprintf(txtbuffer,"VI (CpuFramebuffer): out of texture cache");
		DEBUG_print(txtbuffer,DBG_VIINFO);
#endif
		return;
	}
	GXTexObj	FBtexObj;

	//N64 Framebuffer is in RGB5A1 format, so shift by 1 and retile.
	GX_RedirectWriteGatherPipe(FBtex);

	u32 address = RSP_SegmentToPhysical( *REG.VI_ORIGIN );
	u32 stride = *REG.VI_WIDTH * 2;

	if (*REG.VI_V_CURRENT_LINE & 1)
		address -= stride;

	u8 *src1 = &RDRAM[address - 8];
	u8 *src2 = src1 + stride;
	u8 *src3 = src2 + stride;
	u8 *src4 = src3 + stride;

	int rowpitch = stride * 4 - (FBtexW * 2);
	int rows = FBtexH >> 2;

	while (rows--) {
		int tiles = FBtexW >> 2;

		do {
			__asm__ volatile(
				"lwzu    0, 8(%0) \n"
				"lwz     3, 4(%0) \n"
				"lwzu    4, 8(%1) \n"
				"lwz     5, 4(%1) \n"
				"lwzu    6, 8(%2) \n"
				"lwz     7, 4(%2) \n"
				"lwzu    8, 8(%3) \n"
				"lwz     9, 4(%3) \n"

				"rotrwi  0, 0, 1 \n"
				"rotrwi  3, 3, 1 \n"
				"rotrwi  4, 4, 1 \n"
				"rotrwi  5, 5, 1 \n"
				"rotrwi  6, 6, 1 \n"
				"rotrwi  7, 7, 1 \n"
				"rotrwi  8, 8, 1 \n"
				"rotrwi  9, 9, 1 \n"

				"or  0, 0, %4 \n"
				"or  3, 3, %4 \n"
				"or  4, 4, %4 \n"
				"or  5, 5, %4 \n"
				"or  6, 6, %4 \n"
				"or  7, 7, %4 \n"
				"or  8, 8, %4 \n"
				"or  9, 9, %4 \n"

				"stw     0, 0(%5) \n"
				"stw     3, 0(%5) \n"
				"stw     4, 0(%5) \n"
				"stw     5, 0(%5) \n"
				"stw     6, 0(%5) \n"
				"stw     7, 0(%5) \n"
				"stw     8, 0(%5) \n"
				"stw     9, 0(%5) \n"
				: "+b" (src1), "+b" (src2), "+b" (src3), "+b" (src4)
				: "r" (0x80008000), "b" (wgPipe)
				: "r0", "r3", "r4", "r5", "r6", "r7", "r8", "r9",
				  "memory");
		} while (--tiles);

		src1 += rowpitch;
		src2 += rowpitch;
		src3 += rowpitch;
		src4 += rowpitch;
	}

	GX_RestoreWriteGatherPipe();

	//Initialize texture
	GX_InvalidateTexAll();
	GX_InitTexObj(&FBtexObj, FBtex, FBtexW, FBtexH, GX_TF_RGB5A3, GX_CLAMP, GX_CLAMP, GX_FALSE); 
	GX_LoadTexObj(&FBtexObj, GX_TEXMAP0);

	GX_SetBlendMode(GX_BM_NONE, GX_BL_ONE, GX_BL_ZERO, GX_LO_CLEAR); 
	GX_SetAlphaCompare(GX_ALWAYS,0,GX_AOP_AND,GX_ALWAYS,0);
	GX_SetZMode(GX_DISABLE,GX_ALWAYS,GX_FALSE);
	GX_SetCullMode (GX_CULL_NONE);
	GX_SetFog(GX_FOG_NONE,0.1,1.0,0.0,1.0,(GXColor) {0,0,0,255});

	Mtx44 GXprojection;
	guOrtho(GXprojection, 0, 480, 0, 640, 0.0f, 1.0f);
	GX_LoadProjectionMtx(GXprojection, GX_ORTHOGRAPHIC); 
	Mtx	GXmodelViewIdent;
	guMtxIdentity(GXmodelViewIdent);
	GX_LoadPosMtxImm(GXmodelViewIdent,GX_PNMTX0);
	GX_SetViewport((f32) OGL.GXorigX,(f32) OGL.GXorigY,(f32) OGL.GXwidth,(f32) OGL.GXheight, 0.0f, 1.0f);
	GX_SetScissor((u32) 0,(u32) 0,(u32) OGL.width,(u32) OGL.height);	//Set to the same size as the viewport.

	float u1, v1;

	u1 = (float)VI.width / (float)FBtexW;
	v1 = (float)VI.height / (float)FBtexH;

	//set vertex description
	GX_ClearVtxDesc();
	GX_SetVtxDesc(GX_VA_PTNMTXIDX, GX_PNMTX0);
	GX_SetVtxDesc(GX_VA_TEX0MTXIDX, GX_TEXMTX0);
	GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
	GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
	//set vertex attribute formats
	GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XY, GX_F32, 0);
	GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);

	//enable textures
	GX_SetNumChans (0);
	GX_SetNumTexGens (1);
	GX_SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);
	GX_SetNumTevStages (1);
	GX_SetTevOrder (GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
	GX_SetTevOp (GX_TEVSTAGE0, GX_REPLACE);

	GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
		GX_Position2f32( 0.0f, 0.0f );
		GX_TexCoord2f32( 0.0f, 0.0f );
		GX_Position2f32( 640.0f, 0.0f );
		GX_TexCoord2f32( u1, 0.0f );
		GX_Position2f32( 640.0f, 480.0f );
		GX_TexCoord2f32( u1, v1 );
		GX_Position2f32( 0.0f, 480.0f );
		GX_TexCoord2f32( 0.0f, v1 );
	GX_End();

	__lwp_heap_free(GXtexCache, FBtex);
}

void VI_GX_PreRetraceCallback(u32 retraceCnt)
{
	VI.which_fb ^= 1;
	VIDEO_SetPreRetraceCallback(NULL);
}

void VI_GX_DrawSyncCallback(u16 token)
{
	TextureCache_ReleaseRetired();

	VIDEO_SetNextFramebuffer(VI.xfb[token & 1]);
	VIDEO_Flush();
	VIDEO_SetPreRetraceCallback(VI_GX_PreRetraceCallback);
}
#endif // __GX__
