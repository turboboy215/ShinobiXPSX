/*
	MINE.C - what belongs to stage 5-1, the ride through the cave. The original's routines are at
	0x06056F1C to 0x06058740, and MineTick is its 0x0606DCF0.

	The first cart begins to roll when the hero lands on it. It follows the rails: the map's own tiles say
	where they are, and which way they slope. At a gap it falls and flies. The other carts wait further on,
	and a rock lies in the way of three of them: he must jump before the cart hits it.
	Three more carts come from behind, with enemies on them. The rest of the enemies jump out of the water,
	or drop from the roof.
*/
#include "GAME.H"

#define PX(n)		((n) << 16)
#define GRAVITY		0x6f00
#define WATER		1022				/* its surface */
#define FAST		0x38000				/* a cart on level rails, 3.5 pixels a tick */
#define WHEELS		32					/* from the middle of a cart to each of them */

/* the objects' animations */
#define A_CART		0					/* its steps are the pictures of its parts */
#define A_ROCK		1
#define A_SIGN		2
#define A_LAKE		3
#define A_SPLASH	4
#define A_LAMP		5
enum { P_FALLING, P_RIM, P_AXLE, P_POST, P_BODY, P_WHEEL };

/* the colours of the object set */
#define CL_NEAR		0					/* those of the nearest layer */
#define CL_FAR		1					/* and of the furthest */
#define CL_LAKE		2
#define CL_SPLASH	3

/* o->way & 3 of a cart */
#define W_HERO		0					/* his. It calls the enemies */
#define W_STANDS	1
#define W_ENEMY		2					/* comes from behind */
#define W_FALLS		3

/* o->v of a cart */
#define TILT		0					/* 256 = one step of 256 around */
#define UP			1					/* how many pixels its body is higher because of that */
#define SPEED		2
#define RAIL		3					/* on what it was on the last tick */
#define ROLLS		4

/* what kind of rail. The converter has put these where the kind of ground is */
#define NO_RAIL		0
#define LEVEL		1
#define UPHILL		2
#define DOWNHILL	3

static int	wind;						/* how fast the hero's cart goes. He keeps that while he is in the air */
static int	lead;						/* how far from the left edge of the screen he should be. The camera gets there slowly */
static int	leap;						/* ticks since he began to come out of the water, -1 = he is there */

static int Abs(int n) { return n < 0 ? -n : n; }

void MineStart(void)
{
	wind = leap = 0;
	lead = PX(110);
}

/* ---- the stage --------------------------------------------------------------------------------- */

/* he presses the button himself: only while this is so */
int MineLeap(void)
{
	return g_stage->number == STAGE_5_1 && leap > 64;
}

/* he comes out of the water. A cart takes the left end of the stage with it */
void MineTick(void)
{
	HERO	*h = &g_hero;
	OBJECT	*o;
	int		i;

	if (g_view_x > PX(11264) && g_view_x < PX(11776) && g_view_y > PX(512)) g_stage->top = 0;
	if (g_view_x > PX(19456) && g_view_y >= PX(512)) g_stage->top = 512;
	for (i = 0, o = g_object; i < NUM_OBJECTS; i++, o++)
		if (o->kind == OB_CART && (o->way & 3) == W_HERO && o->v[ROLLS]) break;
	if (i < NUM_OBJECTS && h->x > g_view_x - PX(48))
	{
		g_left_limit = o->b.x - PX(320);
		g_camera_lock |= LOCK_LEFT;
	}
	if (leap < 0) return;
	h->signs |= SIGN_AUTO;
	if (leap < 64)							/* waits under water */
	{
		h->y = PX(1104);
		h->vy = PX(1);
	}
	else if (leap < 74) h->vy = 0x99800;
	if (++leap > 184)
	{
		leap = -1;
		h->signs &= ~SIGN_AUTO;
		g_left_limit = g_view_x;
	}
}

/* ---- carts ---------------------------------------------------------------------------------------- */

static int RailAt(int x, int y)
{
	u_short	*t = TileAt(x >> 16, y >> 16);
	int		k = t ? TileRail(*t) : NO_RAIL;

	return k == UPHILL && !(*t & TILE_HFLIP) ? DOWNHILL : k;
}

