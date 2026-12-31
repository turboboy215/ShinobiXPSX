/*
	TOWER.C - what belongs to stage 5-2, the lift. The original's routines are at 0x0605875C (the lift)
	and 0x06058D20 (the lamps), and TowerTick is its 0x0606DE44.

	The hero runs onto the lift by himself. It shakes, breaks loose, and falls down the whole shaft with
	him. Then it slowly goes up again, 11000 pixels, and enemies come from all sides: a list says at which
	height who appears. No more than six of them are there at a time. At the top he runs out.
	Whoever falls off is lost, but after he has been down once he begins there again.

	The camera goes up with the lift. The wall far behind is nine columns that move at different speeds:
	the ones at the sides are nearer, so the shaft looks round. TowerDraw in STAGE.C draws them.
*/
#include "GAME.H"

#define PX(n)		((n) << 16)
#define GRAVITY		0x6f00
#define MOST		PX(16)				/* it does not fall faster */
#define RISES		0xe640				/* 0.9 pixels a tick */
#define TOP_END		192					/* where the lift is, in pixels */
#define LOW_END		11136
#define BOTTOM		11168				/* the end of the stage down there */
#define VIEW_H		224
#define MOST_ENEMIES 6

/* the objects' animations */
#define A_LIFT		0
#define A_LAMP		1
#define A_CABLES	2

/* what happens */
enum { T_FIRST, T_SECOND, T_RUNS, T_SHAKES, T_FALLS, T_DOWN, T_RISES, T_TOP };
static int	state, timer;

/* the lift */
enum { STANDS, FALLING, RISING };
static int	lift;
static int	speed;						/* fixed, up */
static int	top;						/* fixed: the camera does not go further up */
static int	been_down;					/* from then on the camera's limits move with the lift */
static ANIM	cables;
static ENEMY *mine[MOST_ENEMIES];
static int	next;						/* in the list below */

/* When the lift is at "from" or higher, he appears at x, y. If six are there already he is left out,
   but once the lift is above "until" he waits for a free place */
