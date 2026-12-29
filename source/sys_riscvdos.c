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
// sys_riscvdos.c -- system functions for RISC-V DOS

#include "quakedef.h"
#include "quakegeneric.h"
#include <errno.h>
#include <unistd.h>
#include "riscvdos_int.h"

extern qboolean	graphics;
void Sys_TextMode (void);

qboolean	isDedicated;

#define MAX_HANDLES	10
static FILE	*sys_handles[MAX_HANDLES];

static int findhandle (void)
{
	int		i;

	for (i=1 ; i<MAX_HANDLES ; i++)
		if (!sys_handles[i])
			return i;
	Sys_Error ("out of handles");
	return -1;
}

int Sys_FileOpenRead (char *path, int *hndl)
{
	FILE	*f = fopen (path, "rb");
	int		i, end;

	*hndl = -1;
	if (!f)
		return -1;
	i = findhandle ();
	sys_handles[i] = f;
	*hndl = i;
	fseek (f, 0, SEEK_END);
	end = ftell (f);
	fseek (f, 0, SEEK_SET);
	return end;
}

int Sys_FileOpenWrite (char *path)
{
	int		i = findhandle ();

	sys_handles[i] = fopen (path, "wb");
	if (!sys_handles[i])
		Sys_Error ("Error opening %s: %s", path, strerror (errno));
	return i;
}

void Sys_FileClose (int handle)
{
	fclose (sys_handles[handle]);
	sys_handles[handle] = NULL;
}

void Sys_FileSeek (int handle, int position)
{
	fseek (sys_handles[handle], position, SEEK_SET);
}

int Sys_FileRead (int handle, void *dest, int count)
{
	return fread (dest, 1, count, sys_handles[handle]);
}

int Sys_FileWrite (int handle, void *data, int count)
{
	return fwrite (data, 1, count, sys_handles[handle]);
}

int Sys_FileTime (char *path)
{
	FILE	*f = fopen (path, "rb");

	if (!f)
		return -1;
	fclose (f);
	return 1;
}

void Sys_mkdir (char *path)
{
	mkdir (path);
}

void Sys_MakeCodeWriteable (unsigned long startaddr, unsigned long length)
{
}

void Sys_Error (char *error, ...)
{
	va_list		argptr;

	Sys_TextMode ();
	bios_sound_stop ();
	printf ("Quake: ");
	va_start (argptr, error);
	vprintf (error, argptr);
	va_end (argptr);
	printf ("\n");
	exit (1);
}

void Sys_Printf (char *fmt, ...)
{
	va_list		argptr;

	if (graphics)
		return;
	va_start (argptr, fmt);
	vprintf (fmt, argptr);
	va_end (argptr);
}

void Sys_Quit (void)
{
	Host_Shutdown ();
	Sys_TextMode ();
	exit (0);
}

double Sys_FloatTime (void)
{
	static uint64_t	start;
	uint64_t		now = bios_microseconds ();

	if (!start)
		start = now;
	return (now - start) / 1000000.0;
}

char *Sys_ConsoleInput (void)
{
	return NULL;
}

void Sys_Sleep (void)
{
}

// also called while Quake waits for an answer (y/n)
void Sys_SendKeyEvents (void)
{
	int		down, key;

	while (QG_GetKey (&down, &key))
		Key_Event (key, down);
}

void Sys_HighFPPrecision (void)
{
}

void Sys_LowFPPrecision (void)
{
}
