/*
	SWORD.C - the two swordsmen of the temple: enemy 2 (the original's routine is
	at 0x060963DA) and enemy 15 (0x0606FFF4). They live for two hits.

	Both walk or run at the hero, and leap at him from a distance that depends on
	the kind and on e->way. When a leap ends close to him, they slash in the air.
	If he is right in front of them they hop back. A wall they climb with a jump.
	  enemy 2,  way 0  walks               way 1  waits in the trees, drops down,
	                                              and comes back when the hero has left
	  enemy 15, way 0  runs, and has to    way 1  only walks, but leaps the furthest
	                   slow down to turn
*/
#include "GAME.H"

enum								/* e->b.state, also the animation. The same for both... */
{
	W_STAND = 0, W_WALK = 1, W_CLIMB = 2, W_FALL = 3, W_LAND = 4,
	W_LEAP = 5, W_DOWN_CUT = 6, W_CUT_LAND = 7,
	W_HURT = 8, W_DIES = 9, W_CUT = 10, W_CUT_HALF = 11,
	W_COMES_OUT = 17				/* only in stage 4-1: from behind a panel or a screen. All start like this there */
};
typedef struct						/* ...but not these, and what else is different */
{
	int	slow, air_cut, hop, hop_land, hidden, guarded;
	int	walk;						/* how he comes nearer: a state */
	int	near, leap;					/* pixels: hops back, leaps */
	int	high, highest;				/* fixed: the slowest and the fastest start of a leap */
	int	plan_low, plan_high, plan_top;	/* what the leap is worked out with */
	int	climb;						/* fixed: speed up a wall */
	int	hop_up, hop_back;			/* fixed */
	int	guarded_back;				/* fixed: speed when he is pushed back */
	int	rest, hop_rest, guarded_rest;	/* ticks he stands still after a leap, a hop, a stopped sword */
	int	clut;
	int	middle;						/* pixels from the top of the view */
} SORT;

#define NONE	99

static SORT sort[4] =
{
	/* enemy 2, ways 0 and 1 */
	{ NONE, 12, 13, 14, NONE, 16, W_WALK, 64, 120, 0x86500, 0xa0000, 0x86500, 0xa0000, 81, 0x73200, 0x4cc00, 0x39900, 0x26600, 50, 50, 15, 0, 160 },
	{ NONE, 12, 13, 14, 15,   16, W_WALK, 64, 120, 0x86500, 0xa0000, 0x86500, 0xa0000, 81, 0x73200, 0x4cc00, 0x39900, 0x26600, 50, 50, 15, 0, 160 },
	/* enemy 15 */
	{ 12, 13, 14, 15, NONE, 17, W_WALK, 64, 200, 0x90000, 0xb0000, 0x90000, 0xb0000, 134, 0x60000, 0x40000, 0x40000, 0x26600, 50, 60, 20, 0, 112 },
	{ 12, 13, 14, 15, NONE, 17, 16,     60, 240, 0x90000, 0xb0000, 0xa4000, 0xc0000, 173, 0x60000, 0x40000, 0x30000, 0x26600, 60, 60, 20, 2, 112 }
};

#define WALK		0x17fc0
#define RUN			0x39900
#define PX(n)		((n) << 16)
#define SOFT		-0x14d00		/* falling slower than this he can cut downwards */

/* e->mode */
#define M_GONE_HOME	2				/* way 1: not again before the hero has been far away */

static int Abs(int n) { return n < 0 ? -n : n; }
static int ToHero(ENEMY *e) { return Abs(e->b.x - g_hero.x); }
static SORT *Sort(ENEMY *e) { return &sort[(e->kind == E_SWORD_B ? 2 : 0) + (e->way == 1)]; }
static int Ahead(ENEMY *e, int speed) { return e->b.flags & F_LEFT ? -speed : speed; }

static void Again(ENEMY *e)
{
	e->b.a.ended = 0;
	e->b.a.step = 0;
	e->b.a.count = 0;
}

static void Rest(ENEMY *e, int ticks)
{
	e->b.state = W_STAND;
	e->timer = ticks;
}