static struct { short from, until, x, y; u_char kind, way, item; } comes[] =
{
	{ 10830, 10700, 624, 10496, E_NINJA, 0, 4 },	{ 10830, 10800, 384, 10800, E_NINJA, 2, 0 },
	{ 10830, 10800, 560, 10800, E_NINJA, 2, 255 },	{ 10516, 10498, 480, 10496, E_NINJA, 2, 255 },
	{ 10324, 10304, 384, 10304, E_NINJA, 2, 255 },	{ 10324, 10304, 580, 10304, E_NINJA, 2, 255 },
	{ 10218, 10208, 334, 9984, E_NINJA, 6, 1 },	{ 10004, 9984, 580, 9984, E_NINJA, 2, 255 },
	{ 10004, 9984, 464, 9984, E_NINJA, 2, 255 },	{ 9780, 9760, 420, 9760, E_NINJA, 2, 255 },
	{ 9780, 9760, 500, 9760, E_NINJA, 2, 8 },	{ 9706, 9696, 624, 9472, E_NINJA, 6, 255 },
	{ 9524, 9504, 384, 9504, E_NINJA, 2, 0 },	{ 9484, 9464, 560, 9240, E_NINJA, 4, 255 },
	{ 9044, 9024, 416, 8800, E_NINJA, 4, 255 },	{ 9044, 9024, 544, 8800, E_NINJA, 4, 255 },
	{ 8922, 8914, 322, 8912, E_KUNAI, 2, 0 },	{ 8922, 8914, 638, 8912, E_KUNAI, 1, 8 },
	{ 8756, 8738, 400, 8736, E_NINJA, 2, 255 },	{ 8756, 8738, 544, 8736, E_NINJA, 2, 255 },
	{ 8692, 8672, 624, 8448, E_BOMBER, 0, 4 },	{ 8512, 8500, 384, 8276, E_NINJA, 4, 8 },
	{ 8512, 8500, 432, 8276, E_NINJA, 6, 255 },	{ 8512, 8500, 544, 8276, E_NINJA, 4, 255 },
	{ 8212, 8194, 520, 8192, E_NINJA, 2, 2 },	{ 8084, 8064, 400, 8064, E_NINJA, 2, 255 },
	{ 7908, 7888, 524, 7888, E_NINJA, 2, 8 },	{ 7908, 7888, 322, 7888, E_NINJA, 11, 255 },
	{ 7684, 7666, 448, 7664, E_NINJA, 2, 255 },	{ 7572, 7552, 544, 7552, E_NINJA, 2, 255 },
	{ 7572, 7552, 384, 7328, E_NINJA, 4, 255 },	{ 7386, 7378, 322, 7376, E_KUNAI, 2, 4 },
	{ 7386, 7378, 638, 7376, E_KUNAI, 1, 0 },	{ 7268, 7248, 420, 7248, E_NINJA, 2, 255 },
	{ 7268, 7248, 584, 7248, E_NINJA, 2, 255 },	{ 7060, 7042, 400, 7040, E_NINJA, 2, 255 },
	{ 7060, 7040, 528, 6816, E_NINJA, 4, 255 },	{ 6868, 6848, 376, 6848, E_NINJA, 2, 5 },
	{ 6868, 6848, 584, 6848, E_NINJA, 2, 8 },	{ 6868, 6820, 448, 6596, E_NINJA, 4, 0 },
	{ 6868, 6820, 480, 6596, E_NINJA, 6, 8 },	{ 6868, 6820, 512, 6596, E_NINJA, 6, 1 },
	{ 6628, 6608, 412, 6608, E_NINJA, 2, 255 },	{ 6388, 6368, 400, 6144, E_NINJA, 4, 255 },
	{ 6388, 6368, 528, 6368, E_NINJA, 2, 255 },	{ 6372, 6352, 638, 6352, E_NINJA, 3, 1 },
	{ 6132, 6112, 450, 6112, E_NINJA, 2, 255 },	{ 6004, 5984, 416, 5760, E_NINJA, 4, 255 },
	{ 5860, 5840, 584, 5840, E_NINJA, 2, 8 },	{ 5860, 5840, 536, 5840, E_NINJA, 2, 0 },
	{ 5860, 5840, 400, 5616, E_NINJA, 4, 255 },	{ 5860, 5842, 322, 5840, E_KUNAI, 2, 4 },
	{ 5748, 5728, 624, 5504, E_BOMBER, 0, 0 },	{ 5620, 5602, 384, 5600, E_NINJA, 2, 2 },
	{ 5492, 5472, 334, 5248, E_BOMBER, 0, 255 },	{ 5312, 5312, 480, 5312, E_NINJA, 2, 8 },
	{ 5312, 5312, 584, 5312, E_NINJA, 2, 255 },	{ 5236, 5216, 624, 4992, E_NINJA, 0, 1 },
	{ 5108, 5090, 400, 5088, E_NINJA, 4, 255 },	{ 4980, 4960, 334, 4736, E_NINJA, 6, 4 },
	{ 4852, 4834, 584, 4832, E_NINJA, 2, 8 },	{ 4852, 4834, 504, 4832, E_NINJA, 2, 0 },
	{ 4596, 4578, 544, 4576, E_NINJA, 2, 255 },	{ 4372, 4354, 420, 4352, E_NINJA, 2, 4 },
	{ 4372, 4352, 394, 4128, E_NINJA, 4, 255 },	{ 4324, 4304, 638, 4304, E_NINJA, 3, 0 },
	{ 4084, 4068, 560, 4064, E_NINJA, 2, 255 },	{ 3988, 3970, 528, 3968, E_NINJA, 2, 255 },
	{ 3812, 3794, 322, 3792, E_NINJA, 11, 255 },	{ 3792, 3772, 560, 3548, E_NINJA, 4, 1 },
	{ 3792, 3772, 480, 3548, E_NINJA, 6, 8 },	{ 3792, 3772, 400, 3548, E_NINJA, 4, 4 },
	{ 3476, 3458, 400, 3456, E_NINJA, 2, 2 },	{ 3300, 3282, 638, 3280, E_KUNAI, 1, 5 },
	{ 3280, 3260, 400, 3036, E_NINJA, 4, 8 },	{ 3280, 3260, 448, 3036, E_NINJA, 6, 0 },
	{ 3280, 3260, 496, 3036, E_NINJA, 6, 8 },	{ 3280, 3260, 544, 3036, E_NINJA, 4, 4 },
	{ 2868, 2848, 450, 2624, E_NINJA, 4, 255 },	{ 2788, 2770, 322, 2768, E_KUNAI, 2, 255 },
	{ 2788, 2770, 638, 2768, E_KUNAI, 1, 1 },	{ 2628, 2612, 520, 2608, E_NINJA, 2, 255 },
	{ 2548, 2528, 334, 2304, E_NINJA, 0, 255 },	{ 2468, 2450, 400, 2448, E_NINJA, 2, 0 },
	{ 2228, 2208, 400, 1984, E_NINJA, 4, 1 },	{ 2228, 2208, 448, 1984, E_NINJA, 6, 8 },
	{ 2228, 2208, 496, 1984, E_NINJA, 6, 4 },	{ 2228, 2208, 544, 1984, E_NINJA, 4, 255 },
	{ 2164, 2144, 624, 1920, E_BOMBER, 0, 1 },	{ 1924, 1904, 334, 1664, E_BOMBER, 0, 255 },
	{ 1860, 1844, 400, 1840, E_NINJA, 2, 255 },	{ 1700, 1682, 560, 1680, E_NINJA, 2, 8 },
	{ 1700, 1682, 464, 1680, E_NINJA, 2, 255 },	{ 1524, 1504, 384, 1504, E_NINJA, 2, 255 },
	{ 1524, 1504, 560, 1504, E_NINJA, 2, 255 },	{ 1524, 1504, 334, 1280, E_NINJA, 6, 0 },
	{ 1364, 1348, 560, 1344, E_NINJA, 2, 255 },	{ 1364, 1348, 464, 1344, E_NINJA, 2, 255 },
	{ 1108, 1088, 416, 864, E_NINJA, 4, 4 },	{ 1108, 1088, 544, 864, E_NINJA, 4, 8 },
	{ 692, 676, 456, 672, E_NINJA, 2, 255 },	{ 692, 676, 396, 452, E_NINJA, 4, 255 },
	{ 692, 676, 520, 452, E_NINJA, 4, 255 }
};
#define NUM_COMES	(sizeof(comes) / sizeof(comes[0]))

