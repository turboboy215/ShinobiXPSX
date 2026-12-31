/*
	NYORAI.C - the magic at the end of stage 9-2. Sho has all six spirits: they fly to him, the room goes
	dark, and NYORAI appears in a sky full of stars. The rings of his halo turn faster and faster around his
	light, and that is too much for Kazuma. The original's steps are at 0x06064260 and 0x060659DE.

	For this there is not enough room in video memory. So its pictures are in a file of their own,
	and while the screen is black they are loaded over the tiles of the stage. At the end, when it is all
	white, the tiles come back. The original also loads them just then.
*/
#include "GAME.H"

#define NUM_BEADS	14
#define VIEW_H		224
#define SKY_W		448

/* its frames, behind the 12 of the spirits, 5 of the bird and 6 of the dragon */
#define P_STATUE	23
#define P_HALO		24
#define P_BEAD		25					/* 7 of them */
#define P_LIGHT		32
/* the colours of the objects' set */
#define CL_NYORAI	8
#define CL_LIGHT	9
#define CL_SKY		10

/* the steps */
enum
{
	N_SPIRITS, N_DARK, N_COMES, N_HALO, N_HALO2, N_HALO3, N_HALO4, N_BEADS, N_LIGHTER, N_WAITS, N_GLOWS, N_WHITE,
	N_TURNS, N_WIDER, N_GREEN, N_YELLOW, N_RED, N_PURPLE, N_BLUE, N_INSIDE, N_AGAIN, N_STORM, N_OVER
};
#define FOREVER		0xffff
static u_short	how_long[N_OVER + 1] =	/* ticks. The others end by themselves */
{
	FOREVER, 60, FOREVER, 1, 8, 8, 8, FOREVER, 15, 10, FOREVER, FOREVER, 250, 23, FOREVER, FOREVER, FOREVER, FOREVER, FOREVER,
	FOREVER, 2, FOREVER, FOREVER
};

static int		on, step, time;
static int		phase, left;			/* the spirits: 0 = they begin to shine, 1 = they shine, 2 = they fly */
static int		now_which, gone;		/* bits */
static int		orb_x[6], orb_y[6];		/* fixed, on the screen */

static int		light[3], light_to, light_speed;	/* fixed: red, green, blue. 256 = white, -256 = black */
static int		fading;					/* 1 = back to the usual, 2 = to light_to */
static int		all;					/* 0 = only what is behind the sprites */

static int		size;					/* of the statue */
static int		narrow;					/* how far the beads still have to go */
static int		inner, outer;			/* how wide the two rings are */
static short	bead[NUM_BEADS];		/* 256 times the angle */
static int		speed;
/* the rings lean. Three angles each, and they change by their own lists: how much a tick, how long */
static short	lean[6];
static struct { short now, left; } way[6];
static signed char lists[6][7][2] =
{
	{ { 0, 20 }, { 1, 20 }, { 0, 20 }, { 1, 30 }, { 2, 30 }, { 1, 30 } },
	{ { 0, 20 }, { 1, 20 }, { 2, 60 }, { 1, 30 } },
	{ { 0, 50 }, { 1, 30 }, { 0, 30 } },
	{ { 0, 20 }, { -1, 20 }, { 0, 20 }, { -1, 30 }, { -2, 30 }, { -1, 30 } },
	{ { 0, 10 }, { -1, 20 }, { -2, 60 }, { -1, 30 } },
	{ { 0, 50 } }
};
static u_char	last[6] = { 5, 3, 2, 5, 3, 0 };

static int		wave, wave_long, wave_wide;	/* fixed. The lines of the sky move */
static int		storm, storm_time;
static int		pulse;					/* of the light in the middle */
static int		flashes, flash_time, done;

/* what is in video memory instead of the tiles */
static int		wants;					/* pictures left until something is loaded */
static int		loaded, to_load;		/* 0 = the tiles, 1 = the sky */

void NyoraiStart(void)
{
	on = done = flashes = flash_time = 0;
	light[0] = light[1] = light[2] = fading = 0;
	if (loaded || to_load) { to_load = 0; wants = 1; }		/* he can not die now, but the stage select ends it, too */
}

int NyoraiComes(void) { return on; }
int NyoraiHasSpirits(void) { return on || done; }
int NyoraiHidesStage(void) { return loaded || to_load; }

void NyoraiForget(void) { loaded = to_load = wants = 0; }

/* after a picture is finished, for stage 9-2 only */
void NyoraiLoad(void)
{
	if (loaded == to_load || --wants > 0) return;
	if (to_load) PicturesLoad("\\ST92\\ST92N.STG;1", 0, 3);
	else PicturesLoad("\\ST92\\ST92.STG;1", 1, 4);			/* picture 0 is the colours */
	loaded = to_load;
}

