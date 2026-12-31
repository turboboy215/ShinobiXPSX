/*
	NINJA.C - the ninja, enemy 1. The original's routine is at 0x0608FC78.

	He throws shurikens: standing, crouching, or down from a jump. What he does
	before that depends on e->way, the number from the stage's list:
	  0  stands and waits
	  2  hides until the hero is near, attacks three times, hides again
	  4  drops from above when the hero is near
	  5  leaps out of the water under a bridge
	  6  takes two hits, throws without hiding, and often jumps out of the way
	  7  not a ninja himself: leads a squad of four and tells them when to throw
	  8  one of the squad
	  9  as 0, but when the hero is near he may jump up or down to another floor
	 10  drops from above right next to the hero
	 12  leaps out of a boat. In stage 5-1 he comes out of the water or from the roof, and only once
	  3  runs in from the right, stops, and then is as 0. 11 comes from the left. Both only in stage 5-2
	2, 4, 5, 10 and 12 come back later, but in stage 5-2 none does. The ways 3 and 11 also belong to
	later stages, where they do more. That is not here yet.
*/
#include "GAME.H"

enum								/* e->b.state, also the animation */
{
	N_STAND = 0, N_DUCK = 1, N_CROUCH = 2, N_GET_UP = 3,
	N_JUMP = 4, N_FALL = 5, N_LAND = 6,
	N_RUN = 7, N_STOP = 8,
	N_THROW = 9, N_LOW_THROW = 10, N_AIR_THROW = 11, N_AFTER_THROW = 12,
	N_HURT = 13, N_DIES = 14, N_CUT = 15, N_CUT_HALF = 16,
	N_APPEAR = 17, N_VANISH = 18, N_HIDDEN = 19,
	N_HIGH_STAR = 20, N_LOW_STAR = 21, N_AWAY = 22, N_AWAY_THROW = 23, N_AWAY_LAND = 24,
	N_LEAP_UP = 25, N_LEAP = 27
};

#define FAR				(256 << 16)
#define LEAP			0x80000
#define COME_BACK		720			/* ticks */
#define TOWER			(g_stage->number == STAGE_5_2)
#define TUNNEL			(g_stage->number == STAGE_9_1)
#define PX(n)			((n) << 16)

static int Abs(int n) { return n < 0 ? -n : n; }

/* ---- what all ninjas do ----------------------------------------------- */

/* both swords. Returns what HeroHitsEnemy does */
static int Fight(ENEMY *e)
{
	int s = e->b.state;

	if (s == N_APPEAR || s == N_VANISH || s == N_HIDDEN || s == N_LEAP || s == N_LEAP_UP || s == N_RUN || s == N_STOP)
	{
		e->b.flags |= F_HURT;						/* he can not be hit now */
		return 0;
	}
	if (EnemyHitsHero(e, 1))
	{
		g_hero.flags |= F_LEFT;						/* the hero turns to him */
		if (e->b.flags & F_LEFT) g_hero.flags &= ~F_LEFT;
	}
	return HeroHitsEnemy(e);
}

static int Dying(ENEMY *e)
{
	return e->b.state == N_HURT || e->b.state == N_DIES || e->b.state == N_CUT;
}

static void Hurt(ENEMY *e, int hit)
{
	int slash = hit == 2 ? HeroSlash() : 4;

	if (e->b.health > 0) e->b.state = N_HURT;
	else if (slash == 4 || slash == 5) e->b.state = N_DIES;
	else
	{
		e->b.state = N_CUT;
		AnimStart(&e->half, e->b.a.spr, N_CUT_HALF);
	}
	Sound(SND_NINJA_HURT);
	EnemyNewState(e);
}

static void Rest(ENEMY *e)
{
	e->b.state = e->b.flags & F_CROUCH ? N_CROUCH : N_STAND;
}

static void Restart(ENEMY *e)
{
	e->b.a.step = 0;
	e->b.a.count = 0;
}

/* an animation has ended. Returns 1 if he is gone */
static int WhatNext(ENEMY *e)
{
	int calm = 1;

	switch (e->b.state)
	{
	case N_DUCK:
		e->b.state = e->next;
		e->b.flags |= F_CROUCH;
		calm = e->b.state == N_CROUCH;
		break;
	case N_GET_UP:
		e->b.state = e->next;
		e->b.flags &= ~F_CROUCH;
		calm = e->b.state == N_STAND;
		break;
	case N_DIES:
		EnemyDrops(e);
		e->kind = 0;
		return 1;
	case N_HURT:
		if (e->b.flags & F_AIR)						/* not before he is on the ground */
		{
			e->b.a.ended = 0;
			Restart(e);
			return 0;
		}
	default:
		Rest(e);
		e->b.flags &= ~F_HURT;
	}
	if (calm && e->timer > 50) e->timer = 50;
	return 0;
}

