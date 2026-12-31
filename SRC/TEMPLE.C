/*
	TEMPLE.C - the things in stage 7-1, the night at the temple: clouds, the hills
	with the burning sign, stone lanterns, gates, and the bamboo. They work like the
	original's routines from 0x0605B010 to 0x0605C78C.

	The sword cuts the bamboo in two. When the lower half of one is cut, the upper
	half comes down with it.
*/
#include "GAME.H"

#define PX(n)		((n) << 16)

/* animations of the object set */
#define A_CLOUD		0
#define A_LAMP_FOOT	1
#define A_LAMP		2				/* two steps: 0 = with light, 1 = dark */
#define A_HILL		3
#define A_GATE		4
#define A_STUMP		5
#define A_TREE_TOP	8				/* the upper half of a bamboo */
#define A_TREE_FOOT	9				/* the lower half */
#define A_TREE_CUT	10				/* the upper half when it stands on the ground */
#define A_LEAF		11				/* 2 kinds */
#define A_CLOUD2	13
#define A_SPLASH	14

/* its colour tables: the stage's own, the nearest and the furthest layer's */
#define CL_NEAR		0
#define CL_FAR		((g_clock & 3) != 3 ? g_stage->flicker_clut : StageSet(SET_OBJECTS)->clut[1])

static int OnGround(OBJECT *o) { return StageKind(o->b.x, o->b.y) != 15; }

/* ---- leaves and splashes ------------------------------------------------- */
#define NUM_BITS	24
static struct { int used, x, y, way, timer; ANIM a; } bit[NUM_BITS];
#define BIT_LEAF	1
#define BIT_SPLASH	2

static void BitAdd(int kind, int x, int y, int way)
{
	int i;

	for (i = 0; i < NUM_BITS; i++) if (!bit[i].used) break;
	if (i == NUM_BITS) return;
	bit[i].used = kind;
	bit[i].x = x;
	bit[i].y = y;
	bit[i].way = way;
	bit[i].timer = 0;
	AnimStart(&bit[i].a, StageSet(SET_OBJECTS), kind == BIT_LEAF ? A_LEAF + (way & 1) : A_SPLASH);
}

void Splash(int x, int y)
{
	BitAdd(BIT_SPLASH, x, y, 0);
	Sound(SND_SPLASH);
}

/* they sail down in curves, each of the 8 ways a little different */
static void LeafTick(int i)
{
	static int	wide[8] = { 0xa000, 0x8000, 0x10000, 0xc000, 0x13000, 0x11000, 0x15000, 0x1c000 };
	static int	high[8] = { 0x12000, 0x10000, 0x14000, 0x18000, 0x20000, 0x16000, 0x18000, 0x20000 };
	int			t = bit[i].timer++, way = bit[i].way, s, x, y;

	s = way & 1 ? Sin(t) : Cos(t);
	x = Mul(wide[way], s);
	y = Mul(high[way], s);
	bit[i].x += t & 64 ? -x : x;
	bit[i].y += 0x10000 + (t & 128 ? -y : y);
	if (bit[i].y > g_view_y + PX(260)) bit[i].used = 0;
	AnimTick(&bit[i].a);
}

void TempleStart(void)
{
	bzero((u_char *)bit, sizeof(bit));
}

void TempleTick(void)
{
	int i;

	for (i = 0; i < NUM_BITS; i++)
	{
		if (bit[i].used == BIT_LEAF) LeafTick(i);
		if (bit[i].used != BIT_SPLASH) continue;
		bit[i].timer++;
		bit[i].y -= 0xa0000 - bit[i].timer * 0x6f00;
		if (bit[i].timer & 1) AnimTick(&bit[i].a);
		if (bit[i].a.ended) bit[i].used = 0;
	}
}

void TempleDraw(void)
{
	int i, x, y, clut = StageSet(SET_OBJECTS)->clut[CL_NEAR];

	for (i = 0; i < NUM_BITS; i++)
	{
		if (!bit[i].used) continue;
		x = (bit[i].x >> 16) - g_cam_x;
		y = (bit[i].y >> 16) - g_cam_y;
		g_z = Z_NEAR;
		if (bit[i].used == BIT_LEAF) SpriteFree(&bit[i].a, x, y, 0, ONE, ONE, -bit[i].timer, clut, 0);
		else SpriteDraw(&bit[i].a, x, y, 0, CL_FAR, 1);
	}
}

