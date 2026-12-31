/*
	WINGED.C - the winged creature of stage 3-1, enemy 5. The original's routine is at
	0x06098234. Some sleep on the ground until the hero comes near (way 1), others jump
	out of the glass tubes (way 0).

	What he does next depends on how far away the hero is. He dodges shurikens and the
	sword.
*/
#include "GAME.H"

enum								/* e->b.state, also the animation */
{
	W_STAND, W_WALK, W_LEAP, W_LEAP_FALL, W_LEAP_LAND, W_RISE, W_DIVE, W_DIVE_LAND,
	W_HOP, W_FALL, W_LAND, W_BITE, W_HURT, W_DIES, W_CUT, W_CUT_HALF, W_BACK,
	W_DODGE, W_DODGE_LAND, W_POUNCE
};

/* what to do next: a state, or one of these */
#define N_HOP_BACK	100				/* hops, and turns around when he lands */
#define N_LEAP_OVER	101				/* leaps, and does not strike when he lands */
#define N_SLEEP		102

/* e->mode. e->hop = how fast sideways he goes on after the top of his leap,
   e->count = ticks since he was cut in two */
#define M_TURNS		1
#define M_OVER		2
#define M_DODGES	4
#define M_SLEEPS	8

#define PX(n)		((n) << 16)
#define LEAP		0xac000

static int Abs(int n) { return n < 0 ? -n : n; }

static int Ahead(ENEMY *e, int speed)
{
	return e->b.flags & F_LEFT ? -speed : speed;
}

static void Face(ENEMY *e)
{
	e->b.flags &= ~F_LEFT;
	if (e->b.x >= g_hero.x) e->b.flags |= F_LEFT;
}

static void Next(ENEMY *e, int what)
{
	BODY *b = &e->b;

	switch (what)
	{
	case N_HOP_BACK:	e->mode |= M_TURNS; what = W_HOP; break;
	case N_LEAP_OVER:	e->mode |= M_OVER; what = W_LEAP; break;
	case N_SLEEP:		e->mode |= M_SLEEPS;
	case W_STAND:
		what = W_FALL;
		if (b->vy) break;
		what = W_STAND;
		e->timer = 9;
		break;
	case W_WALK:	Face(e); break;
	case W_LAND:	b->vx = 0; break;
	case W_RISE:
		b->vy = LEAP;
		Sound(SND_ENEMY_JUMP);
		break;
	case W_DODGE:
		b->vx = Ahead(e, -0x56580);
		b->vy = 0x4cc00;
		Sound(SND_ENEMY_JUMP);
		break;
	}
	b->state = what;
}

/* is something coming at him? */
static int Danger(ENEMY *e)
{
	int	x = e->b.x, y = e->b.y, d = Ahead(e, PX(160)), yes;

	yes = StarAhead(x + d, y - PX(64), x + d / 256, y);
	if ((g_hero.flags & F_LEFT) != (e->b.flags & F_LEFT) && Abs(x - g_hero.x) < PX(80) &&
		Abs(y - g_hero.y) < PX(40) && HeroSlash() != 6)
	{
		e->mode |= M_DODGES;
		yes = 1;
	}
	return yes;
}

/* away from the sword, or over the shuriken */
static void Dodge(ENEMY *e)
{
	int back = e->mode & M_DODGES;

	e->mode &= ~M_DODGES;
	Next(e, back ? W_DODGE : W_HOP);
}

static int Choose(ENEMY *e)
{
	int r = Rand() & 2, d = Abs(e->b.x - g_hero.x);

	if (d < PX(32)) return W_BACK;
	if (d < PX(80)) return !r && Abs(e->b.y - g_hero.y) < PX(40) ? W_BITE : W_POUNCE;
	if (d < PX(160)) return r ? W_POUNCE : W_WALK;
	return d < PX(320) ? N_LEAP_OVER : W_STAND;
}

/* leaves the ground at the right speed to come down where the hero is */
static void Leap(ENEMY *e, int ticks)
{
	e->b.vx = Ahead(e, (Abs(g_hero.x - e->b.x) + PX(8)) / ticks);
}

