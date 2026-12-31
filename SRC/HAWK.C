/*
	HAWK.C - the hawks of stage 8-1, enemy 11. The original's routine is at 0x060A2B6E, the feathers'
	at 0x060A3D48.

	A hawk first flies past far behind, in front of the mountains, where nothing can hit it. Then it
	comes back at its own height, thinks for a moment, and dives at the hero if he is below it, or
	else circles above him. When it is dead, another one comes once he is far enough away.
*/
#include "GAME.H"

enum								/* e->b.state, also the animation */
{
	H_FLIES, H_WAITS, H_UNUSED, H_TURNS, H_DIVES, H_CLIMBS, H_HIT, H_FALLS, H_HALVES, H_FAR, H_CUT, H_UNUSED2, H_READY, H_FEATHER
};
enum								/* e->plan */
{
	P_THINK, P_DIVE, P_CIRCLE, P_WAIT, P_HIT, P_DEAD, P_FAR, P_GONE, P_BRAKE
};

/* e->mode */
#define M_DIVED		1
#define M_TIRED		2
#define M_WAITED	4
#define M_THERE		8				/* on the way to the place he circles around */
#define M_RIGHT		16				/* it came from the right */
#define M_AGAIN		32				/* it has been dead */
#define M_SEEN		64

/* e->speed, e->order = its angle, e->told and e->which = where it wants to go,
   e->count = ticks for several things, e->home_x and e->home_y = where it was at first (pixels) */

#define PX(n)		((n) << 16)
/* how far the mountains behind have moved. The original only works that out after the hawks have had their turn */
#define FAR_X		Mul(g_view_was, g_stage->layer[2].rate_x << 8)
#define DRAWN_X		Mul(g_view_x, g_stage->layer[2].rate_x << 8)
#define FAR_Y		((g_view_y >> 8) * g_stage->layer[2].rate_y + PX(g_stage->layer[2].y))

static int Abs(int n) { return n < 0 ? -n : n; }

/* looks at the hero. 1 = it had to turn around for that */
static int Faces(ENEMY *e)
{
	int was = e->b.flags & F_LEFT;

	EnemyFace(e);
	return (e->b.flags & F_LEFT) != was;
}

static void Wait(ENEMY *e)
{
	e->plan = P_WAIT;
	e->b.state = H_WAITS;
	e->b.vx = e->b.vy = 0;
}

static void Start(ENEMY *e)
{
	BODY *b = &e->b;

	b->state = H_FAR;
	AnimStart(&b->a, EnemySet(E_HAWK), H_FAR);
	b->health = 1;
	e->count = e->speed = e->told = e->which = e->order = 0;
	e->slash = -1;
	e->plan = P_FAR;
	b->flags = (b->flags & ~(F_NEW | F_LEFT)) | F_NOGRAVITY | F_HURT;
	e->mode |= M_DIVED;
	if (e->mode & M_AGAIN)
	{
		b->x = PX(e->home_x);
		b->y = PX(e->home_y);
	}
	else
	{
		e->home_x = b->x >> 16;
		e->home_y = b->y >> 16;
	}
	e->mode &= ~(M_RIGHT | M_SEEN);
	if (g_hero.x > b->x) { e->mode |= M_RIGHT; b->flags |= F_LEFT; }
}

/* flies on in its direction */
static void Fly(ENEMY *e)
{
	e->b.vx = Mul(e->speed << 8, Cos(e->order));
	e->b.vy = Mul(-(e->speed << 8), Sin(e->order));
}

static void Aim(ENEMY *e, int x, int y)
{
	e->told = x;
	e->which = y;
	e->order = AimAt(x - (e->b.x >> 16), y - (e->b.y >> 16)) + 128 & 255;
}

/* turns, but not further than a bit above its way ahead */
static void Turn(ENEMY *e, int n)
{
	if (e->b.flags & F_LEFT) { if ((e->order + 128 & 255) > 80) e->order -= n; }
	else if (e->order < 176) e->order += n;
	e->order &= 255;
}

