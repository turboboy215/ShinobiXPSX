/*
	PAUSE.C - the original's pause screen: PAUSE, the score and the high score swing up
	around a lying line in the middle of the screen, and down again when the game goes on.
	The routine there is at 0x0606698C.

	The original also has a stage select in here: A, B, A, B, C as the first buttons after
	START. Here these are SQUARE, X, SQUARE, X, CIRCLE. Then LEFT and RIGHT choose, and
	START goes there.
*/
#include "GAME.H"

enum { P_OFF, P_COMES, P_STAYS, P_GOES };

#define NUM_CODE	5
static int	state, angle, presses, right;
static int	chosen;						/* the stage, -1 = the code was not entered */
static int	changed;

int  PauseOn(void) { return state != P_OFF; }
int  PauseChosen(void) { return state == P_STAYS ? chosen : -1; }
void PauseEnds(void) { state = P_OFF; }

void PauseBegins(void)
{
	state = P_COMES;
	angle = 64;
	presses = changed = 0;
	right = 1;
	chosen = -1;
	MusicPause(1);
	Sound(SND_LIFE);
}

/* now: number of the stage in MAIN.C's list. Next: finds another one that is the first
   part of a stage. Returns the number of the stage to go to, or -1 */
int PauseTick(int now, int (*next)(int from, int way))
{
	static u_short	code[NUM_CODE] = { PAD_SQUARE, PAD_X, PAD_SQUARE, PAD_X, PAD_CIRCLE };

	switch (state)
	{
	case P_COMES:
		if ((angle -= 5) <= 0) { angle = 0; state = P_STAYS; }
		break;
	case P_STAYS:
		if ((g_pad_hit & ~PAD_ST) && presses < NUM_CODE)
		{
			if ((g_pad_hit & 0xffff) != code[presses]) right = 0;
			if (++presses == NUM_CODE && right) { chosen = next(now + 1, -1); g_pad_hit = 0; }
		}
		if (chosen >= 0)
		{
			if (g_pad_hit & PAD_RIGHT) { chosen = next(chosen, 1); changed = 1; }
			if (g_pad_hit & PAD_LEFT) { chosen = next(chosen, -1); changed = 1; }
		}
		if (!(g_pad_hit & PAD_ST)) break;
		if (changed && chosen != next(now + 1, -1)) { state = P_OFF; return chosen; }
		state = P_GOES;
		break;
	case P_GOES:
		if ((angle -= 5) < -64) { state = P_OFF; MusicPause(0); }
	}
	return -1;
}

/* a picture on the board that turns. x, y: from the middle of its lower edge */
static void Board(int part, int clut, int u, int v, int w, int h, int x, int y)
{
	POLY_FT4	*p = (POLY_FT4 *)g_prim;
	short		xy[4];
	int			i, size;

	if (g_prim > g_prim_end) return;
	for (i = 0; i < 2; i++)							/* the upper edge, the lower edge */
	{
		size = 65536 - (y + i * h) * Sin(angle) / 160;	/* what comes nearer gets bigger */
		xy[i * 2] = 152 + ((y + i * h) * (Cos(angle) >> 4) * (size >> 8) >> 20);
		xy[i * 2 + 1] = size >> 4;
	}
	u += g_stage->pause[part].u;
	v += g_stage->pause[part].v;
	setPolyFT4(p);
	setShadeTex(p, 1);
	setXY4(p, 160 + (x * xy[1] >> 12), xy[0], 160 + ((x + w) * xy[1] >> 12), xy[0],
		160 + (x * xy[3] >> 12), xy[2], 160 + ((x + w) * xy[3] >> 12), xy[2]);
	w += u;
	h += v;
	if (w > 255) w = 255;
	if (h > 255) h = 255;
	setUV4(p, u, v, w, v, u, h, w, h);
	p->tpage = g_stage->pause[part].tpage;
	p->clut = g_stage->pause_clut[clut];
	PutPrim(Z_TEXT + 2, p);
	g_prim = (char *)(p + 1);
}

static void Digits(int n, int y)
{
	int i;

	for (i = 7; i >= 0; i--, n /= 10) Board(2, 1, n % 10 * 12, 0, 12, 16, 24 + i * 12, y);
}

void PauseDraw(void)
{
	Board(0, 0, 0, 0, 192, 36, -96, -100);			/* PAUSE */
	Board(1, 1, 0, 0, 72, 16, -88, -48);			/* SCORE */
	Digits(g_score, -48);
	Board(1, 1, 72, 0, 56, 16, -144, -16);			/* HIGH */
	Board(1, 1, 0, 0, 72, 16, -88, -16);
	Digits(g_score > g_high ? g_score : g_high, -16);
	if (PAUSE_QUIT && state == P_STAYS) Text(88, 172, "SELECT - TO THE TITLE");
}
