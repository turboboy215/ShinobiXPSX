/*
	MOVIE.C - plays a .STR file from tools\make_movies.py, with LibPress.

	The disc keeps running at double speed and drops the sectors into a ring of
	memory. A picture is ready when all of its sectors are there. The CPU unpacks
	it to codes, the MDEC turns those into pixels, one column of 16 after another,
	and each column goes to video memory. While one picture is shown, the next one
	is made in the other half of video memory. The sound goes from the disc
	straight to the SPU, so it is always in time.

	The movies use 24 bits for a pixel. That makes them 480 wide in video memory.
*/
#include "GAME.H"
#include <libpress.h>

#define RING_SECTORS	32				/* 64 KB: StageWork */
#define CODES_BYTES		(72*1024)		/* two of these and two columns: StageMemory */
#define TABLE_AT		(200*1024)		/* behind them: the table to unpack with, 68 KB. LibPress makes it when it is
										   needed. DecDCTvlc has one of its own, but that would always be in memory */
#define COLUMN_W		24				/* 16 pixels */
#define TOO_LONG		(g_hz * 2)		/* no picture for this long: something is wrong */

extern int			StCdIntrFlag;

static u_short		*table;
static u_long		*codes[2], *column[2];
static int			which;				/* column being made */
static int			page;				/* 0 = the picture at the top, 1 = below */
static int			high, last;			/* of the movie: its height and its number of pictures */
static volatile int	x, done;

/* what MovieButton and MovieSign have set */
static int			button_from, button_to = 0x7fffffff;
static u_char		*sign;				/* a colour number for each pixel, 0 = nothing there */
static u_char		sign_rgb[16][3];
#define SIGN_X		176
#define SIGN_Y		16
#define SIGN_W		128
#define SIGN_H		16

void MovieButton(int from, int to)
{
	button_from = from;
	button_to = to;
}

void MovieSign(u_char *picture, u_short *colours)
{
	int i, k;

	sign = picture;
	if (picture) for (i = 0; i < 16; i++) for (k = 0; k < 3; k++) sign_rgb[i][k] = (colours[i] >> k * 5 & 31) << 3;
}

/* The GPU can not draw with 24 bits, so the CPU puts the sign into the finished column */
static void SignDraw(u_char *to, int from_x)
{
	u_char	*p, *q, *c;
	int		i, k;

	if (from_x < SIGN_X || from_x >= SIGN_X + SIGN_W) return;
	for (i = 0; i < SIGN_H; i++)
	{
		p = sign + i * SIGN_W + from_x - SIGN_X;
		q = to + (SIGN_Y + i) * 48;
		for (k = 0; k < 16; k++, p++, q += 3)
		{
			if (!*p) continue;
			c = sign_rgb[*p];
			q[0] = c[0];
			q[1] = c[1];
			q[2] = c[2];
		}
	}
}

static int ColumnWords(void) { return COLUMN_W * high / 2; }

/* the MDEC has finished a column */
static void ColumnReady(void)
{
	RECT	r;
	int		n = which, i;

	if (StCdIntrFlag)						/* 24-bit pictures can hold up the disc's own interrupt */
	{
		StCdInterrupt();
		StCdIntrFlag = 0;
	}
	setRECT(&r, x, page * 256 + (SCREEN_H - high) / 2, COLUMN_W, high);
	which ^= 1;
	i = x * 2 / 3;
	x += COLUMN_W;
	if (x < SCREEN_W * 3 / 2) DecDCTout(column[which], ColumnWords());
	else done = 1;
	if (sign) SignDraw((u_char *)column[n], i);
	LoadImage(&r, column[n]);
}

/* the next picture's codes. Returns its number, 0 = there is nothing more */
static int NextPicture(u_long *to)
{
	u_long		*data;
	StHEADER	*head;
	int			start = VSync(-1), n;

	while (StGetNext(&data, (u_long **)&head)) if (VSync(-1) - start > TOO_LONG) return 0;
	n = head->frameCount;
	high = head->height;
	last = head->dummy2;					/* make_movies.py wrote it there */
	DecDCTvlc2(data, to, *(DECDCTTAB *)table);
	StFreeRing(data);
	return n;
}

