/*
	CLIFF.C - what belongs to stage 8-1. The original's routines are at 0x0606E650 (the stage itself),
	0x0605D1F0 (the cave), 0x0605D36C (the ledges), 0x0605D62C (what the sword breaks), 0x0605D8EC (the
	rocks that fall) and 0x0605DCBC (bits of them).

	He climbs up a shaft and comes out in the mountains. There is no way back: the stage ends right below
	him then, and it is bright down there in the haze. In the second half some of the ledges break away
	as soon as he stands on them. The men with the ball (BALL.C) make rocks fall from above.
*/
#include "GAME.H"

#define PX(n)		((n) << 16)
#define GRAVITY		0x6f00

/* the objects' animations. Their steps are the different pictures */
#define A_CAVE		0
#define A_LEDGE		1
#define A_STONE		2
#define A_FALLING	3
#define A_RUBBLE	4

static int	state;				/* C_, what has happened */
#define C_OUT		1			/* he ran out of the shaft */
#define C_HAZE		2			/* the light has changed */
#define C_SECOND	4			/* he is in the second half */
static int	haze;				/* it is above this height of the stage */

void CliffStart(void)
{
	state = 0;
	haze = 512;
}

void CliffTick(void)
{
	HERO	*h = &g_hero;

	if (h->y < PX(481))
	{
		if (g_start) g_bottom = PX(512);
		else if (h->x > PX(208) && h->x < PX(304) && !(state & C_OUT))
		{
			h->signs |= SIGN_AUTO;
			state |= C_OUT;
			g_bottom = PX(592);
		}
	}
	if (state & C_OUT)
	{
		if (g_bottom > PX(512)) g_bottom -= PX(4);
		if (h->x > PX(384)) h->signs &= ~SIGN_AUTO;
	}
	if (h->x > PX(368) && !(state & C_SECOND))
	{
		g_left_limit = PX(245);
		g_bottom = PX(512);
		state |= C_HAZE;
	}
	if (h->x > PX(7360) && !(state & C_SECOND))
	{
		g_left_limit = PX(7204);
		g_bottom = PX(512);
		state |= C_SECOND;
		g_highest = PX(192);						/* from here you see more of what is above him */
	}
	if (h->x > PX(10096)) h->signs |= SIGN_AUTO;	/* also while he uses his magic */
	if (!(state & C_HAZE)) return;
	if (haze > 432) haze--; else state |= C_OUT;	/* it rises, and then it goes up and down a little */
	if (!(g_clock & 7)) haze += (g_clock - 1) & 64 ? 1 : -1;
}

/* one tone over all of the screen from line y0 to y1, added (blend 1) or taken away (2) */
static void Tone(int y0, int y1, int from, int to, int blend)
{
	POLY_G4	*p = (POLY_G4 *)g_prim;

	if (g_prim > g_prim_end || y0 >= y1) return;
	setPolyG4(p);
	setSemiTrans(p, 1);
	setRGB0(p, from, from, from);
	setRGB1(p, from, from, from);
	setRGB2(p, to, to, to);
	setRGB3(p, to, to, to);
	setXY4(p, 0, y0, SCREEN_W, y0, 0, y1, SCREEN_W, y1);
	PutPrim(Z_TEXT - 1, p);
	g_prim = (char *)(p + 1);
	AddTPage(Z_TEXT - 1, getTPage(0, blend, 0, 0));
}

/* The light. In the shaft: the further down the darker, by 1 of 256 for 64 lines, and 1 more for every
   32 lines of the screen. Outside: the haze, 2 brighter with every line */
void CliffLight(void)
{
	int up, y;

	if (g_stage->number != STAGE_8_1) return;
	if (!(state & C_HAZE))
	{
		up = g_view_y >> 22;
		if (up > 0) Tone(0, SCREEN_H, up, up + SCREEN_H / 32, 2);
		return;
	}
	y = haze - g_cam_y;
	if (y < 0) y = 0;
	if (y < SCREEN_H) Tone(y, SCREEN_H, 0, (SCREEN_H - y) * 2 > 255 ? 255 : (SCREEN_H - y) * 2, 1);
}