/* the enemies on it. sinks: how far it has just gone down */
static void CarriesEnemies(OBJECT *o, int sinks)
{
	ENEMY	*e;
	int		i;

	for (i = 0, e = g_enemy; i < NUM_ENEMIES; i++, e++)
	{
		if (!e->kind || !ObjEnemyOn(o, e, 2, 8) || !(e->b.touch & T_ONTOP)) continue;
		e->b.x += o->b.vx;
		e->b.y += sinks;
	}
}

static void CartAdd(OBJECT *o, int kind, int d1, int w1, int d2, int w2, int d3, int w3, int d4, int w4)
{
	int x = o->b.x - PX(256), y = o->b.y - PX(24);

	ObjectAdd(OB_CART, x, o->b.y, W_ENEMY, ITEM_NONE);
	EnemyAdd(kind, x + PX(d1), y, w1, ITEM_NONE);
	EnemyAdd(kind, x + PX(d2), y, w2, ITEM_NONE);
	if (d3 != d2) EnemyAdd(kind, x + PX(d3), y, w3, ITEM_NONE);
	if (d4 != d3) EnemyAdd(kind, x + PX(d4), y, w4, ITEM_NONE);
}

#define PASSES(n)	(o->b.old_x < PX(n) && o->b.x >= PX(n))

/* the hero's cart has come to these places: more enemies */
static void CallsEnemies(OBJECT *o)
{
	/* where the cart is, where he comes from. A ninja leaps out of the water (up = 1) or drops from the
	   roof, staff fighters only do that */
	static struct { short at, dx, dy; char kind, up; } comes[] =
	{
		{ 5200, 176, 96, E_NINJA, 1 }, { 5504, 80, 96, E_NINJA, 1 }, { 7616, 176, 96, E_NINJA, 1 }, { 8256, 176, 96, E_NINJA, 1 },
		{ 9152, 176, 96, E_NINJA, 1 }, { 9808, 176, 96, E_NINJA, 1 }, { 10064, 80, 96, E_NINJA, 1 }, { 10384, 176, 96, E_NINJA, 1 },
		{ 11088, 176, 96, E_NINJA, 1 }, { 21056, 176, 96, E_NINJA, 1 }, { 21232, 80, 96, E_NINJA, 1 }, { 21760, 176, 96, E_NINJA, 1 },
		{ 23328, 176, 96, E_NINJA, 1 }, { 23568, 80, 96, E_NINJA, 1 }, { 24864, 176, 96, E_NINJA, 1 }, { 27712, 176, 96, E_NINJA, 1 },
		{ 28192, 176, 96, E_NINJA, 1 }, { 28368, 80, 96, E_NINJA, 1 }, { 28720, 80, 96, E_NINJA, 1 },
		{ 6400, 96, -176, E_NINJA, 0 }, { 7776, 96, -176, E_NINJA, 0 }, { 8944, 16, -176, E_NINJA, 0 }, { 12576, 16, -176, E_NINJA, 0 },
		{ 12912, 96, -176, E_NINJA, 0 }, { 13072, 16, -176, E_NINJA, 0 }, { 14480, 96, -176, E_NINJA, 0 }, { 15936, 16, -176, E_NINJA, 0 },
		{ 16176, 96, -176, E_NINJA, 0 }, { 16384, 16, -176, E_NINJA, 0 }, { 17696, 96, -176, E_NINJA, 0 }, { 19808, 16, -176, E_NINJA, 0 },
		{ 19808, 96, -176, E_NINJA, 0 }, { 18144, 16, -176, E_NINJA, 0 }, { 21760, 16, -176, E_NINJA, 0 }, { 21232, 96, -176, E_NINJA, 0 },
		{ 29200, 96, -176, E_NINJA, 0 }, { 5888, 16, -176, E_STAFF, 0 }, { 7984, 16, -176, E_STAFF, 0 }, { 10624, 16, -176, E_STAFF, 0 },
		{ 14048, 16, -176, E_STAFF, 0 }, { 15072, 16, -176, E_STAFF, 0 }, { 16960, 16, -176, E_STAFF, 0 }, { 17408, 16, -176, E_STAFF, 0 },
		{ 18512, 96, -176, E_STAFF, 0 }, { 18720, 16, -176, E_STAFF, 0 }, { 21504, 16, -176, E_STAFF, 0 }, { 27936, 96, -176, E_STAFF, 0 },
		{ 28432, 96, -176, E_STAFF, 0 }, { 28960, 72, -176, E_STAFF, 0 }
	};
	ENEMY	*e;
	int		i;

	if (PASSES(2432)) CartAdd(o, E_NINJA, -40, 0, 0, 6, 40, 0, 40, 0);
	if (PASSES(13376)) CartAdd(o, E_NINJA, -24, 6, 24, 6, 24, 0, 24, 0);
	if (PASSES(22912)) CartAdd(o, E_BOMBER, -36, 0, -12, 0, 12, 0, 36, 0);
	for (i = 0; i < sizeof(comes) / sizeof(comes[0]); i++)
	{
		if (!PASSES(comes[i].at)) continue;
		e = EnemyAdd(comes[i].kind, o->b.x + PX(comes[i].dx), o->b.y + PX(comes[i].dy), comes[i].kind == E_STAFF ? 2 : 12, ITEM_NONE);
		if (e) e->b.vy = comes[i].up ? PX(12) : -PX(8);
		if (comes[i].up) ObjectAdd(OB_LAKE_SPLASH, o->b.x + PX(comes[i].dx), 0, 1, ITEM_NONE);
	}
}

