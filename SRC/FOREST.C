/*
	FOREST.C - stage 2-1, the climb up the trees: the leaves, grass, two gates that
	close behind the hero, dead branches that break off, and the GO signs. They work like the
	original's routines from 0x0604D314 to 0x0604E188.

	ForestTick is what happens in the stage itself, 0x0606C836: leaves on the wind,
	another music near the top, and Sakyou.
*/
#include "GAME.H"

#define PX(n)		((n) << 16)

/* animations of the object set */
#define A_LEAVES	0				/* 7 kinds */
#define A_GRASS		7				/* 2 kinds */
#define A_GATE		9
#define A_BRANCH	10				/* 2 kinds */
#define A_LEAF		12

static int Abs(int n) { return n < 0 ? -n : n; }

/* is it more than this many pixels from the middle of the screen? */
static int Away(OBJECT *o, int pixels)
{
	return Abs(o->b.x - g_view_x - PX(160)) > PX(pixels) || Abs(o->b.y - g_view_y - PX(160)) > PX(pixels);
}

/* ---- single leaves ------------------------------------------------------- */
#define NUM_LEAVES	32
static struct { int used, x, y, way, timer; } leaf[NUM_LEAVES];
#define LEAF_CUT	1				/* 5 ways to fall off */
#define LEAF_WIND	2				/* 7 ways to cross the screen */

static void LeafAdd(int kind, int x, int y, int way)
{
	int i;

	for (i = 0; i < NUM_LEAVES; i++) if (!leaf[i].used) break;
	if (i == NUM_LEAVES) return;
	leaf[i].used = kind;
	leaf[i].x = x;
	leaf[i].y = y;
	leaf[i].way = way;
	leaf[i].timer = 0;
}

static void LeafTick(int i)
{
	static struct { int side, down, more; } cut[5] =
	{
		{ 0x6000, -0xa000, 0x1200 }, { -0x6400, -0x1e400, 0x1600 }, { 0x3800, -0x1c800, 0x1200 },
		{ -0xa000, -0x1a000, 0x1400 }, { 0x8000, -0xc000, 0x1200 }
	};
	static struct { int side, down; } wind[7] =
	{
		{ 0x20000, 0x10000 }, { 0x1a000, 0x11000 }, { 0x18000, 0x13000 }, { 0x19000, 0x12000 },
		{ 0x18800, 0x10000 }, { 0x17000, 0x15000 }, { 0x16000, 0x11000 }
	};
	int t = leaf[i].timer++, way = leaf[i].way, x, y;

	if (leaf[i].used == LEAF_CUT)
	{
		x = cut[way].side;
		y = cut[way].down + cut[way].more * t;
		if (t > 32)
		{
			x += Mul(0x8000, Sin(t));
			y += Mul(0x2000, Cos(t));
		}
		if (t > 64) leaf[i].used = 0;
	}
	else
	{
		x = wind[way].side + Cos(t & 127);
		y = wind[way].down + Mul(0x800, Sin(t & 127));
	}
	x = leaf[i].x += x;
	y = leaf[i].y += y;
	if (leaf[i].used == LEAF_WIND && (y > g_view_y + PX(250) || y < g_view_y - PX(50) ||
		x > g_view_x + PX(400) || x < g_view_x - PX(50))) leaf[i].used = 0;
}

static void LeavesDraw(void)
{
	SPRITES	*s = StageSet(SET_OBJECTS);
	ANIM	a;
	int		i, t, fade;

	g_z = Z_NEAR;
	for (i = 0; i < NUM_LEAVES; i++)
	{
		if (!leaf[i].used) continue;
		t = leaf[i].timer;
		fade = 0;
		if (leaf[i].used == LEAF_CUT)
		{
			fade = t > 48 ? 3 : t > 32 ? 2 : t > 16;
			if (!(leaf[i].way & 1)) t = -t;
		}
		AnimStart(&a, s, A_LEAF);
		AnimTick(&a);
		SpriteTurned(&a, (leaf[i].x >> 16) - g_cam_x, (leaf[i].y >> 16) - g_cam_y, -t, s->clut[0], fade);
	}
}

/* ---- leaves on the branches ---------------------------------------------- */
/* They sway once when the hero walks through, and the sword cuts some off.
   v: 0 = 1 when they are still, 1 = 1 after they were hit, 2 = ticks until the next hit counts */