/* ---- bits of rock -------------------------------------------------------------------------------------- */

/* four of them. kind: 2 = all the same */
void Rubble(int x, int y, int kind)
{
	OBJECT	*o;
	u_long	n;
	int		i;

	Sound(SND_CRATE);
	n = (Rand() >> 8) / 7;
	for (i = 0; i < 4; i++)
	{
		n = (n + (Rand() >> 8) / 7) & 3;
		if (kind == 2) n = 2;
		o = ObjectAdd(OB_RUBBLE, x, y, n, ITEM_NONE);
		if (!o) continue;
		o->b.vy = -0x30000 - (int)(((Rand() >> 8) / 7 & 15) << 14);
		if (i & 1) o->b.flags |= F_LEFT;
	}
}

/* bounces once. v: 0 = 1: it has, 1 = its age, 2 = the same since then */
static void RubbleTick(OBJECT *o)
{
	BODY *b = &o->b;

	if (b->flags & F_NEW)
	{
		ObjStart(o, A_RUBBLE, o->way & 3);
		b->flags |= F_HURT;							/* nothing can hit it */
	}
	if (b->y > g_bottom + PX(50)) { o->kind = 0; return; }
	b->vx = (((Rand() >> 8) / 7 & 3) << 12) + (b->flags & F_LEFT ? -0x8000 : 0x8000);
	if (b->vy < 0xc0000) b->vy += GRAVITY;
	b->x += b->vx;
	b->y += b->vy;
	if (b->vy > 0 && !o->v[0] && StageKind(b->x, b->y) != 15)
	{
		b->vy = -0x30000;
		o->v[0] = 1;
		o->v[2] = 0;
	}
	if (o->v[1]) o->v[2]++;
	o->v[1]++;
	AnimTick(&b->a);
}

/* ---- rocks that fall ----------------------------------------------------------------------------------- */

/* two or three of them, to the left of the man who has hit the ground */
void RocksFall(int x, int y)
{
	OBJECT	*o;
	u_long	n;
	int		i;

	Sound(SND_LANTERN);
	n = (Rand() >> 8) / 7;
	i = (n + 2 & 7) >= 3 ? 3 : 2;
	for (; i > 0; i--)
	{
		x -= PX(64);
		n = (n + (Rand() >> 8) / 7) & 3;
		o = ObjectAdd(OB_FALLING, x, y, n, ITEM_NONE);
		if (o) o->timer = ((Rand() >> 8) / 6 & 7) * 4;				/* so long it waits */
	}
}

static void Breaks(OBJECT *o, int x, int y)
{
	Rubble(x, y, o->way & 3);
	o->kind = 0;
	g_shake = 0;
}

/* v: 0 = its age */
static void FallingTick(OBJECT *o)
{
	BODY	*b = &o->b;
	int		slash, wait = o->timer;

	if (b->flags & F_NEW)
	{
		ObjStart(o, A_FALLING, o->way & 3);
		o->timer = wait;							/* ObjStart has cleared it */
	}
	g_shake = 1;
	if (o->timer) { o->timer--; o->v[1] = 0; return; }
	o->v[1] = 1;									/* now it can be seen */
	if (!(b->flags & F_HURT) && ObjSlashed(o))
	{
		slash = HeroSlash();
		if (slash != 4 && slash != 5)
		{
			Sound(SND_CRATE);
			Effect(FX_HIT, g_hit_x, g_hit_y, 0, 0);
			Breaks(o, g_hit_x, g_hit_y);
			return;
		}
	}
	if (StageKind(b->x, b->y) != 15) { Breaks(o, b->x, b->y); return; }
	if (StageKind(b->x, b->y - PX(8)) != 15) { Breaks(o, b->x, b->y - PX(8)); return; }
	if (ObjHurts(o, 1)) { Breaks(o, b->x, b->y); return; }
	if (b->y > g_bottom + PX(50)) { o->kind = 0; g_shake = 0; return; }
	if (b->vy < 0xc0000) b->vy += GRAVITY;
	b->y += b->vy;
	o->v[0]++;
	AnimTick(&b->a);
}