/* how fast it goes, by what it is on */
static void CartSpeed(OBJECT *o, int rail)
{
	int more = 0, x;

	o->timer++;
	if (rail == UPHILL) o->v[SPEED] -= 0x2fc;
	if (rail == DOWNHILL) o->v[SPEED] += 0x8f5;
	if (rail != LEVEL) return;
	if (o->v[SPEED] != FAST)
	{
		more = FAST - o->v[SPEED];
		if (Abs(more) > 0x11eb) more = more < 0 ? -0x11eb : 0x11eb;
	}
	if ((o->way & 3) == W_ENEMY)						/* it catches up, stays a while, and falls back */
	{
		if (o->timer < 60)
		{
			o->v[SPEED] = 0x54000;
			lead = PX(190);								/* so that you can see it */
			more = 0;
		}
		x = o->b.x >> 16;
		if (o->timer > (o->b.x > PX(22528) && x < 24576 ? 200 : 500))
		{
			lead = PX(110);
			more = -0x23d;
		}
	}
	o->v[SPEED] += more;
}

static void CartRolls(OBJECT *o, int hero)
{
	BODY	*b = &o->b;
	int		rail, angle = o->v[TILT] >> 8, want, was = o->v[UP], rises;

	/* it leans the way the rails under its front wheel do */
	rail = RailAt(b->x + Mul(PX(WHEELS), Cos(angle)), b->y - Mul(PX(WHEELS), Sin(angle)) + PX(12));
	want = rail == NO_RAIL ? -0x800 : rail == UPHILL ? 0xd00 : rail == DOWNHILL ? -0xd00 : 0;
	if (o->v[TILT] < want) o->v[TILT] += 128;
	else if (o->v[TILT] > want) o->v[TILT] -= 128;
	o->v[UP] = Abs(o->v[TILT] >> 8);
	rises = PX(o->v[UP] - was);
	if (hero) g_hero.lift += rises;

	rail = RailAt(b->x, b->y + PX(8));
	CartSpeed(o, rail);
	switch (rail)
	{
	case NO_RAIL:
		b->vy += GRAVITY;
		if (b->vy > PX(7)) b->vy = PX(7);
		if (b->x > PX(11776) && b->x < PX(12288))		/* this gap is too wide: it falls into the water */
		{
			o->way = (o->way & ~3) | W_FALLS;
			o->timer = 0;
		}
		break;
	case LEVEL:
		b->vx = o->v[SPEED];
		if (b->vy)										/* it hops when it lands */
		{
			b->vy = -(b->vy >> 2);
			if (Abs(b->vy) < PX(1)) b->vy = 0;
		}
		b->y &= ~0x7ffff;
		if (o->v[RAIL] == NO_RAIL) { Sound(SND_RAILS); Sound(SND_RAILS2); }
		break;
	default:
		b->vx = Mul(o->v[SPEED], 0xf2dc);
		b->vy = Mul(o->v[SPEED], 0x50f4);
		if (rail == UPHILL) b->vy = -b->vy;
	}
	b->x += b->vx;
	b->y += b->vy;
	if (hero)
	{
		g_hero.lift -= b->vy;
		if (!g_hero.slide)
		{
			g_hero.slide += b->vx;
			wind = b->vx;
		}
	}
	o->v[RAIL] = rail;
	b->y -= PX(o->v[UP]);
	CarriesEnemies(o, b->vy + rises);
	b->y += PX(o->v[UP]);
}

