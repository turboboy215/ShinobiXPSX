/*
	SOLDIER.C - the soldier with the bazooka, enemy 22, and his missiles. The original's
	routines are at 0x06073F74 and 0x06074F38. He takes four hits.

	Far away he walks around and shoots, close to the hero he strikes with a knife. In
	some places (way 0) another one drops in from above some time after he has died.
*/
#include "GAME.H"

enum								/* e->b.state, also the animation */
{
	S_STAND, S_AWAY, S_SHOOT, S_KNIFE, S_FALL, S_LAND, S_DIES, S_HURT, S_CUT, S_WALK,
	S_BLAST, S_MISSILE, S_FLASH, S_ARC, S_CUT_HALF, S_GONE, S_BACK, S_WAIT, S_PAUSE
};

/* e->mode */
#define M_KNIFE		1				/* walks up to the hero to use the knife */
#define M_AGAIN		2
#define M_SHOOT		4				/* is where he wants to shoot */
#define M_BLOCKED	8

/* e->next = the state after S_PAUSE, e->plan = how far the hero was when he began to walk,
   e->hop = where he walks to, e->count = place in the table in Choose,
   e->order = 1: the next one may drop in */

#define PX(n)		((n) << 16)

static int Abs(int n) { return n < 0 ? -n : n; }

static int Ahead(ENEMY *e, int speed)
{
	return e->b.flags & F_LEFT ? -speed : speed;
}

static void Start(ENEMY *e)
{
	BODY *b = &e->b;

	b->state = e->way & 31 ? S_WAIT : S_GONE;
	AnimStart(&b->a, EnemySet(E_SOLDIER), b->state);
	b->flags &= ~(F_NEW | F_LEFT);
	if (b->x >= g_hero.x) b->flags |= F_LEFT;
	b->health = 4;
	e->order = 1;
	e->home_x = b->x & ~0xffff;
	e->home_y = b->y & ~0xffff;
}

/* the hero swings his sword right in front of him */
static int StepsBack(ENEMY *e)
{
	BODY *b = &e->b;

	if ((g_hero.flags & F_LEFT) == (b->flags & F_LEFT) || Abs(b->x - g_hero.x) >= PX(80) ||
		Abs(b->y - g_hero.y) >= PX(30) || (b->touch & (T_LEFT | T_RIGHT)) || HeroSlash() == 6) return 0;
	b->state = S_BACK;
	return 1;
}

static int HowFar(ENEMY *e)
{
	int d = Abs(g_hero.x - e->b.x);

	return d < PX(24) ? 0 : d < PX(56) ? 1 : d < PX(72) ? 2 : d < PX(160) ? 3 : 4;
}

/* walks backwards to a place 64 pixels away, to have room for a shot */
static void GoAway(ENEMY *e)
{
	int x, end;

	e->hop = 0;
	if (e->b.touch & (T_LEFT | T_RIGHT)) return;
	e->b.state = S_AWAY;
	e->mode &= ~M_BLOCKED;
	if (e->b.flags & F_LEFT)
	{
		x = e->b.x + PX(64);
		end = PX(g_stage->width - 25);
		if (x >= end) x = end;
	}
	else
	{
		x = e->b.x - PX(64);
		end = g_left_limit + PX(25);
		if (x <= end) x = end;
	}
	e->hop = x >> 16;
}

static void Walk(ENEMY *e, int far)
{
	e->b.state = S_WALK;
	e->plan = far;
}

static void Choose(ENEMY *e, int far)
{
	static u_char	again[13] = { 0, 1, 1, 0, 0, 1, 1, 0, 1, 0, 1, 1, 0 };
	int				hangs = g_hero.flags & F_HANG;

	switch (far)
	{
	case 1:
		if ((g_hero.flags & F_AIR) && !hangs) { e->b.state = S_KNIFE; break; }
	case 0:
		if ((Rand() >> 7) % 101 < 30) e->b.state = S_KNIFE;
		else GoAway(e);
		break;
	case 2:
		if (e->mode & M_AGAIN)
		{
			if (hangs) { e->b.state = S_STAND; break; }
			e->mode = (e->mode & ~M_AGAIN) | M_KNIFE;
			Walk(e, far);
		}
		else if (g_clock & 1)
		{
			e->mode |= M_KNIFE;
			Walk(e, far);
		}
		else GoAway(e);
		break;
	case 3:
		if (e->mode & M_SHOOT)
		{
			if (hangs) { e->b.state = S_STAND; break; }
			e->b.state = S_SHOOT;
			e->mode &= ~M_SHOOT;
			break;
		}
		if (again[e->count])
		{
			Walk(e, far);
			e->mode |= M_AGAIN;
		}
		else if (!(e->mode & M_BLOCKED) && !hangs) e->b.state = S_SHOOT;
		if (++e->count > 12) e->count = 0;
		break;
	case 4:
		Walk(e, far);
	}
}

