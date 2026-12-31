/*
	BOMBER.C - the ninja with hand grenades, enemy 36. The original's routine is at 0x06093C62, the
	grenade's at 0x06094FB0. In stage 5-1 four of them come on a cart.

	He stands like the ordinary ninja, throws from where he can hit the hero, or jumps and throws down.
	The grenade is in his hand first (e->flame), and goes off where it touches something.
*/
#include "GAME.H"

enum								/* e->b.state, also the animation */
{
	N_STAND = 0, N_DUCK = 1, N_CROUCH = 2, N_GET_UP = 3,
	N_JUMP = 4, N_FALL = 5, N_LAND = 6,
	N_THROW = 9, N_LOW_THROW = 10, N_AIR_THROW = 11, N_AFTER_THROW = 12,
	N_HURT = 13, N_DIES = 14, N_CUT = 15, N_CUT_HALF = 16
};
#define A_GRENADE	17
#define A_BLAST		18

#define PX(n)		((n) << 16)
#define FAR			PX(256)
#define LEAP		0x80000
#define SPEED		0x5ff00				/* of a grenade: 6 pixels a tick */
#define NOWHERE		(-PX(1024))			/* a new one is here for one tick */

static int Abs(int n) { return n < 0 ? -n : n; }

/* he has none in his hand any more */
static void LetGo(ENEMY *e)
{
	if (e->flame) StarGone(e->flame);
	e->flame = 0;
}

static void Rest(ENEMY *e, int timer)
{
	e->b.state = e->b.flags & F_CROUCH ? N_CROUCH : N_STAND;
	e->timer = timer;
}

static void Restart(ENEMY *e)
{
	e->b.a.ended = e->b.a.step = e->b.a.count = 0;
}

/* where his hand is in each picture of a throw: how far behind him, and how high */
static signed char hand[3][7][2] =
{
	{ { 24, 56 }, { 24, 66 }, { 16, 64 }, { 14, 58 }, { 11, 51 }, { -34, 44 } },
	{ { 16, 27 }, { 31, 40 }, { 25, 42 }, { 21, 39 }, { 10, 34 }, { -34, 19 } },
	{ { 0, 60 }, { 1, 62 }, { 2, 65 }, { 6, 66 }, { 1, 66 }, { -11, 64 }, { -25, 43 } }
};

/* the three throws: 0 = standing, 1 = crouching, 2 = in the air */
static void Throws(ENEMY *e, int how)
{
	BODY	*b = &e->b, *g;
	int		sign = b->a.flags & 3, i = b->a.step - 1, y, left = b->flags & F_LEFT, angle;

	if (i < 0) i = 0;
	if (i > 6) i = 6;
	y = b->y - PX(hand[how][i][1]);
	if (sign == 1)									/* a new one, if you can see it */
	{
		e->flame = 0;
		if (y >= g_view_y && y <= g_view_y + PX(224)) e->flame = StarThrow(STAR_GRENADE, NOWHERE, NOWHERE, 0, SPEED);
		b->a.flags = (b->a.flags & ~3) | 2;
		if (!e->flame)
		{
			b->state = how == 1 ? N_CROUCH : N_STAND;
			e->timer = 50;
		}
		return;
	}
	g = e->flame;
	if (sign != 2 || !g) return;
	if (StarAnim(g, STAR_GRENADE) == -1)			/* it is gone, and something else may be in its place */
	{
		e->flame = 0;
		b->state = how == 1 ? N_CROUCH : N_STAND;
		e->timer = 50;
		return;
	}
	if (((STAR *)g)->over) { e->flame = 0; b->a.flags &= ~3; return; }		/* it went off in his hand */
	g->flags = (g->flags & ~F_LEFT) | left;
	g->x = b->x + (left ? PX(hand[how][i][0]) : -PX(hand[how][i][0]));
	g->y = y;
	g->vx = g->vy = 0;
	if (b->a.step != (how == 2 ? 6 : 5)) return;
	if (how == 2)
	{
		angle = AimAt((g_hero.x >> 16) - (g->x >> 16), ((g_hero.y - (left ? PX(64) : PX(32))) >> 16) - (g->y >> 16));
		g->vx = Mul(SPEED, Cos(angle));
		g->vy = Mul(SPEED, Sin(angle));
	}
	else
	{
		g->vx = left ? -SPEED : SPEED;
		if (how == 0 && g_stage->number == STAGE_5_1) g->vx += b->x - b->old_x;		/* twice: the original does that there */
	}
	g->vx += b->x - b->old_x;
	e->flame = 0;
	b->a.flags &= ~3;
	Sound(SND_ENEMY_THROW);
}