static void Leap(ENEMY *e, SORT *k)
{
	e->b.state = W_LEAP;
	e->b.vx = 0;
	EnemyLeap(e, k->plan_low, k->plan_high, k->plan_top);
}

/* up a wall, if there is one. how = the state to do it with. Returns 1 if so */
static int MaybeClimb(ENEMY *e, int how)
{
	if (!(e->b.touch & (T_LEFT | T_RIGHT))) return 0;
	e->b.flags &= ~F_LEFT;
	e->plan = 32;
	if (!(e->b.touch & T_RIGHT)) { e->b.flags |= F_LEFT; e->plan = -32; }
	e->b.state = how;
	e->next = W_CLIMB;
	e->timer = 12;
	return 1;
}

/* he is still alive and goes back to where he hides */
static void GoHome(ENEMY *e, SORT *k)
{
	e->b.state = k->hidden;
	e->b.health = 2;
	e->mode = M_GONE_HOME;
	e->b.x = e->home_x;
	e->b.y = e->home_y;
	e->item = ITEM_NONE;
}

/* returns 1 if there is nothing more to do in this tick */
static int Dead(ENEMY *e, SORT *k)
{
	EnemyDrops(e);
	if (k->hidden == NONE) e->kind = 0;
	else GoHome(e, k);
	return 1;
}

/* an animation has ended */
static int WhatNext(ENEMY *e, SORT *k)
{
	int s = e->b.state;

	if (s == W_LAND)
	{
		if (e->b.y - g_hero.y > PX(150)) Rest(e, k->rest); else e->b.state = k->walk;
	}
	else if (s == W_CUT_LAND)
	{
		if (ToHero(e) <= PX(k->leap)) Rest(e, k->rest); else e->b.state = k->walk;
	}
	else if (s == W_HURT)
	{
		if (e->b.flags & F_AIR) Again(e);
		else
		{
			if (e->kind == E_SWORD) e->timer = 3;
			e->b.state = W_STAND;
			e->b.flags &= ~F_HURT;
		}
	}
	else if (s == W_DIES) return Dead(e, k);
	else if (s == W_COMES_OUT && e->kind == E_SWORD) { if (ToHero(e) < PX(140)) Leap(e, k); else e->b.state = W_WALK; }
	else if (s == k->hop_land) Rest(e, k->hop_rest);
	else if (s == k->guarded) Rest(e, k->guarded_rest);
	else if (s == k->slow)
	{
		e->b.state = e->next;
		if (e->next == W_LEAP) Leap(e, k);
	}
	else if (s == k->walk && (e->kind == E_SWORD || e->way == 1))
	{
		if (ToHero(e) < PX(k->leap)) Leap(e, k); else Again(e);
	}
	return 0;
}

static void Stand(ENEMY *e, SORT *k)
{
	EnemyFace(e);
	if (e->b.vy)
	{
		e->b.state = W_FALL;
		e->plan = 0;
	}
	else if (ToHero(e) < PX(k->near) && (Abs(e->b.y - g_hero.y) < PX(16) || (g_hero.flags & F_AIR))) e->b.state = k->hop;
	else if (ToHero(e) >= PX(k->leap)) e->b.state = k->walk;
	else if (e->timer-- == 0)
	{
		Leap(e, k);
		e->b.state = k->walk;						/* the original does that too, so he leaps a tick later */
	}
}

