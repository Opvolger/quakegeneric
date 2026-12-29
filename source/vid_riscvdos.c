// SPDX-License-Identifier: GPL-2.0-or-later
//
// Video for RISC-V DOS, instead of vid_null.c: all 256 colour modes of the kernel, found with the VESA
// functions. Quake draws directly in the picture of the kernel, which puts it on the screen.
//
// Options -width W -height H; without them the cvar vid_mode, for example "640x480", which is kept in
// config.cfg. Also Options, Video Options in the menu.
//
#include "quakedef.h"
#include "d_local.h"
#include "quakegeneric.h"
#include "riscvdos_int.h"

#define MAX_MODES	16
#define DEFAULT_MODE	"640x480"

viddef_t	vid;				// global video state

typedef struct
{
	int		number, width, height;
	byte	*screen;
	char	name[12];
} vidmode_t;

static vidmode_t	modes[MAX_MODES];
static int		nummodes;
static int		current = -1;		// -1: still text mode
qboolean		graphics;			// for sys_riscvdos.c: no text output now
static int		cursor;
static qboolean	forced;				// by the command line
static qboolean	vsync;
static byte		colors[256][4];
static qboolean	new_colors;
static byte		*surfcache;

static cvar_t	vid_mode = {"vid_mode", DEFAULT_MODE, true};

extern void M_Menu_Options_f (void);
extern void M_Print (int cx, int cy, char *str);
extern void M_PrintWhite (int cx, int cy, char *str);
extern void M_DrawCharacter (int cx, int line, int num);
extern void M_DrawPic (int x, int y, qpic_t *pic);

void Sys_TextMode (void)
{
	if (current >= 0)
	{
		current = -1;
		graphics = false;
		bios_set_mode (0x03);
	}
}

static void FindModes (void)
{
	static union { byte b[512]; uint64_t align; } info, about;
	uint16_t	*list;
	vidmode_t	*m;

	if (!vesa_info (&info))
		Sys_Error ("the kernel of DOS is too old: no VESA functions");
	list = (uint16_t *)(uintptr_t)*(uint32_t *)(info.b + 14);
	for ( ; *list != 0xffff && nummodes < MAX_MODES ; list++)
	{
		if (!vesa_mode_info (*list, &about) || about.b[25] != 8)
			continue;
		m = &modes[nummodes];
		m->number = *list;
		m->width = *(uint16_t *)(about.b + 18);
		m->height = *(uint16_t *)(about.b + 20);
		m->screen = *(byte **)(about.b + 72);	// the 64 bits address of RISC-V DOS
		if (m->width > MAXWIDTH || m->height > MAXHEIGHT)
			continue;
		sprintf (m->name, "%dx%d", m->width, m->height);
		nummodes++;
	}
	if (!nummodes)
		Sys_Error ("no graphics mode with 256 colours");
}

static int ModeByName (char *name)
{
	int		i;

	for (i=0 ; i<nummodes ; i++)
		if (!Q_strcasecmp (name, modes[i].name))
			return i;
	return -1;
}

// all that depends on the size, but not the screen itself
static void SetSize (vidmode_t *m)
{
	vid.width = vid.conwidth = vid.rowbytes = vid.conrowbytes = m->width;
	vid.height = vid.conheight = m->height;
	vid.maxwarpwidth = WARP_WIDTH;
	vid.maxwarpheight = WARP_HEIGHT;
	vid.aspect = 1.0;			// pixels are square
	vid.numpages = 1;
	vid.buffer = vid.conbuffer = vid.direct = m->screen;
	vid.recalc_refdef = 1;
	D_InitCaches (surfcache, D_SurfaceCacheForRes (m->width, m->height));
}

static void SetMode (int nr)
{
	if (!vesa_set_mode (modes[nr].number))
	{
		Sys_TextMode ();
		Sys_Error ("cannot set the mode %s", modes[nr].name);
	}
	D_FlushCaches ();
	SetSize (&modes[nr]);
	vesa_palette_8bits ();
	current = nr;
	graphics = true;
	new_colors = true;
}

void VID_SetPalette (unsigned char *palette)
{
	int		i;

	for (i=0 ; i<256 ; i++)
	{
		colors[i][0] = palette[i*3+2];
		colors[i][1] = palette[i*3+1];
		colors[i][2] = palette[i*3];
	}
	new_colors = true;
}

void VID_ShiftPalette (unsigned char *palette)
{
	VID_SetPalette (palette);
}