static void Shoot(ENEMY *e)
{
	BODY	*b = &e->b, *m;
	int		left = b->flags & F_LEFT;

	if ((b->a.flags & 3) == 1)
	{
		b->a.flags &= ~3;
		m = StarThrow(STAR_MISSILE, b->x + Ahead(e, PX(32)), b->y - PX(51), left ? -10 : 10, Ahead(e, 0x7cb80));
		Sound(SND_BAZOOKA);
		if (m) m->flags |= left;
	}
	if (b->a.step == 3 && b->a.count == 1)			/* fire comes out at the back */
	{
		m = StarThrow(STAR_FLASH, b->x, b->y, 0, 0);
		if (m) m->flags |= left;
	}
}

/* returns 1 if there is nothing more to do in this tick */
static int Act(ENEMY *e)
{
	BODY	*b = &e->b;
	int		sign = b->a.flags & 3, left = b->flags & F_LEFT, d = Abs(b->x - g_hero.x), far;

	switch (b->state)
	{
	case S_STAND:
		b->flags &= ~F_LEFT;
		if (b->x >= g_hero.x) b->flags |= F_LEFT;
		if (b->flags & F_AIR) b->state = S_FALL;
		else if (!StepsBack(e) && sign == 1) Choose(e, HowFar(e));
		break;
	case S_AWAY:
		if ((b->touch & (left ? T_RIGHT : T_LEFT)) || (left ? g_hero.x > b->x : g_hero.x < b->x)) { b->state = S_STAND; break; }
		if (sign == 1)
		{
			b->a.flags &= ~3;
			if ((left ? PX(e->hop) < b->x : PX(e->hop) > b->x) || d >= PX(160))
			{
				b->state = S_STAND;
				e->mode |= M_SHOOT;
				break;
			}
		}
		if (b->flags & F_AIR) b->state = S_FALL;
		else if (!StepsBack(e)) b->vx = Ahead(e, -0x17fc0);
		break;
	case S_SHOOT:	Shoot(e); break;
	case S_FALL:	if (!(b->flags & F_AIR)) b->state = S_LAND; break;
	case S_DIES:
	case S_CUT:		if (b->flags & F_AIR) b->a.step = b->a.count = 0; break;
	case S_WALK:
		if (b->touch & (left ? T_LEFT : T_RIGHT))
		{
			b->state = S_STAND;
			e->mode |= M_BLOCKED;
			break;
		}
		if (d < PX(56))
		{
			b->state = S_STAND;
			if (!(e->mode & M_KNIFE)) break;
			e->mode &= ~M_KNIFE;
			b->state = S_PAUSE;
			e->next = S_KNIFE;
			break;
		}
		far = HowFar(e);
		if (far != e->plan)
		{
			Choose(e, far);
			if (b->state != S_WALK)
			{
				e->next = b->state;
				b->state = S_PAUSE;
				break;
			}
		}
		if (b->flags & F_AIR) b->state = S_FALL;
		else if (!StepsBack(e)) b->vx = Ahead(e, 0xe640);
		break;
	case S_GONE:
		if (d < PX(236) && e->order)
		{
			e->order = 0;
			b->y = g_view_y;
			b->vy = -0x80000;
			b->state = S_FALL;
			b->flags &= ~F_HURT;
			break;
		}
		if (!e->timer) e->order = 1;
		return 1;
	case S_BACK:
		if (b->touch & (left ? T_RIGHT : T_LEFT)) b->state = S_STAND;
		else if (b->flags & F_AIR) b->state = S_FALL;
		else b->vx = Ahead(e, -0x1cc80);
		break;
	case S_WAIT:	if (d < PX(200)) b->state = S_STAND; break;
	case S_PAUSE:	if (sign == 1) b->state = e->next; break;
	}
	return 0;
}

/* returns 1 if there will be no other one */
static int Dead(ENEMY *e)
{
	BODY *b = &e->b;

	EnemyDrops(e);
	if (e->way & 31) { e->kind = 0; return 1; }
	b->state = S_GONE;
	b->health = 4;
	b->x = e->home_x;
	b->y = e->home_y;
	e->timer = 500;
	e->mode = 0;
	return 0;
}