static void Think(ENEMY *e)
{
	BODY	*b = &e->b;
	int		dx = Abs(b->x - g_hero.x) >> 19, dy = Abs(b->y - g_hero.y) >> 19, x, y;

	if (Faces(e))
	{
		b->flags ^= F_LEFT;							/* it turns first */
		Wait(e);
		e->mode |= M_WAITED;
		return;
	}
	if (b->y < g_hero.y && dx >= 2 && dx < 50 && dy >= 10 && dy < 50)
	{
		e->plan = P_DIVE;
		b->state = H_DIVES;
		e->speed = 0x400;
		e->mode |= M_DIVED;
		Aim(e, g_hero.x >> 16, (g_hero.y >> 16) - 32);
		return;
	}
	e->plan = P_CIRCLE;
	b->state = H_FLIES;
	e->speed = 0x380;
	e->mode = (e->mode & ~M_DIVED) | M_THERE;
	x = ((Rand() >> 8) / 7 & 63) + 100;
	y = (Rand() >> 8) / 7 & 63;
	if (b->flags & F_LEFT) x = -x;
	if (b->y - g_hero.y > PX(32)) y = -64 - y;
	Aim(e, x + (g_hero.x >> 16), y - 80 + (g_hero.y >> 16));
}

static void Dive(ENEMY *e)
{
	BODY *b = &e->b;

	if (b->state == H_DIVES)
	{
		if (g_hero.y > b->y - PX(48) && g_hero.y < b->y + PX(16) && (b->flags & F_LEFT ? b->x < g_hero.x : b->x > g_hero.x))
		{
			b->state = H_CLIMBS;					/* it has missed him */
			e->told = b->x >> 16;
			e->which = b->y >> 16;
			return;
		}
		if (e->speed < 0x500) e->speed += 0x80;
	}
	if (b->state == H_CLIMBS)
	{
		Turn(e, 4);
		if (e->speed > 0x300) e->speed -= 0x40;
	}
	if (b->state == H_FLIES)
	{
		Turn(e, 4);
		if (e->speed > 0x200) e->speed -= 0x40;
	}
	Fly(e);
	if (b->state == H_FLIES) b->vx /= 2;
	b->vx = -b->vx;
}

static void Circle(ENEMY *e)
{
	BODY *b = &e->b;

	if (e->mode & M_THERE)
	{
		if (e->speed < 0x600) e->speed += 0x140;
		if (Abs(b->x - g_hero.x) < PX(64))
		{
			e->mode &= ~M_THERE;
			e->told = b->x >> 16;
			e->which = b->y >> 16;
		}
		Fly(e);
	}
	else
	{
		Turn(e, 1);
		if (e->speed > 0x300) e->speed -= 0x20;
		if (Abs(PX(e->told) - b->x) > PX(100) || Abs(PX(e->which) - b->y) > PX(80)) e->plan = P_BRAKE;
		Fly(e);
		e->count++;
	}
	b->vx = -b->vx;
}

/* far behind. b.x moves along with the mountains there. Returns 1 when it comes back near */
static int FarAway(ENEMY *e)
{
	BODY *b = &e->b;

	if (b->state != H_FAR) return 0;
	b->x += e->mode & M_RIGHT ? -PX(3) : PX(3);
	if (Abs(FAR_X - b->x) < PX(352)) { e->count += 2; return 0; }
	Wait(e);
	if (e->mode & M_RIGHT)
	{
		b->flags |= F_LEFT;
		b->x = g_view_x - PX(160);
	}
	else b->x = g_view_x + PX(480);
	b->y = PX(e->home_y);
	b->flags &= ~F_HURT;
	return 1;
}

static void Dead(ENEMY *e)
{
	e->plan = P_GONE;
	EnemyDrops(e);
	e->mode |= M_AGAIN;
}

