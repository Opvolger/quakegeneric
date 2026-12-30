// SPDX-License-Identifier: GPL-2.0-or-later
//
// The kernel functions of RISC-V DOS that Quake uses. An INT is an "ecall"; int_call() of the C
// library does it. Pointers are flat addresses. See "Design" in the README of github.com/Opvolger/dos-jh7110
//
#ifndef RISCVDOS_INT_H
#define RISCVDOS_INT_H

#include <dos.h>
#include <stdint.h>

static inline uint64_t dos_int(int nr, unsigned ax, uint64_t bx, uint64_t cx, uint64_t dx)
{
	struct dosregs r = { .ax = ax, .bx = bx, .cx = cx, .dx = dx };

	int_call(nr, &r);
	return r.ax;
}

// INT 10h: 0x03 = text
static inline void bios_set_mode(int mode) { dos_int(0x10, mode, 0, 0, 0); }
static inline void bios_show_screen(int wait) { dos_int(0x10, 0xf100 | !!wait, 0, 0, 0); }

// VESA functions, INT 10h AX=4Fxxh; they return 1 if it worked
static inline int vesa(int function, uint64_t bx, uint64_t cx, uint64_t dx, void *di)
{
	struct dosregs r = { .ax = 0x4f00 | function, .bx = bx, .cx = cx, .dx = dx, .di = (uintptr_t)di };

	int_call(0x10, &r);
	return (r.ax & 0xffff) == 0x004f;
}
static inline int vesa_info(void *to512) { return vesa(0x00, 0, 0, 0, to512); }
static inline int vesa_mode_info(int mode, void *to256) { return vesa(0x01, 0, mode, 0, to256); }
static inline int vesa_set_mode(int mode) { return vesa(0x02, 0x4000 | mode, 0, 0, 0); }
static inline int vesa_palette_8bits(void) { return vesa(0x08, 0x0800, 0, 0, 0); }
// 4 bytes for each colour: blue, green, red, 0
static inline int vesa_set_palette(int first, int count, void *bgr0) { return vesa(0x09, 0, count, first, bgr0); }

// INT 16h: next key event or 0. Bits 0-7: scan code (set 1), bit 8: extended (E0), bit 9: released
#define KEY_EXTENDED 0x100
#define KEY_RELEASED 0x200
static inline unsigned bios_key_event(void) { return dos_int(0x16, 0xf000, 0, 0, 0) & 0x3ff; }

// INT 33h: movement since the last call; returns the buttons: 1 left, 2 right, 4 middle
static inline int bios_mouse_move(int *dx, int *dy)
{
	struct dosregs r = { .ax = 0x0b };

	int_call(0x33, &r);
	*dx = (int16_t)r.cx;
	*dy = (int16_t)r.dx;
	return 0;
}
// steps of the wheel since the last call, down is positive; the buttons in *buttons
static inline int bios_mouse_wheel(int *buttons)
{
	static int		ready;
	struct dosregs	r = { .ax = 0x11 };

	if (!ready)
		int_call(0x33, &r);
	ready = 1;
	r.ax = 3;
	int_call(0x33, &r);
	*buttons = r.bx & 7;
	return (int8_t)(r.bx >> 8);
}

static inline uint64_t bios_microseconds(void) { return dos_int(0x1a, 0xf000, 0, 0, 0); }

// INT 66h: sound, 16 bits stereo
static inline int bios_sound_open(int rate)
{
	return (dos_int(0x66, 0x0000, 0, 0, 0) & 0xffff) != 0
		&& (dos_int(0x66, 0x0100, rate, 2 << 8 | 16, 0) & 0xffff) == 0;
}
// returns how many frames fitted; never waits
static inline int bios_sound_write(const int16_t *stereo, int frames)
{
	return dos_int(0x66, 0x0200, 0, frames, (uintptr_t)stereo);
}
static inline int bios_sound_queued(void) { return dos_int(0x66, 0x0300, 0, 0, 0); }
static inline void bios_sound_stop(void) { dos_int(0x66, 0x0400, 0, 0, 0); }

#endif