static void CutLeaves(OBJECT *o, int wide)
{
	int x = o->b.x, y = g_hit_y;

	Sound(SND_LEAVES);
	if (wide == 16)
	{
		LeafAdd(LEAF_CUT, x, y, 0);
		LeafAdd(LEAF_CUT, x - PX(16), y, 1);
		LeafAdd(LEAF_CUT, x + PX(16), y, 2);
		LeafAdd(LEAF_CUT, x - PX(32), y, 3);
		LeafAdd(LEAF_CUT, x + PX(32), y, 4);
		return;
	}
	if (g_hit_x > x - PX(wide / 2))					/* the right half */
	{
		LeafAdd(LEAF_CUT, x + PX(16), y, 0);
		LeafAdd(LEAF_CUT, x + PX(32), y, 2);
		LeafAdd(LEAF_CUT, x + PX(wide == 64 ? 48 : 40), y, 4);
	}
	if (g_hit_x < x + PX(wide / 2))
	{
		LeafAdd(LEAF_CUT, x - PX(16), y, 0);
		LeafAdd(LEAF_CUT, x - PX(32), y, 1);
		LeafAdd(LEAF_CUT, x - PX(wide == 64 ? 48 : 40), y, 3);
	}
}

static void LeavesTick(OBJECT *o)
{
	HERO	*h = &g_hero;
	int		kind = o->way & 7, wide = kind < 3 ? 16 : kind == 5 ? 64 : 32, slash, near;

	if (o->b.flags & F_NEW)
	{
		ObjStart(o, A_LEAVES + kind, 0);
		o->v[0] = 1;
		o->v[1] = 0;
		o->v[2] = 128;
		if (o->way & 8) o->b.flags |= F_LEFT;
	}
	if (Away(o, 512)) return;
	if (!o->v[1] && ObjSlashed(o))
	{
		slash = HeroSlash();
		if (slash != 4 && slash != 5)
		{
			CutLeaves(o, wide);
			o->v[1] = 1;
		}
	}
	if (o->v[1])
	{
		if (!o->v[2]) { o->v[1] = 0; o->v[2] = 128; }
		else o->v[2]--;
	}
	near = Abs(h->x - o->b.x) <= PX(wide + 32);
	if (o->v[0] && near && Abs(h->x - o->b.x) < PX(wide + 32) && Abs(h->y - o->b.y) < PX(16) && !(h->flags & F_AIR))
	{
		o->b.a.step = 1;
		o->v[0] = 0;
	}
	if (!o->v[0] && (!near || (h->flags & F_AIR))) o->v[0] = 1;
	AnimTick(&o->b.a);
}

/* ---- gates --------------------------------------------------------------- */
/* way 1 and 2: slides shut when the hero has reached the 2nd or the 3rd START, and
   the camera does not go back down any more. timer = pixels to go */
static void GateTick(OBJECT *o)
{
	if (o->b.flags & F_NEW)
	{
		ObjStart(o, A_GATE, 0);
		o->timer = 64;
		o->v[0] = 0;
	}
	if (Away(o, 384)) return;
	ObjHeroOn(o);
	if ((o->way & 3) && (o->way & 3) == g_start)
	{
		if (!o->timer) o->way = 0;
		else
		{
			if (!o->v[0])
			{
				o->v[0] = 1;
				Sound(SND_GATE);
				g_bottom = PX(g_start == 1 ? 2628 : 580);
			}
			o->timer -= 8;
			o->b.x += PX(8);
			g_bottom -= PX(8);
		}
	}
	ObjCrushes(o, E_KUNAI);
	AnimTick(&o->b.a);
}

/* ---- dead branches ------------------------------------------------------- */
/* v: 0 = 1 whole, 2 shakes, 0 falls   1 = ticks until it breaks   2 = angle of the shaking */
static void BranchTick(OBJECT *o)
{
	int on = 0;

	if (o->b.flags & F_NEW)
	{
		ObjStart(o, A_BRANCH + (o->way & 1), 0);
		o->v[0] = 1;
		o->v[1] = 64;
		o->v[2] = 0;
		if (o->way & 1) o->b.flags |= F_LEFT;
	}
	if (o->v[0] == 1 && Away(o, 512)) return;
	if (o->v[0]) on = ObjHeroThin(o);
	if (on == 2 || on == 3) o->v[0] = 2;
	if (o->v[0] == 2)
	{
		if (!o->v[1])
		{
			o->v[0] = 0;
			Sound(SND_LEAVES);
			Sound(SND_HERO_HIT);					/* the wood breaks */
		}
		o->v[1]--;
		o->v[2] += o->v[1] & 16 ? 1 : -1;
	}
	if (!o->v[0])
	{
		if (o->timer >= 65) { o->kind = 0; return; }
		o->timer++;
		o->b.y += o->timer * 0x2000;
	}
	AnimTick(&o->b.a);
}

