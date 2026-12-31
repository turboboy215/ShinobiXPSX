/*
	BALL.C - the man with a ball on a chain, enemy 10. The original's routine is at 0x060A1DB0.

	He never leaves his place. When the hero is near he swings the ball, and from further away he
	hits the ground with it, so that rocks fall down (CLIFF.C). He takes five slashes, and after
	each of the first four he gets angry: he glows red and hits the ground four times.
*/
#include "GAME.H"

enum								/* e->b.state, also the animation */
{
	B_STANDS, B_LIFTS, B_WAITS, B_SLAMS, B_SWINGS, B_HURT, B_DIES, B_UPPER, B_LEGS, B_CUT, B_ANGRY, B_REDDENS, B_CALMS
};
enum { P_NOTHING, P_SLAM, P_SWING, P_HURT, P_DEAD, P_ANGRY };		/* e->plan */

/* e->mode = 1: the ground shakes, e->repeats = how often he still does it, e->count = how red he is, or how long he is dead */

#define PX(n)		((n) << 16)

static int Abs(int n) { return n < 0 ? -n : n; }

static void Start(ENEMY *e)
{
	BODY *b = &e->b;

	b->state = B_STANDS;
	AnimStart(&b->a, EnemySet(E_BALL), B_STANDS);
	b->flags &= ~F_NEW;
	b->health = 5;
	e->slash = -1;
	e->home_x = b->x >> 16;
	e->home_y = b->y >> 16;
}

static void Choose(ENEMY *e)
{
	int dx = Abs(e->b.x - g_hero.x) >> 19, dy = Abs(e->b.y - g_hero.y) >> 19;

	if (dy < 5 && dx < 12) e->plan = P_SWING;
	else if (dx < 40) e->plan = P_SLAM;
	else if (dx < 512) e->plan = P_NOTHING;
	if (e->plan == P_SLAM) e->timer = ((Rand() >> 8) / 10 & 3) * 8 + 16;
	if (e->plan == P_SWING) e->timer = ((Rand() >> 8) / 10 & 3) * 8 + 8;
}

/* the ball hits the ground */
static void Slam(ENEMY *e)
{
	BODY	*b = &e->b;
	int		sign = b->a.flags & 3;

	if (sign == 1)
	{
		Sound(SND_BALL);
		Sound(SND_GOD_RISES);
		RocksFall(b->x, PX(g_stage->top - 64));
		Rubble(b->x + (b->flags & F_LEFT ? -PX(88) : PX(88)), b->y, 2);
		e->mode |= 1;
		b->a.flags &= ~1;
	}
	if (e->mode & 1) g_shake = 1;
	if ((b->a.flags & 3) == 2)
	{
		e->mode &= ~1;
		g_shake = 0;
		b->a.flags &= ~2;
	}
}

static void Dead(ENEMY *e)
{
	EnemyDrops(e);
	e->kind = 0;
}

/* an animation has ended. Returns 1 if he is gone */
static int WhatNext(ENEMY *e)
{
	BODY *b = &e->b;

	b->vx = 0;
	e->timer = 0;
	b->a.ended = 0;
	if (e->plan == P_DEAD) { Dead(e); return 1; }
	if (e->plan == P_SLAM && b->state == B_LIFTS)
	{
		e->repeats = (Rand() >> 8) / 10 & 3;
		b->state = B_WAITS;
		return 0;
	}
	if (e->plan == P_SLAM && b->state == B_WAITS && !e->repeats) { b->state = B_SLAMS; return 0; }
	if (e->plan == P_HURT && b->state == B_HURT)
	{
		if (b->health <= 0)
		{
			Sound(SND_BALL_MAN);
			e->count = 0;
			e->plan = P_DEAD;
			b->state = e->slash >= 0 && e->slash <= 3 ? B_CUT : B_DIES;
			return 0;
		}
		e->plan = P_ANGRY;
		e->repeats = 0;
		b->state = B_REDDENS;
		b->flags &= ~F_HURT;
		return 0;
	}
	if (e->plan == P_ANGRY)
	{
		if (b->state == B_REDDENS) { b->state = B_ANGRY; e->repeats = 3; return 0; }
		if (b->state == B_ANGRY && !e->repeats) { b->state = B_CALMS; return 0; }
		if (b->state != B_ANGRY && b->state != B_CALMS) return 0;
		if (b->state == B_CALMS) e->repeats = 0;
	}
	if (!e->repeats) { b->state = B_STANDS; e->plan = P_NOTHING; return 0; }
	b->old_state = -1;								/* once more */
	e->repeats--;
	return 0;
}

