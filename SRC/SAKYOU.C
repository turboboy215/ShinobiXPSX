/*
	SAKYOU.C - Sakyou, who waits at the top of stage 2-1, enemy 33. The original's
	routine is at 0x06089F10.

	He leaps in, and then does one of three things: throws spinning blades from the
	ground, jumps and throws them down in pairs, or turns himself into a whirlwind that
	sweeps over the place. After a hit he leaps to the other side and scatters seven.

	His pictures stay in main memory, and SPRITE.C copies what is needed.
*/
#include "GAME.H"

enum								/* e->b.state, also the animation */
{
	S_COMES, S_LANDS, S_READY, S_THROWS, S_JUMPS, S_WHIRLS, S_DIES, S_CUT, S_HURT,
	S_BLOOD = 12, S_WHIRL_ENDS, S_DODGES, S_WIND, S_LEAPS
};

#define PX(n)		((n) << 16)
#define JUMP		0xacb00
#define THROW		0x4cc00

/* the place he fights on */
#define LEFT_END	552
#define RIGHT_END	813
#define MIDDLE		674

#define M_THREW		2				/* e->mode: the seven blades are gone */
#define M_RIGHT		1				/* e->plan while he whirls */
#define M_LEFT		2

/* e->count = a counter for each state, next, repeats = how often again,
   plan = where the whirlwind goes, or his angle in the air, hop = part of the whirlwind's way,
   order = where it turns around, or ticks to rise, or how far the halves are apart,
   slash = the hero's last slash, then ticks of blood */

static int	chance;					/* he has random numbers of his own */
static int	wind;					/* how big the whirlwind is, 32 = all of it */

static int Abs(int n) { return n < 0 ? -n : n; }

static void Face(ENEMY *e)
{
	e->b.flags &= ~F_LEFT;
	if (g_hero.x < e->b.x) e->b.flags |= F_LEFT;
}

static void Start(ENEMY *e)
{
	static u_char health[3] = { 15, 18, 21 };

	e->b.state = S_COMES;
	AnimStart(&e->b.a, EnemySet(E_SAKYOU), S_COMES);
	e->b.flags = (e->b.flags & ~F_NEW) | F_LEFT;
	e->b.health = g_boss_full = health[g_level];
	e->count = e->next = e->repeats = e->plan = e->hop = e->slash = e->order = 0;
	wind = 0;
	chance = (g_clock * 5 + 0x3573) & 0xffff;
}

/* the angle from there to the hero's chest */
static int Aim(ENEMY *e, int x, int y)
{
	int a = AimAt((g_hero.x >> 16) - (x >> 16), ((g_hero.y - PX(32)) >> 16) - (y >> 16));

	return e->b.flags & F_LEFT ? a + 128 : a;		/* because the speed is negative then */
}

static void Blade(ENEMY *e, int x, int y, int angle, int speed)
{
	StarThrow(STAR_BLADE, x, y, angle, e->b.flags & F_LEFT ? -speed : speed);
}

static void Next(ENEMY *e, int state)
{
	e->b.state = state;
	e->count = 0;
}

/* standing: what now? */
static void Decide(ENEMY *e)
{
	BODY *b = &e->b;

	if (!e->timer) e->timer = 16;
	else if (!--e->timer)
	{
		e->order = 0;
		b->flags &= ~F_ATTACK;
		if (e->next == 0) { Next(e, S_THROWS); e->next = 1; e->repeats = chance & 3; }
		else if (e->next == 1) { Next(e, S_JUMPS); e->next = 2; e->repeats = chance & 3; }
		else
		{
			Next(e, S_WHIRLS);
			e->next = e->repeats = 0;
			if (!e->hop) e->plan = 0;
			b->flags |= F_ATTACK;
			wind = 0;
		}
		return;
	}
	if (!StarAhead(b->x, b->y - PX(64), b->x + (b->flags & F_LEFT ? -PX(240) : PX(240)), b->y + PX(16))) e->order = 0;
	else if (!e->order)								/* the hero has thrown something: jump over it */
	{
		e->order = 1;
		if ((chance >> 4 & 1) && Abs(g_hero.x - b->x) > PX(200))
		{
			Next(e, S_DODGES);
			e->repeats = 0;
		}
	}
}

/* up while the animation says 1. 3 = go on after landing */
static void JumpUp(ENEMY *e)
{
	BODY *b = &e->b;

	if ((b->a.flags & 3) == 1)
	{
		if (!e->count) b->vy = JUMP;
		if (b->vy >= 0) e->count++;
		else { b->a.flags &= ~1; e->count = 0; }
	}
}