/* an animation has ended. Returns 1 if the hawk is gone */
static int WhatNext(ENEMY *e)
{
	BODY *b = &e->b;

	b->a.ended = 0;
	switch (e->plan)
	{
	case P_DIVE:
		if (b->state == H_DIVES)
		{
			b->state = H_CLIMBS;
			e->told = b->x >> 16;
			e->which = b->y >> 16;
		}
		else if (b->state == H_CLIMBS) b->state = H_FLIES;
		else if (b->state == H_FLIES) Wait(e);
		break;
	case P_CIRCLE:
		if ((e->mode & M_TIRED) && (e->mode & M_WAITED)) { e->mode &= ~M_TIRED; Wait(e); }
		else b->old_state = -1;						/* once more */
		break;
	case P_DEAD:
		Dead(e);
		return 1;
	case P_HIT:
		if (b->health > 0)
		{
			e->plan = P_CIRCLE;
			b->state = H_FLIES;
			e->mode &= ~M_DIVED;
			b->flags &= ~F_HURT;
			break;
		}
		e->count = 0;
		Sound(SND_HAWK);
		e->plan = P_DEAD;
		b->state = e->slash >= 0 && e->slash <= 3 ? H_CUT : H_FALLS;
		break;
	case P_WAIT:
		if (b->state == H_WAITS)
		{
			if (Faces(e)) { b->flags ^= F_LEFT; b->state = H_TURNS; }
			else b->state = H_READY;
		}
		else if (b->state == H_TURNS)
		{
			if (Faces(e)) b->state = H_READY;
			else { b->flags ^= F_LEFT; b->old_state = 0; }
		}
		else if (b->state == H_UNUSED) b->state = H_READY;
		else if (b->state == H_READY)
		{
			e->plan = P_THINK;
			e->speed = 0;
			e->mode = (e->mode & ~M_WAITED) | M_DIVED;
		}
		break;
	}
	return 0;
}

static void Feather(int x, int y)
{
	BODY *s = StarThrow(STAR_FEATHER, x, y, 128, 0);

	if (s) s->state = (Rand() >> 8) / 7 & 7; else Rand();
}

/* returns 0 when nothing of it is on the screen */
static int Lives(ENEMY *e)
{
	BODY	*b = &e->b;
	int		d, done;

	if (b->flags & F_NEW) Start(e);
	if (e->plan == P_GONE && Abs(PX(e->home_x) - g_view_x - PX(160)) > PX(512)) b->flags |= F_NEW;
	d = Abs(b->x - g_view_x - PX(160));
	if (d > PX(384))
	{
		if (!(b->flags & F_HURT)) { if (d > PX(512)) return 0; }
		else if (e->plan == P_FAR && !(e->mode & M_SEEN)) return 0;
	}
	else if (e->plan == P_FAR && !(e->mode & M_SEEN))
	{
		e->mode |= M_SEEN;
		b->x = FAR_X + (e->mode & M_RIGHT ? PX(351) : 0);
	}
	if (e->plan == P_GONE) return 0;

	if (!(g_hero.flags & F_HURT) && EnemyTouch(e, 1, 0)) Sound(SND_HERO_HIT);
	if (!(b->flags & F_HURT))
	{
		e->slash = -1;
		if (HeroHitsEnemy(e) == 2) e->slash = HeroSlash();
	}
	if ((b->flags & F_HURT) && (e->plan < P_HIT || e->plan == P_BRAKE))
	{
		b->state = H_HIT;
		e->plan = P_HIT;
		b->vx = b->vy = 0;
		e->mode &= ~(M_DIVED | M_TIRED);
		Feather(b->x + PX(16), b->y - PX(16));
		Feather(b->x - PX(16), b->y + PX(16));
		Feather(b->x, b->y);
		if (b->health > 0) Sound(SND_HAWK);
	}
	if (e->plan == P_THINK) Think(e);

	done = 0;
	if (e->plan == P_DIVE)
	{
		d = b->state;
		Dive(e);
		done = d == H_DIVES && b->state == H_CLIMBS;
	}
	else if (e->plan == P_CIRCLE) Circle(e);
	else if (e->plan == P_FAR) done = FarAway(e);
	else if (e->plan == P_DEAD)
	{
		if (b->state == H_CUT)
		{
			if (e->count >= 63) { Dead(e); return 0; }
			e->count++;
		}
		b->vy -= 0x6f00;
	}
	if (e->plan == P_BRAKE && !done)
	{
		e->speed -= 0x20;
		if (e->speed <= 0)
		{
			Wait(e);
			e->count = 0;
			e->mode |= M_WAITED;
			done = 1;
		}
		else
		{
			Fly(e);
			b->vx = -b->vx;
		}
	}
	if (!done && b->a.ended && WhatNext(e)) return 0;
	BodyMove(b);
	EnemyNewState(e);
	return 1;
}