static void Act(ENEMY *e)
{
	BODY	*b = &e->b;
	int		sign = b->a.flags & 3;

	switch (b->state)
	{
	case W_STAND:
		b->flags &= ~F_LEFT;
		if (b->x > g_hero.x) b->flags |= F_LEFT;
		if (e->mode & M_SLEEPS)
		{
			if (Abs(b->x - g_hero.x) >= PX(240) || Abs(b->y - g_hero.y) >= PX(110)) break;
			e->mode &= ~M_SLEEPS;
		}
		if (Danger(e)) Dodge(e);
		else if (--e->timer < 0) Next(e, Choose(e));
		break;
	case W_WALK:
		b->vx = Ahead(e, 0x2ff80);
		if (b->vy) Next(e, W_FALL);
		else if (Danger(e)) Dodge(e);
		else if (b->touch & T_RIGHT) { b->flags &= ~F_LEFT; Next(e, N_HOP_BACK); }
		else if (b->touch & T_LEFT) { b->flags |= F_LEFT; Next(e, N_HOP_BACK); }
		break;
	case W_BACK:	b->vx = Ahead(e, -0x2ff80); break;
	case W_HOP:
		if (e->mode & M_TURNS) b->vx = Ahead(e, 0x13300);
		if (sign == 1)
		{
			b->a.flags &= ~3;
			b->vy = 0x98000;
			Sound(SND_ENEMY_JUMP);
		}
		else if (sign == 2 && b->vy <= 0) { Next(e, W_FALL); break; }
		if (!(e->mode & M_TURNS) || b->x == b->old_x) break;
		if (b->flags & F_AIR) b->a.flags = (b->a.flags & ~3) | 2;
		e->mode &= ~M_TURNS;
		break;
	case W_LEAP:
		if (sign == 1)
		{
			b->a.flags &= ~3;
			b->vy = LEAP;
			Sound(SND_ENEMY_JUMP);
			if (e->mode & M_OVER) b->vx = Ahead(e, 0x35555);
			else { Leap(e, 48); e->hop = b->vx; }
		}
		else if (sign == 2 && b->vy <= 0) Next(e, W_LEAP_FALL);
		break;
	case W_POUNCE:
		if (b->a.step < 3 && b->a.step > 0 && b->vy < 0) { Next(e, W_FALL); break; }
		sign = b->a.flags & 15;
		if (sign == 1)
		{
			b->a.flags &= ~15;
			b->vy = LEAP;
			Sound(SND_ENEMY_JUMP);
			Leap(e, 48);
			e->hop = b->vx;
		}
		else if (sign == 2)
		{
			b->a.flags &= ~15;
			b->vy = 0x20000;
			b->vx = 0;
		}
		else if (sign == 3)
		{
			Leap(e, 22);
			if (b->vy <= 0) Next(e, W_LEAP_FALL);
		}
		break;
	case W_RISE:
		b->vx = e->hop;
		if (sign == 1 && b->vy <= 0) Next(e, W_DIVE);
		break;
	case W_FALL:		if (sign == 1 && !(b->flags & F_AIR)) Next(e, W_LAND); break;
	case W_DODGE:		if (sign == 1 && !(b->flags & F_AIR)) Next(e, W_DODGE_LAND); break;
	case W_LEAP_FALL:	if (sign == 1 && !(b->flags & F_AIR)) Next(e, W_LEAP_LAND); break;
	case W_DIVE:		if (sign == 1 && !(b->flags & F_AIR)) Next(e, W_DIVE_LAND); break;
	case W_DIES:
	case W_CUT:			if (b->flags & F_AIR) b->a.ended = b->a.step = b->a.count = 0; break;
	}
}

/* an animation has ended. Returns 1 if he is gone */
static int WhatNext(ENEMY *e)
{
	BODY *b = &e->b;

	switch (b->state)
	{
	case W_DIES:
	case W_CUT:
		EnemyDrops(e);
		e->kind = 0;
		return 1;
	case W_HURT:
		if (b->flags & F_AIR) { b->a.ended = b->a.step = b->a.count = 0; return 0; }
		b->flags &= ~F_HURT;
		break;
	case W_LEAP_LAND:
		if (!(e->mode & M_OVER)) { Next(e, W_RISE); return 0; }
		e->mode &= ~M_OVER;
		break;
	case W_DIVE_LAND:	b->flags ^= F_LEFT; break;
	case W_LAND:
		if (!(e->mode & M_TURNS)) break;
		e->mode &= ~M_TURNS;
		b->flags ^= F_LEFT;
		b->vx = Ahead(e, 0x26600);
		Next(e, W_HOP);
		return 0;
	}
	Next(e, W_STAND);
	return 0;
}

static void Start(ENEMY *e)
{
	BODY *b = &e->b;

	Next(e, e->way & 31 ? N_SLEEP : W_POUNCE);
	b->health = 3;
	AnimStart(&b->a, EnemySet(E_WINGED), b->state);
	b->flags &= ~F_NEW;
	Face(e);
}

void WingedTick(ENEMY *e)
{
	BODY	*b = &e->b;
	int		hit, slash;

	if (b->flags & F_NEW) Start(e);
	if ((Abs(b->x - g_view_x - PX(160)) >= PX(256) || Abs(b->y - g_view_y - PX(160)) >= PX(256)) &&
		!(b->flags & (F_HURT | F_AIR))) return;
	if (EnemyTouch(e, 1, 1))
	{
		g_hero.flags |= F_LEFT;						/* the hero turns to him */
		if (b->flags & F_LEFT) g_hero.flags &= ~F_LEFT;
	}
	if (!(b->flags & F_AIR)) b->vx = 0;
	hit = HeroHitsEnemy(e);
	if ((b->flags & F_HURT) && b->state != W_DIES && b->state != W_CUT && b->state != W_HURT)
	{
		slash = hit == 2 ? HeroSlash() : 4;
		if (b->health > 0) b->state = W_HURT;
		else
		{
			b->state = slash == 4 || slash == 5 ? W_DIES : W_CUT;
			e->count = 0;
			Sound(SND_WINGED_DIES);
		}
	}
	if (b->a.ended) { if (WhatNext(e)) return; }
	else Act(e);
	BodyMove(b);
	EnemyInside(e);
	BodyGround(b, 3, 8);
	if (b->y > PX(896)) { e->kind = 0; return; }
	b->touch &= ~T_ONTOP;
	EnemyNewState(e);
	e->show = 1;
	e->fade = b->state == W_DIES || b->state == W_CUT ? b->a.flags & 3 : 0;
	if (b->state == W_CUT) e->count++;
	AnimTick(&b->a);
}

/* the half that was cut off slides away. The rest of him is drawn like everyone else */
void WingedDraw(ENEMY *e, int x, int y)
{
	ANIM	half;
	int		n = e->count - 1, left = (e->b.flags & F_LEFT) != 0;

	if (e->b.state != W_CUT || n < 0) return;
	AnimStart(&half, e->b.a.spr, W_CUT_HALF);
	AnimTick(&half);
	SpriteDraw(&half, x + ((left ? n : -n) >> 1), y + (n >> 1), left, e->b.a.spr->clut[0], e->fade);
}
