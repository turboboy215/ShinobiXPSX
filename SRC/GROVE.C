/*
	GROVE.C - what belongs to stage 6-2. The original's routines are at 0x0605ACB4 (leaves), 0x0605A1E8
	(the rocks), 0x0605A6D8 (what the wave tears out of the ground) and 0x0605AB06 (bits of rock).

	Nothing here does anything to the hero. His sword makes leaves fly out of the trees above,
	and the boss (MASTER.C) breaks the three rocks and tears out the grass.
*/
#include "GAME.H"

#define PX(n)		((n) << 16)
#define GRAVITY		0x06f00

/* the objects' animations. They only stand for a list of pictures: the step picks one */
#define A_ROCK		0
#define A_BIT		1			/* six bits of rock and two of grass */
#define A_LEAF		2

#define GRASS_ROW	29			/* of tiles: the tips of the grass */
#define GRASS_WIDE	25

static u_short	grass[GRASS_WIDE];		/* as it was */
static int		kept;

static int Abs(int n) { return n < 0 ? -n : n; }

/* ---- the grass --------------------------------------------------------------------------------------- */

/* The stage begins, the first time or again */
void GroveStart(void)
{
	u_short *t;
	int		i;

	if (g_stage->number != STAGE_6_2) { kept = 0; return; }
	t = TileAt(0, GRASS_ROW * 16);
	if (kept) for (i = 0; i < GRASS_WIDE; i++) t[i] = grass[i];
	else for (i = 0; i < GRASS_WIDE; i++) grass[i] = t[i];
	kept = 1;
}

/* column n of the grass is gone: another tile. The converter has put their words where bosses have colours */
void GrassGoes(int n)
{
	if (n >= 0 && n < GRASS_WIDE) *TileAt(n * 16, GRASS_ROW * 16) = ((u_short *)((char *)g_stage + g_stage->boss_colours))[n];
}

/* something the wave tears out. way 0 to 3: small. 8: a tuft, which only sinks */
void GrassFlies(int x, int y, int way, int kind, int left)
{
	OBJECT *o = ObjectAdd(OB_BLOWN, x, y, way, ITEM_NONE);

	if (!o) return;
	o->v[1] = kind & 3;
	o->b.flags |= left;
}

/* v: 0 = its age, 1 = which speeds */
static void BlownTick(OBJECT *o)
{
	static u_short	speed[4][2] = { { 0x2600, 0x8f00 }, { 0x2000, 0x9f00 }, { 0x2300, 0x7f00 }, { 0x2f00, 0x7700 } };
	BODY			*b = &o->b;
	int				tuft = (o->way & 15) >= 4;

	if (b->flags & F_NEW)
	{
		ObjStart(o, A_BIT, tuft ? (o->way & 12) >> 3 : (o->way & 3) + 2);
		b->vy = -Mul(0x50000, Sin(Rand() >> 8 & 63));		/* down is positive here */
	}
	if (tuft) b->vy = o->timer << 11;
	else
	{
		b->vx += b->flags & F_LEFT ? speed[o->v[1]][0] : -(int)speed[o->v[1]][0];
		b->vy += speed[o->v[1]][1];
		b->x += b->vx;
	}
	b->y += b->vy;
	if (o->v[0] > 63 || (!tuft && b->y > g_bottom)) { o->kind = 0; return; }
	o->v[0]++;
	o->timer++;
	AnimTick(&b->a);
}

/* ---- the rocks ------------------------------------------------------------------------------------------ */

/* one of eight bits. front = in front of everybody */
void ChipFlies(int x, int y, int which, int front, int left)
{
	OBJECT	*o = ObjectAdd(OB_CHIP, x, y, which & 15, ITEM_NONE);
	int		n;

	if (!o) return;
	n = ((Rand() >> 8) / 10 & 3) * 0x1000 + 0x3000;
	o->b.vx = left ? -n : n;
	o->b.vy = -0x99800 - (int)(((Rand() >> 8) / 10 & 31) << 14);
	o->v[0] = front;
	if (left) o->b.flags |= F_LEFT;
}

static void ChipTick(OBJECT *o)
{
	BODY *b = &o->b;

	if (b->flags & F_NEW) ObjStart(o, A_BIT, o->way & 7);
	if (b->vy < 0xc0000) b->vy += GRAVITY;
	b->x += b->vx;
	b->y += b->vy;
	if (b->y > g_bottom) { o->kind = 0; return; }
	o->timer++;
	AnimTick(&b->a);
}