static int Abs(int n) { return n < 0 ? -n : n; }

/* ---- the stage ---------------------------------------------------------------------------------- */

void TowerStart(void)
{
	state = timer = lift = speed = been_down = next = 0;
	bzero((u_char *)mine, sizeof(mine));
	if (g_stage->number != STAGE_5_2) return;
	top = 0;
	g_hero.signs = SIGN_FROZEN;
	g_left_limit = 0;
	g_bottom = PX(225);
	if (g_start)
	{
		g_left_limit = PX(319);
		g_bottom = PX(BOTTOM);
	}
}

/* the hero runs by himself, but only at the beginning and at the end */
int TowerRuns(void)
{
	return state == T_RUNS || state == T_TOP;
}

int TowerTop(void)
{
	return top;
}

int TowerWallMoves(void)
{
	return state >= T_SHAKES;
}

/* the camera is in the shaft now, and stays there */
static void InTheShaft(void)
{
	g_bottom = PX(BOTTOM);
	g_left_limit = PX(320);
	CameraHere(g_hero.x, g_hero.y);
}

static void GoesUp(void)
{
	lift = RISING;
	g_hero.signs &= ~(SIGN_AUTO | SIGN_FROZEN);
	Sound(SND_STONE);
}

void TowerTick(void)
{
	switch (state)
	{
	case T_FIRST:
	case T_SECOND:
		if (++timer > 5) { timer = 0; state++; }
		break;
	case T_RUNS:
		timer++;
		if (g_hero.x < PX(480)) break;
		g_shake = 1;
		state = T_SHAKES;
		timer = 110;
		Sound(SND_GOD_RISES);
		break;
	case T_SHAKES:
		if (--timer > 0) break;
		g_shake = 0;
		state = T_FALLS;
		InTheShaft();
		lift = FALLING;
		break;
	case T_DOWN:
		if (--timer > 0) break;
		g_shake = 0;
		state = T_RISES;
		GoesUp();
		break;
	case T_RISES:									/* what is in the air goes up with the lift */
		ItemsRise(RISES);
		StarsRise(RISES);
		break;
	}
}

/* ---- the lift ----------------------------------------------------------------------------------- */

static void LiftBegins(OBJECT *o)
{
	ObjStart(o, A_LIFT, 0);
	AnimStart(&cables, o->b.a.spr, A_CABLES);
	g_hero.signs |= SIGN_AUTO;
	if (!g_start) return;
	state = T_RISES;								/* he has been here before */
	been_down = 1;
	o->b.y = PX(LOW_END);
	GoesUp();
	g_view_y = PX(BOTTOM - VIEW_H);
	InTheShaft();
}

/* the camera's upper limit gets one pixel nearer to its place each tick, but it is never far away */
static void MoveLimits(int there)
{
	if (Abs(top - there) > PX(10)) top = there - PX(10);
	if (Abs(there - top) > PX(1)) top += top < there ? PX(1) : -PX(1);
	else
	{
		top = there;
		g_bottom = top + PX(VIEW_H);
	}
}