static void GoOn(ENEMY *e)
{
	if ((e->b.a.flags & 3) != 3 || (e->b.flags & F_AIR)) return;
	e->b.a.step++;
	e->b.a.flags &= ~3;
}

static void EndWhirl(ENEMY *e)
{
	Next(e, S_WHIRL_ENDS);
	e->hop = e->repeats = wind = 0;
}

/* The whirlwind goes to the middle between where it began and one end, turns around there or
   goes on, until it has crossed the place a few times. e->hop: 0, 2, 4, 6 = waits for the next
   round, 1, 3, 5 = sweeps, 7 = back to the middle, 8 = ends, 9 = the hero is behind it: stops */
static void Whirl(ENEMY *e)
{
	BODY	*b = &e->b;
	int		x = b->x >> 16, part = e->hop, fast = part == 1 || part == 7 ? 0x1330 : 0x2660, to;

	switch (part)
	{
	case 0:
	case 2:
	case 4:
	case 6:
		if (!(b->a.flags & 1)) break;
		if (e->hop && (chance >> 4 & 15) < 4) EndWhirl(e);
		else e->hop++;
		b->a.flags &= ~1;
		break;
	case 1:
	case 3:
	case 5:
	case 7:
		if (!e->count)
		{
			if (part == 7)
			{
				e->plan = b->x > PX(MIDDLE) ? M_LEFT : M_RIGHT;
				e->order = (x + MIDDLE) / 2;
			}
			else
			{
				e->plan = part != 1 ? (e->plan == M_RIGHT ? M_LEFT : M_RIGHT) : b->x > g_hero.x ? M_LEFT : M_RIGHT;
				e->order = (x + (e->plan == M_LEFT ? LEFT_END : RIGHT_END)) / 2;
			}
		}
		b->vx = e->count * (e->plan == M_RIGHT ? fast : -fast);
		to = PX(e->order);
		if (part == 7)
		{
			if (b->x > PX(MIDDLE - 4) && b->x < PX(MIDDLE + 4))
			{
				e->hop++;
				e->count = b->vx = 0;
				b->x = PX(MIDDLE);
				break;
			}
		}
		else if (b->x > to - PX(8) && b->x < to + PX(8) &&
			((e->plan == M_RIGHT && b->x > g_hero.x) || (e->plan == M_LEFT && b->x < g_hero.x)))
		{
			e->order = e->hop;
			e->hop = 9;
			break;
		}
		if (e->plan == M_RIGHT) e->count += b->x > to ? -1 : 1;
		else if (e->plan == M_LEFT) e->count += b->x < to ? -1 : 1;
		break;
	case 8:
		EndWhirl(e);
		break;
	case 9:
		if ((e->count -= 4) >= 0) break;
		e->count = 0;
		e->hop = e->order;
		if (chance >> 8 < 128) { EndWhirl(e); b->vx = 0; }
		break;
	}
	if (e->count && ((e->plan == M_LEFT && b->x < PX(LEFT_END)) || (e->plan == M_RIGHT && b->x > PX(RIGHT_END))))
	{
		b->vx = 0;
		e->hop++;
		e->count = 0;
	}
}

static void ThrowOne(ENEMY *e)
{
	BODY	*b = &e->b;
	int		dx = e->count ? PX(37) : PX(40);

	if (!(b->a.flags & 1)) return;
	Sound(SND_THROW);
	Blade(e, b->x + (b->flags & F_LEFT ? -dx : dx), b->y - (e->count ? PX(36) : PX(63)), 0, THROW);
	b->a.flags &= ~1;
	e->count = !e->count;
}

static void ThrowTwo(ENEMY *e)
{
	BODY	*b = &e->b;
	int		first = !e->count, dx = first ? PX(32) : PX(31), x, y, a;

	if ((b->a.flags & 3) != 2) return;
	x = b->x + (b->flags & F_LEFT ? -dx : dx);
	y = b->y - (first ? PX(46) : PX(48));
	if (first) e->count++;
	a = Aim(e, x, y);
	Sound(SND_THROW_ALL);
	Blade(e, x, y, a - 2, THROW);
	Blade(e, x, y, a + 2, THROW);
	b->a.flags &= ~3;
}