/* those that are this near to x */
void RocksBreak(int x, int near)
{
	OBJECT	*o;
	int		i;

	for (i = 0, o = g_object; i < NUM_OBJECTS; i++, o++)
		if (o->kind == OB_BOULDER && !o->v[0] && Abs(o->b.x - x) < near) o->v[0] = 1;
}

static void RockTick(OBJECT *o)
{
	/* how far from the middle, and which kind of bit. 0 = that is all */
	static signed char	bits[3][9][2] =
	{
		{ { -40, 0 }, { -32, 1 }, { -16, 0 }, { -8, 0 }, { 8, 1 }, { 16, 0 }, { 32, 1 }, { 40, 0 } },
		{ { -12, 1 }, { -8, 1 }, { -4, 0 }, { 4, 0 }, { 8, 0 }, { 12, 1 } },
		{ { -8, 0 }, { -4, 1 }, { -2, 0 }, { 2, 1 }, { 4, 1 }, { 8, 0 } }
	};
	BODY	*b = &o->b;
	int		k = o->way & 3, row, i;

	if (b->flags & F_NEW) ObjStart(o, A_ROCK, k);
	if (o->v[0])
	{
		for (row = 0; row < 3; row++)
		{
			Sound(SND_CRATE);
			for (i = 0; bits[k][i][0]; i++)
				ChipFlies(b->x + PX(bits[k][i][0]), b->y - PX(row * (k == 2 ? 24 : 16)), row * 2 + bits[k][i][1], 0, bits[k][i][0] < 0);
		}
		o->kind = 0;
		return;
	}
	AnimTick(&b->a);
}

/* ---- leaves -------------------------------------------------------------------------------------------- */
/* way 0 waits for his sword. way 1 is a leaf: see LeavesFly in JUNGLE.C
   v: 0 = where it flies, 1 = how far it is turned, 2 = which of two pictures. For way 0: 0 = he has hit it */

static void LeafTick(OBJECT *o)
{
	BODY	*b = &o->b;
	int		slash;

	if (b->flags & F_NEW) ObjStart(o, A_LEAF, o->v[2]);
	if (o->way & 1)
	{
		b->x += Mul(0x20000, Cos(o->v[0]));
		b->y -= Mul(0x20000, Sin(o->v[0]));
		b->y += Mul(0x16000, Sin(o->v[1]));
		o->v[1] += 2;
		if (++o->timer >= 63) o->kind = 0;
		else AnimTick(&b->a);
		return;
	}
	if (o->v[0])
	{
		if (o->timer) o->timer--;
		else { b->flags &= ~F_HURT; o->v[0] = 0; }
	}
	if (!o->v[0] && !(b->flags & F_HURT) && HitTest(b, BOX_BODY, &g_hero, BOX_WEAPON))
	{
		slash = HeroSlash();
		if (slash != 4 && slash != 5)
		{
			b->flags |= F_HURT;
			o->timer = 96;
			LeavesFly(b->x, b->y);
			o->v[0] = 1;
		}
	}
	AnimTick(&b->a);
}

/* ---- each tick, and drawing --------------------------------------------------------------------------------- */

void GroveObject(OBJECT *o)
{
	switch (o->kind)
	{
	case OB_GROVE_LEAF:	LeafTick(o); break;
	case OB_BOULDER:	RockTick(o); break;
	case OB_BLOWN:		BlownTick(o); break;
	case OB_CHIP:		ChipTick(o); break;
	}
}

/* what the original shows on every second tick is half see-through here */
void GroveObjectDraw(OBJECT *o, SPRITES *s)
{
	int	x = (o->b.x >> 16) - g_cam_x, y = (o->b.y >> 16) - g_cam_y, angle;

	switch (o->kind)
	{
	case OB_GROVE_LEAF:
		if (o->way & 1) SpriteTurned(&o->b.a, x, y, -o->v[1] & 255, s->clut[0], o->timer >> 4);
		return;
	case OB_BOULDER:
		SpriteDraw(&o->b.a, x, y, 0, s->clut[0], 0);
		return;
	case OB_BLOWN:
		g_z = Z_NEAR;
		angle = (o->way & 15) < 4 ? o->timer * 4 : o->timer;
		if (o->b.flags & F_LEFT) angle = -angle;
		SpriteFree(&o->b.a, x, y, (o->b.flags & F_LEFT) != 0, ONE, ONE, -angle & 255, s->clut[0], (o->way & 15) < 4);
		return;
	case OB_CHIP:
		if (o->v[0]) g_z = Z_NEAR;
		SpriteTurned(&o->b.a, x, y, -o->timer * 4 & 255, s->clut[0], 1);
		return;
	}
}
