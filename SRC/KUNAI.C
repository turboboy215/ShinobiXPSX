/*
	KUNAI.C - the green ninja with two long knives, enemy 35. The original's routine
	is at 0x0609542A.

	He waits until the hero stands at his place, then he comes in from the left edge
	of the screen, and a second one (way 1) from the right. They run at the hero from
	both sides, climb after him, and strike.
*/
#include "GAME.H"

enum								/* e->b.state, also the animation */
{
	K_STAND, K_DUCK, K_CROUCH, K_GET_UP, K_JUMP, K_FALL, K_LAND, K_RUN, K_STOP,
	K_SLASH, K_LOW_SLASH, K_AIR_SLASH, K_HURT, K_DIES, K_CUT, K_CUT_HALF, K_BACK, K_BACK_LAND
};

#define PX(n)		((n) << 16)
#define GRAVITY		0x6f00
#define MOST		0xacb00			/* the fastest jump */
#define RUNS		0x312b0
#define M_WALL		1				/* e->mode: he jumps because a wall is in his way */

/* e->hop = speed of the next jump / 4096, e->plan = how fast sideways / 4096,
   e->told = has thought about getting out of the way */

static int Abs(int n) { return n < 0 ? -n : n; }

static void Face(ENEMY *e, int x)
{
	e->b.flags &= ~F_LEFT;
	if (e->b.x >= x) e->b.flags |= F_LEFT;
}

static void Start(ENEMY *e)
{
	/* what the two carry: the number in the stage's list -> his item, and the other one's */
	static u_char	carry[15][2] =
	{
		{ 0, 255 }, { 1, 255 }, { 2, 255 }, { 3, 255 }, { 4, 255 }, { 5, 255 }, { 6, 255 }, { 7, 255 },
		{ 8, 255 }, { 255, 255 }, { 8, 0 }, { 8, 2 }, { 8, 4 }, { 8, 5 }, { 8, 7 }
	};
	int				i = e->item < 15 ? e->item : 0;

	e->b.state = K_RUN;
	AnimStart(&e->b.a, EnemySet(E_KUNAI), K_RUN);
	e->b.flags &= ~F_NEW;
	e->b.health = 1;
	e->mode = 0;
	if (!e->way)
	{
		e->item = carry[i][0];
		e->b.x = g_view_x;
		EnemyAdd(E_KUNAI, g_view_x + PX(320), e->b.y, 1, carry[i][1]);
	}
	else if (e->way == 2) e->way = 0;
	Face(e, g_hero.x + 1);
}

/* how fast he has to jump to get this high */
static int JumpSpeed(int high)
{
	int up = 0, way = 0;

	while (way < high) { up += GRAVITY; way += up; }
	return (up > MOST ? MOST : up) >> 12;
}

/* the hero is close, facing him, and has his sword out: maybe hop back */
static void MindTheSword(ENEMY *e)
{
	if ((g_hero.flags & F_LEFT) == (e->b.flags & F_LEFT)) return;
	if (Abs(e->b.x - g_hero.x) >= PX(80) || HeroSlash() == 6) { e->told = 0; return; }
	if (e->told) return;
	e->told = 1;
	if (Rand() & 1) e->b.state = K_BACK;
}

static void Run(ENEMY *e)
{
	BODY	*b = &e->b;
	int		to = g_hero.x + (e->way ? PX(40) : -PX(40));

	Face(e, to);
	if (b->touch & (T_LEFT | T_RIGHT))				/* a wall: jump away from it */
	{
		if (b->touch & T_RIGHT) { b->flags &= ~F_LEFT; e->plan = 32; }
		else { b->flags |= F_LEFT; e->plan = -32; }
		b->state = K_JUMP;
		e->timer = 12;
		e->mode |= M_WALL;
		return;
	}
	MindTheSword(e);
	if (StarAhead(b->x + (b->flags & F_LEFT ? -PX(128) : PX(128)), b->y - PX(64), b->x, b->y))
	{
		if (!e->dodged)
		{
			e->dodged = 1;
			if (!(Rand() & 1))
			{
				e->hop = JumpSpeed(PX(160));
				b->state = K_JUMP;
				e->mode &= ~M_WALL;
				return;
			}
		}
	}
	else e->dodged = 0;
	if (Abs(to - b->x) >= RUNS)
	{
		b->flags &= ~F_CROUCH;
		b->vx = b->flags & F_LEFT ? -RUNS : RUNS;
		return;
	}
	b->x = to;
	if (Abs((g_hero.y >> 16) - (b->y >> 16)) < 3)
	{
		b->state = K_STOP;
		e->next = K_SLASH;
	}
	else if (g_hero.y < b->y)						/* he is above */
	{
		e->hop = JumpSpeed(b->y - g_hero.y);
		b->state = K_JUMP;
		e->mode &= ~M_WALL;
	}
	else
	{
		b->state = K_DUCK;
		e->next = K_LOW_SLASH;
	}
}

static void Jump(ENEMY *e)
{
	BODY	*b = &e->b;
	int		sign = b->a.flags & 3;

	if (e->mode & M_WALL)
	{
		if (sign == 1)
		{
			if (--e->timer == 0 || b->x >> 16 != b->old_x >> 16) b->a.flags = (b->a.flags & ~3) | 2;
			else
			{
				b->vy = 0x60000;
				Sound(SND_ENEMY_JUMP);
			}
		}
		if (b->flags & F_AIR)
		{
			b->vx = e->plan << 12;
			if (b->vy < 0) b->state = K_FALL;
		}
		else if ((b->a.flags & 3) == 2) b->state = K_LAND;
		return;
	}
	if (b->flags & F_AIR)
	{
		if (Abs(b->y - g_hero.y) < PX(64) && Abs(b->x - g_hero.x) < PX(56)) { b->state = K_AIR_SLASH; return; }
	}
	else if (sign == 2) b->state = K_LAND;
	if (sign == 1)
	{
		b->vy = e->hop << 12;
		b->a.flags = (b->a.flags & ~3) | 2;
		Sound(SND_ENEMY_JUMP);
	}
}

