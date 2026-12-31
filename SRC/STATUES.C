/*
	STATUES.C - stage 2-2: the two heads of stone, the beams from their eyes, and the
	birds and leaves around them. They work like the original's routines from 0x0604E6B4 to
	0x0605085C. When both heads are gone, Ukyou comes (UKYOU.C).
*/
#include "GAME.H"

#define PX(n)		((n) << 16)

/* animations of the object set */
#define A_SPARK		0
#define A_BIRD		1
#define A_LEAF		2
#define A_HEAD		3				/* and 4: hit. 5 and 6 = the right one */
#define A_BEAM		8
#define A_TIP		9
#define A_BIRD_UP	10
#define A_EYES		11				/* the eyes open. 12 = the right one's */
#define A_GLOW		13

/* its colours: a row for the birds, stone and beams, and one for the leaves */
#define CL_STONE	0
#define CL_LEAF		1

static int birds;					/* how often birds have flown up already */

static int Abs(int n) { return n < 0 ? -n : n; }

/* a * b / 65536 rounded down, for all numbers (Mul only knows b up to 65536) */
static int Times(int a, int b)
{
	int		minus = (a < 0) != (b < 0);
	u_long	p = a < 0 ? -a : a, q = b < 0 ? -b : b, low, n;

	low = (p & 0xffff) * (q & 0xffff);
	n = ((p >> 16) * (q >> 16) << 16) + (p >> 16) * (q & 0xffff) + (p & 0xffff) * (q >> 16) + (low >> 16);
	if (!minus) return n;
	return -(int)(n + ((low & 0xffff) != 0));
}

/* 65536 * a / b */
static int Over(int a, int b)
{
	int		minus = (a < 0) != (b < 0), i;
	u_long	p = a < 0 ? -a : a, q = b < 0 ? -b : b, n, rest;

	if (!b) return 0;
	n = p / q;
	rest = p % q;
	for (i = 0; i < 16; i++)
	{
		n <<= 1;
		rest <<= 1;
		if (rest >= q) { rest -= q; n++; }
	}
	return minus ? -(int)n : (int)n;
}

/* ---- the heads ----------------------------------------------------------- */
/* timer = ticks it still flashes after a hit.
   v: 0 = ticks to the next beam, 1 = how many there were, 2 = 1 the eyes begin to glow, 2 they
   stop, 3 = how big the glow is, 4 = 1 while it flashes */
#define SMALL_GLOW	0x2000
#define BIG_GLOW	0x12000

static ANIM eyes[2];

static void HeadStart(OBJECT *o, int right)
{
	ObjStart(o, A_HEAD + right * 2, 0);
	o->b.health = 12;
	o->v[0] = right ? 133 : 100;
	o->v[1] = o->v[2] = o->v[4] = 0;
}

static void NextBeam(OBJECT *o, int right)
{
	static u_char	wait[2][7] = { { 122, 126, 142, 167, 138, 126, 117 }, { 126, 117, 155, 126, 105, 167, 0 } };

	o->v[0] = wait[right][o->v[1]];
	if (++o->v[1] > (right ? 5 : 6)) o->v[1] = 0;
}

static void HeadBreaks(OBJECT *o, int right)
{
	static signed char	smoke[6][3] = { { 0, 0, 0 }, { 8, -5, 6 }, { -8, -3, 6 }, { 0, 0, 12 }, { 12, -2, 12 }, { -12, -5, 12 } };
	int					i;

	for (i = 0; i < NUM_OBJECTS; i++) if (g_object[i].kind == (right ? OB_HEAD : OB_HEAD2)) break;
	if (i == NUM_OBJECTS)							/* it was the last one */
	{
		ObjectAdd(OB_BIRD, g_view_x, g_view_y, 0, ITEM_NONE);
		UkyouComes();
	}
	for (i = 0; i < 6; i++) Effect(FX_SMOKE, o->b.x + PX(smoke[i][0]), o->b.y + PX(smoke[i][1]), 0, smoke[i][2]);
	Sound(SND_BURST);
	Score(1000);
	o->kind = 0;
}

