/**
 * Wii64 - audio.c
 * Copyright (C) 2007, 2008, 2009 Mike Slegeir
 * Copyright (C) 2007, 2008, 2009 emu_kidid
 * 
 * Low-level Audio plugin with linear interpolation & 
 * resampling to 32/48KHz for the GC/Wii
 *
 * Wii64 homepage: http://www.emulatemii.com
 * email address: tehpola@gmail.com
 *                emukidid@gmail.com
 *
 *
 * This program is free software; you can redistribute it and/
 * or modify it under the terms of the GNU General Public Li-
 * cence as published by the Free Software Foundation; either
 * version 2 of the Licence, or any later version.
 *
 * This program is distributed in the hope that it will be use-
 * ful, but WITHOUT ANY WARRANTY; without even the implied war-
 * ranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public Licence for more details.
 *
**/

/*
 * Copyright (c) 2013 Extrems <metaradil@gmail.com>
 *
 * This file is part of Not64.
 *
 * Not64 is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * Not64 is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with Not64; if not, write to the Free Software Foundation, Inc.,
 * 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
 */

#include <stdio.h>
#include "../main/winlnxdefs.h"
#include <gccore.h>
#include <string.h>
#include <aesndlib.h>

#include "AudioPlugin.h"
#include "Audio_#1.1.h"
#include "../main/timers.h"
#include "../main/wii64config.h"
#include "../main/ff7_diag.h"

#ifdef FF7_DIAG
extern unsigned ff7_pad_polls;
#endif
AUDIO_INFO AudioInfo;
extern float VILimit;
#define DEFAULT_FREQUENCY 33600
#ifdef RVL_LIBWIIDRC
#include <unistd.h>
#define BUFFER_SIZE (DSP_STREAMBUFFER_SIZE * 32)
#else
#define BUFFER_SIZE (DSP_STREAMBUFFER_SIZE * 64)
#endif
static char buffer[BUFFER_SIZE];
static const char *end_ptr = buffer + BUFFER_SIZE;
static char *write_ptr, *read_ptr;
static volatile int buffered;
static unsigned int freq;
static AESNDPB *voice;

char audioEnabled;
char scalePitch = 0;

#ifdef FF7_DIAG
static volatile unsigned ff7_cb_calls, ff7_cb_feeds, ff7_cb_states, ff7_dropped;
#endif
static volatile unsigned ff7_ai_cbs;
static void ff7_ai_cb(void *buf, u32 len) { ff7_ai_cbs++; }
static void aesnd_callback(AESNDPB *pb, uint32_t state)
{
#ifdef FF7_DIAG
	ff7_cb_calls++; ff7_cb_states |= 1u << (state & 31);
	if (state == VOICE_STATE_STREAM && buffered >= DSP_STREAMBUFFER_SIZE) ff7_cb_feeds++;
#endif
	if (state == VOICE_STATE_STREAM) {
		if (buffered >= DSP_STREAMBUFFER_SIZE) {
			AESND_SetVoiceBuffer(pb, read_ptr, DSP_STREAMBUFFER_SIZE);
			read_ptr += DSP_STREAMBUFFER_SIZE;
			if (read_ptr >= end_ptr)
				read_ptr = buffer;
			buffered -= DSP_STREAMBUFFER_SIZE;
		}
	}
}

static void reset_buffer(void)
{
	write_ptr = buffer;
	read_ptr = buffer;
	buffered = 0;
	memset(buffer, 0, BUFFER_SIZE);
}

EXPORT void CALL AiDacrateChanged(int SystemType)
{
	freq = DEFAULT_FREQUENCY;
	
	switch (SystemType)
	{
		case SYSTEM_NTSC:
			freq = 48681812 / (*AudioInfo.AI_DACRATE_REG + 1);
			break;
		case SYSTEM_PAL:
			freq = 49656530 / (*AudioInfo.AI_DACRATE_REG + 1);
			break;
		case SYSTEM_MPAL:
			freq = 48628316 / (*AudioInfo.AI_DACRATE_REG + 1);
			break;
	}
	
	AESND_SetVoiceFrequency(voice, freq);
}