/* ---- clouds and hills ------------------------------------------------------ */
/* They are further away, so they move with a quarter of the camera's speed. The
   furthest layer does not begin 8 lines higher than on the Saturn, and so neither do they */

static int FarX(OBJECT *o) { return (o->b.x - (g_view_x >> 2)) >> 16; }
static int FarY(OBJECT *o) { return (o->b.y - ((g_view_y & ~0xffff) >> 4)) >> 16; }

static void CloudTick(OBJECT *o)
{
	int left = g_view_x >> 2;

	if (o->b.flags & F_NEW)
	{
		ObjStart(o, o->way & 1 ? A_CLOUD2 : A_CLOUD, 0);
		o->b.x = left + (o->way & 1 ? PX(64) : PX(192));
	}
	o->b.x -= 0x5000;
	if (left - o->b.x > PX(256)) o->b.x = left + PX(640);
	AnimTick(&o->b.a);
}

static void HillTick(OBJECT *o)
{
	if (o->b.flags & F_NEW) ObjStart(o, A_HILL, 0);
	AnimTick(&o->b.a);
}

/* ---- stone lanterns ----------------------------------------------------------- */
/* The sword cuts the upper part off: it slides, falls, rolls over, and goes out.
   v: 0, 1 = place of the lower part */
enum { L_STANDS = 0, L_SLIDES = 1, L_WAITS = 2, L_FALLS = 3, L_ROLLS = 4, L_FLICKERS = 5, L_DARK = 6 };

static void LanternTick(OBJECT *o)
{
	BODY	*b = &o->b;
	int		slash;

	if (b->flags & F_NEW)
	{
		ObjStart(o, A_LAMP_FOOT, 0);
		o->v[0] = b->x;
		o->v[1] = b->y;
		b->y -= PX(18);
	}
	if (ObjFar(o, 256) && (b->state == L_STANDS || b->state == L_DARK)) return;
	if (b->state == L_STANDS && ObjSlashed(o))
	{
		slash = HeroSlash();
		if (slash != 4 && slash != 5)
		{
			Sound(SND_CRATE);
			Effect(FX_HIT, g_hit_x, g_hit_y, 0, 0);
			b->state = L_SLIDES;
			b->vy = 0;
			o->timer = 0;
			if (o->item != ITEM_NONE) Effect(FX_SMOKE, b->x, b->y - PX(16), 0, 0);
			ItemDrop(o->item, b->x, b->y - PX(16));
		}
	}
	switch (b->state)
	{
	case L_SLIDES:
		if (o->timer >= 16) { o->timer = 0; b->state = L_WAITS; break; }
		b->vx -= o->timer * 128;
		b->vy += o->timer * 128;
		o->timer++;
		b->x += b->vx;
		b->y += b->vy;
		break;
	case L_WAITS:
		if (o->timer < 8) { o->timer++; break; }
		o->timer = 0;
		b->state = L_FALLS;
		b->vx = b->vy = 0;
		break;
	case L_FALLS:
		b->vx -= o->timer * 64;
		b->vy += o->timer * 64;
		if (OnGround(o))
		{
			o->timer = 0;
			b->state = L_ROLLS;
			b->vx = b->vy = 0;
			Sound(SND_LANTERN);
			break;
		}
		o->timer++;
		b->x += b->vx;
		b->y += b->vy;
		break;
	case L_ROLLS:									/* vy is the angle now, and vx how fast it turns */
		if (b->vy >= PX(32))
		{
			Sound(SND_LANTERN);
			o->timer = 0;
			b->state = L_FLICKERS;
			break;
		}
		b->vx += o->timer * 128;
		b->vy += b->vx;
		o->timer++;
		break;
	case L_FLICKERS:
		if (o->timer > 72) { o->timer = 0; b->state = L_DARK; }
		else o->timer++;
		break;
	}
	AnimTick(&b->a);
}