/* where is the hero? 0 = above, 1 = close or level, 2 = low */
static int WhereIsHero(ENEMY *e)
{
	HERO	*h = &g_hero;
	int		top = h->y - (h->height << 19);

	if (Abs(h->x - e->b.x) < PX(80) && Abs(h->y - e->b.y) < PX(80)) return 1;
	if (e->b.y - PX(44) < h->y && e->b.y - PX(44) > top + PX(16)) return 0;
	if (e->b.y - PX(15) < h->y && e->b.y - PX(15) > top) return 2;
	return 1;
}

static void Attack(ENEMY *e)
{
	int crouching = e->b.flags & F_CROUCH;

	/* there is no room for a jump in the tunnel */
	switch (TUNNEL && WhereIsHero(e) == 1 ? 0 : WhereIsHero(e))
	{
	case 0:
		e->b.state = crouching ? N_GET_UP : N_THROW;
		if (crouching) e->next = N_THROW;
		break;
	case 1:
		e->b.flags &= ~F_CROUCH;
		e->b.state = N_JUMP;
		Sound(SND_ENEMY_JUMP);
		break;
	case 2:
		e->b.state = crouching ? N_LOW_THROW : N_DUCK;
		if (!crouching) e->next = N_LOW_THROW;
		break;
	}
}

/* throws, but only if that place is on the screen */
static void Throw(ENEMY *e, int dx, int dy, int angle, int left, int right, int top)
{
	int x = e->b.x + (e->b.flags & F_LEFT ? -dx : dx), y = e->b.y + dy;

	if (x >= g_view_x + left && x <= g_view_x + right && y >= g_view_y + top && y <= g_view_y + PX(224))
	{
		StarThrow(STAR_ENEMY, x, y, angle, g_stage->star_speed);
		Sound(SND_ENEMY_THROW);
	}
	e->b.a.flags &= ~3;
}

/* from the air he aims at where the hero is going to be */
static int Aim(ENEMY *e, int dx, int dy)
{
	HERO	*h = &g_hero;
	int		ahead = 0;

	if (e->b.flags & F_LEFT) dx = -dx;
	if (Abs(h->vx) > 0x8000 && !(h->flags & F_AIR))
		ahead = h->flags & F_RUN ? PX(100) : h->flags & F_CROUCH ? PX(16) : PX(70);
	if (h->flags & F_LEFT) ahead = -ahead;
	return AimAt(((h->x + ahead) >> 16) - ((e->b.x + dx) >> 16), ((h->y - PX(40)) >> 16) - ((e->b.y + dy) >> 16));
}

/* a shuriken of the hero comes at him: 1 = he has just seen it */
static int SeesStar(ENEMY *e)
{
	if (StarAhead(e->b.x + (e->b.flags & F_LEFT ? -PX(128) : PX(128)), e->b.y - PX(64), e->b.x, e->b.y))
	{
		if (e->dodged) return 0;
		e->dodged = 1;
		return 1;
	}
	e->dodged = 0;
	return 0;
}

static void Act(ENEMY *e)
{
	BODY	*b = &e->b;
	int		sign = b->a.flags & 3, left = (b->flags & F_LEFT) != 0;

	switch (b->state)
	{
	case N_STAND:
	case N_CROUCH:
		EnemyFace(e);
		if (b->vy) { b->state = N_FALL; return; }
		if (!TUNNEL && SeesStar(e)) { b->state = N_JUMP; return; }
		if (Abs(g_hero.x - b->x) >= FAR) return;
		if (--e->timer > 0) return;
		e->timer = g_stage->number == STAGE_2_1 ? 33 : 50;
		Attack(e);
		break;
	case N_JUMP:
		if (!(b->flags & F_AIR) && b->a.flags == 2) b->state = N_STAND;
		if (!sign) break;
		if (b->air < (TOWER ? 5 : 8))
		{
			if (sign == 1) b->a.flags ^= 3;
			b->vy = LEAP;
		}
		else if (b->air == (TOWER ? 10 : 13))
		{
			b->state = N_AIR_THROW;
			b->a.flags &= ~3;
		}
		break;
	case N_THROW:
		if (sign) Throw(e, PX(34), -PX(47), left ? 128 : 0, PX(10), PX(310), 0);
		break;
	case N_LOW_THROW:
		if (sign) Throw(e, PX(34), -PX(19), left ? 128 : 0, 0, PX(320), 0);
		break;
	case N_AIR_THROW:
		if (!(b->flags & F_AIR)) b->state = N_AFTER_THROW;
		else if (sign) Throw(e, PX(25), -PX(43), Aim(e, PX(25), -PX(43)), 0, PX(320), -PX(40));
		break;
	case N_DIES:
		if (b->flags & F_AIR) Restart(e);
		break;
	}
}

static void Fall(ENEMY *e)
{
	BodyMove(&e->b);
	BodyGround(&e->b, 2, 8);
	if ((e->b.state == N_JUMP || e->b.state == N_FALL) && (e->b.flags & F_LANDED))
	{
		e->b.state = N_LAND;
		EnemyNewState(e);
	}
}