static void FadeTo(int to, int fast)
{
	light_to = to << 16;
	light_speed = fast;
	fading = 2;
}

static void FadeFrom(int r, int g, int b, int fast)
{
	light[0] = r << 16;
	light[1] = g << 16;
	light[2] = b << 16;
	light_speed = fast;
	fading = 1;
}

static void Fade(void)
{
	int i, to = fading == 2 ? light_to : 0, same = 1;

	if (!fading) return;
	for (i = 0; i < 3; i++)
	{
		if (light[i] < to) { if ((light[i] += light_speed) > to) light[i] = to; }
		else if ((light[i] -= light_speed) < to) light[i] = to;
		if (light[i] != to) same = 0;
	}
	if (same) fading = 0;
}

void NyoraiBegins(void)
{
	int i;

	on = done = 1;
	flashes = flash_time = 0;
	step = time = phase = left = 0;
	gone = 0;
	size = 0x1000;
	narrow = 64;
	inner = outer = 70;
	bzero((u_char *)lean, sizeof(lean));
	for (i = 0; i < 6; i++)
	{
		way[i].now = 0;
		way[i].left = lists[i][0][1];
		orb_x[i] = (56 + i * 16) << 16;
		orb_y[i] = 32 << 16;
	}
	speed = wave = pulse = 0;
	Sound(SND_NYORAI);
	all = 0;
	FadeTo(-256, 0x60000);
}

/* a sound of its own for each new step */
static void NextStep(void)
{
	static u_char	flash[6] = { 2, 6, 4, 5, 1, 7 };	/* bits: red, green, blue */
	int				i, k;

	time = 0;
	step++;
	switch (step)
	{
	case N_LIGHTER:
		fading = 1;
		light_speed = 0x50000;
		pulse = 0;
		break;
	case N_WHITE:
		fading = 1;
		light_speed = 0x40000;
		break;
	case N_TURNS:
		Sound(SND_NYORAI_TURNS);
		Sound(SND_NYORAI_TURNS2);
		Sound(SND_NYORAI_SINGS);
		break;
	case N_GREEN: case N_YELLOW: case N_RED: case N_PURPLE: case N_BLUE: case N_INSIDE:
		if (step == N_INSIDE) SoundsStop();
		else
		{
			Sound(SND_NYORAI_TURNS);
			Sound(SND_NYORAI_TURNS2);
		}
		k = step == N_GREEN ? 2 : step == N_YELLOW ? 3 : step == N_RED ? 1 : step == N_PURPLE ? 5 : step == N_BLUE ? 4 : 7;
		i = step == N_BLUE ? 0x29000 : step == N_INSIDE ? 0x40000 : 0x27000;
		FadeFrom(k & 1 ? 255 : 0, k & 2 ? 255 : 0, k & 4 ? 255 : 0, i);
		break;
	case N_AGAIN:
		Sound(SND_NYORAI_TURNS);
		Sound(SND_NYORAI_TURNS2);
		Sound(SND_NYORAI_STORM);
		wave_long = 0x400000;
		wave_wide = 0x200000;
		break;
	case N_STORM:
		Sound(SND_NYORAI_TURNS);
		Sound(SND_NYORAI_TURNS2);
		storm = storm_time = 0;
		break;
	}
}

/* The spirits shine, then one after another flies to him. 1 = he has them all */
static int SpiritsFly(void)
{
	HERO	*h = &g_hero;
	int		i, a;

	KazumaFaced();
	if (!phase)
	{
		phase = 1;
		left = 0;
		SpiritLight(-1);
		return 0;
	}
	if (phase == 1)
	{
		if (++left > 129) { left = 0; phase = 2; }
		return 0;
	}
	if (!left)
	{
		for (i = 0; i < 6; i++) if (!(gone >> i & 1)) break;
		if (i == 6) return 1;
		a = AimAt(((h->x - g_view_x) >> 16) - (orb_x[i] >> 16), ((h->y - g_view_y - (50 << 16)) >> 16) - (orb_y[i] >> 16));
		orb_x[i] += Mul(0x40000, Cos(a));
		orb_y[i] -= Mul(0x40000, Sin(a));
		a = orb_x[i] - h->x + g_view_x;
		if (a >= 16 << 16 || a <= -(16 << 16)) return 0;
		a = orb_y[i] - h->y + g_view_y + (40 << 16);
		if (a >= 32 << 16 || a <= -(32 << 16)) return 0;
		Sound(SND_ITEM);
		left = 20;
		now_which = i;
		gone |= 1 << i;
		return 0;
	}
	if (!--left)
	{
		SpiritLight(-1);
		return gone == 63;
	}
	SpiritLight(left & 1 ? -1 : now_which);
	return 0;
}

