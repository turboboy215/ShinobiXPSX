/*
	SHAFT.C - what belongs to stage 4-2, where the dancer waits. The original's routines are at
	0x06056248 to 0x06056EFE, and ShaftTick is its 0x0606DA26.

	There is no floor, only platforms on chains, which he can jump through from below. They sink, those on the left slowly, those in
	the middle faster, and come back at the top. Whoever falls is lost. Lanterns sink with them.
	The dancer can set the platform the hero stands on on fire: it stays dark until the flames are gone.
	While she dances the picture on the wall behind her moves in waves.
*/
#include "GAME.H"

#define PX(n)		((n) << 16)
#define TOP			PX(g_stage->top)
#define GRAVITY		0x6f00
#define VIEW_H		224

/* the objects' animations */
#define A_PLATFORM	0
#define A_BURNS		2
#define A_CHAIN		3				/* four lengths */
#define A_LANTERN	7
#define A_STUMP		8
#define A_TOP		9
#define A_FLAME		10

/* what o->v[0] to v[4] are. All of them: v[0] = 1: it moves */
#define ON_SCREEN	1				/* a platform: where it is */
#define LOW			2
#define HERO_ON		3
#define FIRE		4				/* 0 = no, 1 gets dark, 2 is dark, 3 gets its colours back */
#define BURNS		5				/* the flames on it: which object, + 1 */

static int	waves;					/* 0 = not yet, 1 = they are there, 2 = the dancer is dead */
static int	wave_size, wave_step, wave_time, wave_wait, wave_slow, wave_count;
static int	quiet;					/* ticks until the waves end */
static u_short	dark[16], usual[16];	/* the colours of a burning platform, and of the others */

static int Abs(int n) { return n < 0 ? -n : n; }

/* ---- colours ----------------------------------------------------------------------------- */

/* one step from these 16 colours to those. 1 = they are there */
int Towards(u_short *now, u_short *there, int step)
{
	int i, k, a, b, c, same = 1;

	for (i = 0; i < 16; i++)
	{
		for (k = c = 0; k < 15; k += 5)
		{
			a = now[i] >> k & 31;
			b = there[i] >> k & 31;
			if (Abs(a - b) < step) a = b;
			else a += a < b ? step : -step;
			c |= a << k;
		}
		if (c != (there[i] & 0x7fff)) same = 0;
		now[i] = i ? c | 0x8000 : 0;
	}
	return same;
}

void ColoursGet(int clut, u_short *to)
{
	RECT r;

	setRECT(&r, (clut & 63) * 16, clut >> 6, 16, 1);
	StoreImage(&r, (u_long *)to);
	DrawSync(0);
}

void ColoursPut(int clut, u_short *from)
{
	RECT r;

	setRECT(&r, (clut & 63) * 16, clut >> 6, 16, 1);
	LoadImage(&r, (u_long *)from);
}

/* ---- the stage ---------------------------------------------------------------------------- */

void ShaftStart(void)
{
	SPRITES *s;

	waves = wave_size = wave_step = wave_time = wave_wait = wave_slow = wave_count = quiet = 0;
	if (g_stage->number != STAGE_4_2) return;
	s = StageSet(SET_OBJECTS);
	ColoursGet(s->clut[0], usual);
	ColoursGet(s->clut[0], dark);
	ColoursPut(s->clut[1], dark);
}

/* the platforms begin to sink, or stop */
void ShaftMoves(int on)
{
	OBJECT	*o;
	int		i;

	for (i = 0, o = g_object; i < NUM_OBJECTS; i++, o++)
		if (o->kind == OB_PLATFORM || o->kind == OB_CHAINS || o->kind == OB_HANGING) o->v[0] = on;
}

void ShaftWaves(void)
{
	if (waves) return;
	waves = 1;
	wave_step = PX(5) / 64;
	wave_time = 64;
}

void ShaftQuiet(void)
{
	waves = 2;
	quiet = 80;
}

void ShaftTick(void)
{
	DancerBar();
	if (waves != 2) ItemsSink();
	else if (quiet && !--quiet)
	{
		wave_step = -(wave_size / 128);
		wave_time = 128;
		wave_slow = 1;
	}
	if (!waves) return;
	if (wave_wait) { wave_wait--; return; }
	wave_wait = wave_slow;
	wave_count++;
	if (!wave_time) return;
	wave_size += wave_step;
	if (!--wave_time && waves == 2) wave_size = 0;
}

/* one line of the picture on the wall, or all of it. The converter has put it into the first two pages:
   the left 256 pixels in one, the rest in the other */
static void Wall(int x, int y, int line, int h)
{
	SPRT	*s;
	int		i;

	for (i = 0; i < 2; i++)
	{
		if (g_prim > g_prim_end) return;
		s = (SPRT *)g_prim;
		setSprt(s);
		setShadeTex(s, 1);
		setXY0(s, x + i * 256, y);
		setUV0(s, 0, line);
		setWH(s, i ? 64 : 256, h);
		s->clut = g_stage->layer[1].clut;
		PutPrim(Z_LAYER(0) + i, s);
		g_prim = (char *)(s + 1);
	}
}