/* the lower half after a cut. Returns 1 when that is over */
static int HalfTick(ENEMY *e)
{
	if (TOWER && e->b.state == N_CUT && (e->b.flags & F_AIR)) Restart(e);		/* not before he has landed */
	if (e->b.state != N_CUT || (e->b.a.flags & 3) != 1) return 0;
	AnimTick(&e->half);
	if (!e->half.ended) return 0;
	EnemyDrops(e);
	return 1;
}

static void Show(ENEMY *e)
{
	int s = e->b.state;

	e->show = !(s == N_HIDDEN || (s == N_APPEAR && !e->b.a.step));
	e->fade = 0;
	if (s == N_DIES || s == N_APPEAR || s == N_VANISH) e->fade = e->b.a.flags & 3;
	if (s == N_CUT && (e->b.a.flags & 3) == 1) e->fade = e->half.flags & 3;
	AnimTick(&e->b.a);
}

static void Start(ENEMY *e, int state)
{
	e->b.state = state;								/* old_state stays 0, as in the original */
	AnimStart(&e->b.a, EnemySet(E_NINJA), state);
	e->b.flags &= ~F_NEW;
	e->b.health = 1;
	e->home_x = e->b.x & ~0xffff;
	e->home_y = e->b.y & ~0xffff;
}

static void GoHome(ENEMY *e, int timer)
{
	e->b.x = e->home_x;
	e->b.y = e->home_y;
	e->b.health = 1;
	e->b.state = N_HIDDEN;
	e->mode = 0;									/* 0 = not ready yet, 1 = waits for the hero */
	e->timer = timer;
}

/* ---- way 0 ------------------------------------------------------------- */
static void Guard(ENEMY *e)
{
	int hit;

	if (EnemyFar(e, FAR) && !(e->b.flags & (F_AIR | F_HURT))) return;
	if (e->b.flags & F_NEW)
	{
		Start(e, N_STAND);
		e->timer = 30;
	}
	hit = Fight(e);
	if ((e->b.flags & F_HURT) && !Dying(e)) Hurt(e, hit);
	else if (e->b.a.ended) { if (WhatNext(e)) return; }
	else Act(e);
	Fall(e);
	EnemyNewState(e);
	if (e->b.state == N_CUT && (e->b.flags & F_AIR)) Restart(e);
	if (HalfTick(e)) { e->kind = 0; return; }
	Show(e);
}

/* ---- way 9 ------------------------------------------------------------- */
#define M_THROUGH	1				/* e->mode: he falls through the floors */
#define M_CLIMB		2				/* he is going to another floor */
#define M_THOUGHT	4				/* the hero is near, and he has decided what to do */

/* e->count = ticks until the big jump, e->plan = the height he jumped from */
static void ClimberActs(ENEMY *e)
{
	BODY	*b = &e->b;
	int		sign = b->a.flags & 3;

	if (b->state == N_JUMP)
	{
		if (!(b->flags & F_AIR) && b->a.flags == 2) b->state = N_STAND;
		if (!sign) return;
		if (b->air < 5)
		{
			if (sign == 1) b->a.flags ^= 3;
			b->vy = 0x73200;
			if (--e->count == 0) { e->count = 2; b->vy = 0xd3100; }
		}
		else if (b->vy <= 0x13300)
		{
			b->state = N_AIR_THROW;
			b->a.flags &= ~3;
		}
		return;
	}
	if (b->state != N_STAND && b->state != N_CROUCH) { Act(e); return; }
	Act(e);
	if ((b->state != N_STAND && b->state != N_CROUCH) || Abs(g_hero.x - b->x) >= PX(96) || Abs(g_hero.y - b->y) >= PX(80))
	{
		e->mode &= ~M_THOUGHT;
		return;
	}
	if (e->mode & M_THOUGHT) return;
	e->mode |= M_THOUGHT;
	if ((Rand() >> 9) % 3) return;
	e->mode |= M_CLIMB;
	e->plan = b->y >> 16;
	b->flags &= ~F_CROUCH;
	b->state = N_JUMP;
	e->count = 1;
}