static void StoneHeadTick(OBJECT *o)
{
	BODY	*b = &o->b;
	int		right = o->kind == OB_HEAD2;
	ANIM	*eye = &eyes[right];

	if (b->flags & F_NEW) HeadStart(o, right);
	if (!(b->flags & F_HURT) && ObjSlashed(o))
	{
		Sound(SND_HIT);
		b->health -= MagicSlash();
		b->flags |= F_HURT;
	}
	if ((b->flags & F_HURT) && !o->v[4])
	{
		o->v[4] = 1;
		o->timer = 10;
		o->v[2] = 0;
		if (b->health <= 0) { HeadBreaks(o, right); return; }
	}
	if (!o->v[4])
	{
		if (--o->v[0] <= 0)
		{
			o->v[2] = 1;
			o->v[3] = SMALL_GLOW;
			AnimStart(eye, b->a.spr, A_EYES + right);
			NextBeam(o, right);
		}
	}
	else if (--o->timer > 0) AnimStart(&b->a, b->a.spr, A_HEAD + right * 2 + (g_clock & 1));
	else
	{
		AnimStart(&b->a, b->a.spr, A_HEAD + right * 2);
		o->v[4] = 0;
		b->flags &= ~F_HURT;
		NextBeam(o, right);
	}
	if (o->v[2])
	{
		AnimTick(eye);
		if (!eye->ended) ;
		else if (o->v[2] == 1)
		{
			if ((o->v[3] += 0x700) >= BIG_GLOW)
			{
				ObjectAdd(OB_BEAM, b->x + (right ? -PX(1) : PX(3)), b->y - (right ? PX(27) : PX(21)), 0, ITEM_NONE);
				Sound(SND_BEAM);
				o->v[2] = 2;
			}
		}
		else if ((o->v[3] -= 0x1c00) <= SMALL_GLOW) o->v[2] = 0;
	}
	AnimTick(&b->a);
}

/* one of the hero's shurikens: has it hit a head? */
int StatueHit(BODY *star, int damage)
{
	OBJECT	*o;
	int		i;

	for (i = 0, o = g_object; i < NUM_OBJECTS; i++, o++)
	{
		if ((o->kind != OB_HEAD && o->kind != OB_HEAD2 && (o->kind != OB_FALLING || o->timer)) || (o->b.flags & F_HURT)) continue;
		if (Abs(o->b.x - star->x) >= PX(160) || Abs(o->b.y - star->y) >= PX(112)) continue;
		if (!HitTest(&o->b, BOX_BODY, star, BOX_WEAPON)) continue;
		Effect(FX_HIT, g_hit_x, g_hit_y, 0, 0);
		Sound(SND_HIT);
		o->b.flags |= F_HURT;
		o->b.health -= damage;
		return 1;
	}
	return 0;
}

/* ---- the beam ------------------------------------------------------------ */
/* It comes out of the eyes, gets longer until it reaches the floor, and then its other end
   follows.
   v: 0 = its angle, 1 = its length, 65536 = 16 pixels, 2, 3 = where it touches the floor,
   4 = size of the spark there, 5 = ticks until it can hurt again. b.state = 1: touches the floor
   way 1: the fire on the floor afterwards */

static int CanHurt(void)
{
	return !(g_hero.flags & F_HURT) && !g_hero.safe && g_hero.a.frame >= 0;
}

/* the hero does not turn around for this */
static void Burn(void)
{
	if (g_hero.signs & (SIGN_AUTO | SIGN_FROZEN)) return;
	HeroHurt(1, g_hero.flags & F_LEFT ? g_hero.x - 1 : g_hero.x, 0);
}

/* the hero's hit area number i. Returns 0 if it is one that can not be hurt */
static int HeroBox(int i, int *r)
{
	HERO	*h = &g_hero;
	BOX		*k = BOXES(h->a.spr, h->a.frame) + i;

	if (k->kind != BOX_BODY && k->kind != BOX_WEAK) return 0;
	r[0] = h->x + (h->flags & F_LEFT ? -PX(k->x1) : PX(k->x0));
	r[2] = h->x + (h->flags & F_LEFT ? -PX(k->x0) : PX(k->x1));
	r[1] = h->y + PX(k->y0);
	r[3] = h->y + PX(k->y1);
	return 1;
}

/* does the line from the beam's start to x, y go through this area? */
static int Crosses(OBJECT *o, int x, int y, int *r)
{
	int sx = o->b.x, sy = o->b.y, dx = x - sx, dy = y - sy;
	int low = sx < x ? sx : x, high = sx > x ? sx : x, a, b;

	a = sy + Times(Over((r[0] > low ? r[0] : low) - sx, dx), dy);	/* its height at both sides of the area */
	b = sy + Times(Over((r[2] < high ? r[2] : high) - sx, dx), dy);
	if (dx && (a >= r[1] || b >= r[1]) && (a <= r[3] || b <= r[3]) && high >= r[0] && low <= r[2]) return 1;
	return dx >= 0 && dx < 65536 && y > r[1] && y < r[3];			/* straight down */
}

