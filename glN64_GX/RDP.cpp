#include <string.h>
#include <stdio.h>
#include <math.h>
#include "../main/ff7_diag.h"
#include <ogc/system.h>
#include <malloc.h>
/**
 * glN64_GX - RDP.cpp
 * Copyright (C) 2003 Orkin
 * Copyright (C) 2008, 2009 sepp256 (Port to Wii/Gamecube/PS3)
 *
 * glN64 homepage: http://gln64.emulation64.com
 * Wii64 homepage: http://www.emulatemii.com
 * email address: sepp256@gmail.com
 *
**/

#ifdef __GX__
#include <gccore.h>
extern "C" {
#include "../main/gamehacks.h"
}
#endif // __GX__

#include "N64.h"
#include "RSP.h"
#include "GBI.h"
#include "gDP.h"
#include "Types.h"
#include "Debug.h"
#include "OpenGL.h"
#include "VI.h"
#include "DepthCopy.h"
#include "RDP.h"

void RDP_Unknown( u32 w0, u32 w1 )
{
#ifdef DEBUG
	DebugMsg( DEBUG_UNKNOWN, "RDP_Unknown\r\n" );
	DebugMsg( DEBUG_UNKNOWN, "\tUnknown RDP opcode %02X\r\n", _SHIFTR( w0, 24, 8 ) );
#endif
}

void RDP_NoOp( u32 w0, u32 w1 )
{
	gDPNoOp();
}

void RDP_SetCImg( u32 w0, u32 w1 )
{
	gDPSetColorImage( _SHIFTR( w0, 21,  3 ),		// fmt
		              _SHIFTR( w0, 19,  2 ),		// siz
                      _SHIFTR( w0,  0, 12 ) + 1,	// width
					  w1 );							// img
}

void RDP_SetZImg( u32 w0, u32 w1 )
{
	gDPSetDepthImage( w1 );	// img
}

void RDP_SetTImg( u32 w0, u32 w1 )
{
	gDPSetTextureImage( _SHIFTR( w0, 21,  3),		// fmt
						_SHIFTR( w0, 19,  2 ),		// siz
						_SHIFTR( w0,  0, 12 ) + 1,	// width
						w1 );						// img
}

void RDP_SetCombine( u32 w0, u32 w1 )
{
	gDPSetCombine( _SHIFTR( w0, 0, 24 ),	// muxs0
				   w1 );					// muxs1
}

void RDP_SetEnvColor( u32 w0, u32 w1 )
{
	gDPSetEnvColor( _SHIFTR( w1, 24, 8 ),		// r
					_SHIFTR( w1, 16, 8 ),		// g
					_SHIFTR( w1,  8, 8 ),		// b
					_SHIFTR( w1,  0, 8 ) );		// a
}

void RDP_SetPrimColor( u32 w0, u32 w1 )
{
	gDPSetPrimColor( _SHIFTL( w0,  8, 8 ),		// m
		             _SHIFTL( w0,  0, 8 ),		// l
					 _SHIFTR( w1, 24, 8 ),		// r
					 _SHIFTR( w1, 16, 8 ),		// g
					 _SHIFTR( w1,  8, 8 ),		// b
					 _SHIFTR( w1,  0, 8 ) );	// a

}

void RDP_SetBlendColor( u32 w0, u32 w1 )
{
	gDPSetBlendColor( _SHIFTR( w1, 24, 8 ),		// r
			 		  _SHIFTR( w1, 16, 8 ),		// g
					  _SHIFTR( w1,  8, 8 ),		// b
					  _SHIFTR( w1,  0, 8 ) );	// a
}

void RDP_SetFogColor( u32 w0, u32 w1 )
{
	gDPSetFogColor( _SHIFTR( w1, 24, 8 ),		// r
					_SHIFTR( w1, 16, 8 ),		// g
					_SHIFTR( w1,  8, 8 ),		// b
					_SHIFTR( w1,  0, 8 ) );		// a
}

void RDP_SetFillColor( u32 w0, u32 w1 )
{
	gDPSetFillColor( w1 );
}

void RDP_FillRect( u32 w0, u32 w1 )
{
	gDPFillRectangle( _SHIFTR( w1, 14, 10 ),		// ulx
					  _SHIFTR( w1,  2, 10 ),		// uly
					  _SHIFTR( w0, 14, 10 ) + 1,	// lrx
					  _SHIFTR( w0,  2, 10 ) + 1 );	// lry
}

void RDP_SetTile( u32 w0, u32 w1 )
{
	gDPSetTile( _SHIFTR( w0, 21, 3 ),	// fmt
	            _SHIFTR( w0, 19, 2 ),	// siz
	            _SHIFTR( w0,  9, 9 ),	// line
				_SHIFTR( w0,  0, 9 ),	// tmem
				_SHIFTR( w1, 24, 3 ),	// tile
				_SHIFTR( w1, 20, 4 ),	// palette
				_SHIFTR( w1, 18, 2 ),	// cmt
				_SHIFTR( w1,  8, 2 ),	// cms
				_SHIFTR( w1, 14, 4 ),	// maskt
				_SHIFTR( w1,  4, 4 ),	// masks
				_SHIFTR( w1, 10, 4 ),	// shiftt
				_SHIFTR( w1,  0, 4 ) );	// shifts
}

void RDP_LoadTile( u32 w0, u32 w1 )
{
	gDPLoadTile( _SHIFTR( w1, 24,  3 ),		// tile
		         _SHIFTR( w0, 12, 12 ),		// uls
				 _SHIFTR( w0,  0, 12 ),		// ult
				 _SHIFTR( w1, 12, 12 ),		// lrs
				 _SHIFTR( w1,  0, 12 ) );	// lrt
}

void RDP_LoadBlock( u32 w0, u32 w1 )
{
	gDPLoadBlock( _SHIFTR( w1, 24,  3 ),	// tile
		          _SHIFTR( w0, 12, 12 ),	// uls
				  _SHIFTR( w0,  0, 12 ),	// ult
				  _SHIFTR( w1, 12, 12 ),	// lrs
				  _SHIFTR( w1,  0, 12 ) );	// dxt
}

void RDP_SetTileSize( u32 w0, u32 w1 )
{
	gDPSetTileSize( _SHIFTR( w1, 24,  3 ),		// tile
		            _SHIFTR( w0, 12, 12 ),		// uls
				    _SHIFTR( w0,  0, 12 ),		// ult
				    _SHIFTR( w1, 12, 12 ),		// lrs
				    _SHIFTR( w1,  0, 12 ) );	// lrt
}

void RDP_LoadTLUT( u32 w0, u32 w1 )
{
	gDPLoadTLUT( _SHIFTR( w1, 24,  3 ),	// tile
		          _SHIFTR( w0, 12, 12 ),	// uls
				  _SHIFTR( w0,  0, 12 ),	// ult
				  _SHIFTR( w1, 12, 12 ),	// lrs
				  _SHIFTR( w1,  0, 12 ) );	// lrt
}

void RDP_SetOtherMode( u32 w0, u32 w1 )
{
	gDPSetOtherMode( _SHIFTR( w0, 0, 24 ),	// mode0
					 w1 );					// mode1
}

void RDP_SetPrimDepth( u32 w0, u32 w1 )
{
	gDPSetPrimDepth( _SHIFTR( w1, 16, 16 ),		// z
		             _SHIFTR( w1,  0, 16 ) );	// dz
}

void RDP_SetScissor( u32 w0, u32 w1 )
{
	gDPSetScissor( _SHIFTR( w1, 24, 2 ),							// mode
		           _FIXED2FLOAT( (u16)_SHIFTR( w0, 12, 12 ), 2 ),	// ulx
				   _FIXED2FLOAT( (u16)_SHIFTR( w0,  0, 12 ), 2 ),	// uly
				   _FIXED2FLOAT( (u16)_SHIFTR( w1, 12, 12 ), 2 ),	// lrx
				   _FIXED2FLOAT( (u16)_SHIFTR( w1,  0, 12 ), 2 ) );	// lry
}

void RDP_SetConvert( u32 w0, u32 w1 )
{
	gDPSetConvert( _SHIFTR( w0, 13, 9 ),	// k0
		           _SHIFTR( w0,  4, 9 ),	// k1
				   _SHIFTL( w0,  5, 4 ) | _SHIFTR( w1, 25, 5 ),	// k2
				   _SHIFTR( w1, 18, 9 ),	// k3
				   _SHIFTR( w1,  9, 9 ),	// k4
				   _SHIFTR( w1,  0, 9 ) );	// k5
}