static void Calls(int y)
{
	int i;

	while (next < NUM_COMES && comes[next].from << 16 >= y)
	{
		for (i = 0; i < MOST_ENEMIES && mine[i]; i++) ;
		if (i == MOST_ENEMIES)
		{
			if (comes[next].until << 16 <= y) next++;
			return;
		}
		mine[i] = EnemyAdd(comes[next].kind, comes[next].x << 16, comes[next].y << 16, comes[next].way, comes[next].item);
		next++;
	}
}

static void LiftTick(OBJECT *o)
{
	BODY	*b = &o->b;
	ENEMY	*e;
	int		i;

	if (b->flags & F_NEW) LiftBegins(o);
	g_view_x &= ~0xffff;							/* or it would tremble beside the wall */
	switch (lift)
	{
	case STANDS:
		speed = 0;
		break;
	case FALLING:									/* and he does with it */
		speed -= GRAVITY;
		if (speed < -MOST) speed = -MOST;
		g_hero.lift = speed - g_hero.vy;
		break;
	case RISING:
		speed = RISES;
		break;
	}
	b->y -= speed;
	if (b->y > PX(LOW_END))							/* it hits the ground */
	{
		b->y = PX(LOW_END);
		state++;
		timer = 60;
		g_shake = 1;
		lift = STANDS;
		been_down = 1;
		Sound(SND_RAILS2);
	}
	if (b->y < PX(TOP_END))
	{
		b->y = PX(TOP_END);
		state++;
		g_hero.signs |= SIGN_AUTO;
		lift = STANDS;
		Sound(SND_RAILS2);
	}
	if (been_down) MoveLimits(b->y - PX(192));
	if (lift == RISING) Calls(b->y);
	if (ObjHeroOn(o) == 2) g_hero.lift -= speed;
	for (i = 0; i < MOST_ENEMIES; i++)
	{
		e = mine[i];
		if (!e) continue;
		if (!e->kind) mine[i] = 0;
		else if (e->b.y > g_bottom + PX(88)) { e->kind = 0; mine[i] = 0; }		/* fallen */
		else ObjEnemyOn(o, e, 2, 8);
	}
	AnimTick(&b->a);
	AnimTick(&cables);
}

/* a grenade goes off on it */
int TowerStops(BODY *b)
{
	return g_stage->number == STAGE_5_2 && b->x > PX(352) && b->x < PX(608) && b->y > g_view_y + PX(184);
}

/* ---- the lamps on the walls ----------------------------------------------------------------------- */

static void LampTick(OBJECT *o)
{
	static signed char	smoke[6][3] = { { 16, 16, 0 }, { -16, 24, 4 }, { 8, 32, 8 }, { -8, 40, 12 }, { 0, 32, 2 }, { -8, 24, 6 } };
	BODY				*b = &o->b;
	int					i;

	if (b->flags & F_NEW) ObjStart(o, A_LAMP, 0);
	if (ObjFar(o, 256) || Abs(b->y - g_view_y - PX(160)) >= PX(256)) return;
	if (ObjSlashed(o))
	{
		Sound(SND_BURST);
		Effect(FX_HIT, g_hit_x, g_hit_y, 0, 0);
		for (i = 0; i < 6; i++) Effect(FX_SMOKE, b->x + PX(smoke[i][0]), b->y + PX(smoke[i][1]), 0, smoke[i][2]);
		if (o->item != ITEM_NONE) ItemDrop(o->item, b->x, b->y + PX(32));
		o->kind = 0;
		return;
	}
	AnimTick(&b->a);
}

/* ---- each tick, and drawing ------------------------------------------------------------------------ */

void TowerObject(OBJECT *o)
{
	if (o->kind == OB_TOWER_LIFT) LiftTick(o); else LampTick(o);
}

void TowerObjectDraw(OBJECT *o, SPRITES *s)
{
	int x = (o->b.x >> 16) - g_cam_x, y = (o->b.y >> 16) - g_cam_y;

	if (y < -SCREEN_H || y > SCREEN_H + 200) return;
	g_z = Z_BEHIND;
	if (o->kind == OB_TOWER_LIFT)
	{
		SpriteDraw(&cables, x, y, 0, s->clut[0], 0);
		g_z = Z_NEAR;
	}
	SpriteDraw(&o->b.a, x, y, 0, s->clut[0], 0);
}