/* ---- ledges, stones, and the cave ----------------------------------------------------------------------- */

/* way: 1 = the other picture, 2 = it does not hold him.
   v: 0 = 1: he stands on it, 2: it falls, 1 = for so long */
static void LedgeTick(OBJECT *o)
{
	BODY	*b = &o->b;
	int		on;

	if (b->flags & F_NEW) ObjStart(o, A_LEDGE, o->way & 1);
	if (ObjFar(o, 512) && !o->v[0]) return;
	b->flags &= ~F_HURT;
	ObjCrushes(o, E_BOMBER);
	ObjStopsSword(o);
	on = ObjHeroOn(o) == 2;
	if (on && (o->way & 2) && !o->v[0]) o->v[0] = 1;
	if (o->v[0] == 1)
	{
		o->v[0] = 2;
		Sound(SND_GOD_RISES);
	}
	if (o->v[0] == 2)
	{
		if (b->y > g_bottom + PX(252)) { o->kind = 0; return; }
		if (b->vy < 0x4cc00) b->vy = o->v[1] * 0x1330;
		if (on) g_hero.lift = -0x4cc00;				/* he falls along with it */
		b->y += b->vy;
		o->v[1]++;
	}
	o->timer++;
	AnimTick(&b->a);
}

static void StoneBreaks(OBJECT *o)
{
	static signed char	smoke[4][3] = { { 16, -16, 0 }, { -16, -24, 4 }, { 8, -32, 8 }, { -8, -40, 12 } };
	int					i;

	Sound(SND_CRATE);
	Effect(FX_HIT, g_hit_x, g_hit_y, 0, 0);
	Sound(SND_BURST);
	for (i = 0; i < 4; i++) Effect(FX_SMOKE, o->b.x + PX(smoke[i][0]), o->b.y + PX(smoke[i][1]), 0, smoke[i][2]);
	ItemDrop(o->item, o->b.x, o->b.y);
	o->kind = 0;
}

static void LooseTick(OBJECT *o)
{
	BODY *b = &o->b;

	if (b->flags & F_NEW) ObjStart(o, A_STONE, 0);
	if (ObjFar(o, 256)) return;
	if ((b->flags & F_HURT) || ObjSlashed(o)) { StoneBreaks(o); return; }		/* his magic does it, too */
	AnimTick(&b->a);
}

void CliffObject(OBJECT *o)
{
	switch (o->kind)
	{
	case OB_CAVE:
		if (o->b.flags & F_NEW) ObjStart(o, A_CAVE, o->way & 1);
		o->b.flags &= ~F_HURT;
		if (!ObjFar(o, 256)) AnimTick(&o->b.a);
		break;
	case OB_LEDGE:		LedgeTick(o); break;
	case OB_STONE:		LooseTick(o); break;
	case OB_FALLING:	FallingTick(o); break;
	case OB_RUBBLE:		RubbleTick(o); break;
	}
}

void CliffObjectDraw(OBJECT *o, SPRITES *s)
{
	int	x = (o->b.x >> 16) - g_cam_x, y = (o->b.y >> 16) - g_cam_y, fade;

	switch (o->kind)
	{
	case OB_CAVE:
		if (o->way & 1) g_z = Z_NEAR;				/* he walks in between the two halves */
		break;
	case OB_LEDGE:
		if (o->v[0]) x += o->timer & 1 ? 2 : -2;	/* it shakes */
		break;
	case OB_FALLING:
		if (!o->v[1]) return;
		g_z = Z_NEAR;
		SpriteTurned(&o->b.a, x, y, -o->v[0] * 4 & 255, s->clut[0], 0);
		return;
	case OB_RUBBLE:
		g_z = Z_NEAR;
		fade = o->v[2] >> 4;
		if (fade < 4) SpriteTurned(&o->b.a, x, y, -o->v[1] * 4 & 255, s->clut[0], fade);
		return;
	}
	SpriteDraw(&o->b.a, x, y, 0, s->clut[0], 0);
}