static void BeamEnd(OBJECT *o, int *x, int *y)
{
	*x = o->b.x + (Mul(o->v[1], Cos(o->v[0])) << 4);
	*y = o->b.y - (Mul(o->v[1], Sin(o->v[0])) << 4);
}

/* the floor bursts where the beam was, and birds fly up */
static void FloorBurns(OBJECT *o)
{
	static signed char	place[11][3] =
	{
		{ 0, 8, 0 }, { 18, 8, 0 }, { -22, 8, 0 }, { 12, 18, 0 }, { -14, 20, 0 }, { 0, 26, 10 }, { 0, 28, 10 },
		{ 18, 29, 10 }, { -20, 31, 10 }, { 22, 35, 20 }, { -24, 37, 20 }
	};
	static u_char		many[5] = { 2, 3, 1, 4, 2 };
	OBJECT				*p;
	int					i, x = o->v[2], y = o->v[3] & ~7, left, far;

	for (i = 0; i < 11; i++) Effect(FX_DUST, PX(x + place[i][0]), PX(y - place[i][1]), 0, place[i][2]);
	Sound(SND_FLOOR_BURNS);
	ObjectAdd(OB_BEAM, PX(x), PX(y), 1, ITEM_NONE);

	left = x >= (g_view_x >> 16) + 160;
	x = g_view_x + (left ? PX(240) : PX(80));
	y = g_view_y + PX(224);
	i = many[birds];
	if (++birds > 4) birds = 0;
	for (; i > 0; i--)
	{
		p = ObjectAdd(OB_BIRD, x, y, 2, ITEM_NONE);
		if (p && left) p->b.flags |= F_LEFT;
		far = PX((g_clock >> i & 15) + 10);
		x += left ? -far : far;
		y += PX(5);
	}
}

static void BeamStart(OBJECT *o)
{
	int a = AimAt((g_hero.x >> 16) - (o->b.x >> 16), (g_hero.y >> 16) - (o->b.y >> 16));

	if (a < 150 || a > 234) a = o->b.x >= g_hero.x ? 150 : 234;
	o->b.flags &= ~F_NEW;
	o->timer = 10;
	o->v[0] = a;
	o->v[1] = 65536;
}

static void BeamTick(OBJECT *o)
{
	int x, y, i, r[4];

	if (o->b.flags & F_NEW) BeamStart(o);
	o->v[1] += 0x7320;
	BeamEnd(o, &x, &y);
	if (o->v[5]) o->v[5]--;
	else if (CanHurt())
		for (i = 0; i < FRAMES(g_hero.a.spr)[g_hero.a.frame].boxes; i++)
		{
			if (!HeroBox(i, r) || !Crosses(o, x, y, r)) continue;
			Burn();
			o->v[5] = 15;
			break;
		}
	if (o->b.state) o->v[4] += 0x1800;
	else if (StageTouch(x, y & ~0x7ffff) & T_FLOOR)
	{
		o->b.state = 1;
		i = y & ~0x7ffff;
		o->v[2] = (o->b.x + Times(Over(i - o->b.y, y - o->b.y), x - o->b.x)) >> 16;
		o->v[3] = i >> 16;
	}
	if (--o->timer > 0) return;
	o->b.x += Mul(0x984d0, Cos(o->v[0]));
	o->b.y -= Mul(0x984d0, Sin(o->v[0]));
	x = o->b.x - g_view_x;
	if (x >= -PX(40) && x <= PX(350) && o->b.y - g_view_y <= PX(240)) return;
	if (o->b.state) FloorBurns(o);
	o->kind = 0;
}

static void FireTick(OBJECT *o)
{
	int i, r[4];

	if (o->b.flags & F_NEW) { o->b.flags &= ~F_NEW; o->timer = 25; }
	if (CanHurt())
		for (i = 0; i < FRAMES(g_hero.a.spr)[g_hero.a.frame].boxes; i++)
		{
			if (!HeroBox(i, r)) continue;
			if ((r[0] - o->b.x - PX(20) < 0) == (r[2] - o->b.x + PX(20) < 0)) continue;
			if ((r[1] - o->b.y < 0) == (r[3] - o->b.y + PX(30) < 0)) continue;
			Burn();
			break;
		}
	if (--o->timer <= 0) o->kind = 0;
}

