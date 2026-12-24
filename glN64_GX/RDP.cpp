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
unsigned int RDP_lleCmds, RDP_lleFrames, RDP_lleSkipped;

static void RDP_LLEInit()
{
	for (int i = 0; i < 64; i++)
		RDP_lle[i] = RDP_Unknown;
	// real RDP opcode = bits 29..24 (bits 31..30 are ignored by the hardware)
	RDP_lle[0x00] = RDP_NoOp;
	RDP_lle[G_SETCIMG & 0x3F]		= RDP_SetCImg;
	RDP_lle[G_SETZIMG & 0x3F]		= RDP_SetZImg;
	RDP_lle[G_SETTIMG & 0x3F]		= RDP_SetTImg;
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

// Returns TRUE if a SYNC_FULL was executed (caller raises the DP interrupt).
#ifdef FF7_DIAG
extern "C" void ff7_diag_printf(const char* fmt, ...);
#endif
extern int gDP_lleSync;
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
	while (cur < end)
	{
		u32 w0 = *(const u32*)&mem[cur];
		u32 w1 = *(const u32*)&mem[cur + 4];
		u32 op = (w0 >> 24) & 0x3F;
		u32 len = RDP_CmdLength( op );
		if (cur + len > end) break;	// incomplete command, resume when DPC_END advances

		RDP_lleCmds++;
#ifdef FF7_DIAG
		{ static unsigned int nd; if ((op == 0x3F || op == 0x2F || op == 0x38) && nd < 24) { nd++; ff7_diag_printf("RDP cmd op=%02x w0=%08x w1=%08x cur=%06x", op, w0, w1, cur); } }
#endif
		if (op == 0x29)
		{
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
			RDP_lleSkipped++;	// triangles: Stage 2
		}
		else
		{
			if (op != 0x00 && RDP_lle[op] != RDP_Unknown) RDP_LLEBeginFrame();
			RDP_lle[op]( w0, w1 );
		}
		cur += len;
	}
	*REG.DPC_CURRENT = (cur < end) ? cur : *REG.DPC_END;
	return synced;
}