static void Walk(ENEMY *e, SORT *k)
{
	BODY	*b = &e->b;
	int		runs = e->kind == E_SWORD_B && e->way != 1, before = b->flags & F_LEFT;

	EnemyFace(e);
	if (runs)
	{
		if ((b->flags & F_LEFT) != before && e->speed)	/* too fast to turn at once */
		{
			b->flags ^= F_LEFT;
			b->state = k->slow;
			e->next = W_WALK;
			return;
		}
		if ((b->a.flags & 3) == 1) b->vx = Ahead(e, RUN);
	}
	else
	{
		if (e->kind == E_SWORD && b->a.step > 2 && b->x >> 16 == b->old_x >> 16)
			b->touch |= b->flags & F_LEFT ? T_LEFT : T_RIGHT;		/* he does not get any further */
		b->vx = Ahead(e, WALK);
	}
	if (b->vy)
	{
		b->state = W_FALL;
		e->plan = 0;
		return;
	}
	if ((g_clock & 2) && StarAhead(b->x + Ahead(e, PX(64)), b->y - PX(64), b->x + Ahead(e, 0x4000), b->y))
	{
		b->state = k->air_cut;						/* at the shuriken that is coming */
		e->plan = 0;
		return;
	}
	if (MaybeClimb(e, runs ? k->slow : W_CLIMB)) return;
	if (runs && g_clock % 7 == 0) Sound(SND_LAND);	/* his steps */
	if (ToHero(e) < PX(k->leap)) Leap(e, k);
}

static void Leaping(ENEMY *e, SORT *k)
{
	BODY	*b = &e->b;
	int		sign = b->a.flags & 3;

	if (b->flags & F_AIR)
	{
		if (e->plan > 0) b->flags &= ~F_LEFT;
		else if (e->plan < 0) b->flags |= F_LEFT;
		else EnemyFace(e);
		if (b->vy < 0 && Abs(b->y - g_hero.y) < PX(50))
			b->state = e->hop << 12 > k->high && b->vy >= SOFT ? W_DOWN_CUT : k->air_cut;
	}
	else if (sign == 2) b->state = W_CUT_LAND;
	if (sign != 1) return;
	b->a.flags ^= 3;								/* off the ground */
	b->vy = e->hop << 12;
	b->vx = e->plan << 12;
	if (b->vy > k->highest) b->vy = k->highest;
	if (b->vy < k->high) b->vy = k->high;
}

static void Act(ENEMY *e, SORT *k)
{
	static int	slower[4] = { 0x39900, 0x26600, 0x13300, 0x5f00 };
	BODY		*b = &e->b;
	int			s = b->state, sign = b->a.flags & 3;

	if (s == W_STAND) Stand(e, k);
	else if (s == W_COMES_OUT && e->kind == E_SWORD) EnemyFace(e);
	else if (s == k->walk) Walk(e, k);
	else if (s == W_CLIMB)
	{
		if (sign == 1)
		{
			if (--e->timer == 0 || b->x >> 16 != b->old_x >> 16) b->a.flags ^= 3;
			else b->vy = k->climb;
		}
		if (b->flags & F_AIR) b->vx = e->plan << 12;
		else if ((b->a.flags & 3) == 2) b->state = W_LAND;
	}
	else if (s == W_FALL) { if (!b->vy) b->state = W_LAND; }
	else if (s == W_LEAP) Leaping(e, k);
	else if (s == W_DOWN_CUT || s == k->air_cut)
	{
		if (sign == 1 && !(e->kind == E_SWORD_B && e->way == 1 ? b->vy : b->flags & F_AIR)) b->state = W_CUT_LAND;
	}
	else if (s == W_DIES || s == W_CUT) { if (b->flags & F_AIR) Again(e); }
	else if (s == k->slow) b->vx = Ahead(e, slower[sign]);
	else if (s == k->hop)
	{
		if (sign == 1)
		{
			b->vy = k->hop_up;
			b->vx = Ahead(e, -k->hop_back);
			b->a.flags ^= 3;
		}
		else if (sign == 2 && !(b->flags & F_AIR) && !MaybeClimb(e, W_CLIMB)) b->state = k->hop_land;
	}
	else if (s == k->guarded)
	{
		if (e->kind == E_SWORD) b->x -= Ahead(e, k->guarded_back);
		else if (sign == 1) b->vx = Ahead(e, -k->guarded_back);
	}
}

/* way 1 of enemy 2 is somewhere up in the trees. Returns 1 as long as he stays there */
static int Hiding(ENEMY *e)
{
	BODY *b = &e->b;

	if (ToHero(e) >= PX(236) || (e->mode & M_GONE_HOME)) return 1;
	b->state = W_DOWN_CUT;
	e->timer = 2;
	b->y = g_view_y;
	e->plan = 0;
	b->flags &= ~(F_HURT | F_LEFT);
	if (b->x >= g_hero.x) b->flags |= F_LEFT;
	return 0;
}