/* the lists of how the rings lean */
static void Leans(int half)
{
	int i, n;

	for (i = 0; i < 6; i++)
	{
		n = lists[i][way[i].now][0];
		lean[i] += half ? n >> 1 : n;
	}
	for (i = 0; i < 6; i++)
		if (!--way[i].left)
		{
			if (++way[i].now > last[i]) way[i].now = 0;
			way[i].left = lists[i][way[i].now][1];
		}
}

/* how: 1 = the beads stand still, 2 = they turn, 3 = the rings get wider, 4 = they turn fast,
   5 = they fall into the middle, 6 = and out again */
static void BeadsTurn(int how)
{
	int i;

	if (how >= 2)
	{
		Leans(how < 4);
		for (i = 0; i < NUM_BEADS; i++) bead[i] += speed;
	}
	if (how == 3)
	{
		inner += 2;
		outer += 2;
		if (g_clock % 5 == 0) { inner += 2; outer += 2; }
	}
	if (how == 5)
	{
		if ((inner -= 2) < 0) inner = 0;
		if ((outer -= 2) < 0) outer = 0;
	}
	if (how == 6)
	{
		outer += g_clock % 5 ? 1 : 2;
		inner += g_clock % 5 ? 1 : 2;
		if (outer > 140) outer = 140;
		if (inner > 140) inner = 140;
	}
}

static void Waves(int length, int width)
{
	wave_long = length;
	wave_wide = width;
	wave++;
}

/* the pictures are white for five ticks, and as usual for so many */
static void Flashes(int usual)
{
	if (++flash_time <= (flashes ? 4 : usual)) return;
	flash_time = 0;
	flashes ^= 1;
}

/* each tick. 1 = it is over */
int NyoraiTick(void)
{
	static u_char	pattern[36] =			/* red, green, blue: 1 = it is dark, 0 = it is bright */
	{
		1, 0, 1, 0, 1, 1, 1, 1, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1, 0, 1, 1, 0, 0, 1, 1, 1, 0, 1
	};
	static u_char	turns[5] = { 40, 35, 30, 25, 0 };		/* how often it is to be heard */
	static u_char	faster[5] = { 4, 3, 2, 2, 246 };
	static u_char	longer[5] = { 8, 18, 24, 32, 36 }, wider[5] = { 16, 30, 32, 32, 36 };
	int				i, k, over = 0;

	if (how_long[step] != FOREVER && time >= how_long[step]) NextStep();
	time++;
	g_shake = 0;
	switch (step)
	{
	case N_SPIRITS:
		if (SpiritsFly()) left = -1;
		if (left < 0 && !fading)						/* all black: the sky can come */
		{
			to_load = 1;
			wants = 2;
			FadeTo(-48, 0x40000);
			NextStep();
		}
		break;
	case N_COMES:
		if (g_clock % 15 == 0) Sound(SND_NYORAI_COMES);
		if ((size += 0x200) >= 0x10000) { size = 0x10000; NextStep(); }
		break;
	case N_BEADS:										/* they slide around him, from below */
		if (narrow >> 2 > -64) narrow -= 3;
		else
		{
			for (i = 0; i < 7; i++)
			{
				k = (narrow >> 2) + 9 + i * 18;
				bead[i * 2] = k << 8;
				bead[i * 2 + 1] = (128 - k & 255) << 8;
			}
			for (i = 3; i < 6; i++) { way[i].now = lean[i] = 0; way[i].left = lists[i][0][1]; }
			speed = 0x300;
			NextStep();
		}
		break;
	case N_WAITS:
		if (time == 1) all = 1;
		if (time == 1) FadeTo(255, 0x20000);
		break;
	case N_GLOWS: case N_WHITE:
		pulse++;
		if (!fading) NextStep();
		break;
	case N_TURNS:
		BeadsTurn(2);
		break;
	case N_WIDER:
		if (g_clock % 33 == 0) Sound(SND_NYORAI_TURNS);
		BeadsTurn(3);
		break;
	case N_GREEN: case N_YELLOW: case N_RED: case N_PURPLE: case N_BLUE:
		i = step - N_GREEN;
		if (turns[i] && g_clock % turns[i] == 0) Sound(SND_NYORAI_TURNS);
		Waves(longer[i] << 16, wider[i] << 16);
		speed += (signed char)faster[i];
		BeadsTurn(step == N_BLUE ? 5 : 4);
		if (!fading) NextStep();
		break;
	case N_INSIDE:
		if (!SoundPlays(SND_NYORAI_INSIDE)) Sound(SND_NYORAI_INSIDE);
		Waves(0x280000, 0x280000);
		speed = 0x300;
		BeadsTurn(5);
		if (!fading) NextStep();
		break;
	case N_AGAIN:
		if (g_clock % 17 == 0) Sound(SND_NYORAI_TURNS);
		wave++;
		wave_long -= 0xa00;
		wave_wide -= 0xf00;
		speed += 9;
		Flashes(1);
		BeadsTurn(6);
		break;
	case N_STORM:
		if (g_clock % 20 == 0) Sound(SND_NYORAI_TURNS);
		if (g_clock % 40 == 0) Sound(SND_NYORAI_INSIDE);
		wave++;
		wave_long -= 0xa00;
		wave_wide -= 0x1000;
		if ((speed += 4) > 0xa00) speed = 0xa00;
		storm_time++;
		Flashes(2);
		BeadsTurn(6);
		if (storm == 0xef0000)							/* all white: the stage comes back */
		{
			light[0] = light[1] = light[2] = 255 << 16;
			if (fading) break;
			to_load = 0;
			wants = 3;
			g_stage->layer[2].priority = 2;
			FadeTo(-48, 0x40000);
			NextStep();
			break;
		}
		k = storm_time % 12 * 3;
		for (i = 0; i < 3; i++) light[i] = storm - (pattern[k + i] ? 0x1000000 : 0);
		if ((storm += 0x8001) > 0xef0000) storm = 0xef0000;
		break;
	case N_OVER:
		Sound(SND_NYORAI_ENDS);
		FadeTo(0, 0x40000);
		on = 0;
		over = 1;
		break;
	}
	return over;
}