static void Climber(ENEMY *e)
{
	BODY	*b = &e->b;
	int		hit, dy;

	if (EnemyFar(e, FAR) && (!(b->flags & (F_AIR | F_HURT)) || b->state == N_HIDDEN))
	{
		if (b->flags & F_NEW) return;
		if (Abs(b->y - g_view_y - PX(160)) < PX(384))
		{
			e->count = 2;
			b->state = N_STAND;
			if (e->timer < 3) e->timer = 3;
			return;
		}
		b->y = e->home_y;
		dy = Abs(b->y - g_view_y - PX(160));
		if (dy > PX(256)) return;
		if (b->y - g_hero.y > PX(256)) b->y -= PX(128);
		b->state = N_APPEAR;
	}
	if (b->flags & F_NEW)
	{
		Start(e, N_STAND);
		e->timer = 10;
		e->count = 2;
		e->mode = 0;
	}
	hit = Fight(e);
	if ((b->flags & F_HURT) && !Dying(e) && b->state != N_APPEAR) Hurt(e, hit);
	if (b->a.ended)
	{
		if (b->state == N_APPEAR) { Rest(e); b->flags &= ~F_HURT; }
		else
		{
			dy = 0;
			if (b->state == N_AFTER_THROW && (e->mode & M_CLIMB))
			{
				e->mode &= ~M_CLIMB;
				/* still on the same floor, and above his own: down through it */
				dy = e->plan == b->y >> 16 && e->home_y >> 16 > b->y >> 16;
			}
			if (dy)
			{
				e->mode |= M_THROUGH;
				b->state = N_FALL;
				b->flags |= F_AIR;
			}
			else if (WhatNext(e)) return;
		}
	}
	else ClimberActs(e);
	BodyMove(b);
	if (!(e->mode & M_THROUGH)) BodyGround(b, 2, 8);
	else if (Abs((e->home_y >> 16) - (b->y >> 16)) <= 200) e->mode &= ~M_THROUGH;
	if ((b->state == N_JUMP || b->state == N_FALL) && (b->flags & F_LANDED))
	{
		b->y &= ~0x7ffff;
		b->state = N_LAND;
	}
	EnemyNewState(e);
	if (b->state == N_CUT && (b->flags & F_AIR)) Restart(e);
	if (HalfTick(e)) { e->kind = 0; return; }
	Show(e);
}

/* ---- way 2 ------------------------------------------------------------- */
static void Ambush(ENEMY *e)
{
	BODY	*b = &e->b;
	int		hit;

	if (b->flags & F_NEW)
	{
		Start(e, TOWER ? N_APPEAR : N_HIDDEN);
		e->mode = 1;
		b->flags &= ~F_LEFT;
		if (b->x >= g_hero.x) b->flags |= F_LEFT;
	}
	if (EnemyFar(e, FAR) && (!(b->flags & (F_AIR | F_HURT)) || b->state == N_HIDDEN)) return;
	hit = Fight(e);
	if ((b->flags & F_HURT) && !Dying(e) && b->state < N_APPEAR) Hurt(e, hit);
	if (b->a.ended)
	{
		if (b->state == N_DIES && !TOWER) { EnemyDrops(e); GoHome(e, COME_BACK); }
		else if (b->state == N_VANISH) GoHome(e, COME_BACK);
		else if (b->state == N_APPEAR)
		{
			Rest(e);
			b->flags &= ~F_HURT;
			e->timer = TOWER ? 50 : 20;
		}
		else if (WhatNext(e)) return;
	}
	else switch (b->state)
	{
	case N_HIDDEN:
		if (!e->mode)
		{
			if (e->timer-- > 0) return;
			e->timer = 0;
			e->mode = 1;
			return;
		}
		if (Abs(b->x - g_hero.x) >= PX(200)) return;
		b->state = N_APPEAR;
		e->count = 3;
		b->flags &= ~F_LEFT;
		if (b->x >= g_hero.x) b->flags |= F_LEFT;
		break;
	case N_STAND:
	case N_CROUCH:
		if (!e->count && !TOWER) b->state = N_VANISH;
		else Act(e);
		break;
	case N_THROW:
	case N_LOW_THROW:
	case N_AIR_THROW:
		if (b->a.flags & 3) e->count--;
	default:
		Act(e);
	}
	if (b->state == N_APPEAR)
	{
		BodyMove(b);
		BodyGround(b, 2, 8);
	}
	else if (b->state != N_HIDDEN) Fall(e);
	EnemyNewState(e);
	if (HalfTick(e))
	{
		if (TOWER) { e->kind = 0; return; }
		GoHome(e, COME_BACK);
		EnemyNewState(e);
	}
	Show(e);
}

