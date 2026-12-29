/*
Copyright (C) 1996-1997 Id Software, Inc.

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  

See the GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.

*/
// snd_riscvdos.c -- INT 66h of RISC-V DOS behind the "DMA buffer" that snd_dma.c expects

#include "quakedef.h"
#include "riscvdos_int.h"

#define SAMPLES	32768			// left and right together

static short	buffer[SAMPLES];
static int		sent;			// pairs that went to the kernel, counted as paintedtime
static int		played;			// pairs that were heard, in the same way

qboolean SNDDMA_Init (void)
{
	if (!bios_sound_open (44100))
		return false;
	shm = &sn;
	memset ((void *)shm, 0, sizeof(*shm));
	shm->channels = 2;
	shm->samplebits = 16;
	shm->speed = 44100;			// 4 times the rate of the sounds; the kernel makes 48000 of it
	shm->samples = SAMPLES;
	shm->submission_chunk = 1;
	shm->soundalive = shm->gamealive = true;
	shm->buffer = (unsigned char *)buffer;
	sent = played = 0;
	return true;
}

// what is being played now, in samples, in the ring
int SNDDMA_GetDMAPos (void)
{
	int		now = sent - bios_sound_queued ();

	// The kernel counts at 48000 Hz, so this can be one less than the last time. It must not go back:
	// snd_dma.c would think that the whole ring was played, and skip 0.4 s of every sound
	if (now > played)
		played = now;
	shm->samplepos = played * 2 & (SAMPLES - 1);
	return shm->samplepos;
}

// everything until paintedtime is ready
void SNDDMA_Submit (void)
{
	if (sent > paintedtime)		// snd_dma.c started to count again
		sent = played = paintedtime;
	while (sent < paintedtime)
	{
		int		pos = sent & (SAMPLES/2 - 1);
		int		n = paintedtime - sent;

		if (n > SAMPLES/2 - pos)
			n = SAMPLES/2 - pos;
		n = bios_sound_write (buffer + pos*2, n);
		if (n <= 0)
			break;
		sent += n;
	}
}

void SNDDMA_Shutdown (void)
{
	bios_sound_stop ();
}