/* the light goes on changing after the end */
void NyoraiFade(void) { Fade(); }

int NyoraiLight(void) { return light[0] >> 16; }

/* how much darker it is behind the sprites, for the tiles in front of them */
int NyoraiShade(void) { return all ? 0 : light[0] >> 16; }

/* ---- drawing --------------------------------------------------------------------------------------- */

/* The sky, 448 x 224 on two pages. The screen shows 320 of it, and each line can be somewhere else */
static void Sky(void)
{
	SPRT	*s;
	int		y, x, w, turn, i, from, page, waves = step >= N_GREEN && step <= N_STORM, clut = StageSet(SET_OBJECTS)->clut[CL_SKY], high = waves ? 1 : VIEW_H;

	turn = waves && wave_long >> 16 ? 256 / (wave_long >> 16) : 0;
	for (y = 0; y < VIEW_H; y += high)
	{
		from = 64;
		if (waves) from += Mul(wave_wide, Sin((wave - 1 + y) * turn)) >> 16;
		from = (from % SKY_W + SKY_W) % SKY_W;
		for (x = 0; x < SCREEN_W; x += w, from = (from + w) % SKY_W)
		{
			page = from >= 256;
			i = from - page * 256;
			w = (page ? SKY_W - 256 : 256) - i;
			if (w > SCREEN_W - x) w = SCREEN_W - x;
			if (g_prim > g_prim_end) return;
			s = (SPRT *)g_prim;
			setSprt(s);
			setShadeTex(s, 1);
			setXY0(s, x, y + 8);
			setUV0(s, i, y);
			setWH(s, w, high);
			s->clut = clut;
			PutPrim(Z_LAYER(0) + page, s);
			g_prim = (char *)(s + 1);
		}
	}
	AddTPage(Z_LAYER(0), getTPage(1, 0, 320, 0));
	AddTPage(Z_LAYER(0) + 1, getTPage(1, 0, 320, 256));
}

static void Show(int frame, int x, int y, int z, int scale, int clut, int fade)
{
	SPRITES	*s = StageSet(SET_OBJECTS);
	ANIM	a;

	bzero((u_char *)&a, sizeof(a));
	a.spr = s;
	a.frame = frame;
	g_z = z;
	SpriteFree(&a, x, y + 8, 0, scale, scale, 0, s->clut[clut], fade);
	g_z = Z_SPRITES;
}