void ShaftDraw(void)
{
	int y, line, edge = (SCREEN_H - VIEW_H) / 2;

	for (y = 0; y < SCREEN_H; y++)
	{
		line = y - edge;
		if (!wave_size && line == 0)
		{
			Wall(0, y, 0, VIEW_H);
			y += VIEW_H - 1;
			continue;
		}
		/* the screen shows a bit more than the picture has: its edges once more, the other way around */
		Wall(-(Mul(wave_size, Sin((wave_count + line) * 8)) >> 16), y,
			line < 0 ? -1 - line : line >= VIEW_H ? VIEW_H * 2 - 1 - line : line, 1);
	}
	AddTPage(Z_LAYER(0), getTPage(1, 0, 320, 0));
	AddTPage(Z_LAYER(0) + 1, getTPage(1, 0, 320, 256));
}

/* ---- the platforms ------------------------------------------------------------------------- */

/* how fast each of the three columns sinks */
static void Sinks(OBJECT *o, int column)
{
	static u_short speed[4] = { 0x2660, 0x7320, 0x4cc0, 0 };

	o->b.y += speed[column & 3];
}

/* the flames on it */
static void BurnsTick(OBJECT *o)
{
	OBJECT *under = &g_object[o->v[0]];

	if (o->b.flags & F_NEW)
	{
		AnimStart(&o->b.a, StageSet(SET_OBJECTS), A_BURNS);
		o->b.flags &= ~F_NEW;
	}
	if (o->b.a.ended)
	{
		under->v[BURNS] = 0;
		o->kind = 0;
		return;
	}
	o->b.x = under->b.x;
	o->b.y = under->b.y;
	AnimTick(&o->b.a);
}

/* its colours and the flames on it. This goes on while the hero uses his magic */
static void PlatformBurns(OBJECT *o)
{
	static u_short burnt[16] =
	{
		0x0000, 0x6ef4, 0x56b3, 0x5ab2, 0x4672, 0x4651, 0x4250, 0x56b5,
		0x420d, 0x39cc, 0x318a, 0x39ce, 0x2927, 0x24e4, 0x1c81, 0x0000
	};
	OBJECT	*flames;

	if (Abs(o->b.y - TOP - PX(112)) >= PX(176)) return;
	if (o->v[FIRE] == 1)
	{
		if (!o->v[BURNS] && (flames = ObjectAdd(OB_FLAMES, o->b.x, o->b.y, 0, ITEM_NONE)) != 0)
		{
			flames->v[0] = o - g_object;
			o->v[BURNS] = flames - g_object + 1;
		}
		if (Towards(dark, burnt, 1)) o->v[FIRE] = 2;
	}
	else if (o->v[FIRE] == 3 && Towards(dark, usual, 1)) o->v[FIRE] = 0;
}

static void PlatformTick(OBJECT *o)
{
	BODY *b = &o->b;

	if (b->flags & F_NEW) ObjStart(o, A_PLATFORM, 0);
	if (o->v[0])
	{
		Sinks(o, o->way);
		if (b->y > g_bottom + PX(512))
		{
			b->y -= PX(1024);
			o->v[ON_SCREEN] = o->v[LOW] = 0;
		}
		else
		{
			o->v[LOW] = b->y > TOP + PX(200);
			o->v[ON_SCREEN] = b->y > TOP - PX(48) && b->y < TOP + PX(168);
		}
	}
	o->v[HERO_ON] = 0;
	if (b->y <= TOP - PX(16) || Abs(g_hero.y - b->y) >= PX(100)) b->touch = 0;
	else if (ObjHeroThin(o) == 2)
	{
		g_hero.lift -= PX(2);
		o->v[HERO_ON] = 1;
	}
	PlatformBurns(o);
	AnimTick(&b->a);
}

/* ---- lanterns ----------------------------------------------------------------------------------- */
/* way & 28: 0 = a whole one, 4 = its upper half falls, 8 = the fire of one that was cut.
   v[1] of a whole one = its fire, + 1. Of the others: v[1] = the angle, or the lantern */

static void CutsLantern(OBJECT *o)
{
	BODY	*b = &o->b;
	OBJECT	*bit;

	Sound(SND_CRATE);
	Effect(FX_HIT, g_hit_x, g_hit_y, 0, 0);
	b->flags |= F_HURT;
	if (o->item != ITEM_NONE)
	{
		Effect(FX_SMOKE, b->x, b->y, 0, 0);
		ItemDrop(o->item, b->x, b->y);
	}
	b->state = A_STUMP;
	AnimStart(&b->a, b->a.spr, A_STUMP);
	bit = ObjectAdd(OB_HANGING, b->x, b->y - PX(31), 4, ITEM_NONE);
	if (bit)
	{
		bit->b.vy = PX(6);
		bit->b.vx = b->x < g_hero.x ? -PX(1) : PX(1);
	}
	bit = ObjectAdd(OB_HANGING, b->x, b->y, 8, ITEM_NONE);
	o->v[1] = bit ? bit - g_object + 1 : 0;
	if (bit) bit->v[1] = o - g_object;
}

