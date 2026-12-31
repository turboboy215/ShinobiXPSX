/*
	STAFF.C - the fighter with a staff, enemy 4. The original's routine is at
	0x06067406. He comes out of the doors, stays near his home, and takes one hit
	of the sword or two shurikens.
	  way 0  leaps at the hero with the staff
	  way 1  waits with the staff ready and thrusts when the hero comes close
	  way 2  drops from the roof onto the cart in stage 5-1, and strikes when the hero is near
*/
#include "GAME.H"

enum								/* e->b.state, also the animation */
{
	Q_STAND = 0, Q_READY_UP = 1, Q_READY = 2, Q_READY_DOWN = 3,
	Q_FALL = 4, Q_LAND = 5, Q_LEAP = 6, Q_AIR_ATTACK = 7, Q_AIR_AFTER = 8,
	Q_RUN = 9, Q_THRUST = 10, Q_HURT = 11, Q_DIES = 12, Q_CUT = 13, Q_CUT_HALF = 14,
	Q_WALK = 15, Q_HOP_BACK = 16, Q_HOP_LAND = 17, Q_GUARDED = 18,
	Q_COMES_OUT = 19				/* only in stage 4-1: from behind a panel or a screen. All start like this there */
};
/* e->mode */
#define M_CLIMB		1				/* this leap is only to get over a wall */
#define M_AWAY		2				/* walks away from the hero, not back home */

#define PX(n)		((n) << 16)
#define WALK		0x13300
#define RUN			0x1cc80

static int Abs(int n) { return n < 0 ? -n : n; }
static int ToHero(ENEMY *e) { return Abs(e->b.x - g_hero.x); }
static int FromHome(ENEMY *e) { return Abs(g_hero.x - e->home_x); }

static void NewState(ENEMY *e, int state, int timer)
{
	e->b.state = state;
	e->timer = timer;
}

static void Restart(ENEMY *e)
{
	e->b.a.ended = 0;
	e->b.a.step = 0;
	e->b.a.count = 0;
}

/* a speed forwards */
static int Ahead(ENEMY *e, int speed)
{
	return e->b.flags & F_LEFT ? -speed : speed;
}

static void FaceHero(ENEMY *e)
{
	e->b.flags &= ~F_LEFT;
	if (g_hero.x < e->b.x) e->b.flags |= F_LEFT;
}

/* a sword right in front of him: back! */
static void MaybeHopBack(ENEMY *e)
{
	if ((g_hero.flags & F_LEFT) == (e->b.flags & F_LEFT)) return;
	if (ToHero(e) >= PX(80) || Abs(e->b.y - g_hero.y) >= PX(40) || HeroSlash() == 6) return;
	e->b.state = Q_HOP_BACK;
}

static void Leap(ENEMY *e)
{
	EnemyLeap(e, 0x86500, 0xacb00, 81);
	e->b.state = Q_LEAP;
	e->mode &= ~M_CLIMB;
}

/* over a wall. Returns 1 if there is one */
static int MaybeClimb(ENEMY *e)
{
	if (!(e->b.touch & (T_LEFT | T_RIGHT))) return 0;
	e->b.flags &= ~F_LEFT;
	e->plan = 32;
	if (!(e->b.touch & T_RIGHT)) { e->b.flags |= F_LEFT; e->plan = -32; }
	NewState(e, Q_LEAP, 12);
	e->mode |= M_CLIMB;
	return 1;
}

/* the hero is far from his home, and it is behind him: he goes back. Returns 1 if so */
static int MaybeGoHome(ENEMY *e)
{
	int x = e->b.x;

	if (!((e->home_x < x && x < g_hero.x) || (e->home_x > x && x > g_hero.x))) return 0;
	e->b.state = Q_WALK;
	e->mode &= ~M_AWAY;
	return 1;
}

static int TooClose(ENEMY *e)
{
	if (ToHero(e) >= PX(60)) return 0;
	e->b.state = Q_WALK;
	e->mode |= M_AWAY;
	return 1;
}