/* where the beads are: two rings that lean to all sides. Nearer ones are bigger */
static void Beads(int how)
{
	int i, a, x, y, z, cz, sz, xx, yy, near, wide, scale, n;

	for (i = 0; i < NUM_BEADS; i++)
	{
		n = i & 2 ? 0 : 3;
		wide = (i & 2 ? inner : outer) << 16;
		a = bead[i] >> 8;
		x = Mul(wide, Cos(a));
		y = Mul(wide, Sin(a));
		cz = Cos(lean[n + 2]);
		sz = Sin(lean[n + 2]);
		xx = Mul(x, Cos(lean[n + 1]));
		yy = Mul(y, Cos(lean[n]));
		z = Mul(x, Sin(lean[n + 1])) + Mul(y, Sin(lean[n]));
		scale = (z >> 6) + 0x10000;
		if (how != 5 && scale < 0) scale = 1;
		near = (z >> 7) + 0x10000;
		x = Mul(Mul(xx, cz) + Mul(yy, sz) >> 4, near >> 4) >> 8;
		y = Mul(Mul(yy, cz) - Mul(xx, sz) >> 4, near >> 4) >> 8;
		Show(P_BEAD + (i >> 1), x + 160, y + 120, how == 1 ? ((a & 255) > 128 ? Z_NEAR + 4 : Z_NEAR + 1) : z >= 0 ? Z_NEAR + 4 : Z_BEHIND,
			scale >> 4, CL_NYORAI, 1);
	}
}

/* The light in the middle glows, and in the end everything flashes */
static void LightColours(void)
{
	static u_char	white[16] = { 0, 31, 31, 31, 30, 28, 26, 23, 22, 20, 19, 18, 15, 14, 31, 0 };
	static u_char	grey[16] = { 0, 22, 20, 18, 16, 14, 12, 9, 8, 6, 5, 4, 0, 0, 31, 0 };
	static u_short	usual[128], row[128];
	static int		have_them;
	int				i, c, n = pulse & 31;
	RECT			r;

	c = StageSet(SET_OBJECTS)->clut[CL_NYORAI];
	setRECT(&r, (c & 63) * 16, c >> 6, 128, 1);
	if (!have_them)
	{
		StoreImage(&r, (u_long *)usual);
		DrawSync(0);
		have_them = 1;
	}
	if (n > 15) n = 32 - n;
	memcpy(row, usual, sizeof(row));
	for (i = 1; i < 16; i++)
	{
		c = step >= N_GLOWS ? grey[i] + (n * 15 >> 3) : white[i];
		if (c > 31) c = 31;
		row[112 + i] = 0x8000 | c << 10 | c << 5 | c;
	}
	if (flashes) for (i = 1; i < 128; i++) row[i] = 0xffff;
	LoadImage(&r, (u_long *)row);
}

void NyoraiDraw(void)
{
	static u_char	halo[5] = { 3, 2, 1, 0, 0 };
	int				i, k, a, x, y, n;

	if (g_stage->number != STAGE_9_2) return;
	LightDraw(all ? Z_TEXT - 1 : Z_FAR, light[0] >> 16, light[1] >> 16, light[2] >> 16);
	if (!on) return;
	if (step == N_SPIRITS)
	{
		n = g_clock % 24 - 12;
		for (i = 0; i < 6; i++)
			if (!(gone >> i & 1)) SpiritDraw(i, orb_x[i] >> 16, (orb_y[i] >> 16) + 8, 1, phase ? (n < 0 ? -n : n) * 20 : 0);
		return;
	}
	if (!loaded || !to_load) return;
	Sky();
	if (step >= N_COMES && step < N_WHITE) Show(P_STATUE, 160, 216, Z_NEAR + 2, size >> 4, CL_NYORAI, step < N_HALO4 ? 1 : 0);
	if (step >= N_HALO && step < N_WHITE)
	{
		i = step - N_HALO;
		Show(P_HALO, 160, 216, Z_NEAR, ONE, CL_NYORAI, i < 4 ? halo[i] : 0);
	}
	if (step < N_BEADS) return;
	LightColours();
	Show(P_LIGHT, 160, 120, Z_NEAR + 3, ONE, CL_LIGHT, step > N_BEADS);
	if (step > N_BEADS)
	{
		Beads(step < N_TURNS ? 1 : step == N_INSIDE ? 5 : 4);
		return;
	}
	for (i = 0; i < 7; i++)
	{
		k = (narrow >> 2) + 9 + i * 18;
		if (k > 64) break;
		a = k & 255;
		x = Mul(70 << 16, Cos(a)) >> 16;
		y = Mul(70 << 16, Sin(a)) >> 16;
		for (n = 0; n < 2; n++) Show(P_BEAD + i, n ? 160 - x : 160 + x, 120 + y, k < 0 ? Z_NEAR + 4 : Z_NEAR + 1, ONE, CL_NYORAI, 1);
	}
}