void RDP_SetKeyR( u32 w0, u32 w1 )
{
	gDPSetKeyR( _SHIFTR( w1,  8,  8 ),		// cR
			    _SHIFTR( w1,  0,  8 ),		// sR
				_SHIFTR( w1, 16, 12 ) );	// wR
}

void RDP_SetKeyGB( u32 w0, u32 w1 )
{
	gDPSetKeyGB( _SHIFTR( w1, 24,  8 ),		// cG
		         _SHIFTR( w1, 16,  8 ),		// sG
				 _SHIFTR( w0, 12, 12 ),		// wG
				 _SHIFTR( w1,  8,  8 ),		// cB
				 _SHIFTR( w1,  0,  8 ),		// SB
				 _SHIFTR( w0,  0, 12 ) );	// wB
}

void RDP_FullSync( u32 w0, u32 w1 )
{
	gDPFullSync();
}

void RDP_TileSync( u32 w0, u32 w1 )
{
	gDPTileSync();
}

void RDP_PipeSync( u32 w0, u32 w1 )
{
	gDPPipeSync();
}

void RDP_LoadSync( u32 w0, u32 w1 )
{
	gDPLoadSync();
}

// The stripped S2DEX background code puts together texture rectangles rather than
// reading them out of the DL, so it hands the parameters over directly.
// GLideN64 does the same through RDP.w2/w3 under RSP.LLE
static BOOL RDP_texRectParamsArmed = FALSE;
static u32  RDP_texRectW2 = 0;
static u32  RDP_texRectW3 = 0;

void RDP_SetTexRectParams( u32 w2, u32 w3 )
{
	RDP_texRectParamsArmed = TRUE;
	RDP_texRectW2 = w2;
	RDP_texRectW3 = w3;
}
// Mirrors _getTexRectParams() in GLideN64's RDP.cpp
static void _getTexRectParams( u32 &w2, u32 &w3 )
{
	if (RDP_texRectParamsArmed)
	{
		w2 = RDP_texRectW2;
		w3 = RDP_texRectW3;
		RDP_texRectParamsArmed = FALSE;
		return;
	}
	if (GBI.current != NULL &&
		(GBI.current->type == F5Rogue || GBI.current->type == F5Indi_Naboo))
	{
		w2 = *(u32*)&RDRAM[RSP.PC[RSP.PCi] + 8];
		w3 = *(u32*)&RDRAM[RSP.PC[RSP.PCi] + 12];
		RSP.PC[RSP.PCi] += 8;
		return;
	}

	w2 = *(u32*)&RDRAM[RSP.PC[RSP.PCi] + 4];
	RSP.PC[RSP.PCi] += 8;

	w3 = *(u32*)&RDRAM[RSP.PC[RSP.PCi] + 4];
	RSP.PC[RSP.PCi] += 8;
}

void RDP_TexRectFlip( u32 w0, u32 w1 )
{
	u32 w2, w3;

	_getTexRectParams( w2, w3 );

	gDPTextureRectangleFlip( _FIXED2FLOAT( (u16)_SHIFTR( w1, 12, 12 ), 2 ),		// ulx
							 _FIXED2FLOAT( (u16)_SHIFTR( w1,  0, 12 ), 2 ),		// uly
							 _FIXED2FLOAT( (u16)_SHIFTR( w0, 12, 12 ), 2 ),		// lrx
							 _FIXED2FLOAT( (u16)_SHIFTR( w0,  0, 12 ), 2 ),		// lry
							 _SHIFTR( w1, 24,  3 ),								// tile
							 _FIXED2FLOAT( (s16)_SHIFTR( w2, 16, 16 ), 5 ),		// s
							 _FIXED2FLOAT( (s16)_SHIFTR( w2,  0, 16 ), 5 ),		// t
							 _FIXED2FLOAT( (s16)_SHIFTR( w3, 16, 16 ), 10 ),	// dsdx
							 _FIXED2FLOAT( (s16)_SHIFTR( w3,  0, 16 ), 10 ) );	// dsdy
}

void RDP_TexRect( u32 w0, u32 w1 )
{
	u32 w2, w3;

	_getTexRectParams( w2, w3 );
#ifdef __GX__
	// Winback floating square hack, retrofitted version of https://github.com/gonetz/GLideN64/issues/63
	if(GetGameSpecificHack() == &hack_winback) {
		u32 cmd1 = (*(u32*)&RDRAM[RSP.PC[RSP.PCi] + 0]) >> 24;
		u32 cmd2 = (*(u32*)&RDRAM[RSP.PC[RSP.PCi] + 8]) >> 24;
		enum {
			gspTexRect,
			gdpTexRect,
			halfTexRect
		} texRectMode = gdpTexRect;
		if (cmd1 == G_RDPHALF_1) {
			if (cmd2 == G_RDPHALF_2)
				texRectMode = gspTexRect;
		} else if (cmd1 == 0xB3) {
			if (cmd2 == 0xB2)
				texRectMode = gspTexRect;
			else
				texRectMode = halfTexRect;
		} else if (cmd1 == 0xF1)
			texRectMode = halfTexRect;
			
		if(texRectMode == gdpTexRect) {
			return;
		}
	}
#endif

	gDPTextureRectangle( _FIXED2FLOAT( (u16)_SHIFTR( w1, 12, 12 ), 2 ),		// ulx
						 _FIXED2FLOAT( (u16)_SHIFTR( w1,  0, 12 ), 2 ),		// uly
						 _FIXED2FLOAT( (u16)_SHIFTR( w0, 12, 12 ), 2 ),		// lrx
						 _FIXED2FLOAT( (u16)_SHIFTR( w0,  0, 12 ), 2 ),		// lry
						 _SHIFTR( w1, 24,  3 ),								// tile
						 _FIXED2FLOAT( (s16)_SHIFTR( w2, 16, 16 ), 5 ),		// s
						 _FIXED2FLOAT( (s16)_SHIFTR( w2,  0, 16 ), 5 ),		// t
						 _FIXED2FLOAT( (s16)_SHIFTR( w3, 16, 16 ), 10 ),	// dsdx
						 _FIXED2FLOAT( (s16)_SHIFTR( w3,  0, 16 ), 10 ) );	// dsdy
}

void RDP_Init()
{
	// Initialize RDP commands to RDP_UNKNOWN
	for (int i = 0xC8; i <= 0xCF; i++)
		GBI.cmd[i] = RDP_Unknown;

	// Initialize RDP commands to RDP_UNKNOWN
	for (int i = 0xE4; i <= 0xFF; i++)
		GBI.cmd[i] = RDP_Unknown;

	// Set known GBI commands
	GBI.cmd[G_NOOP]				= RDP_NoOp;
	GBI.cmd[G_SETCIMG]			= RDP_SetCImg;
	GBI.cmd[G_SETZIMG]			= RDP_SetZImg;
	GBI.cmd[G_SETTIMG]			= RDP_SetTImg;
	GBI.cmd[G_SETCOMBINE]		= RDP_SetCombine;
	GBI.cmd[G_SETENVCOLOR]		= RDP_SetEnvColor;
	GBI.cmd[G_SETPRIMCOLOR]		= RDP_SetPrimColor;
	GBI.cmd[G_SETBLENDCOLOR]	= RDP_SetBlendColor;
	GBI.cmd[G_SETFOGCOLOR]		= RDP_SetFogColor;
	GBI.cmd[G_SETFILLCOLOR]		= RDP_SetFillColor;
	GBI.cmd[G_FILLRECT]			= RDP_FillRect;
	GBI.cmd[G_SETTILE]			= RDP_SetTile;
	GBI.cmd[G_LOADTILE]			= RDP_LoadTile;
	GBI.cmd[G_LOADBLOCK]		= RDP_LoadBlock;
	GBI.cmd[G_SETTILESIZE]		= RDP_SetTileSize;
	GBI.cmd[G_LOADTLUT]			= RDP_LoadTLUT;
	GBI.cmd[G_RDPSETOTHERMODE]	= RDP_SetOtherMode;
	GBI.cmd[G_SETPRIMDEPTH]		= RDP_SetPrimDepth;
	GBI.cmd[G_SETSCISSOR]		= RDP_SetScissor;
	GBI.cmd[G_SETCONVERT]		= RDP_SetConvert;
	GBI.cmd[G_SETKEYR]			= RDP_SetKeyR;
	GBI.cmd[G_SETKEYGB]			= RDP_SetKeyGB;
	GBI.cmd[G_RDPFULLSYNC]		= RDP_FullSync;
	GBI.cmd[G_RDPTILESYNC]		= RDP_TileSync;
	GBI.cmd[G_RDPPIPESYNC]		= RDP_PipeSync;
	GBI.cmd[G_RDPLOADSYNC]		= RDP_LoadSync;
	GBI.cmd[G_TEXRECTFLIP]		= RDP_TexRectFlip;
	GBI.cmd[G_TEXRECT]			= RDP_TexRect;
}