static void Leap(ENEMY *e)
{
	BODY	*b = &e->b;
	int		i, a;

	if (b->air < e->order) b->vy = 0xa0000;
	if (b->vy < 0 && !(e->mode & M_THREW) && Abs(b->y - g_bottom) > PX(180))
	{
		a = Aim(e, b->x, b->y);
		Sound(SND_THROW_ALL);
		for (i = -24; i <= 24; i += 8) Blade(e, b->x, b->y - PX(32), a + i, 0x40000);
		e->mode |= M_THREW;
	}
	b->vx = b->flags & F_LEFT ? -0x58000 : 0x58000;
	if (b->flags & F_LANDED)
	{
		b->state = S_READY;
		b->vx = b->vy = 0;
		e->next = chance / 7 >> 8 & 3;
		if (e->next == 3) e->next = 0;
		e->mode &= ~M_THREW;
	}
	e->plan++;
}

/* to the side of the screen that is further away */
static void LeapAway(ENEMY *e)
{
	int to, d = g_view_x - e->b.x;

	if (Abs(d) >= Abs(d + PX(320)))
	{
		e->b.flags |= F_LEFT;
		to = g_view_x + PX(10);
	}
	else
	{
		e->b.flags &= ~F_LEFT;
		to = g_view_x + PX(310);
	}
	e->order = (Abs(to - e->b.x) >> 16) / 2 / 4 - 23;
	if (e->order < 3) e->order = 3;
	e->b.state = S_LEAPS;
}

/* smoke, and he is gone. Returns 1 when that is over */
static int Vanishes(ENEMY *e, int kind, int dx)
{
	BODY *b, *star;

	if (!e->count)
	{
		e->kind = 0;
		g_boss = 0;
		g_camera_lock = 0;
		CameraHere(g_hero.x, g_hero.y);
		g_hero.signs |= SIGN_AUTO;					/* he goes on by himself */
		Score(1500);
		return 1;
	}
	b = &e->b;
	if (!(e->count & 63))
	{
		star = StarThrow(STAR_SMOKE + kind, e->count == 256 ? b->x : b->x + dx, b->y, 0, 0);
		if (star) star->flags |= b->flags & F_LEFT;
	}
	if (!(e->count & 7)) Sound(SND_BURST);
	e->count--;
	return 0;
}

static void WhatNext(ENEMY *e)
{
	BODY *b = &e->b;

	b->vx = 0;
	b->flags &= ~F_ATTACK;
	e->timer = 0;
	b->a.ended = 0;
	if (b->state != S_HURT)
	{
		if (!e->repeats)
		{
			b->state = S_READY;
			e->order = 0;
			return;
		}
		e->repeats--;
		b->a.step = 0;
		Face(e);
		if (b->state == S_JUMPS) e->count = 0;
		return;
	}
	if (b->flags & F_AIR) { b->a.step = 0; return; }
	if (b->health > 0)
	{
		b->flags &= ~F_HURT;
		LeapAway(e);
		return;
	}
	Sound(SND_SAKYOU_DIES);
	Next(e, S_DIES);
	e->count = 256;
	if (e->slash >= 0 && e->slash <= 3)
	{
		b->state = S_CUT;
		e->slash = 41;
		e->order = 0;
	}
	else e->slash = 0;
}

static int Dying(ENEMY *e) { return e->b.state == S_DIES || e->b.state == S_CUT || e->b.state == S_HURT; }

/* his random number goes on even while everything stands still */
void SakyouWait(void) { chance = (chance * 5 + 0x3573) & 0xffff; }