/* ---- ways 4 and 10 ------------------------------------------------------ */
static void DropIn(ENEMY *e)
{
	BODY	*b = &e->b;
	int		hit, dx, close = e->way == 10;

	if (b->flags & F_NEW)
	{
		Start(e, TOWER ? N_STAND : N_HIDDEN);		/* there he is above the screen already */
		e->mode = 1;
		b->flags &= ~F_LEFT;
		if ((b->x >= g_hero.x) != close) b->flags |= F_LEFT;
	}
	if (EnemyFar(e, FAR) && (!(b->flags & (F_AIR | F_HURT)) || b->state == N_HIDDEN))
	{
		if (close && b->state == N_HIDDEN) return;
		if (b->state != N_HIDDEN) b->state = N_STAND;
		e->timer = 3;
		e->mode = 1;
		EnemyNewState(e);
		return;
	}
	hit = Fight(e);
	if ((b->flags & F_HURT) && !Dying(e) && b->state != N_HIDDEN) Hurt(e, hit);
	if (b->a.ended)
	{
		if (b->state == N_DIES && !TOWER) { EnemyDrops(e); GoHome(e, e->timer); }
		else if (WhatNext(e)) return;
	}
	else if (b->state == N_HIDDEN)
	{
		dx = Abs(b->x - g_hero.x);
		if (!e->mode)
		{
			if (dx >= PX(320)) e->mode = 1;			/* the hero has gone away: ready again */
			return;
		}
		if (dx >= (close ? PX(160) : PX(236))) return;
		if (close)
		{
			hit = b->x >= g_hero.x;
			b->flags &= ~F_LEFT;
			if (!hit) b->flags |= F_LEFT;
			b->x = g_hero.x + (hit ? -PX(8) : PX(8));
		}
		b->y = g_view_y;
		b->vy = close ? -PX(8) : -PX(10);
		b->state = N_STAND;
		b->flags &= ~F_HURT;
	}
	else Act(e);
	if (b->state != N_HIDDEN) Fall(e);
	EnemyNewState(e);
	if (HalfTick(e))
	{
		if (TOWER) { e->kind = 0; return; }
		GoHome(e, e->timer);
		EnemyNewState(e);
	}
	Show(e);
}

/* ---- ways 3 and 11, as they are in stage 5-2 ------------------------------ */
static void RunIn(ENEMY *e)
{
	/* how fast he slips when he stops. The first is nearly nothing */
	static int	slips[4] = { -3, 0x15960, 0xf970, 0x8650 };
	BODY		*b = &e->b;
	int			hit, sign;

	if (b->flags & F_NEW)
	{
		Start(e, N_RUN);
		e->plan = b->x + (e->way == 3 ? -PX(80) : PX(80)) & ~0xffff;		/* to here */
	}
	if (EnemyFar(e, FAR) && !(b->flags & (F_AIR | F_HURT))) return;
	hit = Fight(e);
	b->vx = 0;
	if ((b->flags & F_HURT) && !Dying(e) && b->state != N_RUN && b->state != N_STOP) Hurt(e, hit);
	sign = b->a.flags & 3;
	if (b->a.ended)
	{
		if (b->state == N_STOP)
		{
			b->flags &= ~F_HURT;
			b->x = e->plan;
			b->state = N_STAND;
			e->timer = 10;
		}
		else if (WhatNext(e)) return;
	}
	else if (b->state == N_RUN)
	{
		b->flags &= ~F_LEFT;
		if (b->x >> 16 >= e->plan >> 16) b->flags |= F_LEFT;
		b->vx = sign ? 0x35f70 : 0x26600;
		if (b->flags & F_LEFT) b->vx = -b->vx;
		if (Abs((b->x >> 16) - (e->plan >> 16)) < 6) b->state = N_STOP;
	}
	else if (b->state == N_STOP)
	{
		b->vx = b->flags & F_LEFT ? -slips[sign] : slips[sign];
		if (Abs(b->x - e->plan) < Abs(b->vx)) b->x = e->plan;
	}
	else Act(e);
	/* the floor he runs on is not on the map: it is inside the wall */
	if (b->state == N_RUN || b->state == N_STOP)
	{
		b->flags |= F_NOGRAVITY;
		BodyMove(b);
	}
	else
	{
		b->flags &= ~F_NOGRAVITY;
		Fall(e);
	}
	EnemyNewState(e);
	if (HalfTick(e)) { e->kind = 0; return; }
	Show(e);
}

/* ---- ways 7 and 8 ------------------------------------------------------- */
#define THROW_NOW	9

/* is this one still in the squad, and alive? */
static int StillThere(ENEMY *e, ENEMY *m)
{
	return m && m->kind == E_NINJA && m->owner == e && m->way == 8 &&
		m->b.state != N_DIES && m->b.state != N_CUT;
}

static void CallSquad(ENEMY *e)
{
	/* the leader's item decides what his four carry */
	static u_char	carry[8][4] =
	{
		{ 255, 0, 4, 255 }, { 255, 1, 255, 255 }, { 0, 255, 8, 255 }, { 255, 2, 255, 8 },
		{ 255, 8, 5, 255 }, { 255, 255, 7, 0 }, { 255, 6, 255, 8 }, { 4, 8, 255, 255 }
	};
	ENEMY	*m;
	int		i, item = e->item;

	e->item = ITEM_NONE;							/* only the first four */

	for (i = 0; i < 4; i++)
	{
		m = e->member[i] = EnemyAdd(E_NINJA, e->b.x + PX(32) * i, e->b.y, 8, item < 8 ? carry[item][i] : ITEM_NONE);
		if (!m) continue;
		m->owner = e;
		m->b.state = N_HIDDEN;
		m->b.vy = -PX(8);
	}
	e->mode = 0;
	e->timer = 0;
}

static int NearLeader(ENEMY *e)
{
	return Abs(e->b.y - g_hero.y) < PX(84) && Abs(e->b.x - g_hero.x) < PX(236);
}