/* ---- birds ---------------------------------------------------------------- */
/* way 0: sends off a flock now and then. 1: one bird of it, far away, moves with the camera.
   2: flies up from below
   v of way 0: 0, 1 = which flock is next. Of way 1: where the camera was. Of way 2: 0 = its angle */

static void Flock(OBJECT *o)
{
	static u_char		many[5] = { 5, 8, 3, 4, 6 };
	static u_char		side[8] = { 0, 1, 0, 0, 1, 0, 1, 1 };
	static signed char	dx[8] = { 0, 7, 7, 14, 14, 14, 21, 21 }, dy[8] = { 0, -2, 3, -5, 0, 3, -6, -4 };
	int					n = many[o->v[0]], left = side[o->v[1]], i;
	OBJECT				*p;

	if (++o->v[0] > 4) o->v[0] = 0;
	if (++o->v[1] > 7) o->v[1] = 0;
	for (i = 0; i < n; i++)
	{
		p = ObjectAdd(OB_BIRD, g_view_x + PX((left ? 300 + dx[i] : 20 - dx[i]) + (g_clock & i)),
			g_view_y + PX(100 + dy[i] + (g_clock >> 2 & i)), 1, ITEM_NONE);
		if (!p) continue;
		if (left) p->b.flags |= F_LEFT;
		p->v[0] = g_view_x >> 16;
		p->v[1] = g_view_y >> 16;
		p->v[2] = i;
	}
}

static void BirdTick(OBJECT *o)
{
	BODY	*b = &o->b;
	int		left = b->flags & F_LEFT, x;

	if (b->flags & F_NEW)
	{
		ObjStart(o, o->way == 2 ? A_BIRD_UP : A_BIRD, 0);
		if (o->way == 0) { o->timer = 60; o->v[0] = o->v[1] = 0; }
		else if (o->way == 1) b->a.step = (g_clock >> o->v[2]) & 3;
		else o->v[0] = left ? 85 : 37;
	}
	if (o->way == 0)
	{
		if (--o->timer == 0) { Flock(o); o->timer = 2500; }
		return;
	}
	if (o->way == 1)
	{
		b->x += left ? -0x2000 : 0x2000;
		x = b->x - PX(o->v[0]);
		if (x < 0 || x > PX(320)) o->kind = 0;
	}
	else
	{
		b->x += Mul(0x30000, Cos(o->v[0]));
		b->y -= Mul(0x30000, Sin(o->v[0]));
		if (b->y < g_view_y) o->kind = 0;
	}
	AnimTick(&b->a);
}

/* ---- leaves --------------------------------------------------------------- */
/* way 0: lets some go now and then. 1: one leaf, v[0] = where it is in its swing, v[1] = its angle
   v of way 0: 0 = side, 1, 2 = place, 3 = swing, 4 = how many: which one of the lists is next */

static int Next(int *n, int many)
{
	int i = *n;

	*n = i + 1 < many ? i + 1 : 0;
	return i;
}

static void LeavesFall(OBJECT *o)
{
	static u_char		side[8] = { 1, 0, 0, 1, 1, 1, 0, 0 }, many[9] = { 3, 2, 4, 3, 3, 4, 2, 6, 5 };
	static signed char	dx[5] = { -25, 25, -30, 15, 40 };
	static short		dy[6] = { -80, -150, -30, -150, -100, -50 };
	static u_char		swing[5] = { 0, 64, 96, 0, 32 };
	int					left = side[Next(&o->v[0], 8)], n = many[Next(&o->v[4], 9)], x = 0, y = 0;
	OBJECT				*p;

	for (; n > 0; n--)
	{
		p = ObjectAdd(OB_LEAF_FALLS, g_view_x + PX((left ? 220 : 100) + x), g_view_y + PX(y), 1, ITEM_NONE);
		x = dx[Next(&o->v[1], 5)];
		y = dy[Next(&o->v[2], 6)];
		if (!p) continue;
		if (left) p->b.flags |= F_LEFT;
		p->v[0] = swing[Next(&o->v[3], 5)];
	}
}