static void MenuDraw (void)
{
	qpic_t	*p;
	int		i;

	p = Draw_CachePic ("gfx/vidmodes.lmp");
	M_DrawPic ((320 - p->width)/2, 4, p);
	for (i=0 ; i<nummodes ; i++)
		if (i == current)
			M_PrintWhite (120, 40 + i*8, modes[i].name);
		else
			M_Print (120, 40 + i*8, modes[i].name);
	M_DrawCharacter (104, 40 + cursor*8, 12+((int)(realtime*4)&1));
	M_Print (40, 56 + nummodes*8, "Press Enter to set the mode");
	M_Print (40, 64 + nummodes*8, "Esc to go back");
}

static void MenuKey (int key)
{
	switch (key)
	{
	case K_ESCAPE:
		S_LocalSound ("misc/menu1.wav");
		M_Menu_Options_f ();
		break;
	case K_UPARROW:
	case K_LEFTARROW:
		S_LocalSound ("misc/menu1.wav");
		cursor = (cursor + nummodes - 1) % nummodes;
		break;
	case K_DOWNARROW:
	case K_RIGHTARROW:
		S_LocalSound ("misc/menu1.wav");
		cursor = (cursor + 1) % nummodes;
		break;
	case K_ENTER:
		S_LocalSound ("misc/menu2.wav");
		forced = false;
		Cvar_Set ("vid_mode", modes[cursor].name);
		break;
	}
}

static void ListModes (void)
{
	int		i;

	for (i=0 ; i<nummodes ; i++)
		Con_Printf ("%s%s\n", modes[i].name, i == current ? " *" : "");
}

void VID_Init (unsigned char *palette)
{
	int		w, h, i, big;
	char	name[32];

	FindModes ();
	for (i=big=0 ; i<nummodes ; i++)
		if (modes[i].width * modes[i].height > modes[big].width * modes[big].height)
			big = i;
	d_pzbuffer = malloc (modes[big].width * modes[big].height * sizeof(short));
	surfcache = malloc (D_SurfaceCacheForRes (modes[big].width, modes[big].height));
	if (!d_pzbuffer || !surfcache)
		Sys_Error ("not enough memory for the video buffers");

	Cvar_RegisterVariable (&vid_mode);
	Cmd_AddCommand ("vid_describemodes", ListModes);
	vsync = !COM_CheckParm ("-novsync") && !COM_CheckParm ("-timedemo") && !COM_CheckParm ("+timedemo");
	vid.colormap = host_colormap;
	vid.fullbright = 256 - LittleLong (*((int *)vid.colormap + 2048));

	w = COM_CheckParm ("-width");
	h = COM_CheckParm ("-height");
	if ((w && w < com_argc-1) || (h && h < com_argc-1))
	{
		w = w && w < com_argc-1 ? Q_atoi (com_argv[w+1]) : 0;
		h = h && h < com_argc-1 ? Q_atoi (com_argv[h+1]) : 0;
		for (i=0 ; i<nummodes ; i++)
			if ((!w || modes[i].width == w) && (!h || modes[i].height == h))
				break;
		if (i == nummodes)
		{
			printf ("Sizes for -width and -height:\n");
			for (i=0 ; i<nummodes ; i++)
				printf ("  %s\n", modes[i].name);
			Sys_Error ("this size is not there");
		}
		cursor = i;
		forced = true;
	}
	else
		cursor = ModeByName (DEFAULT_MODE);
	if (cursor < 0)
		cursor = 0;
	SetSize (&modes[cursor]);		// text mode until the first frame, to read the messages
	VID_SetPalette (palette);
	vid_menudrawfn = MenuDraw;
	vid_menukeyfn = MenuKey;
	QG_Init ();
}

void VID_Shutdown (void)
{
	Sys_TextMode ();
}

void VID_Update (vrect_t *rects)
{
	int		nr;

	nr = forced ? cursor : ModeByName (vid_mode.string);
	if (forced && current >= 0)
		nr = current;
	if (nr < 0)
	{
		Con_Printf ("vid_mode %s is not there; see vid_describemodes\n", vid_mode.string);
		nr = current >= 0 ? current : cursor;
		Cvar_Set ("vid_mode", modes[nr].name);
	}
	if (nr != current)
	{
		cursor = nr;
		SetMode (nr);			// the picture is black now; the next frame draws all
	}
	if (new_colors)
		vesa_set_palette (0, 256, colors);
	new_colors = false;
	bios_show_screen (vsync);
}

void D_BeginDirectRect (int x, int y, byte *pbitmap, int width, int height)
{
}

void D_EndDirectRect (int x, int y, int width, int height)
{
}