/* a cart without rails turns over and falls into the water */
static void CartFalls(OBJECT *o)
{
	BODY *b = &o->b;

	b->old_x = b->x;
	b->old_y = b->y;
	b->vy += GRAVITY;
	if (b->vy > PX(7)) b->vy = PX(7);
	b->y += b->vy;
	b->x += b->vx;
	if (--o->timer < -64) o->timer = -64;
	if (b->old_y < PX(976) && b->y >= PX(976))
	{
		ObjectAdd(OB_LAKE_SPLASH, b->x + PX(32), 0, 1, ITEM_NONE);
		ObjectAdd(OB_LAKE_SPLASH, b->x, 0, 1, ITEM_NONE);
	}
}

static void CartTick(OBJECT *o)
{
	BODY	*b = &o->b;
	int		way = o->way & 3, hero, y;

	if (way == W_FALLS)
	{
		if (b->y > g_bottom + PX(128) || g_view_x - b->x > PX(1024)) o->kind = 0;
		else CartFalls(o);
		return;
	}
	if (b->flags & F_NEW)
	{
		ObjStart(o, A_CART, P_BODY);
		o->v[RAIL] = LEVEL;
		o->v[ROLLS] = way == W_ENEMY;
	}
	if (ObjFar(o, 384) && !o->v[ROLLS]) return;
	if (b->y > g_bottom + PX(128) || g_view_x - b->x > PX(1024)) { o->kind = 0; return; }
	b->old_x = b->x;
	b->old_y = b->y;
	y = b->y;
	b->y -= PX(o->v[UP]);
	hero = ObjHeroOn(o) == 2;
	b->y = y;
	if (hero && way != W_STANDS)
	{
		if (!o->v[ROLLS]) Sound(SND_STONE);
		o->v[ROLLS] = 1;
	}
	if (o->v[ROLLS]) CartRolls(o, hero);
	else CarriesEnemies(o, 0);
	if (way == W_HERO) CallsEnemies(o);
	AnimTick(&b->a);
}

/* does a grenade hit a cart, or a ledge in 8-1? */
int CartStops(BODY *star)
{
	OBJECT	*o;
	int		i;

	for (i = 0, o = g_object; i < NUM_OBJECTS; i++, o++)
		if ((o->kind == OB_CART || o->kind == OB_LEDGE) && HitTest(&o->b, BOX_BODY, star, BOX_WEAPON)) return 1;
	return 0;
}

/* ---- the other things ------------------------------------------------------------------------------- */

/* the cart is lost, and everybody on it */
static void RockTick(OBJECT *o)
{
	static signed char	place[5][2] = { { 0, 24 }, { 0, -24 }, { -32, 0 }, { -64, 24 }, { -80, -24 } };
	OBJECT				*c;
	int					i, k;

	if (o->b.flags & F_NEW) ObjStart(o, A_ROCK, 0);
	if (ObjFar(o, 384)) return;
	AnimTick(&o->b.a);
	for (i = 0, c = g_object; i < NUM_OBJECTS; i++, c++)
	{
		if (c->kind != OB_CART || (c->way & 3) != W_HERO || !c->v[ROLLS]) continue;
		if (o->b.x <= c->b.x || o->b.x - c->b.x >= PX(80)) continue;
		for (k = 0; k < 5; k++) StarThrow(STAR_BOMB, o->b.x + PX(place[k][0]), o->b.y + PX(place[k][1]), 0, 0);
		o->kind = c->kind = 0;
		return;
	}
}

/* what the hero jumps through goes with the cart */
void MineWind(void)
{
	HERO *h = &g_hero;

	if (h->flags & F_AIR) { if (!h->slide) h->slide = wind; }
	else if (h->flags & F_LANDED) wind = 0;
}