static void HangingTick(OBJECT *o)
{
	BODY	*b = &o->b;
	OBJECT	*lantern;
	int		slash;

	if (b->flags & F_NEW)
	{
		b->state = o->way & 28 ? (o->way & 28) == 4 ? A_TOP : A_FLAME : A_LANTERN;
		ObjStart(o, b->state, 0);
		if (b->state == A_TOP) o->timer = 50;
	}
	if (b->state == A_LANTERN || b->state == A_STUMP)
	{
		if (o->v[0]) Sinks(o, o->way);
		if (b->y > g_bottom + PX(128))
		{
			b->y -= PX(5120);
			if (b->state == A_STUMP)				/* a whole one again */
			{
				b->state = A_LANTERN;
				AnimStart(&b->a, b->a.spr, A_LANTERN);
				if (o->v[1]) g_object[o->v[1] - 1].kind = 0;
			}
		}
		if (b->state == A_LANTERN && b->y > TOP + PX(8) && b->y < g_bottom + PX(80) && ObjSlashed(o))
		{
			slash = HeroSlash();
			if (slash < 4 || slash > 6) CutsLantern(o);
		}
	}
	else if (b->state == A_TOP)
	{
		b->x += b->vx;
		b->y -= b->vy;
		b->vy -= GRAVITY;
		if (!--o->timer) { o->kind = 0; return; }
		o->v[1] += b->vx < 0 ? -4 : 4;
	}
	else
	{
		lantern = &g_object[o->v[1]];
		if (lantern->b.state != A_STUMP) { o->kind = 0; return; }
		b->x = lantern->b.x;
		b->y = lantern->b.y;
		b->vx += 0x400;								/* how big it is */
		if (b->vx > PX(1)) b->vx = PX(1);
	}
	if (b->y > g_bottom + PX(64) || b->y < TOP - PX(16)) return;
	AnimTick(&b->a);
}

/* ---- each tick, and drawing ------------------------------------------------------------------------ */

void ShaftWait(OBJECT *o)
{
	if (o->kind == OB_PLATFORM && !(o->b.flags & F_NEW)) PlatformBurns(o);
}

void ShaftObject(OBJECT *o)
{
	BODY *b = &o->b;

	switch (o->kind)
	{
	case OB_PLATFORM:	PlatformTick(o); break;
	case OB_HANGING:	HangingTick(o); break;
	case OB_FLAMES:		BurnsTick(o); break;
	case OB_CHAINS:
		if (b->flags & F_NEW) ObjStart(o, A_CHAIN + (o->way & 3), 0);
		if (o->v[0])
		{
			Sinks(o, o->way >> 2);
			if (b->y > g_bottom + PX(144)) b->y -= PX(512);
		}
		AnimTick(&b->a);
		break;
	}
}

void ShaftObjectDraw(OBJECT *o, SPRITES *s)
{
	BODY	*b = &o->b;
	int		x = (b->x >> 16) - g_cam_x, y = (b->y >> 16) - g_cam_y, clut = s->clut[0];

	if (y < -176 || y > SCREEN_H + 64) return;
	/* fire flickers, and so does the upper half of a lantern at the end */
	if ((g_clock & 1) && (o->kind == OB_FLAMES || (o->kind == OB_HANGING && (b->state == A_FLAME || (b->state == A_TOP && o->timer < 25))))) return;
	switch (o->kind)
	{
	case OB_PLATFORM:
		g_z = Z_DOOR;
		if (o->v[FIRE]) ColoursPut(s->clut[1], dark);
		SpriteDraw(&b->a, x, y, 0, o->v[FIRE] ? s->clut[1] : clut, 0);
		break;
	case OB_CHAINS:
		SpriteDraw(&b->a, x, y, 0, clut, 0);
		break;
	case OB_FLAMES:
		g_z = Z_DOOR;
		SpriteDraw(&b->a, x, y, 0, s->clut[2], 1);
		break;
	case OB_HANGING:
		g_z = Z_DOOR;
		if (b->state == A_TOP) SpriteFree(&b->a, x, y, 0, ONE, ONE, -o->v[1] & 255, s->clut[3], 0);
		else if (b->state == A_FLAME) SpriteFree(&b->a, x, y, 0, b->vx >> 4, b->vx >> 4, 0, s->clut[4], 0);
		else SpriteDraw(&b->a, x, y, 0, s->clut[3], 0);
		break;
	}
}