/* an animation has ended. Returns 1 if he is gone */
static int WhatNext(ENEMY *e)
{
	int second = e->way == 1;

	switch (e->b.state)
	{
	case Q_READY_UP:	NewState(e, Q_READY, second ? 17 : 50); break;
	case Q_LAND:		e->b.state = Q_READY_DOWN; break;
	case Q_THRUST:		NewState(e, Q_READY, 50); break;
	case Q_READY_DOWN:	NewState(e, Q_STAND, 25); break;
	case Q_AIR_AFTER:
		if (!second && !TooClose(e)) NewState(e, Q_STAND, 25);
		break;
	case Q_HOP_LAND:
		if (second || !TooClose(e)) NewState(e, Q_STAND, 25);
		break;
	case Q_GUARDED:		NewState(e, Q_STAND, 8); break;
	case Q_COMES_OUT:	NewState(e, Q_STAND, 25); break;
	case Q_HURT:
		if (e->b.flags & F_AIR) { Restart(e); break; }
		e->b.flags &= ~F_HURT;
		NewState(e, Q_STAND, 25);
		break;
	case Q_DIES:
		EnemyDrops(e);
		e->kind = 0;
		return 1;
	}
	return 0;
}

static void Stand(ENEMY *e)
{
	int d, second = e->way == 1;

	FaceHero(e);
	MaybeHopBack(e);
	if (second && (e->b.a.flags & 3) != 1) return;
	if (FromHome(e) >= (second ? PX(320) : PX(230)) && e->b.x >> 16 != e->home_x >> 16)
	{
		if (MaybeGoHome(e)) return;
	}
	else if (TooClose(e)) return;
	d = e->b.y - g_hero.y;
	if (ToHero(e) >= PX(230) || d < -PX(3) || d >= PX(100)) return;
	if (second || ToHero(e) >= PX(150)) e->b.state = Q_RUN;
	else if (--e->timer == 0) Leap(e);
}

/* way 1: the staff is ready */
static void Ready(ENEMY *e)
{
	int d = ToHero(e);

	if ((e->b.a.flags & 3) == 1)
		if ((e->b.x >= g_hero.x) != ((e->b.flags & F_LEFT) != 0) || d >= PX(101) || d < PX(60))
		{
			e->b.state = Q_READY_DOWN;
			return;
		}
	if (d < PX(101) && e->b.y - g_hero.y < PX(40))
	{
		if (--e->timer == 0) e->b.state = Q_THRUST;
	}
	else e->timer = 1;
}

/* in the air, on the way to the hero or over a wall */
static void Leaping(ENEMY *e)
{
	BODY	*b = &e->b;
	int		d;

	if (e->mode & M_CLIMB)
	{
		if ((b->a.flags & 3) == 1)
		{
			if (--e->timer == 0 || b->x >> 16 != b->old_x >> 16) b->a.flags = (b->a.flags & ~3) | 2;
			else b->vy = 0x60000;					/* up along the wall */
		}
		if (b->flags & F_AIR)
		{
			b->vx = e->plan << 12;
			if (b->vy < 0) b->state = Q_FALL;
		}
		else if ((b->a.flags & 3) == 2) b->state = Q_LAND;
		return;
	}
	if (e->way == 1) return;
	if (b->flags & F_AIR)
	{
		d = b->flags & F_LEFT ? b->x - g_hero.x : g_hero.x - b->x;
		if (b->vy <= 0 && Abs(b->y - g_hero.y) < PX(100) && d < PX(60) && d >= 0) { b->state = Q_AIR_ATTACK; return; }
	}
	else if ((b->a.flags & 3) == 2) b->state = Q_LAND;
	if ((b->a.flags & 3) == 1)						/* off the ground */
	{
		b->vy = e->hop << 12;
		b->vx = e->plan << 12;
		if (b->vy < 0x70000) b->vy = 0x70000;
		if (b->vy > 0x90000) b->vy = 0x90000;
		b->a.flags = (b->a.flags & ~3) | 2;
	}
}