// ---------------------------------------------------------------------------
// Low-level RDP command list execution (DPC_START..DPC_END), used when the RSP
// (cxd4 core running libdragon rspq) writes RDP commands instead of a GBI display list.
// ---------------------------------------------------------------------------
typedef void (*RDPCmdFunc)( u32 w0, u32 w1 );
static RDPCmdFunc RDP_lle[64];
static BOOL RDP_lleFrameOpen = FALSE;
unsigned int RDP_lleCmds, RDP_lleFrames, RDP_lleSkipped, RDP_lleTris;

// The RDP hardware decodes only 10 bits of the SET_COLOR_IMAGE / SET_TEXTURE_IMAGE width field
// (the GBI macros use 12). libdragon's rdpq keeps its own flags in bits 10-11 (e.g. fd88fc1f for a
// 32-texel image), so reading 12 bits made the image 3104 texels wide and every LOAD_TILE row after
// the first came from the wrong RDRAM address (02_rdpqdemo tile noise).
static void RDP_LLEFlushSwTarget();
BOOL RDP_lleSwTarget();
static void RDP_lleScreenSwitch( u32 w0, u32 w1 );
static void RDP_LLESetCImg( u32 w0, u32 w1 )
{
	if ((w1 & 0x00FFFFFF) != gDP.colorImage.address) RDP_LLEFlushSwTarget();
	RDP_lleScreenSwitch( w0, w1 );
	gDPSetColorImage( _SHIFTR( w0, 21, 3 ), _SHIFTR( w0, 19, 2 ), _SHIFTR( w0, 0, 10 ) + 1, w1 & 0x00FFFFFF );
}

static void RDP_LLESetTImg( u32 w0, u32 w1 )
{
	gDPSetTextureImage( _SHIFTR( w0, 21, 3 ), _SHIFTR( w0, 19, 2 ), _SHIFTR( w0, 0, 10 ) + 1, w1 & 0x00FFFFFF );
}

extern char glN64_useFrameBufferTextures;
void FrameBuffer_ReadEFBToRDRAM( u32 address, u32 stride, u32 w, u32 h, BOOL keyed );
void FrameBuffer_Remove( struct FrameBuffer *buffer );
struct FrameBuffer *FrameBuffer_GetBuffer( u32 startAddress );
void FrameBuffer_SaveBuffer( u32 address, u16 size, u16 width, u16 height );
void FrameBuffer_RestoreBuffer( u32 address, u16 size, u16 width );
#define RDP_LLE_EFBSAVE_ADDR 0x100	/* private key of the EFB copy kept while a pass renders into the EFB */
static void RDP_LLEInit()
{
	// LLE (rdpq/libdragon) games render into off-screen RGBA16 color images and read them back as textures
	// (pepa's FF7 demo composes its field background in 512x64 chunks this way). Those images only exist in
	// the EFB/glN64 FrameBuffer list, never in RDRAM, so textures must be resolved from them.
	extern char glN64_lleSwRaster; glN64_lleSwRaster = 1;
	for (int i = 0; i < 64; i++)
		RDP_lle[i] = RDP_Unknown;
	// real RDP opcode = bits 29..24 (bits 31..30 are ignored by the hardware)
	RDP_lle[0x00] = RDP_NoOp;
	RDP_lle[G_SETCIMG & 0x3F]		= RDP_LLESetCImg;
	RDP_lle[G_SETZIMG & 0x3F]		= RDP_SetZImg;
	RDP_lle[G_SETTIMG & 0x3F]		= RDP_LLESetTImg;
	RDP_lle[G_SETCOMBINE & 0x3F]	= RDP_SetCombine;
	RDP_lle[G_SETENVCOLOR & 0x3F]	= RDP_SetEnvColor;
	RDP_lle[G_SETPRIMCOLOR & 0x3F]	= RDP_SetPrimColor;
	RDP_lle[G_SETBLENDCOLOR & 0x3F]	= RDP_SetBlendColor;
	RDP_lle[G_SETFOGCOLOR & 0x3F]	= RDP_SetFogColor;
	RDP_lle[G_SETFILLCOLOR & 0x3F]	= RDP_SetFillColor;
	RDP_lle[G_FILLRECT & 0x3F]		= RDP_FillRect;
	RDP_lle[G_SETTILE & 0x3F]		= RDP_SetTile;
	RDP_lle[G_LOADTILE & 0x3F]		= RDP_LoadTile;
	RDP_lle[G_LOADBLOCK & 0x3F]		= RDP_LoadBlock;
	RDP_lle[G_SETTILESIZE & 0x3F]	= RDP_SetTileSize;
	RDP_lle[G_LOADTLUT & 0x3F]		= RDP_LoadTLUT;
	RDP_lle[G_RDPSETOTHERMODE & 0x3F]	= RDP_SetOtherMode;
	RDP_lle[G_SETPRIMDEPTH & 0x3F]	= RDP_SetPrimDepth;
	RDP_lle[G_SETSCISSOR & 0x3F]	= RDP_SetScissor;
	RDP_lle[G_SETCONVERT & 0x3F]	= RDP_SetConvert;
	RDP_lle[G_SETKEYR & 0x3F]		= RDP_SetKeyR;
	RDP_lle[G_SETKEYGB & 0x3F]		= RDP_SetKeyGB;
	RDP_lle[G_RDPTILESYNC & 0x3F]	= RDP_TileSync;
	RDP_lle[G_RDPPIPESYNC & 0x3F]	= RDP_PipeSync;
	RDP_lle[G_RDPLOADSYNC & 0x3F]	= RDP_LoadSync;
	// SYNC_FULL (0x29), TEX_RECT (0x24), TEX_RECT_FLIP (0x25) and triangles (0x08..0x0F) are handled in the walker
}

// Length in bytes of the RDP command with 6-bit opcode op
static u32 RDP_CmdLength( u32 op )
{
	if (op == 0x24 || op == 0x25) return 16;
	if (op >= 0x08 && op <= 0x0F)
	{
		u32 len = 32;
		if (op & 1) len += 16;	// Z-buffer coefficients
		if (op & 2) len += 64;	// texture coefficients
		if (op & 4) len += 64;	// shade coefficients
		return len;
	}
	return 8;
}


#ifdef FF7_DIAG
extern "C" void ff7_diag_printf(const char* fmt, ...);
#endif
// Decode one RDP triangle command (op 0x08..0x0F) and draw it.
static inline f32 _rdpS16_16( u32 hi, u32 lo, int shift )
{
	// hi/lo hold two 16-bit fields each; extract field at 'shift' (16 or 0)
	s32 v = (s32)(((((hi >> shift) & 0xFFFF) << 16)) | ((lo >> shift) & 0xFFFF));
	return (f32)v / 65536.0f;
}

static int s_triKey = -1;
// Highest mip level of the current low-level triangle run (0 = no mipmapping). With texture LOD on, the
// RDP picks tile+level from the per-pixel LOD; the texture cache builds a GX mip chain from those tiles.
u32 RDP_lleMipLevels = 0;
static u32 s_gm;
static gDPTile *s_tileOrg0, *s_tileOrg1;
// End the current run of low-level triangles: restore the saved RSP/RDP state and the GX state.
static void RDP_LLETriEnd()
{
	if (s_triKey < 0) return;
	s_triKey = -1;
	OGL_RDPTriRunEnd();
	RDP_lleMipLevels = 0;
	gSP.geometryMode = s_gm;
	gSP.textureTile[0] = s_tileOrg0; gSP.textureTile[1] = s_tileOrg1;
	gDP.changed |= CHANGED_TILE | CHANGED_RENDERMODE;
	gSP.changed |= CHANGED_TEXTURE;
}

void RDP_LLEFlushTris() { RDP_LLETriEnd(); }