void BallTick(ENEMY *e)
{
	BODY *b = &e->b;

	if (b->flags & F_NEW) Start(e);
	if (Abs(b->x - g_view_x - PX(160)) > PX(256) || Abs(b->y - g_view_y - PX(160)) > PX(256))
	{
		if (e->mode & 1) g_shake = 0;
		if (!(b->flags & F_HURT)) return;
	}
	if (b->state == B_STANDS || e->plan == P_ANGRY) EnemyFace(e);
	if (!(g_hero.flags & F_HURT) && EnemyTouch(e, 2, 0)) Sound(SND_HERO_HIT);
	if (!(b->flags & F_HURT))
	{
		e->slash = -1;
		if (HeroHitsEnemy(e) == 2) e->slash = HeroSlash();
	}
	if ((b->flags & F_HURT) && e->plan != P_HURT && e->plan != P_DEAD)
	{
		b->state = B_HURT;
		e->plan = P_HURT;
		b->vx = 0;
		e->repeats = 0;
		if (b->health > 0) Sound(SND_BALL_MAN);
		g_shake = 0;
	}
	if (b->state == B_STANDS)
	{
		if (!e->timer) Choose(e);
		else if (!--e->timer)
		{
			e->repeats = 0;
			if (e->plan == P_SLAM) b->state = B_LIFTS;
			if (e->plan == P_SWING) b->state = B_SWINGS;
		}
	}
	if (e->plan == P_SWING && b->state == B_SWINGS && (b->a.flags & 3) == 1)
	{
		Sound(SND_BALL);
		/* The original adds a wrong number here (its stack pointer), so that nobody ever sees these */
		Rubble(b->x + 0x6003eb4, b->y, 2);
		b->a.flags &= ~1;
	}
	if ((e->plan == P_SLAM && b->state == B_SLAMS) || (e->plan == P_ANGRY && b->state == B_ANGRY)) Slam(e);
	if (b->state == B_CUT && e->count++ >= 31) { Dead(e); return; }
	if (e->plan == P_ANGRY)
	{
		if (b->state == B_REDDENS && e->count < 15) e->count++;
		if (b->state == B_CALMS && e->count > 0) e->count--;
	}
	if (b->a.ended && WhatNext(e)) return;
	BodyMove(b);
	BodyGround(b, 1, 1);
	EnemyNewState(e);
	e->show = 1;
	AnimTick(&b->a);
}

static void Half(ENEMY *e, int anim, int x, int y)
{
	ANIM a;

	AnimStart(&a, e->b.a.spr, anim);
	AnimTick(&a);
	SpriteDraw(&a, x, y, (e->b.flags & F_LEFT) != 0, a.spr->clut[0], e->count >> 3 & 3);
}

void BallDraw(ENEMY *e)
{
	BODY	*b = &e->b;
	SPRITES	*s = b->a.spr;
	int		x = e->home_x - g_cam_x, y = e->home_y - g_cam_y, left = (b->flags & F_LEFT) != 0;

	if (b->state == B_CUT)
	{
		Half(e, B_UPPER, x + (left ? e->count >> 2 : -(e->count >> 2)), y + (e->count >> 2));
		Half(e, B_LEGS, x, y);
		SpriteDraw(&b->a, x, y - 52, left, s->clut[1], e->count >> 3 & 3);
		return;
	}
	SpriteDraw(&b->a, x, y, left, s->clut[e->plan == P_ANGRY ? (e->count >> 2 & 3) + 2 : 0], b->state == B_DIES ? b->a.flags & 3 : 0);
}