static void LeafFallTick(OBJECT *o)
{
	BODY *b = &o->b;

	if (b->flags & F_NEW)
	{
		ObjStart(o, A_LEAF, 0);
		if (o->way) o->v[1] = b->flags & F_LEFT ? 176 : 208;
		else o->timer = 60;
	}
	if (!o->way)
	{
		if (--o->timer == 0) { LeavesFall(o); o->timer = 200; }
		return;
	}
	b->x += Mul(0x8000, Cos(o->v[1]));
	b->y -= Mul(0x8000, Sin(o->v[1])) + Mul(0x5000, Sin(o->v[0]));
	if (++o->v[0] > 256) o->v[0] -= 256;
	if (b->y > g_view_y + PX(224)) o->kind = 0;
	AnimTick(&b->a);
}

/* -------------------------------------------------------------------------- */

void StatuesStart(void) { birds = 0; }

void StatueObject(OBJECT *o)
{
	switch (o->kind)
	{
	case OB_BIRD:		BirdTick(o); break;
	case OB_LEAF_FALLS:	LeafFallTick(o); break;
	case OB_BEAM:		if (o->way) FireTick(o); else BeamTick(o); break;
	default:			StoneHeadTick(o);
	}
}

/* one picture of another animation, five pixels to the left and to the right */
static void Twice(SPRITES *s, int anim, int x, int y, int flip, int sx, int sy, int angle, int fade)
{
	ANIM a;

	AnimStart(&a, s, anim);
	AnimTick(&a);
	SpriteFree(&a, x - 5, y, flip, sx, sy, angle, s->clut[CL_STONE], fade);
	SpriteFree(&a, x + 5, y, flip, sx, sy, angle, s->clut[CL_STONE], fade);
}

static void BeamDraw(OBJECT *o, SPRITES *s, int x, int y)
{
	ANIM	a;
	int		ex, ey;

	if (o->way) return;
	g_z = Z_DOOR;
	if (o->b.state && o->v[4])						/* the spark on the floor */
	{
		AnimStart(&a, s, A_SPARK);
		AnimTick(&a);
		SpriteFree(&a, o->v[2] - g_cam_x, o->v[3] - g_cam_y, 0, o->v[4] >> 4, o->v[4] >> 4, 0, s->clut[CL_STONE], 0);
	}
	BeamEnd(o, &ex, &ey);
	Twice(s, A_TIP, (ex >> 16) - g_cam_x, (ey >> 16) - g_cam_y, 0, ONE, ONE, -o->v[0], 0);
	Twice(s, A_BEAM, x, y, 0, o->v[1] >> 4, ONE, -o->v[0], 0);
}

void StatueObjectDraw(OBJECT *o, SPRITES *s)
{
	int x = (o->b.x >> 16) - g_cam_x, y = (o->b.y >> 16) - g_cam_y, left = (o->b.flags & F_LEFT) != 0, right, angle;

	switch (o->kind)
	{
	case OB_BIRD:
		g_z = Z_HILLS;
		if (o->way == 1)
			SpriteFree(&o->b.a, (o->b.x >> 16) - o->v[0], (o->b.y >> 16) - o->v[1] + 8, left, ONE / 2, ONE / 2, 0, s->clut[CL_STONE], 0);
		if (o->way == 2)
		{
			angle = o->v[0] > 64 ? o->v[0] + 128 : o->v[0];
			SpriteFree(&o->b.a, x, y, left, ONE, ONE, -angle, s->clut[CL_STONE], 0);
		}
		return;
	case OB_LEAF_FALLS:
		g_z = Z_HILLS;
		if (o->way) SpriteFree(&o->b.a, x, y, left, ONE, ONE, -o->v[0], s->clut[CL_LEAF], 0);
		return;
	case OB_BEAM:
		BeamDraw(o, s, x, y);
		return;
	}
	right = o->kind == OB_HEAD2;
	g_z = Z_FAR;
	SpriteDraw(&o->b.a, x, y, left, s->clut[CL_STONE], 0);
	if (!o->v[2]) return;
	g_z = Z_BEHIND;
	SpriteDraw(&eyes[right], x, y, left, s->clut[CL_STONE], 0);
	if (!eyes[right].ended) return;
	g_z = Z_DOOR;									/* the original shows the glow on every second tick */
	Twice(s, A_GLOW, x + (right ? -1 : 3), y - (right ? 27 : 21), left, o->v[3] >> 4, o->v[3] >> 4, 0, 1);
}