static void Stand(ENEMY *e)
{
	BODY	*b = &e->b;
	HERO	*h = &g_hero;
	int		crouching = b->flags & F_CROUCH, top = h->y - (h->height << 19), y;

	EnemyFace(e);
	if (b->flags & F_AIR) { b->state = N_FALL; EnemyNewState(e); return; }
	if (StarAhead(b->x + (b->flags & F_LEFT ? -PX(128) : PX(128)), b->y - PX(64), b->x, b->y))
	{
		if (!e->dodged)
		{
			e->dodged = 1;
			if (!(Rand() & 1)) { b->state = N_JUMP; return; }
		}
	}
	else e->dodged = 0;
	if (Abs(h->x - b->x) >= FAR || --e->timer > 0) return;
	y = b->y - PX(44);
	if (y < h->y && y > top)
	{
		b->state = crouching ? N_GET_UP : N_THROW;
		if (crouching) e->next = N_THROW;
		return;
	}
	y = b->y - PX(19);
	if (y < h->y && y > top)
	{
		b->state = crouching ? N_LOW_THROW : N_DUCK;
		if (!crouching) e->next = N_LOW_THROW;
		return;
	}
	b->state = N_JUMP;
}

static void Act(ENEMY *e)
{
	BODY	*b = &e->b;
	int		sign = b->a.flags & 3;

	switch (b->state)
	{
	case N_STAND:
	case N_CROUCH:	Stand(e); break;
	case N_JUMP:
		if (!(b->flags & F_AIR) && b->a.flags == 2) b->state = N_STAND;
		if (!sign) break;
		if (b->air < (g_stage->number == STAGE_5_2 ? 5 : 8))
		{
			if (sign == 1) b->a.flags ^= 3;
			b->vy = LEAP;
		}
		else if (b->air == (g_stage->number == STAGE_5_2 ? 10 : 13))
		{
			b->state = N_AIR_THROW;
			b->a.flags &= ~3;
		}
		break;
	case N_FALL:
		if (b->flags & F_AIR) break;
		b->flags &= ~F_CROUCH;
		b->state = N_STAND;
		e->timer = 50;
		break;
	case N_THROW:		Throws(e, 0); break;
	case N_LOW_THROW:	Throws(e, 1); break;
	case N_AIR_THROW:
		if (b->flags & F_AIR) { Throws(e, 2); break; }
		LetGo(e);
		b->state = N_AFTER_THROW;
		break;
	case N_DIES:
	case N_CUT:
		if (b->flags & F_AIR) b->a.step = b->a.count = 0;
		break;
	}
}

/* an animation has ended. Returns 1 if he is gone */
static int WhatNext(ENEMY *e)
{
	BODY *b = &e->b;

	switch (b->state)
	{
	case N_DUCK:	b->flags |= F_CROUCH; b->state = e->next; break;
	case N_GET_UP:	b->flags &= ~F_CROUCH; b->state = e->next; break;
	case N_HURT:
		if (b->flags & F_AIR) { Restart(e); break; }
		Rest(e, 3);
		b->flags &= ~F_HURT;
		break;
	case N_DIES:
		EnemyDrops(e);
		LetGo(e);
		e->kind = 0;
		return 1;
	default:		Rest(e, 50);
	}
	return 0;
}