/* a sign that shows before a rock or a wide gap. This one also puts the items into the stage */
static void SignTick(OBJECT *o)
{
	static short	at[4] = { 6512, 11520, 23936, 29568 };
	static short	item[36][3] =
	{
		{ 0, 2184, 824 }, { 4, 3704, 824 }, { 4, 4056, 776 }, { 2, 4664, 824 }, { 1, 5608, 776 }, { 4, 7464, 744 },
		{ 4, 8552, 776 }, { 4, 8632, 824 }, { 2, 9432, 824 }, { 4, 9976, 696 }, { 0, 10520, 744 }, { 7, 10824, 648 },
		{ 4, 11128, 696 }, { 4, 11208, 696 }, { 0, 11384, 760 }, { 4, 12312, 600 }, { 4, 13416, 552 }, { 2, 14248, 600 },
		{ 2, 14616, 504 }, { 5, 15224, 552 }, { 0, 16456, 600 }, { 2, 18328, 504 }, { 1, 19512, 744 }, { 4, 20504, 696 },
		{ 4, 21192, 696 }, { 0, 21944, 744 }, { 2, 22280, 744 }, { 7, 24872, 648 }, { 4, 25480, 744 }, { 0, 26136, 744 },
		{ 4, 27864, 824 }, { 0, 28104, 824 }, { 2, 28312, 776 }, { 0, 29128, 824 }, { 1, 29400, 776 }, { ITEM_NONE, 0, 0 }
	};
	HERO			*h = &g_hero;
	int				i;

	if (o->b.flags & F_NEW)
	{
		ObjStart(o, A_SIGN, 0);
		for (i = 0; item[i][0] != ITEM_NONE; i++) ItemDrop(item[i][0], PX(item[i][1]), PX(item[i][2]));
	}
	MineWind();
	StarsWind(h->slide);
	if (g_leftmost >> 16 > lead >> 16) g_leftmost -= PX(1);
	if (g_leftmost >> 16 < lead >> 16) g_leftmost += PX(1);
	if (!o->timer) for (i = 0; i < 4; i++) if (h->old_x < PX(at[i]) && h->x >= PX(at[i])) o->timer = 1;
	if (!o->timer) return;
	if (o->timer++ > 128) o->timer = 0;
	AnimTick(&o->b.a);
}

static void SplashTick(OBJECT *o)
{
	HERO	*h = &g_hero;
	int		once = o->way & 1;

	if (o->b.flags & F_NEW)
	{
		ObjStart(o, A_SPLASH, 0);
		if (once) { o->b.y = PX(WATER); o->timer = 1; }
	}
	if (!o->timer && ((h->y > PX(WATER) && h->old_y < PX(WATER)) || (h->y < PX(WATER) && h->old_y > PX(WATER))))
	{
		o->b.x = h->x;
		o->b.y = PX(WATER);
		ObjStart(o, A_SPLASH, 0);
		o->timer = 1;
	}
	if (o->b.a.ended)
	{
		o->timer = 0;
		if (once) { o->kind = 0; return; }
	}
	if (o->timer) AnimTick(&o->b.a);
}

/* the lights on the far wall. The first one makes the last 16 of that layer's colours brighter and darker */
#define LAMP_COLOURS	(g_stage->layer[2].clut + 15)		/* 15 x 16 colours further */

static void LampTick(OBJECT *o)
{
	static u_short	glow[2][16] =
	{
		{ 0x0000, 0x73ff, 0x63ff, 0x4b7f, 0x3eda, 0x3657, 0x3a35, 0x2df3, 0x35f0, 0x2590, 0x192b, 0x14c8, 0x0c85, 0x0442, 0x7fff, 0x0000 },
		{ 0x0000, 0x4231, 0x3631, 0x29f1, 0x218e, 0x1d4d, 0x212c, 0x190a, 0x1d09, 0x14e9, 0x0ca6, 0x0c64, 0x0843, 0x0021, 0x4631, 0x0000 }
	};
	static u_short	now[16];

	if (o->b.flags & F_NEW)
	{
		ObjStart(o, A_LAMP, 0);
		if (o->way & 1) ColoursGet(LAMP_COLOURS, now);
	}
	AnimTick(&o->b.a);
	if (!(o->way & 1)) return;
	if (Towards(now, glow[o->timer], 1)) o->timer ^= 1;
	ColoursPut(LAMP_COLOURS, now);
}