// Triangles into an off-screen 16-bit colour image that is not a VI buffer and not the Z image (the arena scene of
// pepa's FF7 demo goes to 0x5c9840, 328 wide): GX draws them into the EFB, so when the game switches to another
// colour image (or syncs) the EFB is read back into that image's RDRAM, where the copy texrects/loads that
// consume it look. Same predicate as the software rasteriser's target (gDP.cpp _gDPSwTarget).
BOOL RDP_lleSwTarget();
static u32 s_swTriImg, s_swTriStride, s_swTriW, s_swTriH, s_swTriN; static BOOL s_swTriSmall; static f32 s_swSc[4];
static void RDP_LLEFlushSwTarget()
{
	if (!s_swTriImg) return;
	RDP_LLETriEnd();
#ifdef FF7_BTLTRACE
	{ static unsigned int np; if (np++ < 400) SYS_Report("[FF7] ARENAPASS f=%u img=%06x stride=%u scissor=%.1f,%.1f,%.1f,%.1f ntri=%u fill=%08x\n", RDP_lleFrames, (unsigned)s_swTriImg, (unsigned)s_swTriStride, s_swSc[0], s_swSc[1], s_swSc[2], s_swSc[3], s_swTriN, (unsigned)gDP.fillColor.color); }
#endif
	FrameBuffer_ReadEFBToRDRAM( s_swTriImg, s_swTriStride, s_swTriW, s_swTriH, s_swTriSmall );
	if (s_swTriSmall && FrameBuffer_GetBuffer( RDP_LLE_EFBSAVE_ADDR ))
		FrameBuffer_RestoreBuffer( RDP_LLE_EFBSAVE_ADDR, G_IM_SIZ_16b, (u16)VI.width );
	s_swTriImg = 0; s_swTriN = 0;
}