static void Act(ENEMY *e)
{
	BODY	*b = &e->b;
	int		sign = b->a.flags & 3, left = b->flags & F_LEFT;

	switch (b->state)
	{
	case K_STAND:
	case K_CROUCH:
		if (Abs(b->x - g_hero.x) <= PX(40) && --e->timer) break;
		if (b->flags & F_CROUCH) { b->state = K_GET_UP; e->next = K_RUN; }
		else b->state = K_RUN;
		break;
	case K_JUMP:	Jump(e); break;
	case K_FALL:
		if (b->flags & F_AIR) b->vx = e->plan << 12;
		else b->state = K_LAND;
		break;
	case K_RUN:		Run(e); break;
	case K_STOP:
		if (sign) b->vx = sign == 1 ? 0x1cc80 : sign == 2 ? 0x13300 : 0x9980;
		if (sign && left) b->vx = -b->vx;
		break;
	case K_SLASH:
	case K_LOW_SLASH:	Face(e, g_hero.x); break;
	case K_AIR_SLASH:
		Face(e, g_hero.x);
		if (sign == 1 && !(b->flags & F_AIR)) b->state = K_LAND;
		break;
	case K_BACK:
		if (sign == 1)
		{
			b->vx = left ? 0x39900 : -0x39900;
			b->vy = 0x4cc00;
			Sound(SND_ENEMY_JUMP);
			b->a.flags &= ~3;
		}
		else if (!(b->flags & F_AIR)) b->state = K_BACK_LAND;
		break;
	}
}

/* an animation has ended. Returns 1 if he is gone */
static int WhatNext(ENEMY *e)
{
	BODY *b = &e->b;

	switch (b->state)
	{
	case K_DUCK:	b->flags |= F_CROUCH; b->state = e->next; break;
	case K_GET_UP:	b->flags &= ~F_CROUCH; b->state = e->next; break;
	case K_STOP:	b->state = e->next; break;
	case K_LAND:
		b->flags &= ~F_CROUCH;
		if (e->mode & M_WALL) { e->mode &= ~M_WALL; b->state = K_RUN; break; }
	case K_SLASH:
		b->flags &= ~F_CROUCH;
		b->state = K_STAND;
		e->timer = 120;
		break;
	case K_LOW_SLASH:
		b->flags |= F_CROUCH;
		b->state = K_CROUCH;
		EnemyNewState(e);
		e->timer = 120;
		break;
	case K_HURT:
		if (b->flags & F_AIR) { b->a.ended = b->a.step = b->a.count = 0; break; }
		b->state = K_STAND;
		b->flags &= ~F_HURT;
		e->timer = 3;
		break;
	case K_BACK_LAND:	b->state = K_STAND; e->timer = 3; break;
	case K_DIES:
		EnemyDrops(e);
		e->kind = 0;
		return 1;
	}
	return 0;
}

static void Hurt(ENEMY *e, int hit)
{
	int slash = hit == 2 ? HeroSlash() : 4;

	if (e->b.health > 0) e->b.state = K_HURT;
	else
	{
		e->b.state = K_DIES;
		if (slash != 4 && slash != 5)
		{
			e->b.state = K_CUT;
			AnimStart(&e->half, e->b.a.spr, K_CUT_HALF);
		}
		Sound(SND_NINJA_HURT);
	}
	EnemyNewState(e);
}

void KunaiTick(ENEMY *e)
{
	BODY	*b = &e->b;
	int		hit;

	if ((Abs(b->x - g_view_x - PX(160)) >= PX(256) || Abs(b->y - g_view_y - PX(112)) >= PX(256)) &&
		!(b->flags & (F_HURT | F_AIR))) return;
	if (b->flags & F_NEW)
	{
		if (!e->way && (Abs(b->x - g_hero.x) >= PX(16) || Abs(b->y - g_hero.y) >= PX(200))) return;
		if (g_stage->number == STAGE_2_1 && b->y < g_hero.y) return;	/* only from below */
		Start(e);
	}
	if (EnemyTouch(e, 1, 1))
	{
		Sound(SND_HIT);
		g_hero.flags |= F_LEFT;						/* the hero turns to him */
		if (b->flags & F_LEFT) g_hero.flags &= ~F_LEFT;
	}
	hit = HeroHitsEnemy(e);
	if (!(b->flags & F_AIR)) b->vx = 0;
	if ((b->flags & F_HURT) && b->state != K_DIES && b->state != K_CUT && b->state != K_HURT) Hurt(e, hit);
	if (b->a.ended) { if (WhatNext(e)) return; }
	else Act(e);
	BodyMove(b);
	EnemyInside(e);
	BodyGround(b, 3, 8);
	EnemyNewState(e);
	e->show = 1;
	e->fade = b->state == K_DIES ? b->a.flags & 3 : 0;
	if (b->state == K_CUT && (b->a.flags & 3) == 1)
	{
		AnimTick(&e->half);
		if (e->half.ended) { EnemyDrops(e); e->kind = 0; return; }
		e->fade = e->half.flags & 3;
	}
	AnimTick(&b->a);
}