void SakyouTick(ENEMY *e)
{
	BODY *b = &e->b;

	SakyouWait();
	if (b->flags & F_NEW) Start(e);
	g_boss = b->health > 0 ? b->health : 0;

	if (b->state == S_READY || b->state == S_JUMPS) Face(e);
	if (!(g_hero.flags & F_HURT) && EnemyTouch(e, 1, 0)) Sound(SND_HERO_HIT);	/* he can not guard */
	if (!Dying(e) && !(b->flags & F_HURT))
	{
		e->slash = -1;
		if (HeroHitsEnemy(e) == 2) e->slash = HeroSlash();
	}
	if (!Dying(e) && (b->flags & F_HURT))
	{
		b->state = S_HURT;
		b->vx = 0;
		b->vy = 0x39900;
		if (b->health > 0) Sound(SND_STAFF_HURT);
	}

	if (b->state == S_READY) Decide(e);
	if (b->state == S_DODGES) { JumpUp(e); GoOn(e); }
	if (b->state == S_COMES)
	{
		b->vx = -0x43280;
		if (e->count < 19) b->vy = 0x60000;
		if (e->count > 19 && (b->flags & F_LANDED))
		{
			b->vx = 0;
			b->state = S_LANDS;
		}
		e->count++;
		e->plan++;
	}
	if (b->state == S_WHIRLS)
	{
		if (b->a.step > 13) Whirl(e);
		e->timer++;
	}
	if (b->state == S_WHIRL_ENDS) e->timer++;
	if (b->state == S_THROWS) ThrowOne(e);
	if (b->state == S_JUMPS) { JumpUp(e); ThrowTwo(e); GoOn(e); }
	if (b->state == S_DIES && (b->a.flags & 3) == 1) if (Vanishes(e, 1, -PX(16))) return;
	if (b->state == S_CUT)
	{
		if (e->slash) e->slash--;
		else
		{
			if (Vanishes(e, 0, PX(20))) return;
			e->order++;
		}
	}
	if (b->state == S_HURT)
	{
		b->vx = b->flags & F_LEFT ? 0x13300 : -0x13300;
		if (b->x < PX(LEFT_END) || b->x > PX(RIGHT_END)) b->vx = 0;
	}
	if (b->state == S_LEAPS) Leap(e);
	if (b->a.ended) WhatNext(e);

	BodyMove(b);
	if (b->state != S_COMES)
	{
		if (b->x < g_view_x + PX(8)) b->x = g_view_x + PX(8);
		if (b->x > g_view_x + PX(312)) b->x = g_view_x + PX(312);
	}
	BodyGround(b, 3, 6);
	EnemyNewState(e);
	if (b->state == S_WHIRLS || b->state == S_WHIRL_ENDS) wind++;
	e->show = 1;
	e->fade = 0;
	if (b->state == S_DIES || b->state == S_CUT)
	{
		e->fade = e->count < 160 ? 3 : e->count < 176 ? 2 : e->count < 192;
		if (e->count < 144) e->fade = 4;			/* nothing left */
	}
	AnimTick(&b->a);
}

/* one picture of another animation */
static void Extra(ENEMY *e, int anim, int step, int x, int y, int size, int clut, int fade)
{
	SPRITES	*s = e->b.a.spr;
	ANIM	a;

	a.spr = s;
	a.frame = (STEPS(s) + ANIMS(s)[anim].first)[step].op & 0xfff;
	SpriteFree(&a, x, y, (e->b.flags & F_LEFT) != 0, size, size, 0, clut, fade);
}

void SakyouDraw(ENEMY *e)
{
	SPRITES	*s = e->b.a.spr;
	int		x = (e->b.x >> 16) - g_cam_x, y = (e->b.y >> 16) - g_cam_y, left = (e->b.flags & F_LEFT) != 0;
	int		state = e->b.state, angle, size, d, back = (g_clock & 1) == 0;

	/* the wind is behind him and in front of him in turns */
	if (state == S_WHIRLS || state == S_WHIRL_ENDS)
	{
		size = wind > 32 ? ONE : wind * ONE / 32;
		if (state == S_WHIRL_ENDS) size = ONE - size;
		else if (e->b.a.step >= 13) size = ONE;
		if (size > 0)
		{
			g_z = back ? Z_BEHIND : Z_NEAR;
			Extra(e, S_WIND, (e->timer >> 2) % 5, x, y, size, s->clut[1], back ? 3 : 0);
			g_z = Z_SPRITES;
		}
	}
	if (e->fade > 3) return;
	if (state == S_CUT)
	{
		d = e->order >> 4;							/* the lower half slides down */
		Extra(e, S_CUT, 1, x + (left ? d : -d), y + d, ONE, s->clut[0], e->fade);
		if (e->slash)
		{
			g_z = Z_NEAR;
			d = (41 - e->slash) / 6;
			Extra(e, S_BLOOD, d ? d : 1, x, y, ONE, s->clut[0], 0);
			g_z = Z_SPRITES;
		}
	}
	if (state == S_COMES || state == S_LEAPS)		/* turns over in the air */
	{
		angle = e->plan << 4;
		SpriteFree(&e->b.a, x, y - 34, left, ONE, ONE, left ? -angle : angle, s->clut[0], 0);
	}
	else SpriteDraw(&e->b.a, x, y, left, s->clut[0], e->fade);
}