void MineObject(OBJECT *o)
{
	switch (o->kind)
	{
	case OB_CART:		CartTick(o); break;
	case OB_ROCK:		RockTick(o); break;
	case OB_ROCK_SIGN:	SignTick(o); break;
	case OB_LAKE:
		if (o->b.flags & F_NEW) ObjStart(o, A_LAKE, 0);
		AnimTick(&o->b.a);
		break;
	case OB_LAKE_SPLASH: SplashTick(o); break;
	case OB_MINE_LAMP:	LampTick(o); break;
	}
}

/* ---- drawing ------------------------------------------------------------------------------------------ */

/* one part of a cart */
static void Part(SPRITES *s, int part, int x, int y, int angle)
{
	ANIM a;

	AnimStart(&a, s, A_CART);
	a.step = part;
	AnimTick(&a);
	SpriteFree(&a, x, y, 0, ONE, ONE, angle & 255, s->clut[CL_NEAR], 0);
}

static void CartDraw(OBJECT *o, SPRITES *s, int x, int y)
{
	int angle = o->v[TILT] >> 8, dx, dy, i;

	g_z = Z_BEHIND;
	if ((o->way & 3) == W_FALLS) { Part(s, P_FALLING, x, y + 8, -o->timer); return; }
	dx = Mul(PX(WHEELS), Cos(angle)) >> 16;
	dy = Mul(PX(WHEELS), Sin(angle)) >> 16;
	Part(s, P_POST, x, y, 0);
	Part(s, P_AXLE, x, y, -angle);
	for (i = 0; i < 2; i++) Part(s, P_WHEEL, i ? x - dx : x + dx, i ? y + dy : y - dy, (o->b.x >> 16 & 63) * 4);
	for (i = 0; i < 2; i++) Part(s, P_RIM, i ? x - dx : x + dx, i ? y + dy : y - dy, 0);
	Part(s, P_BODY, x, y - o->v[UP] + 1, 0);
}

/* the water: see WaterDraw in OBJECT.C */
#define LAKE_Z	(CLEAR_WATER || (g_clock & 1) ? Z_INSIDE : Z_FAR)

static void LakeDraw(OBJECT *o, SPRITES *s)
{
	int i, x, high;

	if (g_view_y < PX(736)) return;
	x = (((g_view_x >> 16) - 128) & ~127) + ((g_moving * 2 + 128 & 256) >> 2);
	high = ONE + Mul(ONE * 3 / 4, Cos(g_moving * 2));
	g_z = LAKE_Z;
	for (i = 0; i < 5; i++, x += 128)
		SpriteFree(&o->b.a, x - g_cam_x, (o->b.y >> 16) - g_cam_y, 0, ONE, high, 0, s->clut[CL_LAKE], CLEAR_WATER);
}

void MineObjectDraw(OBJECT *o, SPRITES *s)
{
	int x = (o->b.x >> 16) - g_cam_x, y = (o->b.y >> 16) - g_cam_y;

	switch (o->kind)
	{
	case OB_CART:	CartDraw(o, s, x, y); break;
	case OB_ROCK:
		g_z = Z_BEHIND;
		SpriteDraw(&o->b.a, x, y, 0, s->clut[CL_NEAR], 0);
		break;
	case OB_ROCK_SIGN:								/* always at the same place on the screen */
		if (!o->timer) break;
		g_z = Z_NEAR;
		SpriteDraw(&o->b.a, 256, 120, 0, s->clut[CL_FAR], 0);
		break;
	case OB_LAKE:	LakeDraw(o, s); break;
	case OB_LAKE_SPLASH:
		if (!o->timer) break;
		g_z = LAKE_Z;
		SpriteDraw(&o->b.a, x, y, 0, s->clut[CL_SPLASH], CLEAR_WATER);
		break;
	case OB_MINE_LAMP:								/* moves like the furthest layer, which goes around after 2048 pixels */
		x = (o->b.x >> 16) - (g_cam_x * g_stage->layer[2].rate_x >> 8 & 2047);
		y = (o->b.y >> 16) + g_stage->layer[2].y - LayerLine(&g_stage->layer[2]);
		if (x < -128) x += 2048;
		if (x > SCREEN_W + 32) break;
		g_z = Z_CLOUDS;
		SpriteDraw(&o->b.a, x, y, 0, LAMP_COLOURS, 0);
		break;
	}
}
