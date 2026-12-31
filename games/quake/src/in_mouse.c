/* The mouse for our DOS build of Quake, through the DOS mouse driver (int 33h). For id's Quake source, so GPL-2.0-or-later. */
#include "quakedef.h"
#ifdef __WATCOMC__
#include <i86.h>
static int buttons, last;                       /* buttons: how many the driver has. 0 = no mouse */
static void mouse(int what, union REGS *r) { memset(r, 0, sizeof *r); r->w.ax = (unsigned short)what; int386(0x33, r, r); }
void IN_Init(void) {
	union REGS r; if (COM_CheckParm("-nomouse")) return;
	mouse(0, &r); if (r.w.ax != 0xffff) { Con_Printf("No mouse driver\n"); return; }
	buttons = r.w.bx == 3 ? 3 : 2; mouse(0x0b, &r); Con_Printf("Mouse with %d buttons\n", buttons);
}
void IN_Shutdown(void) { buttons = 0; }
void IN_Commands(void) {
	union REGS r; int i, now;
	if (!buttons) return;
	mouse(3, &r); now = r.w.bx;
	for (i = 0; i < buttons; i++) {
		int was = last >> i & 1, is = now >> i & 1;
		memset(&r, 0, sizeof r); r.w.ax = 5; r.w.bx = i; int386(0x33, &r, &r);         /* pressed since the last time? A click can be shorter than a frame */
		if (was != is) Key_Event(K_MOUSE1 + i, is); else if (!is && r.w.bx) { Key_Event(K_MOUSE1 + i, true); Key_Event(K_MOUSE1 + i, false); }
	}
	last = now;
}
/* How far it moved since the last time: turns and looks up and down, or walks and sidesteps, as id's versions do it. */
void IN_Move(usercmd_t *cmd) {
	union REGS r; float x, y;
	if (!buttons) return;
	mouse(0x0b, &r); x = (short)r.w.cx * sensitivity.value; y = (short)r.w.dx * sensitivity.value;
	if (in_strafe.state & 1 || (lookstrafe.value && in_mlook.state & 1)) cmd->sidemove += m_side.value * x; else cl.viewangles[YAW] -= m_yaw.value * x;
	if (in_mlook.state & 1) V_StopPitchDrift();
	if (in_mlook.state & 1 && !(in_strafe.state & 1)) {
		cl.viewangles[PITCH] += m_pitch.value * y;
		if (cl.viewangles[PITCH] > 80) cl.viewangles[PITCH] = 80;
		if (cl.viewangles[PITCH] < -70) cl.viewangles[PITCH] = -70;
	} else cmd->forwardmove -= m_forward.value * y;
}
#else
void IN_Init(void) {}
void IN_Shutdown(void) {}
void IN_Commands(void) {}
void IN_Move(usercmd_t *cmd) {}
#endif
