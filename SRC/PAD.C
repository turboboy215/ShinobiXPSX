/* PAD.C - controller. */
#include "GAME.H"

int g_pad, g_pad_hit;
static u_char buf0[34], buf1[34];

void PadStart(void)
{
	PadInitDirect(buf0, buf1);
	PadStartCom();
}

/* nothing more is asked until the next PadStart */
void PadsOff(void)
{
	PadStopCom();
	buf0[0] = 0xff;							/* nobody answers */
}

/* after PadStart: until the controller answers again, so that a button which is still held
   down does not look like a new press */
void PadWait(void)
{
	int i;

	for (i = 0; i < 20 && buf0[0]; i++) VSync(0);
}

void PadUpdate(void)
{
	int old = g_pad;

	g_pad = 0;
	if (buf0[0] == 0)						/* 0 = a controller answered */
		g_pad = ~((buf0[2] << 8) | buf0[3]) & 0xffff;
	g_pad_hit = g_pad & ~old;
}