static void Run(ENEMY *e)
{
	BODY *b = &e->b;

	FaceHero(e);
	b->vx = Ahead(e, RUN);
	if (b->vy) { b->state = Q_FALL; e->plan = 0; return; }
	MaybeHopBack(e);
	if (MaybeClimb(e)) return;
	if (e->way != 1 && ToHero(e) < PX(150)) { Leap(e); return; }
	if (e->way == 1 && ToHero(e) < PX(101)) { b->state = Q_READY_UP; return; }
	if (FromHome(e) >= PX(320)) MaybeGoHome(e);
	else if (e->way != 1) TooClose(e);
}

static void Walk(ENEMY *e)
{
	BODY	*b = &e->b;
	int		home = e->home_x, d;

	if (e->mode & M_AWAY)
	{
		b->flags |= F_LEFT;
		if (b->x < g_hero.x) b->flags &= ~F_LEFT;
	}
	else if (b->x < home)
	{
		b->flags |= F_LEFT;
		if (b->x < g_hero.x) { NewState(e, Q_STAND, 2); return; }
	}
	else
	{
		b->flags &= ~F_LEFT;
		if (g_hero.x < b->x) { NewState(e, Q_STAND, 2); return; }
	}
	if (b->vy) { b->state = Q_FALL; e->plan = 0; return; }
	MaybeHopBack(e);
	if (MaybeClimb(e)) return;
	if (e->mode & M_AWAY)
	{
		if (ToHero(e) >= PX(80)) NewState(e, Q_STAND, 25);
		else b->vx = b->x >= g_hero.x ? WALK : -WALK;
		return;
	}
	d = b->x - home;
	if (Abs(d) < WALK) { b->x = home; NewState(e, Q_STAND, 25); }
	else b->vx = d >= 0 ? -WALK : WALK;
}

static void Act(ENEMY *e)
{
	BODY *b = &e->b;

	switch (b->state)
	{
	case Q_STAND:	Stand(e); break;
	case Q_COMES_OUT: FaceHero(e); break;
	case Q_READY:	if (e->way == 1) Ready(e); break;
	case Q_FALL:
		if (b->flags & F_AIR) b->vx = e->plan << 12; else b->state = Q_LAND;
		break;
	case Q_LEAP:	Leaping(e); break;
	case Q_AIR_ATTACK:
		if (e->way != 1 && !(b->flags & F_AIR) && (b->a.flags & 3) == 1) b->state = Q_AIR_AFTER;
		break;
	case Q_RUN:		Run(e); break;
	case Q_DIES:
	case Q_CUT:		if (b->flags & F_AIR) Restart(e); break;
	case Q_WALK:	Walk(e); break;
	case Q_HOP_BACK:
		if ((b->a.flags & 3) == 1)
		{
			b->a.flags &= ~3;
			b->vx = Ahead(e, -0x39900);
			b->vy = 0x4cc00;
		}
		else if (!(b->flags & F_AIR)) b->state = Q_HOP_LAND;
		break;
	case Q_GUARDED:
		if ((b->a.flags & 3) == 1) b->vx = Ahead(e, -0x26600);
		break;
	}
}

static void Hurt(ENEMY *e, int hit)
{
	int slash = hit == 2 ? HeroSlash() : 4;

	if (e->b.health > 0) e->b.state = Q_HURT;
	else if (slash == 4 || slash == 5) e->b.state = Q_DIES;
	else
	{
		e->b.state = Q_CUT;
		AnimStart(&e->half, e->b.a.spr, Q_CUT_HALF);
	}
	EnemyNewState(e);
	Sound(SND_STAFF_HURT);
}

/* the lower half after a cut. Returns 1 when that is over */
static int HalfEnds(ENEMY *e)
{
	if (e->b.state != Q_CUT || (e->b.a.flags & 3) != 1) return 0;
	AnimTick(&e->half);
	if (e->half.ended)
	{
		EnemyDrops(e);
		e->kind = 0;
		return 1;
	}
	e->fade = e->half.flags & 3;
	return 0;
}