/* on to the next one of the squad. Returns 1 after the last */
static int NextMember(ENEMY *e)
{
	if (e->b.flags & F_LEFT ? e->which >= 3 : e->which <= 0)
	{
		e->mode = 0;
		e->timer = 50;
		return 1;
	}
	e->which += e->b.flags & F_LEFT ? 1 : -1;
	return 0;
}

static void Leader(ENEMY *e)
{
	ENEMY	*m, *first, *last;
	int		i, ready, s;

	if (e->b.flags & F_NEW)
	{
		if (!NearLeader(e)) return;
		EnemyFace(e);
		e->b.flags &= ~F_NEW;
		e->b.flags |= F_HURT;						/* nobody can hit him */
		e->b.state = N_HIDDEN;
		e->which = 0;
		e->told = 0;
		CallSquad(e);
	}
	if (EnemyFar(e, PX(280)) && e->mode != 2) return;

	switch (e->mode)
	{
	case 0:											/* waits until all of them are ready */
		first = last = 0;
		for (i = 0; i < 4; i++)
		{
			if (!StillThere(e, e->member[i])) e->member[i] = 0;
			if (!e->member[i]) continue;
			if (!first) first = e->member[i];
			last = e->member[i];
		}
		if (!first) e->mode = 2;
		else
		{
			e->b.flags &= ~F_LEFT;
			if (g_hero.x < ((first->b.x - g_view_x + last->b.x - g_view_x) / 2) + g_view_x) e->b.flags |= F_LEFT;
		}
		if (e->timer <= 0)
		{
			e->timer = 50;
			e->mode = 1;
			e->which = e->b.flags & F_LEFT ? 0 : 3;	/* the one nearest to the hero begins */
			e->told = 0;
			return;
		}
		if (e->timer > 50) e->timer = 1;
		for (i = 0, ready = 1; i < 4; i++)
		{
			if (!e->member[i]) continue;
			s = e->member[i]->b.state;
			if (s != N_STAND && s != N_CROUCH && s != N_HIDDEN && s != N_LAND && s != N_HURT && s != N_DIES && s != N_CUT) ready = 0;
		}
		if (ready) e->timer--;
		break;
	case 1:											/* one after another */
		if (!e->told)
		{
			while (1)
			{
				m = e->member[e->which];
				if (StillThere(e, m)) break;
				e->member[e->which] = 0;
				if (NextMember(e)) return;
			}
			m->order = THROW_NOW;
			e->told = 1;
			return;
		}
		m = e->member[e->which];
		if (!StillThere(e, m))
		{
			e->member[e->which] = 0;
			if (!NextMember(e)) e->told = 0;
		}
		else if (m->order != THROW_NOW) m->order = THROW_NOW;
		else if ((m->b.state == N_THROW || m->b.state == N_LOW_THROW || m->b.state == N_AIR_THROW) && (m->b.a.flags & 3))
		{
			m->order = 0;
			if (!NextMember(e)) e->told = 0;
		}
		break;
	case 2:											/* all gone. A new squad when the hero comes back */
		if (Abs(e->b.x - g_hero.x) > PX(320)) e->mode = 3;
		break;
	case 3:
		if (NearLeader(e)) CallSquad(e);
		break;
	}
}

static void Member(ENEMY *e)
{
	BODY	*b = &e->b;
	int		hit;

	if (EnemyFar(e, FAR) && (!(b->flags & (F_AIR | F_HURT)) || b->state == N_HIDDEN))
	{
		if (b->flags & F_NEW) b->a.spr = EnemySet(E_NINJA);
		if (b->state != N_HIDDEN) b->state = N_STAND;
		if (e->timer < 3) e->timer = 3;
		e->order = 0;
		EnemyNewState(e);
		return;
	}
	if (b->flags & F_NEW)
	{
		Start(e, N_HIDDEN);
		EnemyFace(e);
		e->order = 0;
	}
	hit = Fight(e);
	if ((b->flags & F_HURT) && !Dying(e) && b->state != N_HIDDEN) Hurt(e, hit);
	else if (b->a.ended) { if (WhatNext(e)) return; }
	else switch (b->state)
	{
	case N_STAND:
	case N_CROUCH:
		EnemyFace(e);
		if (b->vy) { b->state = N_FALL; break; }
		if (SeesStar(e) && !(Rand() & 1)) { b->state = N_JUMP; break; }
		if (e->order == THROW_NOW) Attack(e);
		break;
	case N_HIDDEN:
		e->timer = 10;
		b->y = g_view_y - PX(20);
		b->state = N_STAND;
		b->flags &= ~F_HURT;
		break;
	default:
		Act(e);
	}
	if (b->state != N_HIDDEN) Fall(e);
	EnemyNewState(e);
	if (b->state == N_CUT && (b->flags & F_AIR)) Restart(e);
	if (HalfTick(e)) { e->kind = 0; return; }
	Show(e);
}

