/* VIDEO.C - screen set-up, double buffering, frame timing. No LibGS. */
#include "GAME.H"

int		g_pal, g_hz;
u_long	*g_ot;
char	*g_prim, *g_prim_end;
int		g_ticks = 1, g_busy;

static DISPENV	disp[2];
static DRAWENV	draw[2];
static u_long	ot[2][OT_LEN];
static u_long	packets[2][PACKET_BYTES/4];
static int		buf;				/* the buffer being filled */
static int		last_vbl;
static int		keep;				/* the display does not change at the next FrameEnd */

void VideoInit(int pal)
{
	RECT	r;
	int		i;

	g_pal = pal;
	g_hz = pal ? 50 : 60;
	SetVideoMode(pal ? MODE_PAL : MODE_NTSC);
	ResetGraph(0);
	SetGraphDebug(0);
	setRECT(&r, 0, 0, 1023, 511);
	ClearImage(&r, 0, 0, 0);
	DrawSync(0);

	/* one picture at the top of video memory, the other at line 256 */
	for (i = 0; i < 2; i++)
	{
		SetDefDispEnv(&disp[i], 0, i ? 0 : 256, SCREEN_W, SCREEN_H);
		SetDefDrawEnv(&draw[i], 0, i ? 256 : 0, SCREEN_W, SCREEN_H);
		disp[i].screen.y = pal ? 24 : 0;	/* PAL shows 288 lines, so centre it */
		disp[i].screen.h = SCREEN_H;
		draw[i].isbg = 1;					/* black where no layer draws */
		setRGB0(&draw[i], 0, 0, 0);
		draw[i].dtd = 0;					/* 2D pictures look best without dithering */
	}
	last_vbl = VSync(-1);
}

/* shows what is in the upper half of video memory */
void VideoShow(void)
{
	VSync(0);
	PutDispEnv(&disp[1]);
	SetDispMask(1);
}

void VideoKeep(int page)
{
	buf = page;						/* FrameBegin goes on to the other one */
	keep = 1;
}

/* takes some light away from everything */
void ScreenFade(int dark)
{
	TILE *t = (TILE *)g_prim;

	if (dark > 255) dark = 255;
	setTile(t);
	setSemiTrans(t, 1);
	setRGB0(t, dark, dark, dark);
	setXY0(t, 0, 0);
	setWH(t, SCREEN_W, SCREEN_H);
	PutPrim(OT_LEN - 1, t);
	g_prim = (char *)(t + 1);
	AddTPage(OT_LEN - 1, getTPage(0, 2, 0, 0));		/* 2 = subtract */
}

void FrameBegin(void)
{
	buf ^= 1;
	g_ot = ot[buf];
	g_prim = (char *)packets[buf];
	g_prim_end = g_prim + PACKET_BYTES - 64;
	ClearOTagR(g_ot, OT_LEN);
}

/* z: see GAME.H. The table is drawn from its last entry to its first, so turn it
   around. In one place, what is added last is drawn first. */
void PutPrim(int z, void *prim)
{
	addPrim(&g_ot[OT_LEN - 1 - z], prim);
}

/* While a stage is loading and during a movie nothing is drawn, so the drawing memory of both frames is free.
   One picture of 128 x 256 pixels fits into it, or the 32 sectors that are ahead in a movie */
u_long *StageWork(void)
{
	DrawSync(0);						/* the last frame may still be on its way */
	return packets[0];
}

/* chooses the texture page for the sprites already added at z */
void AddTPage(int z, int tpage)
{
	DR_TPAGE *p = (DR_TPAGE *)g_prim;

	if (g_prim > g_prim_end) return;
	setDrawTPage(p, 0, 0, tpage);
	PutPrim(z, p);
	g_prim = (char *)(p + 1);
}

void FrameEnd(void)
{
	int now;

	DrawSync(0);						/* wait for the last picture to be drawn */
	g_busy = VSync(1);					/* lines since the last refresh */
	if (VSync(-1) == last_vbl) VSync(0);
	else g_busy += g_pal ? 312 : 262;
	now = VSync(-1);
	g_ticks = now - last_vbl;			/* if a frame was slow, run more ticks */
	if (g_ticks > 4) g_ticks = 4;
	last_vbl = now;
	if (!keep) PutDispEnv(&disp[buf]);
	keep = 0;
	PutDrawEnv(&draw[buf]);
	DrawOTag(&g_ot[OT_LEN-1]);
	SetDispMask(1);
}