EXPORT void CALL AiLenChanged(void)
{
	FF7_PROF_BEGIN(pai, FF7P_AUDIO);
	if (audioEnabled) {
#ifdef RVL_LIBWIIDRC
		while(buffered > (DSP_STREAMBUFFER_SIZE * 24))
			usleep(100);
#endif
		uint32_t level = IRQ_Disable();
#ifdef FF7_DIAG
		{
			FF7_PROF_BEGIN(pdg, FF7P_SWCHK);
			static unsigned n, nz_calls; static unsigned long long bytes;
			const short *p = (const short*)(AudioInfo.RDRAM + (*AudioInfo.AI_DRAM_ADDR_REG & 0xFFFFFF));
			int len = *AudioInfo.AI_LEN_REG, i, peak = 0, nz = 0, clip = 0; long long dsum = 0, asum = 0;
			for (i = 0; i < len/2; i++) { int v = p[i]; if (v < 0) v = -v; if (v) nz++; if (v > peak) peak = v; if (v >= 32767) clip++; asum += v; if (i >= 2) { int d = p[i] - p[i-2]; dsum += d < 0 ? -d : d; } }
			n++; bytes += len; if (nz) nz_calls++;
			ff7_prof_report();
			{ /* dump the first two clipping buffers as raw s16 hex (L,R interleaved) */
				static int dumped;
				if (clip && dumped < 2) { int j, k; dumped++;
					for (j = 0; j < len/2; j += 24) { char t[200], *q = t; q += sprintf(q, "PCM%d %04x:", dumped, j);
						for (k = j; k < j+24 && k < len/2; k++) q += sprintf(q, " %04x", (unsigned short)p[k]);
						ff7_diag_printf("%s", t); } }
			}
			if (n <= 5 || (n % 50) == 0 || peak > 0)
				ff7_diag_printf("AUDIO #%u a=%06x len=%d dr=%u pads=%u f=%u peak=%d clip=%d mabs=%d mdif=%d nz=%d nzc=%u tot=%llu buf=%d cb=%u fd=%u st=%x drop=%u vis=%d aicb=%u dspt=%u tbms=%u",
					n, (unsigned)*AudioInfo.AI_DRAM_ADDR_REG & 0xFFFFFF, len, (unsigned)*AudioInfo.AI_DACRATE_REG, ff7_pad_polls, freq, peak, clip, (int)(asum / (len/2 ? len/2 : 1)), (int)(dsum / (len/2 ? len/2 : 1)), nz, nz_calls, bytes, buffered, ff7_cb_calls, ff7_cb_feeds, ff7_cb_states, ff7_dropped, (int)(Timers.vis*10), ff7_ai_cbs, (unsigned)AESND_GetDSPProcessTime(), (unsigned)(ff7_tb() / 40500u));
			FF7_PROF_END(FF7P_SWCHK, pdg);
		}
#endif
		
		unsigned char *stream = AudioInfo.RDRAM + (*AudioInfo.AI_DRAM_ADDR_REG & 0xFFFFFF);
		int length = *AudioInfo.AI_LEN_REG;
		
		if (buffered + length < BUFFER_SIZE) {
			do {
				int size = MIN(end_ptr - write_ptr, length);
				memcpy(write_ptr, stream, size);
				stream += size;
				length -= size;
				
				write_ptr += size;
				if (write_ptr >= end_ptr)
					write_ptr = buffer;
				buffered += size;
			} while (length > 0);
		}
#ifdef FF7_DIAG
		else ff7_dropped += length;
#endif

#ifdef RVL_LIBWIIDRC
		if (scalePitch)
#else
		if (scalePitch || Timers.vis > VILimit)
#endif
			AESND_SetVoiceFrequencyRatio(voice, (Timers.vis * freq) / (VILimit * DSP_DEFAULT_FREQ));
			
		IRQ_Restore(level);
	}
	FF7_PROF_END(FF7P_AUDIO, pai);
}

EXPORT void CALL CloseDLL(void)
{
	AESND_FreeVoice(voice);
	voice = NULL;
}

EXPORT BOOL CALL InitiateAudio(AUDIO_INFO Audio_Info)
{
	AudioInfo = Audio_Info;
	
#ifdef FF7_DIAG
	AESND_RegisterAudioCallback(ff7_ai_cb);
#endif
	voice = AESND_AllocateVoice(aesnd_callback);
	if (voice == NULL) return FALSE;
	
	AESND_SetVoiceFormat(voice, VOICE_STEREO16);
	AESND_SetVoiceStream(voice, true);
	
	return TRUE;
}

EXPORT void CALL RomOpen(void)
{
	reset_buffer();
	AESND_SetVoiceStop(voice, false);
}

EXPORT void CALL RomClosed(void)
{
	AESND_SetVoiceStop(voice, true);
}

EXPORT void CALL ProcessAlist(void)
{
}

void pauseAudio(void)
{
	AESND_SetVoiceLoop(voice, false);
	AESND_SetVoiceMute(voice, true);
}

void resumeAudio(void)
{
	AESND_SetVoiceFrequency(voice, freq);
	AESND_SetVoiceLoop(voice, !scalePitch);
	AESND_SetVoiceMute(voice, !audioEnabled);
}