static void LanternDraw(OBJECT *o, SPRITES *s)
{
	ANIM	a;
	int		t = o->timer, angle = 0, clut = CL_FAR;

	SpriteDraw(&o->b.a, (o->v[0] >> 16) - g_cam_x, (o->v[1] >> 16) - g_cam_y, 0, clut, 0);
	AnimStart(&a, s, A_LAMP);
	switch (o->b.state)
	{
	case L_FALLS:		a.step = !(t & 1); break;
	case L_ROLLS:		a.step = t >> 2 & 1; break;
	case L_FLICKERS:	a.step = t >> 3 & 1; break;
	case L_DARK:		a.step = 1; break;
	}
	if (o->b.state >= L_ROLLS) angle = o->b.vy >> 16;
	AnimTick(&a);
	SpriteFree(&a, (o->b.x >> 16) - g_cam_x, (o->b.y >> 16) - g_cam_y, 0, ONE, ONE, angle, clut, 0);
}

/* ---- gates ---------------------------------------------------------------------- */
static void GateTick(OBJECT *o)
{
	if (o->b.flags & F_NEW) ObjStart(o, A_GATE, 0);
	if (ObjFar(o, 256)) return;
	ObjHeroOn(o);
	ObjStopsSword(o);
	AnimTick(&o->b.a);
}

/* ---- bamboo ---------------------------------------------------------------------- */
/* Each one is two objects: way 1 the lower half, way 2 the upper half.
   v: 0 = the upper half's place in the list   1 = parts of the fall   2 = cut by itself   3 = angle */
enum { B_FALLS = 0, B_STANDS = 1, B_TIPS = 2, B_TIPPED = 4, B_LET_GO = 5, B_TURNS = 6, B_DROPS = 7, B_LIES = 8 };

static void TreeStart(OBJECT *o)
{
	int i;

	ObjStart(o, o->way == 1 ? A_TREE_FOOT : A_TREE_TOP, 0);
	o->b.state = B_STANDS;
	if (o->way == 1)
	{
		for (i = 0; i < NUM_OBJECTS; i++)
			if (g_object[i].kind == OB_TREE && g_object[i].way == 2 && g_object[i].b.x == o->b.x) o->v[0] = i;
		o->b.y -= PX(53);
	}
	else o->b.y -= PX(174);
}

static void TreeIsCut(OBJECT *o)
{
	static short	place[4][2] = { { 0, 0 }, { 20, -9 }, { -16, 5 }, { -18, -12 } };
	OBJECT			*top;
	int				i;

	Sound(SND_TREE);
	o->b.state = B_FALLS;
	o->b.flags |= F_HURT;
	if (o->item != ITEM_NONE) Effect(FX_SMOKE, o->b.x, o->b.y - PX(32), 0, 0);
	ItemDrop(o->item, o->b.x, o->b.y - PX(32));
	for (i = 0; i < 4; i++) BitAdd(BIT_LEAF, g_hit_x + PX(place[i][0]), g_hit_y + PX(place[i][1]), Rand() & 7);
	Sound(SND_LEAVES);
	if (o->way == 1)
	{
		top = &g_object[o->v[0]];
		if (top->v[2]) return;
		top->b.state = B_LET_GO;
		top->b.y = o->b.y;
		top->b.flags |= F_HURT;
	}
	else
	{
		o->v[2] = 1;
		o->b.state = B_TURNS;
		o->timer = 0;
	}
}

/* thrown up a little, then faster and faster down. Returns 1 when it reaches the ground */
static int TreeFalls(OBJECT *o, int up, int faster)
{
	o->b.y -= up - o->timer * faster;
	return o->timer * faster > up && OnGround(o);
}