void HawkTick(ENEMY *e)
{
	if (!Lives(e)) return;
	e->show = 1;
	AnimTick(&e->b.a);
}

static void Half(ENEMY *e, int step, int x, int y)
{
	ANIM a;

	AnimStart(&a, e->b.a.spr, H_HALVES);
	a.step = step;
	AnimTick(&a);
	SpriteDraw(&a, x, y, (e->b.flags & F_LEFT) != 0, a.spr->clut[0], e->count >> 4 & 3);
}

void HawkDraw(ENEMY *e)
{
	BODY	*b = &e->b;
	SPRITES	*s = b->a.spr;
	int		x = (b->x >> 16) - g_cam_x, y = (b->y >> 16) - g_cam_y, left = (b->flags & F_LEFT) != 0, d = e->count * 0x1800;

	g_z = Z_INSIDE;									/* in front of everything */
	if (e->plan == P_FAR)
	{
		g_z = Z_LAYER(1) + 8;						/* and here between the mountains and the rocks */
		SpriteDraw(&b->a, (b->x - DRAWN_X) >> 16, e->home_y - (FAR_Y >> 16) + (SCREEN_H - 224) / 2, left, s->clut[0], 0);
	}
	else if (b->state == H_CUT)
	{
		Half(e, 0, ((b->x + (left ? d : -d)) >> 16) - g_cam_x, ((b->y + d) >> 16) - g_cam_y);
		Half(e, 1, x, y);
		SpriteDraw(&b->a, x, y, left, s->clut[1], e->count >> 4 & 3);
	}
	else SpriteDraw(&b->a, x, y, left, s->clut[0], 0);
	g_z = Z_SPRITES;
}

/* ---- the feathers ------------------------------------------------------------------------- */
/* b.state = which of eight ways to fall, s->angle = how far it has swung */

void FeatherTick(STAR *s)
{
	/* how wide it swings at least, and how high */
	static int	swing[8][2] =
	{
		{ 0xa000, 0x12000 }, { 0x8000, 0x10000 }, { 0x10000, 0x13000 }, { 0xc000, 0x10000 },
		{ 0x13000, 0x14800 }, { 0x11000, 0x12800 }, { 0x15000, 0x13200 }, { 0x1c000, 0x14300 }
	};
	BODY		*b = &s->b;
	int			n = b->state & 7, wide, sine;

	if (b->flags & F_NEW)
	{
		AnimStart(&b->a, EnemySet(E_HAWK), H_FEATHER);
		b->flags &= ~F_NEW;
	}
	wide = ((Rand() >> 8) / 7 & 0xf000) + swing[n][0];
	sine = n & 1 ? Sin(s->angle) : Cos(s->angle);
	b->vy = Mul(swing[n][1], sine);
	b->vx = Mul(wide, sine);
	b->y += 0x10000 + (s->angle & 128 ? -b->vy : b->vy);
	b->x += s->angle & 64 ? -b->vx : b->vx;
	s->angle++;
	AnimTick(&b->a);
	if (b->a.ended) s->used = 0;
}

void FeatherDraw(STAR *s, int x, int y)
{
	if (!s->b.a.spr) return;
	g_z = Z_NEAR;
	SpriteTurned(&s->b.a, x, y, -s->angle & 255, s->b.a.spr->clut[0], s->b.a.flags & 3);
	g_z = Z_SPRITES;
}