/* way 2 */
static void DropsIn(ENEMY *e)
{
	BODY	*b = &e->b;
	int		hit;

	if (b->flags & F_NEW)
	{
		AnimStart(&b->a, EnemySet(E_STAFF), b->state = Q_READY);
		b->flags &= ~F_NEW;
		b->health = e->timer = 2;
		FaceHero(e);
	}
	if (Abs(b->x - g_view_x - PX(160)) > PX(512)) { e->kind = 0; return; }
	if ((Abs(b->x - g_view_x - PX(160)) >= PX(256) || Abs(b->y - g_view_y - PX(112)) >= PX(256)) &&
		!(b->flags & (F_HURT | F_AIR))) return;
	if (EnemyHitsHero(e, 1) == 1) g_hero.signs |= SIGN_SMALL;
	hit = HeroHitsEnemy(e);
	if ((b->flags & F_HURT) && b->state != Q_HURT && b->state != Q_DIES && b->state != Q_CUT) Hurt(e, hit);
	b->vx = 0;
	if (b->a.ended) switch (b->state)
	{
	case Q_READY_UP:
	case Q_LAND:	NewState(e, Q_READY, 2); break;
	case Q_THRUST:	NewState(e, Q_READY, 50); break;
	case Q_HURT:
		if (b->flags & F_AIR) { Restart(e); break; }
		b->flags &= ~F_HURT;
		b->state = Q_READY_UP;
		break;
	case Q_DIES:
		EnemyDrops(e);
		e->kind = 0;
		return;
	}
	else switch (b->state)
	{
	case Q_READY:
		if (b->vy) b->state = Q_FALL;
		else if (ToHero(e) >= PX(105)) e->timer = 1;
		else if (--e->timer == 0) b->state = Q_THRUST;
		else FaceHero(e);
		break;
	case Q_FALL:
		FaceHero(e);
		if (!(b->flags & F_AIR)) b->state = Q_LAND;
		break;
	case Q_DIES:
	case Q_CUT:		if (b->flags & F_AIR) Restart(e); break;
	}
	BodyMove(b);
	if (g_stage->number == STAGE_5_1) BodyFloats(b, 3, 8);		/* only the cart stops him */
	else BodyGround(b, 3, 8);
	EnemyNewState(e);
	e->show = 1;
	e->fade = b->state == Q_DIES ? b->a.flags & 3 : 0;
	if (HalfEnds(e)) return;
	AnimTick(&b->a);
}

void StaffTick(ENEMY *e)
{
	BODY	*b = &e->b;
	int		hit, second = e->way == 1, width;

	if (e->way == 2) { DropsIn(e); return; }
	if (b->flags & F_NEW)
	{
		b->state = g_stage->number == STAGE_4_1 ? Q_COMES_OUT : Q_STAND;
		if (!second) e->timer = b->state == Q_STAND ? 2 : 32;
		AnimStart(&b->a, EnemySet(E_STAFF), b->state);
		b->flags &= ~F_NEW;
		b->health = 2;
		e->home_x = b->x & ~0xffff;
	}
	if ((Abs(b->x - g_view_x - PX(160)) >= PX(256) || Abs(b->y - g_view_y - PX(112)) >= PX(256)) &&
		!(b->flags & (F_HURT | F_AIR))) return;
	EnemyHitsHero(e, 1);
	hit = HeroHitsEnemy(e);
	if (hit == 1 && !(b->flags & F_AIR)) b->state = Q_GUARDED;
	if ((b->flags & F_HURT) && b->state != Q_HURT && b->state != Q_DIES && b->state != Q_CUT) Hurt(e, hit);
	if (!(b->flags & F_AIR)) b->vx = 0;
	if (b->a.ended) { if (WhatNext(e)) return; }
	else Act(e);

	width = b->state == Q_STAND ? 1 : 3;
	BodyMove(b);
	if (second) EnemyInside(e);
	BodyGround(b, width, 8);
	if (!second) EnemyInside(e);
	EnemyNewState(e);

	e->show = 1;
	e->fade = b->state == Q_DIES ? b->a.flags & 3 : 0;
	if (HalfEnds(e)) return;
	AnimTick(&b->a);
}