void BomberTick(ENEMY *e)
{
	BODY	*b = &e->b;
	int		hit, slash;

	if (b->flags & F_NEW)
	{
		b->state = N_STAND;
		AnimStart(&b->a, EnemySet(E_BOMBER), N_STAND);
		b->flags &= ~F_NEW;
		b->health = 1;
		EnemyFace(e);
	}
	if (EnemyFar(e, FAR) && !(b->flags & (F_AIR | F_HURT)))
	{
		b->state = N_STAND;
		LetGo(e);
		e->timer = 3;
		EnemyNewState(e);
		return;
	}
	if (EnemyHitsHero(e, 1))
	{
		g_hero.flags |= F_LEFT;						/* the hero turns to him */
		if (b->flags & F_LEFT) g_hero.flags &= ~F_LEFT;
	}
	hit = HeroHitsEnemy(e);
	if ((b->flags & F_HURT) && b->state != N_HURT && b->state != N_DIES && b->state != N_CUT)
	{
		LetGo(e);
		slash = hit == 2 ? HeroSlash() : 4;
		if (b->health > 0) b->state = N_HURT;
		else if (slash == 4 || slash == 5) b->state = N_DIES;
		else
		{
			b->state = N_CUT;
			AnimStart(&e->half, b->a.spr, N_CUT_HALF);
		}
		Sound(SND_NINJA_HURT);
		EnemyNewState(e);
	}
	if (b->a.ended) { if (WhatNext(e)) return; }
	else Act(e);
	BodyMove(b);
	BodyGround(b, 3, 8);
	EnemyNewState(e);

	e->show = 1;
	e->fade = b->state == N_DIES ? b->a.flags & 3 : 0;
	if (b->state == N_CUT && (b->a.flags & 3) == 1)
	{
		AnimTick(&e->half);
		if (e->half.ended)
		{
			EnemyDrops(e);
			LetGo(e);
			e->kind = 0;
			return;
		}
		e->fade = e->half.flags & 3;
	}
	AnimTick(&b->a);
}

/* ---- the grenade ------------------------------------------------------------------------ */

static void HurtsHero(void)
{
	Effect(FX_HIT, g_hit_x, g_hit_y, 0, 0);
	HeroHurt(1, g_hit_x, 0);
}

/* s->over = 1: it has gone off. Then it only is a hit area for a moment */
void GrenadeTick(STAR *s)
{
	BODY	*b = &s->b;
	int		bang, x, y;

	if (b->flags & F_NEW)
	{
		AnimStart(&b->a, EnemySet(E_BOMBER), A_GRENADE);
		b->flags &= ~F_NEW;
		b->vx = b->vy = 0;
		s->angle = 0;
	}
	if (!s->over)
	{
		b->x += b->vx;
		b->y -= b->vy;
		if (b->vx || b->vy)
		{
			b->vy -= 0x2660;
			s->angle += b->flags & F_LEFT ? -2 : 2;
		}
		bang = StarTouchesHero(s, 0) >= 0;
		if (StarTouchesHero(s, 1) == BOX_BODY) { HurtsHero(); bang = 1; }
		if ((g_stage->number == STAGE_5_1 || g_stage->number == STAGE_8_1) && CartStops(b)) bang = 1;
		if (TowerStops(b)) bang = 1;
		if ((b->vx || b->vy) && (StageTouch(b->x, b->y) & 15)) bang = 1;
		if (bang)
		{
			Sound(SND_EXPLOSION);
			s->over = 1;
			Effect(FX_DUST, b->x, b->y, 0, 0);
			Effect(FX_DUST, b->x + PX(5), b->y - PX(5), 0, 5);
			Effect(FX_DUST, b->x - PX(7), b->y - PX(3), 0, 8);
			AnimStart(&b->a, b->a.spr, A_BLAST);
		}
		x = b->x - g_view_x;
		y = b->y - g_view_y;
		if (b->x != NOWHERE && (x < -PX(128) || x > PX(448) || y < -PX(128) || y > PX(448))) { s->used = 0; return; }
	}
	else
	{
		if (StarTouchesHero(s, 2) == BOX_BODY) HurtsHero();
		if (b->a.ended) { s->used = 0; return; }
	}
	AnimTick(&b->a);
}

void GrenadeDraw(STAR *s, int x, int y)
{
	if (s->over) return;							/* only the smoke is there */
	SpriteFree(&s->b.a, x, y, (s->b.flags & F_LEFT) != 0, ONE, ONE, -s->angle & 255, s->b.a.spr->clut[2], 0);
}