static void BranchDraw(OBJECT *o, SPRITES *s)
{
	int left = (o->b.flags & F_LEFT) != 0, t = o->timer, angle = 0;

	if (o->v[0] == 2) angle = Mul(0x80000, Sin(o->v[2])) >> 16;
	if (left) angle = -angle;
	if (!o->v[0])
	{
		angle = Mul(0x400000, Sin(t)) >> 16;
		if (left) angle = -angle;
		angle /= 2;
	}
	g_z = Z_BEHIND;
	SpriteFree(&o->b.a, (o->b.x >> 16) - g_cam_x, (o->b.y >> 16) - g_cam_y, left, ONE, ONE, -angle, s->clut[0],
		t > 56 ? 3 : t > 48 ? 2 : t > 32);
}

/* -------------------------------------------------------------------------- */

void ForestObject(OBJECT *o)
{
	switch (o->kind)
	{
	case OB_LEAVES:		LeavesTick(o); break;
	case OB_GRASS:
	case OB_GRASS2:
		if (o->b.flags & F_NEW) ObjStart(o, A_GRASS + o->kind - OB_GRASS, 0);
		AnimTick(&o->b.a);
		break;
	case OB_TREE_GATE:	GateTick(o); break;
	case OB_BRANCH:		BranchTick(o); break;
	default:										/* GO, with an arrow: it blinks */
		if (o->b.flags & F_NEW)
		{
			ObjStart(o, 0, 0);
			AnimStart(&o->b.a, StageSet(SET_EFFECTS), FX_GO + (o->kind == OB_GO + 3 ? 2 : o->kind - OB_GO));
		}
		AnimTick(&o->b.a);
	}
}

void ForestObjectDraw(OBJECT *o, SPRITES *s)
{
	int x = (o->b.x >> 16) - g_cam_x, y = (o->b.y >> 16) - g_cam_y;

	switch (o->kind)
	{
	case OB_BRANCH:
		BranchDraw(o, s);
		return;
	case OB_TREE_GATE:
		g_z = Z_DOOR;
		SpriteDraw(&o->b.a, x, y + 1, 0, s->clut[0], 0);
		return;
	case OB_LEAVES:
	case OB_GRASS:
	case OB_GRASS2:
		g_z = Z_NEAR;
		SpriteDraw(&o->b.a, x, y, (o->b.flags & F_LEFT) != 0, s->clut[0], 0);
		return;
	}
	g_z = Z_SPRITES;
	SpriteDraw(&o->b.a, x, y, 0, StageSet(SET_EFFECTS)->clut[FX_GO], 0);
}

/* ---- the stage itself ---------------------------------------------------- */
static int clock, music_changed, boss_came;

void ForestStart(void)
{
	bzero((u_char *)leaf, sizeof(leaf));
	clock = music_changed = boss_came = 0;
}

void ForestTick(void)
{
	/* when a leaf comes in every 1024 ticks, where, and which way it goes */
	static struct { short when, x, way; } wind[11] =
	{
		{ 0, 30, 0 }, { 100, 120, 1 }, { 200, 80, 2 }, { 300, 110, 4 }, { 400, 50, 5 }, { 500, 40, 6 },
		{ 600, 70, 1 }, { 700, 90, 0 }, { 800, 30, 2 }, { 900, 160, 4 }, { 1000, 0, 3 }
	};
	int i;

	if (g_view_y > PX(767))
		for (i = 0; i < 11; i++)
			if ((clock + wind[i].when & 1023) == 1023) LeafAdd(LEAF_WIND, g_view_x + PX(wind[i].x), g_view_y, wind[i].way);
	if (!music_changed && g_hero.y < PX(544) && g_hero.x > PX(299))
	{
		music_changed = 1;
		g_open_top = 1;
		MusicSecond();
	}
	if (!boss_came && g_view_y < PX(300) && g_view_x > PX(521))
	{
		boss_came = 1;
		clock = 0;
		EnemyAdd(E_SAKYOU, PX(890), PX(479), 0, ITEM_NONE);
		g_camera_lock |= LOCK_LEFT | LOCK_RIGHT | LOCK_UP;
	}
	clock++;
	for (i = 0; i < NUM_LEAVES; i++) if (leaf[i].used) LeafTick(i);
}

void ForestDraw(void)
{
	LeavesDraw();
}