static void Hurt(ENEMY *e, int hit)
{
	int slash = hit == 2 ? HeroSlash() : 4;

	if (e->b.health > 0) e->b.state = W_HURT;
	else if (slash == 4 || slash == 5) e->b.state = W_DIES;
	else
	{
		e->b.state = W_CUT;
		AnimStart(&e->half, e->b.a.spr, W_CUT_HALF);
	}
	EnemyNewState(e);
	Sound(SND_NINJA_HURT);
}

static void Start(ENEMY *e, SORT *k)
{
	BODY *b = &e->b;

	b->state = k->hidden != NONE ? k->hidden : g_stage->number == STAGE_4_1 ? W_COMES_OUT : k->walk;
	AnimStart(&b->a, EnemySet(e->kind), b->state);
	b->flags &= ~F_NEW;
	b->health = 2;
	e->home_x = b->x & ~0xffff;
	e->home_y = b->y & ~0xffff;
	if (k->hidden != NONE || (e->kind == E_SWORD_B && e->way != 1))
	{
		b->flags &= ~F_LEFT;
		if (k->hidden != NONE ? b->x >= g_hero.x : b->x > g_hero.x) b->flags |= F_LEFT;
	}
}

void SwordTick(ENEMY *e)
{
	BODY	*b = &e->b;
	SORT	*k = Sort(e);
	int		hit = 0, s;

	if (b->flags & F_NEW) Start(e, k);
	if (e->kind == E_SWORD && ToHero(e) > PX(320)) e->mode &= ~M_GONE_HOME;
	if (Abs(b->x - g_view_x - PX(160)) >= PX(256) || Abs(b->y - g_view_y - PX(k->middle)) >= PX(256))
	{
		if (!(b->flags & (F_HURT | F_AIR)) || b->state == k->hidden) return;
	}
	if (b->state == k->hidden) b->flags |= F_HURT;	/* nothing can hit him there */
	else
	{
		if (EnemyHitsHero(e, e->kind == E_SWORD_B && e->way != 1 ? 2 : 1))
		{
			g_hero.flags |= F_LEFT;					/* the hero turns to him */
			if (b->flags & F_LEFT) g_hero.flags &= ~F_LEFT;
		}
		hit = HeroHitsEnemy(e);
		if (hit == 1 && !(b->flags & F_AIR)) b->state = k->guarded;
	}
	if (!(b->flags & F_AIR)) b->vx = 0;
	s = b->state;
	if ((b->flags & F_HURT) && s != k->hidden && s != W_HURT && s != W_DIES && s != W_CUT) Hurt(e, hit);

	if (b->a.ended) { if (WhatNext(e, k)) return; }
	else if (b->state == k->hidden) { if (Hiding(e)) return; }
	else Act(e, k);

	e->speed = b->vx >> 12;
	if (b->state != k->hidden)
	{
		BodyMove(b);
		if (e->kind == E_SWORD && e->way != 1) EnemyInside(e);
		BodyGround(b, 3, 8);
	}
	EnemyNewState(e);
	s = b->state;
	b->flags &= ~F_ATTACK;
	if (s == W_LEAP || s == W_DOWN_CUT || s == W_CUT_LAND || s == k->air_cut) b->flags |= F_ATTACK;

	e->show = s != k->hidden;
	e->fade = s == W_DIES ? b->a.flags & 3 : 0;
	if (s == W_CUT && b->a.ended)
	{
		AnimTick(&e->half);
		if (e->half.ended)
		{
			Dead(e, k);
			EnemyNewState(e);
			e->show = 0;
			return;
		}
		e->fade = e->half.flags & 3;
	}
	AnimTick(&b->a);
}

/* which of the set's colours he has */
int SwordClut(ENEMY *e) { return Sort(e)->clut; }