static void RDP_LLETriangle( u32 op, const u32 *c )
{
	if (RDP_lleSwTarget())
	{
		if (s_swTriImg != gDP.colorImage.address)
		{
			RDP_LLEFlushSwTarget();
			s_swTriImg = gDP.colorImage.address; s_swTriStride = gDP.colorImage.width;
			// A short pass (the UI/banner cache: a few rows) must leave the visible screen in the EFB alone: keep a copy of the
			// rows it overwrites and put them back, and read back only the pixels its triangles touched (magenta key).
			// A tall pass (the arena scene) owns the whole EFB, the game redraws the screen from it afterwards.
			s_swTriSmall = (gDP.scissor.lry <= 128.0f) ? TRUE : FALSE;
			float key[4] = { 1.0f, 0.0f, 1.0f, 1.0f }, black[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
			if (s_swTriSmall) FrameBuffer_SaveBuffer( RDP_LLE_EFBSAVE_ADDR, G_IM_SIZ_16b, (u16)VI.width, (u16)(ceilf( gDP.scissor.lry ) + 2) );
			{ extern unsigned int OGL_GXclearRows; OGL_GXclearRows = s_swTriSmall ? (u32)ceilf( gDP.scissor.lry ) : 0; }
			OGL_ClearColorBuffer( s_swTriSmall ? key : black );
			OGL_ClearDepthBuffer();
		}
		s_swTriN++; s_swSc[0] = gDP.scissor.ulx; s_swSc[1] = gDP.scissor.uly; s_swSc[2] = gDP.scissor.lrx; s_swSc[3] = gDP.scissor.lry;
		s_swTriW = (u32)ceilf( gDP.scissor.lrx ); s_swTriH = (u32)ceilf( gDP.scissor.lry );
	}

	u32 off = 8;	// words
	const u32 *sh = (op & 4) ? &c[off] : NULL; if (op & 4) off += 16;
	const u32 *tx = (op & 2) ? &c[off] : NULL; if (op & 2) off += 16;
	const u32 *zz = (op & 1) ? &c[off] : NULL;

	u32 tile = (c[0] >> 16) & 7;
	f32 X[3], Y[3], Z[3];
	f32 col[3][4] = { {1,1,1,1}, {1,1,1,1}, {1,1,1,1} };
	f32 S[3] = {0,0,0}, T[3] = {0,0,0};
	if (c[0] & 0x00400000)
	{
		// Private record written by the native triangle fast path (rsp_hle/ff7_tri.h): the three
		// transformed vertices instead of edge/attribute coefficients. Same total length as the real command.
		for (int i = 0; i < 3; i++)
		{
			X[i] = (f32)(s16)(c[1 + i] >> 16) * 0.25f;
			Y[i] = (f32)(s16)(c[1 + i] & 0xFFFF) * 0.25f;
			if (zz)
			{
				f32 zf = (f32)(s32)c[4 + i] / 32768.0f;
				if (zf < 0.0f) zf = 0.0f; if (zf > 1.0f) zf = 1.0f;
				Z[i] = zf - 1.0f;
			}
			else Z[i] = 0.0f;
			if (sh)
				for (int ch = 0; ch < 4; ch++)
					col[i][ch] = (f32)((sh[i] >> (24 - 8 * ch)) & 0xFF) * (1.0f / 255.0f);
			if (tx)
			{
				S[i] = (f32)(s16)(tx[i] >> 16) * (1.0f / 32.0f);
				T[i] = (f32)(s16)(tx[i] & 0xFFFF) * (1.0f / 32.0f);
			}
		}
	}
	else
	{
	s32 yl = (s32)((c[0] & 0x3FFF) << 18) >> 18;
	s32 ym = (s32)(((c[1] >> 16) & 0x3FFF) << 18) >> 18;
	s32 yh = (s32)((c[1] & 0x3FFF) << 18) >> 18;
	f32 xl = (s32)c[2] / 65536.0f, dxldy = (s32)c[3] / 65536.0f;
	f32 xh = (s32)c[4] / 65536.0f, dxhdy = (s32)c[5] / 65536.0f;
	f32 xm = (s32)c[6] / 65536.0f; (void)xm;
	f32 Yh = yh / 4.0f, Ym = ym / 4.0f, Yl = yl / 4.0f;
	// The RDP edge walker starts at the top of the scanline that contains YH (yh & ~3): XH/XM and every
	// attribute base value are given at that integer Y, while XL is given exactly at YM. Taking XH at YH
	// shifted the major edge by dxhdy*frac(YH) (several pixels on shallow edges), so neighbouring
	// triangles no longer met: background-coloured cracks between the ground triangles (08_animation).
	f32 Yt = (f32)(yh >> 2);

	X[0] = xh + dxhdy * (Yh - Yt);      Y[0] = Yh;
	X[1] = xl;                          Y[1] = Ym;
	X[2] = xh + dxhdy * (Yl - Yt);      Y[2] = Yl;
	(void)dxldy;

	// attribute evaluation at the 3 vertices: base + dAde*(y-yt) + dAdx*(x - (xh + dxhdy*(y-yt)))
	f32 dy[3], dx[3];
	for (int i = 0; i < 3; i++)
	{
		dy[i] = Y[i] - Yt;
		dx[i] = X[i] - (xh + dxhdy * dy[i]);
	}
	if (sh)
	{
		for (int ch = 0; ch < 4; ch++)
		{
			int sft = (ch & 1) ? 0 : 16;
			int w = ch >> 1;
			f32 base = _rdpS16_16( sh[0 + w], sh[4 + w], sft );
			f32 dadx = _rdpS16_16( sh[2 + w], sh[6 + w], sft );
			f32 dade = _rdpS16_16( sh[8 + w], sh[12 + w], sft );
			for (int i = 0; i < 3; i++)
			{
				f32 v = (base + dade * dy[i] + dadx * dx[i]) / 255.0f;
				col[i][ch] = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
			}
		}
	}
	if (tx)
	{
		f32 sb = _rdpS16_16( tx[0], tx[4], 16 ), tb = _rdpS16_16( tx[0], tx[4], 0 );
		f32 wb = _rdpS16_16( tx[1], tx[5], 16 );
		f32 dsdx = _rdpS16_16( tx[2], tx[6], 16 ), dtdx = _rdpS16_16( tx[2], tx[6], 0 );
		f32 dwdx = _rdpS16_16( tx[3], tx[7], 16 );
		f32 dsde = _rdpS16_16( tx[8], tx[12], 16 ), dtde = _rdpS16_16( tx[8], tx[12], 0 );
		f32 dwde = _rdpS16_16( tx[9], tx[13], 16 );
		for (int i = 0; i < 3; i++)
		{
			f32 sv = sb + dsde * dy[i] + dsdx * dx[i];
			f32 tv = tb + dtde * dy[i] + dtdx * dx[i];
			f32 wv = wb + dwde * dy[i] + dwdx * dx[i];
			f32 k = (wv > 1.0f) ? (32768.0f / wv) : 1.0f;
			S[i] = sv * k / 32.0f;
			T[i] = tv * k / 32.0f;
		}
	}
	for (int i = 0; i < 3; i++) Z[i] = 0.0f;
	if (zz)
	{
		f32 z0 = (s32)zz[0] / 65536.0f, dzdx = (s32)zz[1] / 65536.0f, dzde = (s32)zz[2] / 65536.0f;
		for (int i = 0; i < 3; i++)
		{
			f32 zf = (z0 + dzde * dy[i] + dzdx * dx[i]) / 32768.0f;
			if (zf < 0.0f) zf = 0.0f; if (zf > 1.0f) zf = 1.0f;
			Z[i] = zf - 1.0f;	// GX ortho clip Z is [-1,0]; this sign gives a correct-looking depth order on 05_t3d_01_model (measured by screenshot)
		}
	}
	}

	// A run of consecutive triangles with the same tile / Z / texture mode shares one GX state setup.
	u32 mip = (tx && gDP.otherMode.textureLOD == G_TL_LOD && gDP.otherMode.textureDetail == G_TD_CLAMP) ? ((c[0] >> 19) & 7) : 0;
	int key = (int)tile | (zz ? 8 : 0) | (tx ? 16 : 0) | (int)(mip << 5);
	if (key != s_triKey)
	{
		RDP_LLETriEnd();
		// bind the tile like a texrect does
		s_tileOrg0 = gSP.textureTile[0]; s_tileOrg1 = gSP.textureTile[1];
		gSP.textureTile[0] = &gDP.tiles[tile];
		gSP.textureTile[1] = &gDP.tiles[(tile + 1) & 7];
		// Mipmapped: tile+1.. are the next levels, not a second texture. Both GX stages sample the same
		// mip chain, so the 2-cycle LOD_FRAC lerp of TEX0/TEX1 (MIPMAP_INTERPOLATE) becomes GX trilinear.
		RDP_lleMipLevels = mip;
		if (mip) gSP.textureTile[1] = &gDP.tiles[tile];
		gDP.changed |= CHANGED_TILE | CHANGED_TMEM;
		gSP.changed |= CHANGED_TEXTURE;
			s_gm = gSP.geometryMode;
		if (zz) gSP.geometryMode |= G_ZBUFFER; else gSP.geometryMode &= ~G_ZBUFFER;
		if (gDP.textureMode == TEXTUREMODE_NORMAL) gDP.textureMode = TEXTUREMODE_TEXRECT;
		gDP.changed |= CHANGED_RENDERMODE;
		s_triKey = key;
		FF7_PROF_BEGIN(pb);
		OGL_RDPTriRunBegin( tx != NULL );
		FF7_PROF_END(FF7P_TRIDRAW, pb);
	}

#ifdef FF7_DIAG
	{ static unsigned int nt; if (nt++ < 12 || (nt & 4095) == 0) ff7_diag_printf("TRI op=%02x lvl=%u tile=%u (%.1f,%.1f,%.3f) (%.1f,%.1f,%.3f) (%.1f,%.1f,%.3f) col0=%.2f,%.2f,%.2f,%.2f st0=%.1f,%.1f cyc=%d zmode=%d/%d", op, (unsigned)((c[0] >> 19) & 7), tile, X[0],Y[0],Z[0],X[1],Y[1],Z[1],X[2],Y[2],Z[2], col[0][0],col[0][1],col[0][2],col[0][3], S[0],T[0], (int)gDP.otherMode.cycleType, (int)gDP.otherMode.depthCompare, (int)gDP.otherMode.depthUpdate); }
#endif
#ifdef FF7_BTLDUMP
	{ static unsigned int lf = ~0u, n; if (RDP_lleFrames != lf) { lf = RDP_lleFrames; n = 0; }
	  if (RDP_lleFrames >= FF7_BTLDUMP && RDP_lleFrames < FF7_BTLDUMP + 40 && (n++ % 60) == 0)
		SYS_Report("[FF7] BD f=%u TRI op=%02x tile=%u (%.1f,%.1f,%.3f) col0=%.2f,%.2f,%.2f,%.2f st0=%.1f,%.1f tx=%d zz=%d\n", RDP_lleFrames, op, tile, X[0], Y[0], Z[0], col[0][0], col[0][1], col[0][2], col[0][3], S[0], T[0], tx != NULL, zz != NULL); }
#endif
	FF7_PROF_BEGIN(pd);
	OGL_RDPTriEmit( X, Y, Z, col, S, T );
	FF7_PROF_END(FF7P_TRIDRAW, pd);
	RDP_lleTris++;
}

static void RDP_LLEBeginFrame()
{
	if (RDP_lleFrameOpen) return;
	RDP_lleFrameOpen = TRUE;
	VI_UpdateSize();
	OGL_UpdateScale();
	RSP.busy = TRUE;
#ifdef __GX__
	OGL_GXinitDlist();
	DepthCopy_BeginDList();
#endif
}

static void RDP_LLEEndFrame()
{
	if (!RDP_lleFrameOpen) return;
	RDP_lleFrameOpen = FALSE;
	DepthCopy_EndDList();
	RSP.busy = FALSE;
	RSP.DList++;
	RDP_lleFrames++;
	gSP.changed |= CHANGED_COLORBUFFER;	// VI_UpdateScreen presents the EFB
}

// Colour images the game has shown through the VI (origin writes). A libdragon game also renders into colour images
// that are never displayed: the Z buffer's memory (tiny3d copies pre-rendered depth into it with copy texrects), an
// RGBA32 scratch image, ... All of that shares the single EFB here, so once the screen buffers are known the draws
// into any other screen-sized colour image are not visible output and are skipped.
static u32 RDP_lleShown[8];
static unsigned int RDP_lleShownN = 0, RDP_lleFlips = 0;
void RDP_lleNoteOrigin( u32 origin )
{
	origin &= 0x00FFFFFF;
	RDP_lleFlips++;
	for (unsigned int i = 0; i < RDP_lleShownN; i++)
		if (RDP_lleShown[i] == origin) return;
	if (RDP_lleShownN < 8) RDP_lleShown[RDP_lleShownN++] = origin;
}
static BOOL RDP_lleIsShown( u32 address )
{
	for (unsigned int i = 0; i < RDP_lleShownN; i++)
		if (address >= RDP_lleShown[i] && address < RDP_lleShown[i] + 0x2000) return TRUE;
	return FALSE;
}
static u32 RDP_lleLastScreen;
void RDP_LLEFlushTris();
static void RDP_lleScreenSwitch( u32 w0, u32 w1 )
{
	// The game starts drawing into a different screen buffer: the previous one is a finished frame. Present it now
	// (the EFB holds exactly that frame), never at a VI origin flip / VI time while the next frame is half drawn.
	// Screen buffers = 16b RGBA images of the VI width that the game has shown (never the arena / UI cache / depth).
	const u32 a = w1 & 0x00FFFFFF;
	if (_SHIFTR( w0, 19, 2 ) == G_IM_SIZ_16b && _SHIFTR( w0, 0, 10 ) + 1 == (u32)VI.width && a != gDP.depthImageAddress &&
	    RDP_lleFlips >= 8 && RDP_lleShownN >= 2 && RDP_lleIsShown( a ))
	{
		if (RDP_lleLastScreen && RDP_lleLastScreen != a) { RDP_LLEFlushTris(); VI_GX_frameDone(); }
		RDP_lleLastScreen = a;
	}
}
// A 16-bit RGBA colour image the game never shows (an off-screen render target: the arena image, the UI/banner cache, ...).
// Fills and texrects into it are rasterised straight into RDRAM, triangles are read back from the EFB (see below).
BOOL RDP_lleSwTarget()
{
	if (gDP.colorImage.size != G_IM_SIZ_16b || gDP.colorImage.format != G_IM_FMT_RGBA || gDP.colorImage.width == 0 ||
	    gDP.colorImage.address == gDP.depthImageAddress || gDP.colorImage.address >= RDRAMSize) return FALSE;
	if (gDP.colorImage.width != VI.width) return TRUE;
	return (RDP_lleFlips >= 8 && RDP_lleShownN >= 2 && !RDP_lleIsShown( gDP.colorImage.address )) ? TRUE : FALSE;
}
static BOOL RDP_lleOffscreenTarget()
{
	if (RDP_lleFlips < 8 || RDP_lleShownN < 2 || gDP.colorImage.width != (u32)VI.width) return FALSE;
	if (RDP_lleIsShown( gDP.colorImage.address )) return FALSE;
	if (RDP_lleSwTarget()) return FALSE;	// rendered into RDRAM instead of being dropped
	return TRUE;
}

// 32-bit colour images that are never shown (libdragon scratch images: the game saves screen blocks and rendered
// characters into them and blits them back). We cannot render into them (they would share the single EFB), so
// anything that later reads from them would show whatever RDRAM held: solid blue/black boxes. Remember where they are
// and drop texrects sourced from them.
static BOOL s_lleFbLoad = FALSE;
static u32 RDP_lleAuxLo[4], RDP_lleAuxHi[4];
static unsigned int RDP_lleAuxN;
static void RDP_lleNoteAux()
{
	const u32 lo = gDP.colorImage.address, hi = lo + gDP.colorImage.width * 4 * 240;
	for (unsigned int i = 0; i < RDP_lleAuxN; i++) if (RDP_lleAuxLo[i] == lo) return;
	if (RDP_lleAuxN < 4) { RDP_lleAuxLo[RDP_lleAuxN] = lo; RDP_lleAuxHi[RDP_lleAuxN] = hi; RDP_lleAuxN++; }
}
static BOOL RDP_lleReadsAux()
{
	const u32 a = gDP.textureImage.address;
	for (unsigned int i = 0; i < RDP_lleAuxN; i++) if (a >= RDP_lleAuxLo[i] && a < RDP_lleAuxHi[i]) return TRUE;
	return FALSE;
}

// Returns TRUE if a SYNC_FULL was executed (caller raises the DP interrupt).
#ifdef FF7_DIAG
extern "C" void ff7_diag_printf(const char* fmt, ...);
#endif
extern int gDP_lleSync;
#ifdef FF7_BTLTRACE
unsigned int ff7_bt_on;
#endif
#if defined(FF7_DIAG) && defined(FF7_RDPDUMP)
unsigned int ff7_rdpdump_on;	// 1 while the FF7_RDPDUMP-th list is processed: Textures.cpp/gDP.cpp then log loads
#endif
// Lowest scissor row (in game rows) the game has used on a screen buffer since the video mode last changed; 0 = unknown.
float RDP_lleScissorMax = 0.0f;
BOOL RDP_ProcessList()
{
	static BOOL inited = FALSE;
	if (!inited) { RDP_LLEInit(); inited = TRUE; }

	BOOL xbus = (*REG.DPC_STATUS & 1) != 0;
	const u8 *mem = xbus ? DMEM : RDRAM;
	u32 mask = xbus ? 0xFFF : 0x7FFFFF;
	u32 cur = *REG.DPC_CURRENT & mask & ~7u;
	u32 end = *REG.DPC_END & mask & ~7u;
	BOOL synced = FALSE;
	FF7_PROF_BEGIN(plist);
	while (cur < end)
	{
		u32 w0 = *(const u32*)&mem[cur];
		u32 w1 = *(const u32*)&mem[cur + 4];
		u32 op = (w0 >> 24) & 0x3F;
		u32 len = RDP_CmdLength( op );
		if (op == 0x2D && gDP.colorImage.width == (u32)VI.width && RDP_lleFlips >= 8 && RDP_lleShownN >= 2 && RDP_lleIsShown( gDP.colorImage.address ))
		{	// SetScissor into a screen buffer: remember the lowest row the game ever draws (VI_GX_presentEFB blanks below it)
			const float lry = (float)(w1 & 0xFFF) / 4.0f;
			if (lry > RDP_lleScissorMax) RDP_lleScissorMax = lry;
		}
		if (cur + len > end) break;	// incomplete command, resume when DPC_END advances

		if (!(op >= 0x08 && op <= 0x0F)) RDP_LLETriEnd();
		RDP_lleCmds++;
#ifdef FF7_DIAG
#ifdef FF7_DIAG_HASH
		{ static unsigned int fh = 2166136261u, fnum = 0, fcmd = 0; u32 k; for (k = 0; k < len; k += 4) { fh ^= *(const u32*)&mem[cur + k]; fh *= 16777619u; } fcmd++;
		  if (op == 0x29) { if (fnum < 16) { struct mallinfo mi = mallinfo(); ff7_diag_printf("FRAME %u cmdhash=%08x cmds=%u heap used=%d free=%d arena=%d a1free=%u", fnum, fh, fcmd, mi.uordblks, mi.fordblks, mi.arena, (unsigned)SYS_GetArena1Size()); } fnum++; fh = 2166136261u; fcmd = 0; } }
#endif
		{ static unsigned int nd; if ((op == 0x3F || op == 0x2F || op == 0x38) && nd < 24) { nd++; ff7_diag_printf("RDP cmd op=%02x w0=%08x w1=%08x cur=%06x", op, w0, w1, cur); } }
#endif
#if defined(FF7_DIAG) && defined(FF7_RDPDUMP)
		// FF7_RDPDUMP=N: log every RDP command of the N-th SYNC_FULL-terminated list (debug only)
		{ static unsigned int dframe, dlines; ff7_rdpdump_on = (dframe == FF7_RDPDUMP);
		  if (dframe == FF7_RDPDUMP && dlines == 0) { static const u32 ca[2] = { 0x55d020, 0x56d030 }; for (int ci = 0; ci < 2; ci++) for (u32 o = 0; o < 0x10000; o += 80) { char hb[170]; int q = 0; for (u32 b = 0; b < 80; b++) q += snprintf(hb + q, sizeof hb - q, "%02x", RDRAM[ca[ci] + o + b]); ff7_diag_printf("CH %06x %s", ca[ci] + o, hb); } } if (dframe == FF7_RDPDUMP && dlines < 3000) { dlines++;
			if (len == 16) ff7_diag_printf("RDPD %02x %08x %08x %08x %08x", op, w0, w1, *(const u32*)&mem[cur + 8], *(const u32*)&mem[cur + 12]);
			else ff7_diag_printf("RDPD %02x %08x %08x", op, w0, w1); }
		  if (op == 0x29) dframe++; }
#endif
#ifdef FF7_DIAG
		{ static u32 seen[64][4]; static unsigned int ns; if (ns < 64 && RDP_lleFrames > 450 && gDP.colorImage.width == VI.width && (op == 0x24 || op == 0x25 || (op >= 0x08 && op <= 0x0F))) {
			u32 k0 = gDP.textureImage.address, k1 = gDP.otherMode.l ^ (gDP.otherMode.h << 3), k2 = gDP.combine.muxs0 ^ gDP.combine.muxs1, k3 = (op << 8) | gSP.textureTile[0]->format << 4 | gSP.textureTile[0]->size;
			bool f = false; for (unsigned q = 0; q < ns; q++) if (seen[q][0] == k0 && seen[q][1] == k1 && seen[q][2] == k2 && seen[q][3] == k3) { f = true; break; }
			if (!f) { seen[ns][0] = k0; seen[ns][1] = k1; seen[ns][2] = k2; seen[ns][3] = k3; ns++;
			  const gDPTile *tl = gSP.textureTile[0];
			  ff7_diag_printf("COMBO f=%u op=%02x cyc=%d ac=%d om=%08x/%08x mux=%08x%08x timg=%06x tile f%u s%u line=%u tlut=%d w0=%08x w1=%08x", RDP_lleFrames, op, (int)gDP.otherMode.cycleType, (int)gDP.otherMode.alphaCompare,
				(unsigned)gDP.otherMode.h, (unsigned)gDP.otherMode.l, (unsigned)gDP.combine.muxs0, (unsigned)gDP.combine.muxs1, (unsigned)gDP.textureImage.address, (unsigned)tl->format, (unsigned)tl->size, (unsigned)tl->line, (int)gDP.otherMode.textureLUT, w0, w1); } } }
#endif
#ifdef FF7_DIAG
		{ static unsigned int nc; u32 ta = gDP.textureImage.address;
		  if (op == 0x36 && gDP.colorImage.width != VI.width && gDP.colorImage.width < 300 && gDP.colorImage.address != 0 && nc++ < 20)
			ff7_diag_printf("FILLX img=%06x w=%u fill=%08x", (unsigned)gDP.colorImage.address, (unsigned)gDP.colorImage.width, (unsigned)gDP.fillColor.color);
		  static unsigned int nu; if (nu < 60 && gDP.colorImage.width == VI.width && ta >= 0x53e600 && ta < 0x54d000 && (op == 0x24 || op == 0x25 || (op >= 0x08 && op <= 0x0F)) && RDP_lleFrames > 400) { nu++;
			ff7_diag_printf("USEX op=%02x cyc=%d timg=%06x f%u s%u mux=%08x%08x om=%08x/%08x", op, (int)gDP.otherMode.cycleType, (unsigned)ta, (unsigned)gDP.textureImage.format, (unsigned)gDP.textureImage.size,
				(unsigned)gDP.combine.muxs0, (unsigned)gDP.combine.muxs1, (unsigned)gDP.otherMode.h, (unsigned)gDP.otherMode.l); } }
#endif
#ifdef FF7_BTLDUMP
		{	// BD: command-level log of FF7_BTLDUMP .. +5 frames; triangles are folded into one line per run
			static unsigned int trun; const bool on = (RDP_lleFrames >= FF7_BTLDUMP && RDP_lleFrames < FF7_BTLDUMP + 40);
			if (on) {
				if (op >= 0x08 && op <= 0x0F) { if (trun++ == 0) SYS_Report("[FF7] BD f=%u tlut=%d pal[0..3]=%04x %04x %04x %04x pal[16..19]=%04x %04x %04x %04x tex[0..7]=%016llx tri-run start op=%02x ci=%06x timg=%06x tile0 f%u s%u tmem=%u line=%u cyc=%d om=%08x/%08x mux=%08x%08x\n", RDP_lleFrames, (int)gDP.otherMode.textureLUT, ((const u16*)&TMEM[256])[0], ((const u16*)&TMEM[256])[1], ((const u16*)&TMEM[256])[2], ((const u16*)&TMEM[256])[3], ((const u16*)&TMEM[256])[64], ((const u16*)&TMEM[256])[65], ((const u16*)&TMEM[256])[66], ((const u16*)&TMEM[256])[67], (unsigned long long)TMEM[gSP.textureTile[0]->tmem & 0x1FF], op, (unsigned)gDP.colorImage.address, (unsigned)gDP.textureImage.address, (unsigned)gSP.textureTile[0]->format, (unsigned)gSP.textureTile[0]->size, (unsigned)gSP.textureTile[0]->tmem, (unsigned)gSP.textureTile[0]->line, (int)gDP.otherMode.cycleType, (unsigned)gDP.otherMode.h, (unsigned)gDP.otherMode.l, (unsigned)gDP.combine.muxs0, (unsigned)gDP.combine.muxs1); }
				else { if (trun) { SYS_Report("[FF7] BD f=%u tri-run end n=%u\n", RDP_lleFrames, trun); trun = 0; }
					if (op == 0x24 || op == 0x25) SYS_Report("[FF7] BD f=%u op=%02x %08x %08x %08x %08x ci=%06x/w%u/s%u cyc=%d ac=%d timg=%06x tf%u/s%u tmem=%u ln=%u pal=%u mux=%08x%08x\n", RDP_lleFrames, op, w0, w1, *(const u32*)&mem[cur + 8], *(const u32*)&mem[cur + 12], (unsigned)gDP.colorImage.address, (unsigned)gDP.colorImage.width, (unsigned)gDP.colorImage.size, (int)gDP.otherMode.cycleType, (int)gDP.otherMode.alphaCompare, (unsigned)gDP.textureImage.address, (unsigned)gDP.tiles[(w1 >> 24) & 7].format, (unsigned)gDP.tiles[(w1 >> 24) & 7].size, (unsigned)gDP.tiles[(w1 >> 24) & 7].tmem, (unsigned)gDP.tiles[(w1 >> 24) & 7].line, (unsigned)gDP.tiles[(w1 >> 24) & 7].palette, (unsigned)gDP.combine.muxs0, (unsigned)gDP.combine.muxs1);
					else SYS_Report("[FF7] BD f=%u op=%02x %08x %08x\n", RDP_lleFrames, op, w0, w1); }
			} else trun = 0;
		}
#endif
#ifndef FF7_BTLIMG
#define FF7_BTLIMG 0x800000
#endif
#ifdef FF7_BTLTRACE
		{	// BTLTRACE=N: from the N-th SetColorImage 0x800000 log 4 frames as run-length segments (colour image, op class, tile, timg, rect)
			static unsigned int arm, lf = ~0u, nline, fr0 = ~0u, tris, lastTris; static struct { u32 ci, w, ts, timg, cls, n; u32 r0[4], r1[4]; } sg; static int have;
			extern unsigned int ff7_bt_on; bool tracing = (fr0 != ~0u && RDP_lleFrames >= fr0 && RDP_lleFrames < fr0 + 6 && nline < 4000);
			if (op == 0x3F && (w1 & 0xFFFFFF) == FF7_BTLIMG && fr0 == ~0u && lastTris > 1500 && ++arm == FF7_BTLTRACE) fr0 = RDP_lleFrames;
			if (op >= 0x08 && op <= 0x0F) tris++; else if (op == 0x29) { lastTris = tris; tris = 0; }
			ff7_bt_on = tracing;
			if (tracing) {
				u32 cls = 0, rr[4] = {0,0,0,0}, ts = (gSP.textureTile[0]->format << 4) | gSP.textureTile[0]->size;
				if (op >= 0x08 && op <= 0x0F) cls = 1;
				else if (op == 0x24 || op == 0x25) { cls = 2 + (u32)gDP.otherMode.cycleType; rr[0] = (w1 >> 12) & 0xFFF; rr[1] = w1 & 0xFFF; rr[2] = (w0 >> 12) & 0xFFF; rr[3] = w0 & 0xFFF; }
				else if (op == 0x36) { cls = 8 + (u32)gDP.otherMode.cycleType; rr[0] = (w1 >> 12) & 0xFFF; rr[1] = w1 & 0xFFF; rr[2] = (w0 >> 12) & 0xFFF; rr[3] = w0 & 0xFFF; }
				bool special = (op == 0x3F || op == 0x3E || op == 0x29 || op == 0x2D || op == 0x37 || op == 0x2F);
				if (cls && have && sg.cls == cls && sg.ci == gDP.colorImage.address && sg.timg == gDP.textureImage.address && (cls == 1 || sg.ts == ts)) { sg.n++; memcpy(sg.r1, rr, sizeof rr); }
				else {
					if (have) { SYS_Report("[FF7] BT f=%u SEG ci=%06x/w%u cls=%u n=%u tile=%02x timg=%06x r0=%u,%u,%u,%u r1=%u,%u,%u,%u\n", RDP_lleFrames, sg.ci, sg.w, sg.cls, sg.n, sg.ts, sg.timg, sg.r0[0], sg.r0[1], sg.r0[2], sg.r0[3], sg.r1[0], sg.r1[1], sg.r1[2], sg.r1[3]); nline++; have = 0; }
					if (cls) { sg.ci = gDP.colorImage.address; sg.w = gDP.colorImage.width; sg.cls = cls; sg.n = 1; sg.ts = ts; sg.timg = gDP.textureImage.address; memcpy(sg.r0, rr, sizeof rr); memcpy(sg.r1, rr, sizeof rr); have = 1; }
					if (special) { SYS_Report("[FF7] BT f=%u op=%02x %08x %08x\n", RDP_lleFrames, op, w0, w1); nline++; }
				}
			}
			(void)lf;
		}
#endif
#if defined(FF7_DIAG) || defined(FF7_FRSUM)
		{	// FRSUM: per-SYNC_FULL-frame summary (colour images set, op counts, VI origin) - battle diagnosis
			static struct { u32 ci[6][4]; unsigned nci; unsigned tri, trect, frect, copy, fill, c1, c2, ldb, ldt, ldtile, setti; } fs;
			static unsigned int nl;
			if (op == 0x3F) { u32 a = w1 & 0xFFFFFF, wd = (w0 & 0xFFF) + 1, fz = (w0 >> 19) & 7, sz = (w0 >> 19) & 3; (void)sz; bool f = false;
				for (unsigned q = 0; q < fs.nci; q++) if (fs.ci[q][0] == a) { f = true; fs.ci[q][3]++; }
				if (!f && fs.nci < 6) { fs.ci[fs.nci][0] = a; fs.ci[fs.nci][1] = wd; fs.ci[fs.nci][2] = (w0 >> 21) & 7 | ((w0 >> 19) & 3) << 4; fs.ci[fs.nci][3] = 1; fs.nci++; } (void)fz; }
			else if (op >= 0x08 && op <= 0x0F) fs.tri++;
			else if (op == 0x24 || op == 0x25) { fs.trect++; if (gDP.otherMode.cycleType == G_CYC_COPY) fs.copy++; else if (gDP.otherMode.cycleType == G_CYC_1CYCLE) fs.c1++; else fs.c2++; }
			else if (op == 0x36) { fs.frect++; if (gDP.otherMode.cycleType == G_CYC_FILL) fs.fill++; }
			else if (op == 0x33) fs.ldb++; else if (op == 0x30) fs.ldt++; else if (op == 0x34) fs.ldtile++; else if (op == 0x3D) fs.setti++;
			else if (op == 0x29) { if (RDP_lleFrames > 400 && nl < 30000) { nl++; char b[160]; int q = 0; b[0] = 0;
					for (unsigned i = 0; i < fs.nci; i++) q += snprintf(b + q, sizeof b - q, " %06x/w%u/f%x x%u", fs.ci[i][0], fs.ci[i][1], fs.ci[i][2], fs.ci[i][3]);
					unsigned int ch[5], wh0 = 0; { static const u32 ca[5] = { 0x55d020, 0x56d030, 0x5c9840, 0x5eff80, 0x59d060 };
					  for (int ci = 0; ci < 5; ci++) { unsigned int h = 2166136261u; const u32 *w = (const u32*)&RDRAM[ca[ci]]; for (u32 k = 0; k < 0x4000; k++) h = (h ^ w[k]) * 16777619u; ch[ci] = h; }
					  const u16 *hw = (const u16*)&RDRAM[0x5c9840]; for (u32 k = 0; k < 0x8000; k++) if (hw[k] != 0 && hw[k] != 1) wh0++; }
					SYS_Report("[FF7] FRSUM f=%u vi=%06x dep=%06x tri=%u trect=%u(copy=%u 1c=%u 2c=%u) frect=%u(fill=%u) ldb=%u ldt=%u ldtile=%u timg=%u chunk=%08x,%08x,%08x,%08x,%08x white0=%u ci:%s\n", RDP_lleFrames, (unsigned)(*REG.VI_ORIGIN & 0xFFFFFF), (unsigned)gDP.depthImageAddress, fs.tri, fs.trect, fs.copy, fs.c1, fs.c2, fs.frect, fs.fill, fs.ldb, fs.ldt, fs.ldtile, fs.setti, ch[0], ch[1], ch[2], ch[3], ch[4], wh0, b); }
				memset( &fs, 0, sizeof fs ); }
		}
#endif
#ifdef FF7_DIAG
		{ static unsigned int nd2; if (gDP.colorImage.width != VI.width && gDP.colorImage.address != 0 && gDP.colorImage.size == 2 && RDP_lleFrames > 400 && gDP.colorImage.address != 0x498f80 && gDP.colorImage.address != 0x518fc0 &&
		      (op == 0x24 || op == 0x25 || op == 0x36 || (op >= 0x08 && op <= 0x0F)) && nd2++ < 400)
			ff7_diag_printf("TGTX img=%06x w=%u op=%02x cyc=%d tlut=%d tfmt=%u/%u timg=%06x w0=%08x w1=%08x", (unsigned)gDP.colorImage.address, (unsigned)gDP.colorImage.width, op, (int)gDP.otherMode.cycleType,
				(int)gDP.otherMode.textureLUT, (unsigned)gSP.textureTile[0]->format, (unsigned)gSP.textureTile[0]->size, (unsigned)gDP.textureImage.address, w0, w1); }
#endif
#ifdef FF7_DIAG
		if (op == 0x29) { static unsigned int hf; if ((hf++ & 31) == 0 && hf < 3000) { unsigned int h0 = 2166136261u, h1 = 2166136261u, h2 = 2166136261u, z = 0; u32 k;
			for (k = 0; k < 0x10000; k++) { u8 b = RDRAM[0x55d020 + k]; h0 = (h0 ^ b) * 16777619u; z |= b; }
			for (k = 0; k < 0x10000; k++) { h1 = (h1 ^ RDRAM[0x56d030 + k]) * 16777619u; }
			for (k = 0; k < 0x10000; k++) { h2 = (h2 ^ RDRAM[0x498f80 + k]) * 16777619u; }
			if (RDP_lleFrames >= 1000 && RDP_lleFrames < 1032) { static int done; if (!done) { done = 1;
				int eq0 = !memcmp(&RDRAM[0x55d020], &RDRAM[0x498f80], 0x10000), eq1 = !memcmp(&RDRAM[0x56d030], &RDRAM[0x498f80 + 0x10000], 0x10000);
				ff7_diag_printf("CHUNKCMP chunk0==target rows0-63: %d chunk1==target rows64-127: %d", eq0, eq1);
				for (int ty = 0; ty < 512; ty += 8) { char hb[170]; int q = 0; for (int tx = 0; tx < 512; tx += 16) q += snprintf(hb + q, sizeof hb - q, "%04x", *(const u16*)&RDRAM[0x498f80 + ty * 1024 + tx * 2]); ff7_diag_printf("TH %03d %s", ty, hb); }
				for (int ty = 0; ty < 64; ty += 8) { char hb[170]; int q = 0; for (int tx = 0; tx < 512; tx += 16) q += snprintf(hb + q, sizeof hb - q, "%04x", *(const u16*)&RDRAM[0x55d020 + ty * 1024 + tx * 2]); ff7_diag_printf("CH0 %03d %s", ty, hb); } } }
			ff7_diag_printf("CHUNKHASH f=%u c0=%08x(nz=%d) c1=%08x t498f80=%08x", RDP_lleFrames, h0, z != 0, h1, h2); } }
#endif
		if (((op >= 0x08 && op <= 0x0F) || op == 0x24 || op == 0x25 || (op == 0x36 && gDP.colorImage.address != gDP.depthImageAddress)) && RDP_lleOffscreenTarget())
		{
			if (!(op >= 0x08 && op <= 0x0F)) RDP_LLEBeginFrame();	// keep the frame bookkeeping, draw nothing
			if (gDP.colorImage.size == G_IM_SIZ_32b) RDP_lleNoteAux();
			cur += len;
			continue;
		}
		if ((op == 0x24 || op == 0x25) && RDP_lleAuxN && RDP_lleReadsAux())
		{
			RDP_LLEBeginFrame();	// texrect sourced from a scratch image we never rendered into: draw nothing
			cur += len;
			continue;
		}
		// A texture loaded from the colour image the game is drawing into reads the frame being built. That frame lives in
		// the EFB here; RDRAM only holds an old copy of it, so a texrect that samples it would composite stale pixels over
		// the picture (bigtex builds its screen strip by strip like this). The EFB already holds the right pixels: draw nothing.
		if (op == 0x30 || op == 0x33 || op == 0x34)
		{
			const u32 ta = gDP.textureImage.address, ca = gDP.colorImage.address;
			if (RDP_lleFlips >= 8 && RDP_lleShownN >= 2 && RDP_lleIsShown( ca ) && ta >= ca && ta < ca + 0x25800) s_lleFbLoad = TRUE;
		}
		if ((op == 0x24 || op == 0x25) && s_lleFbLoad)
		{
			s_lleFbLoad = FALSE;
			RDP_LLEBeginFrame();
			cur += len;
			continue;
		}
		if (s_swTriImg && (op == 0x24 || op == 0x25 || op == 0x36)) RDP_LLEFlushSwTarget();	// keep draw order between EFB triangles and RDRAM rects
		if (op == 0x29)
		{
			RDP_LLEFlushSwTarget();
			RDP_LLEBeginFrame();
			gDP_lleSync = 1;
			RDP_FullSync( w0, w1 );
			gDP_lleSync = 0;
			RDP_LLEEndFrame();
			synced = TRUE;
		}
		else if (op == 0x24 || op == 0x25)
		{
			u32 w2 = *(const u32*)&mem[cur + 8];
			u32 w3 = *(const u32*)&mem[cur + 12];
			RDP_LLEBeginFrame();
			RDP_SetTexRectParams( w2, w3 );
			if (op == 0x24) RDP_TexRect( w0, w1 );
			else RDP_TexRectFlip( w0, w1 );
		}
		else if (op >= 0x08 && op <= 0x0F)
		{
			RDP_LLEBeginFrame();
			FF7_PROF_BEGIN(pt);
			RDP_LLETriangle( op, (const u32*)&mem[cur] );
			FF7_PROF_END(FF7P_TRI, pt);
		}
		else
		{
			if (op != 0x00 && RDP_lle[op] != RDP_Unknown) RDP_LLEBeginFrame();
			RDP_lle[op]( w0, w1 );
		}
		cur += len;
	}
	// the triangle run stays open across lists (tiny3d flushes DPC_END per batch); it is closed by any other command, SYNC_FULL or VI_UpdateScreen
	*REG.DPC_CURRENT = (cur < end) ? cur : *REG.DPC_END;
	FF7_PROF_END(FF7P_RDPLIST, plist);
#ifdef FF7_DIAG
	if (ff7_in_rsp) ff7_prof[FF7P_RDPIN] += (unsigned int)(ff7_tb() - plist);
#endif
#ifdef FF7_DIAG
	if (synced) { ff7_prof_cnt[FF7P_FRAME]++; ff7_prof_report(); }
#endif
	return synced;
}