static int WhatNext(ENEMY *e)
{
	BODY *b = &e->b;

	switch (b->state)
	{
	case S_HURT:
		if (b->flags & F_AIR) { b->a.ended = b->a.step = b->a.count = 0; break; }
		b->flags &= ~F_HURT;
	case S_SHOOT:
	case S_KNIFE:
	case S_LAND:
	case S_BACK:	b->state = S_STAND; break;
	case S_DIES:	return Dead(e);
	}
	return 0;
}

/* he does not walk over an edge */
static void MindTheEdge(ENEMY *e)
{
	BODY	*b = &e->b;
	int		left = b->flags & F_LEFT, right_way;

	if (b->state != S_BACK && b->state != S_AWAY && b->state != S_WALK) return;
	right_way = b->state == S_WALK ? !left : left != 0;
	if (StageTouch(b->x + (right_way ? PX(16) : -PX(16)), b->y + PX(8)) & T_FLOOR) return;
	b->touch |= right_way ? T_RIGHT : T_LEFT;
}

static int ArcFrame(ENEMY *e)
{
	static signed char	arc[13] = { -1, -1, -1, 0, 1, 2, -1, -1, 3, 4, -1, -1, -1 };

	return e->b.state == S_KNIFE ? arc[e->b.a.step] : -1;
}

void SoldierTick(ENEMY *e)
{
	BODY	*b = &e->b;
	int		hit = 0, slash, y;

	if (b->flags & F_NEW) Start(e);
	if (e->timer) e->timer--;
	y = b->y - g_view_y - PX(112);
	if ((Abs(b->x - g_view_x - PX(160)) >= PX(256) || Abs(y) >= PX(176)) && (!(b->flags & F_HURT) || b->state == S_GONE)) return;
	if (b->state != S_GONE)
	{
		if (Abs(b->y - g_hero.y) > PX(160)) b->state = S_WAIT;
		if (EnemyTouch(e, 1, 1) == 1) Sound(SND_HIT);
		hit = HeroHitsEnemy(e);
	}
	else b->flags |= F_HURT;						/* nothing can hit him */
	if (!(b->flags & F_AIR)) b->vx = 0;
	if ((b->flags & F_HURT) && b->state != S_GONE && b->state != S_HURT && b->state != S_DIES && b->state != S_CUT)
	{
		slash = hit == 2 ? HeroSlash() : 4;
		if (b->health > 0) b->state = S_HURT;
		else if (slash == 4 || slash == 5) b->state = S_DIES;
		else
		{
			b->state = S_CUT;
			AnimStart(&e->half, b->a.spr, S_CUT_HALF);
		}
		EnemyNewState(e);
	}
	if (b->a.ended) { if (WhatNext(e)) return; }
	else if (Act(e)) return;
	if (b->state != S_GONE)
	{
		BodyMove(b);
		EnemyInside(e);
		BodyGround(b, 4, 1);
		MindTheEdge(e);
	}
	EnemyNewState(e);
	e->show = b->state != S_GONE;
	e->fade = b->state == S_DIES ? b->a.flags & 3 : 0;
	if (b->state == S_CUT && (b->a.flags & 3) == 1)
	{
		AnimTick(&e->half);
		e->fade = e->half.flags & 3;
		if (e->half.ended)
		{
			if (Dead(e)) return;
			EnemyNewState(e);
			e->show = 0;
		}
	}
	if ((ArcFrame(e) == 0 || ArcFrame(e) == 3) && !b->a.count) Sound(SND_SWISH);
	e->which = ArcFrame(e);
	AnimTick(&b->a);
}

/* the arc of his knife, and the half that was cut off */
void SoldierDraw(ENEMY *e, int x, int y)
{
	SPRITES	*s = e->b.a.spr;
	int		left = (e->b.flags & F_LEFT) != 0;
	ANIM	arc;

	if (e->b.state == S_CUT && (e->b.a.flags & 3) == 1) SpriteDraw(&e->half, x, y, left, s->clut[2], e->half.flags & 3);
	if (e->which < 0 || e->b.state != S_KNIFE) return;
	AnimStart(&arc, s, S_ARC);
	arc.step = e->which;
	AnimTick(&arc);
	SpriteDraw(&arc, x, y, left, s->clut[1], 1);
}