/* ---- way 12 ------------------------------------------------------------- */
static void LeapOut(ENEMY *e)
{
	BODY	*b = &e->b;
	int		hit, once = g_stage->number == STAGE_5_1;

	if (b->flags & F_NEW)
	{
		Start(e, once ? N_AIR_THROW : N_HIDDEN);
		e->mode = 1;
		e->timer = 0;
		b->flags |= F_AIR;
		if (once) EnemyFace(e);
	}
	if (once && Abs(b->x - g_view_x - PX(160)) > PX(512)) { e->kind = 0; return; }
	if (EnemyFar(e, FAR) && (!(b->flags & (F_AIR | F_HURT)) || b->state == N_HIDDEN))
	{
		b->y = e->home_y;
		b->state = N_HIDDEN;
		e->mode = 1;
		EnemyNewState(e);
		return;
	}
	hit = Fight(e);
	if ((b->flags & F_HURT) && !Dying(e) && b->state < N_APPEAR) Hurt(e, hit);
	if (b->a.ended)
	{
		if (b->state == N_DIES)
		{
			EnemyDrops(e);
			if (once) { e->kind = 0; return; }
			GoHome(e, 0);
		}
		else if (WhatNext(e)) return;
	}
	else switch (b->state)
	{
	case N_CUT:
		if (b->flags & F_AIR) Restart(e);
		break;
	case N_HIDDEN:
		if (!e->mode || Abs(b->x - g_hero.x) >= PX(192)) return;
		b->state = N_LEAP;
		e->timer = 0;
		EnemyFace(e);
		b->vy = 0x86000;
		break;
	case N_LEAP:
		if (!(b->a.flags & 1)) break;
		if (b->vy < 0)
		{
			b->state = N_AIR_THROW;
			b->a.flags &= ~1;
			b->flags &= ~F_HURT;
			b->vx = 0;
		}
		else { e->timer++; BodyMove(b); }
		break;
	default:
		Act(e);
	}
	if (b->state != N_HIDDEN && b->state != N_LEAP)
	{
		g_no_ground = once;						/* only the cart stops him */
		Fall(e);
		g_no_ground = 0;
	}
	EnemyNewState(e);
	if (HalfTick(e))
	{
		if (once) { e->kind = 0; return; }
		GoHome(e, 0);
		EnemyNewState(e);
	}
	Show(e);
}

/* ---- way 5 -------------------------------------------------------------- */
#define UNDER_WATER	PX(g_stage->height + 100)

static void LeapUp(ENEMY *e)
{
	BODY	*b = &e->b;
	int		hit;

	if (EnemyFar(e, FAR) && !(b->flags & (F_AIR | F_HURT))) return;
	if (b->flags & F_NEW)
	{
		b->y = UNDER_WATER;
		Start(e, N_HIDDEN);
		e->mode = 1;
		e->timer = 0;
	}
	if (b->state == N_HIDDEN && Abs(b->x - g_hero.x) > PX(320) && Abs(b->y - g_view_y - PX(160)) < FAR)
	{
		b->y = UNDER_WATER;
		e->mode = 1;
		return;
	}
	hit = Fight(e);
	if ((b->flags & F_HURT) && !Dying(e) && b->state < N_APPEAR) Hurt(e, hit);
	if (b->a.ended)
	{
		if (b->state == N_DIES) { EnemyDrops(e); GoHome(e, 0); }
		else if (WhatNext(e)) return;
	}
	else switch (b->state)
	{
	case N_HIDDEN:
		if (!e->mode || Abs(b->x - g_hero.x) >= PX(250)) return;
		b->state = N_LEAP_UP;
		e->timer = 0;
		Splash(b->x, b->y + PX(32));
		EnemyFace(e);
		b->vy = 0x100a20;
		break;
	case N_LEAP_UP:
		if (!(b->a.flags & 1)) break;
		if (e->timer > 14)
		{
			b->state = N_AIR_THROW;
			b->a.flags &= ~1;
			b->flags &= ~F_HURT;
			b->vx = 0;
		}
		else { e->timer++; BodyMove(b); }
		break;
	default:
		Act(e);
	}
	if (b->state != N_HIDDEN && b->state != N_LEAP_UP) Fall(e);
	EnemyNewState(e);
	if (HalfTick(e)) { GoHome(e, 0); EnemyNewState(e); }
	Show(e);
}

/* ---- way 6 -------------------------------------------------------------- */

/* his shurikens also get the speed he moves with himself. Returns 1 if that place is on the screen */
static int ThrowMoving(ENEMY *e, int dx, int dy, int angle)
{
	BODY	*star;
	int		x = e->b.x + (e->b.flags & F_LEFT ? -dx : dx), y = e->b.y + dy, moves = e->b.x - e->b.old_x;

	if (g_stage->number == STAGE_5_1 && e->b.state != N_AWAY_THROW) moves = 0;		/* StarsWind does it there */

	if (x <= g_view_x || x >= g_view_x + PX(320) || y <= g_view_y || y >= g_view_y + PX(224)) return 0;
	star = StarThrow(STAR_ENEMY, x, y, angle, g_stage->star_speed);
	Sound(SND_ENEMY_THROW);
	if (star) star->vx += moves;
	return 1;
}

