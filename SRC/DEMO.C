/*
	DEMO.C - when nobody does anything on the title, the game plays by itself.

	The original has recorded play for the first parts of its first five stages: 7-1, 2-1,
	3-1, 4-1 and 5-1, one after the other. It is a list of buttons, and for how many ticks each
	stays pressed (0x06046AA0). It only works because everything else is the same every time,
	the random numbers too: they always start with 0. DEMOS.DAT has the lists, one in each sector.
*/
#include "GAME.H"

#define DEMO_STEPS	180

int g_demo;									/* it runs now */

static u_short	list[DEMO_STEPS][2];		/* buttons, ticks */
static int		at, ticks, now, pressed;

/* n = 0 to 4. The stage is already there */
void DemoStart(int n)
{
	int size, sector = CdFind("\\MENU\\DEMOS.DAT;1", &size);

	CdReadSectors(sector + n, 1, StageWork());
	bcopy((u_char *)StageWork(), (u_char *)list, sizeof(list));
	DemoRewind();
}

void DemoRewind(void)
{
	at = ticks = now = pressed = 0;
	RandStart(0);
}

/* One tick more. The hero asks for his buttons here and not at the controller */
void DemoKeys(int *held, int *hit, int *hit_before)
{
	int k, old = now;

	if (++ticks >= list[at][1]) { at++; ticks = 0; }
	k = list[at][0];
	now = k & (PAD_UP | PAD_DOWN | PAD_LEFT | PAD_RIGHT);
	if (k & 1) now |= g_slash;
	if (k & 2) now |= g_jump;
	if (k & 4) now |= g_throw;
	*hit_before = pressed;
	pressed = now & ~old;
	*held = now;
	*hit = pressed;
}
