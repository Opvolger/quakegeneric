// SPDX-License-Identifier: GPL-2.0-or-later
//
// quakegeneric for RISC-V DOS: keyboard and mouse through INT calls, and main(). The screen: vid_riscvdos.c
//
// Extra options: -width W -height H, -novsync (do not wait for the vertical blank), -nomlook (the mouse
// walks, as in 1996), -mem MB (default 64, or less on a small board),
// -timedemo NAME (play this demo as fast as possible, show the speed and stop)
//
#include "quakedef.h"
#include "quakegeneric.h"
#include "riscvdos_int.h"

void Sys_TextMode (void);		// vid_riscvdos.c

void QG_Init (void)
{
}

void QG_Quit (void)
{
	Sys_TextMode ();
}

// vid_riscvdos.c does not need these two
void QG_SetPalette (unsigned char palette[768])
{
}

void QG_DrawFrame (void *pixels)
{
}

// scan codes of a US keyboard; the number pad gives arrow keys, as in the DOS version
static const byte scan_to_key[128] =
{
	0, K_ESCAPE, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', K_BACKSPACE, K_TAB,
	'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', K_ENTER, K_CTRL, 'a', 's',
	'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`', K_SHIFT, '\\', 'z', 'x', 'c', 'v',
	'b', 'n', 'm', ',', '.', '/', K_SHIFT, '*', K_ALT, K_SPACE, 0,
	K_F1, K_F2, K_F3, K_F4, K_F5, K_F6, K_F7, K_F8, K_F9, K_F10,
	0, 0, K_HOME, K_UPARROW, K_PGUP, '-', K_LEFTARROW, '5', K_RIGHTARROW, '+',
	K_END, K_DOWNARROW, K_PGDN, K_INS, K_DEL,
	[0x56] = '\\', [0x57] = K_F11, [0x58] = K_F12,
};

int QG_GetKey (int *down, int *key)
{
	static int	old_buttons, wheel, wheel_key;
	unsigned	event;
	int			i, changed, buttons;

	while ((event = bios_key_event ()) != 0)
	{
		*down = !(event & KEY_RELEASED);
		if (event & KEY_EXTENDED && (event & 0x7f) == 0x45)
			*key = K_PAUSE;
		else if (event & KEY_EXTENDED && (event & 0x7f) == 0x35)
			*key = '/';
		else
			*key = scan_to_key[event & 0x7f];
		if (*key)
			return 1;
	}
	if (wheel_key)		// a turn of the wheel is a key that goes down and up
	{
		*key = wheel_key;
		*down = wheel_key = 0;
		return 1;
	}
	wheel += bios_mouse_wheel (&buttons);
	if (wheel)
	{
		wheel_key = wheel < 0 ? K_MWHEELUP : K_MWHEELDOWN;
		if (!keybindings[wheel_key])	// default.cfg does not know the wheel
			Key_SetBinding (wheel_key, wheel < 0 ? "impulse 12" : "impulse 10");
		wheel += wheel < 0 ? 1 : -1;
		*key = wheel_key;
		*down = 1;
		return 1;
	}
	changed = buttons ^ old_buttons;
	for (i=0 ; i<3 ; i++)
		if (changed & (1<<i))
		{
			old_buttons ^= 1<<i;
			*down = old_buttons >> i & 1;
			*key = K_MOUSE1 + i;
			return 1;
		}
	return 0;
}

void QG_GetMouseMove (int *x, int *y)
{
	bios_mouse_move (x, y);
}

void QG_GetJoyAxes (float *axes)
{
	memset (axes, 0, QUAKEGENERIC_JOY_MAX_AXES * sizeof(*axes));
}

int main (int argc, char **argv)
{
	static quakeparms_t	parms;
	double				time, oldtime;
	int					i, frames;
	qboolean			demo = false;

	COM_InitArgv (argc, argv);
	parms.argc = com_argc;
	parms.argv = com_argv;
	parms.basedir = ".";
	i = COM_CheckParm ("-mem");
	parms.memsize = (i && i < com_argc-1 ? Q_atoi (com_argv[i+1]) : 64) * 1024*1024;
	parms.membase = malloc (parms.memsize);
	while (!parms.membase && !i && parms.memsize > 16*1024*1024)
		parms.membase = malloc (parms.memsize /= 2);
	if (!parms.membase)
		Sys_Error ("not enough memory");
	Host_Init (&parms);
	if (!COM_CheckParm ("-nomlook"))
		Cbuf_AddText ("+mlook\n");		// after quake.rc

	i = COM_CheckParm ("-timedemo");
	if (i && i < com_argc-1)
		Cbuf_AddText (va("timedemo %s\n", com_argv[i+1]));
	else
		i = 0;

	oldtime = Sys_FloatTime () - 0.1;
	while (1)
	{
		time = Sys_FloatTime ();
		QG_Tick (time - oldtime);
		oldtime = time;
		if (cls.timedemo)
			demo = true;
		else if (i && demo)
		{
			// as in CL_FinishTimeDemo
			frames = host_framecount - cls.td_startframe - 1;
			time = realtime - cls.td_starttime;
			Sys_TextMode ();
			printf ("%dx%d: %d frames %.1f seconds %.1f fps\n", vid.width, vid.height, frames, time, frames / time);
			Sys_Quit ();
		}
	}
}