static void VeteranAttacks(ENEMY *e)
{
	int crouching = e->b.flags & F_CROUCH, next = N_AWAY, top = g_hero.y - (g_hero.height << 19);

	if (Abs(g_hero.x - e->b.x) >= PX(80) || Abs(g_hero.y - e->b.y) >= PX(80))
	{
		if (e->b.y - PX(47) < g_hero.y && e->b.y - PX(47) > top) next = N_HIGH_STAR;
		else if (e->b.y - PX(19) < g_hero.y && e->b.y - PX(19) > top) next = N_LOW_STAR;
	}
	/* he may have to get up or down first */
	e->next = next;
	if (next == N_LOW_STAR) e->b.state = crouching ? next : N_DUCK;
	else e->b.state = crouching ? N_GET_UP : next;
}

static void VeteranActs(ENEMY *e)
{
	BODY	*b = &e->b;
	int		sign = b->a.flags & 3, dx;

	switch (b->state)
	{
	case N_STAND:
	case N_CROUCH:
		EnemyFace(e);
		if (b->vy) { b->state = N_FALL; break; }
		if (SeesStar(e) && !(Rand() & 1)) { b->state = N_AWAY; break; }
		if (--e->timer) break;
		e->timer = 150;
		VeteranAttacks(e);
		break;
	case N_FALL:
		if (!(b->flags & F_AIR)) b->state = N_LAND;
		break;
	case N_HIGH_STAR:
	case N_LOW_STAR:
		if (sign != 1) break;
		b->a.flags &= ~3;
		if (!ThrowMoving(e, PX(34), b->state == N_HIGH_STAR ? -PX(47) : -PX(19), b->flags & F_LEFT ? 128 : 0))
		{
			e->timer = 10;
			b->state = N_STAND;
		}
		break;
	case N_AWAY:
		if (sign == 1)
		{
			b->a.flags ^= 3;
			b->vy = LEAP;
		}
		else if (sign == 2 && b->vy <= 0x78000) b->state = N_AWAY_THROW;
		break;
	case N_AWAY_THROW:
		if (sign == 1)
		{
			b->a.flags &= ~3;
			dx = b->flags & F_LEFT ? -PX(25) : PX(25);
			ThrowMoving(e, PX(25), -PX(43), AimAt((g_hero.x >> 16) - ((b->x + dx) >> 16),
				((g_hero.y - PX(32)) >> 16) - ((b->y - PX(43)) >> 16)));
		}
		else if (sign == 2 && !(b->flags & F_AIR)) b->state = N_AWAY_LAND;
		break;
	}
}

static void Veteran(ENEMY *e)
{
	BODY	*b = &e->b;
	int		hit;

	if (EnemyFar(e, FAR) && !(b->flags & F_HURT) && b->state != N_HIGH_STAR && b->state != N_LOW_STAR) return;
	if (b->flags & F_NEW)
	{
		Start(e, N_STAND);
		b->health = 2;
		e->timer = 10;
		EnemyFace(e);
	}
	hit = Fight(e);
	b->vx = 0;
	if ((b->flags & F_HURT) && !Dying(e)) Hurt(e, hit);
	if (b->a.ended) switch (b->state)
	{
	case N_DUCK:	b->state = e->next; b->flags |= F_CROUCH; break;
	case N_GET_UP:	b->state = e->next; b->flags &= ~F_CROUCH; break;
	case N_DIES:	EnemyDrops(e); e->kind = 0; return;
	case N_HURT:	b->flags &= ~F_HURT; Rest(e); break;
	case N_LAND:
	case N_HIGH_STAR:
	case N_LOW_STAR:
	case N_AWAY_LAND:	Rest(e); break;
	}
	else VeteranActs(e);
	BodyMove(b);
	BodyGround(b, 3, 10);
	EnemyNewState(e);
	e->show = 1;
	e->fade = b->state == N_DIES ? b->a.flags & 3 : 0;
	if (b->state == N_CUT && (b->a.flags & 3))
	{
		AnimTick(&e->half);
		if (e->half.ended) { EnemyDrops(e); e->kind = 0; return; }
		e->fade = e->half.flags & 3;
	}
	AnimTick(&b->a);
}

void NinjaTick(ENEMY *e)
{
	switch (e->way)
	{
	case 2:			Ambush(e); break;
	case 3:
	case 11:		RunIn(e); break;
	case 4:
	case 10:		DropIn(e); break;
	case 5:			LeapUp(e); break;
	case 6:			Veteran(e); break;
	case 7:			Leader(e); break;
	case 8:			Member(e); break;
	case 9:			Climber(e); break;
	case 12:		LeapOut(e); break;
	default:		Guard(e);
	}
}