static void Show(int n, int bits24)
{
	DISPENV	d;

	SetDefDispEnv(&d, 0, n * 256, SCREEN_W, SCREEN_H);
	d.screen.y = g_pal ? 24 : 0;
	d.screen.h = SCREEN_H;
	d.isrgb24 = bits24;
	VSync(0);
	PutDispEnv(&d);
	SetDispMask(1);
}

/* Returns 0 if START ended it. keep = the last picture stays on the screen until the next
   FrameEnd, otherwise the screen is black after it */
int MoviePlay(char *name, int keep)
{
	CdlLOC	loc;
	RECT	r;
	int		sector = CdFind(name, 0), n, now = 0, skipped = 0, start, begin;

	codes[0] = StageMemory();
	codes[1] = codes[0] + CODES_BYTES / 4;
	column[0] = codes[1] + CODES_BYTES / 4;
	column[1] = column[0] + COLUMN_W * SCREEN_H / 2;
	table = (u_short *)(StageMemory() + TABLE_AT / 4);
	DecDCTvlcBuild(table);

	DrawSync(0);
	VSync(0);
	SetDispMask(0);
	setRECT(&r, 0, 0, SCREEN_W * 3 / 2, 512);
	ClearImage(&r, 0, 0, 0);
	DrawSync(0);

	DecDCTReset(0);
	DecDCToutCallback(ColumnReady);
	StSetRing(StageWork(), RING_SECTORS);
	StSetStream(1, 1, 0xffffffff, 0, 0);
	SoundFromDisc(1);
	CdIntToPos(sector, &loc);
	do while (!CdControl(CdlSetloc, (u_char *)&loc, 0)) ;
	while (!CdRead2(CdlModeStream | CdlModeSpeed | CdlModeRT));

	page = which = 0;
	n = NextPicture(codes[0]);
	begin = VSync(-1);
	while (n)
	{
		x = done = 0;
		DecDCTin(codes[now], 1);					/* 1 = 24 bits for a pixel */
		DecDCTout(column[which], ColumnWords());
		now ^= 1;
		n = n < last ? NextPicture(codes[now]) : 0;	/* meanwhile the CPU unpacks the next one */
		start = VSync(-1);
		while (!done && VSync(-1) - start < TOO_LONG) ;
		DrawSync(0);
		Show(page, 1);
		page ^= 1;
		PadUpdate();
		start = VSync(-1) - begin;
		if ((g_pad_hit & PAD_ST) && start >= button_from && start < button_to) { skipped = 1; break; }
	}
	MovieButton(0, 0x7fffffff);

	DecDCToutCallback(0);
	StUnSetRing();
	CdControlB(CdlPause, 0, 0);
	SoundFromDisc(0);
	if (skipped || !keep)
	{
		VSync(0);
		SetDispMask(0);
		ClearImage(&r, 0, 0, 0);
		DrawSync(0);
	}
	VideoKeep(page ^ 1);							/* the picture that is being shown */
	return !skipped;
}

/* after a movie that kept its last picture */
void MoviePicture(int to_x, int to_y)
{
	u_char	*from = (u_char *)StageMemory();
	u_short	*to = (u_short *)from;
	RECT	r;
	int		i;

	setRECT(&r, 0, (page ^ 1) * 256 + 8, SCREEN_W * 3 / 2, 224);
	StoreImage(&r, (u_long *)from);
	DrawSync(0);
	/* it gets shorter, so it can be done in the same memory */
	for (i = SCREEN_W * 224; i > 0; i--, from += 3) *to++ = from[0] >> 3 | from[1] >> 3 << 5 | from[2] >> 3 << 10;
	setRECT(&r, to_x, to_y, SCREEN_W, 224);
	LoadImage(&r, StageMemory());
	DrawSync(0);
}