static void TreeTick(OBJECT *o)
{
	BODY	*b = &o->b;
	int		slash;

	if (b->flags & F_NEW) TreeStart(o);
	if (ObjFar(o, 256) && (b->state == B_STANDS || b->state == B_LIES)) return;
	if (b->state == B_LET_GO)
	{
		ObjStart(o, A_TREE_CUT, 0);
		b->state = B_FALLS;
	}
	if (b->state == B_STANDS && ObjSlashed(o))
	{
		slash = HeroSlash();
		if (slash != 4 && slash != 5) TreeIsCut(o);
	}
	switch (b->state)
	{
	case B_DROPS:
		if (TreeFalls(o, 0x20000, 0x2000)) b->state = B_LIES;
		o->timer++;
		break;
	case B_TURNS:
		if (b->vx < PX(64)) b->vx += o->timer * 0x800;		/* the angle */
		if (TreeFalls(o, 0x20000, 0x2000))
		{
			Sound(SND_LEAVES);
			b->state = B_DROPS;
			o->timer = 0;
		}
		o->timer++;
		break;
	case B_FALLS:
		if (o->v[1] < 2)
		{
			b->x -= o->timer * (o->v[1] ? 0x300 : 0x380);
			b->y -= (o->v[1] ? 0x20000 : 0x18000) - o->timer * 0x2000;
		}
		o->timer++;
		if (o->timer * 0x2000 <= 0x20000 || !OnGround(o)) break;
		Sound(SND_TREE);
		if (!o->v[1]) o->timer = 1;						/* it hops once */
		else if (o->v[1] == 1) { b->state = B_TIPS; o->timer = 0; }
		o->v[1]++;
		break;
	}
	if (o->v[1] == 2)
	{
		o->v[3] = o->timer * o->timer / 512;
		o->timer += 2;
		if (o->v[3] > 64)
		{
			Sound(SND_LEAVES);
			o->v[1] = 3;
			b->state = B_TIPPED;
			o->timer = 0;
		}
	}
	if (o->v[1] == 3)
	{
		b->y -= 0x8000 - o->timer * 0x1000;
		if (o->timer * 0x1000 <= 0x8000) o->timer++;
		else if (OnGround(o)) o->v[1] = 4;
	}
	AnimTick(&b->a);
}

static void TreeDraw(OBJECT *o, SPRITES *s)
{
	ANIM	a;
	int		x = (o->b.x >> 16) - g_cam_x, angle = 0, clut = s->clut[CL_NEAR];

	if (o->b.a.anim == A_TREE_FOOT)
	{
		AnimStart(&a, s, A_STUMP);
		AnimTick(&a);
		SpriteDraw(&a, (o->b.old_x >> 16) - g_cam_x, 447 - g_cam_y, 0, clut, 0);
	}
	if (o->v[1] == 2) x += o->timer & 16 ? 1 : -1;
	if (o->v[1] == 2 || o->b.state == B_TIPPED) angle = o->v[3];
	if (o->b.state >= B_TURNS) angle = o->b.vx >> 16;
	SpriteFree(&o->b.a, x, (o->b.y >> 16) - g_cam_y, 0, ONE, ONE, angle, clut, 0);
}

/* ===================================================================== */

void TempleObject(OBJECT *o)
{
	switch (o->kind)
	{
	case OB_CLOUD:		CloudTick(o); break;
	case OB_HILL:		HillTick(o); break;
	case OB_LANTERN:	LanternTick(o); break;
	case OB_GATE:		GateTick(o); break;
	case OB_TREE:		TreeTick(o); break;
	}
}

void TempleObjectDraw(OBJECT *o, SPRITES *s)
{
	switch (o->kind)
	{
	case OB_CLOUD:
		g_z = Z_CLOUDS;
		SpriteDraw(&o->b.a, FarX(o), FarY(o), 0, CL_FAR, 1);
		break;
	case OB_HILL:
		g_z = Z_HILLS;
		SpriteDraw(&o->b.a, FarX(o), FarY(o), 0, CL_FAR, 0);
		break;
	case OB_LANTERN:	LanternDraw(o, s); break;
	case OB_GATE:
		g_z = Z_FRONT + 10;
		SpriteDraw(&o->b.a, (o->b.x >> 16) - g_cam_x, (o->b.y >> 16) - g_cam_y, 0, s->clut[CL_NEAR], 0);
		break;
	case OB_TREE:		TreeDraw(o, s); break;
	}
}
