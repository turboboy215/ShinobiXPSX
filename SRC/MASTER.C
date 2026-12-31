/*
	MASTER.C - the boss of stage 6-2, enemy 9. The original's routine is at 0x0609B51C.

	He fights with his hands and feet, and throws a ball of force that runs along the ground.
	By how far away the hero is he picks one of 14 plans, and most of them take several
	animations. The big ball goes through a guard, tears out the grass and breaks the rocks
	(GROVE.C). The small one does not. After a hit he may charge right through the hero.
	He goes up in a ball of light that gets bigger and bigger. If the last hit was a slash he
	is cut in two first.
*/
#include "GAME.H"

#define PX(n)		((n) << 16)

/* b.state, also the animation */
enum
{
	M_STANDS = 0, M_BALL_FLIES = 1, M_JUMPS = 2, M_BACKFLIP = 3, M_STEPS = 5, M_BLOCKS = 9, M_KICK_BEGINS = 10,
	M_KICK = 11, M_THROWS = 13, M_JUMP_KICK = 14, M_RUN_BEGINS = 15, M_RUNS = 16, M_RUN_ENDS = 17, M_DROPS = 18,
	M_CHARGES = 19, M_CHARGE_ENDS = 20, M_STANDS2 = 21, M_HURT = 22, M_DIES = 23, M_UPPER = 24, M_CUT = 25,
	M_BALL = 26, M_BIG_WAVE = 29, M_WAVE = 30, M_BIG_HIT = 31, M_WAVE_HIT = 32, M_AURA = 33, M_SPARKS = 34,
	M_RING = 35, M_NEAR_KICK = 36, M_LANDS = 37, M_DUST = 38, M_LEAP_LANDS = 39, M_LEAPS = 40, M_LEAP_KICK = 41
};

/* e->plan: what he is up to */
enum
{
	P_NOTHING, P_THROW, P_KICK, P_KICK2, P_KICK3, P_JUMP, P_RUN, P_FAST_RUN, P_FROM_ABOVE, P_9, P_WALK, P_WALK2,
	P_WALK3, P_WALK5, P_BACK, P_BLOCK, P_16, P_CHARGE, P_HURT, P_DIE, P_FLIP, P_LEAP
};

/* e->mode */
#define G_IMAGES	1				/* he leaves images behind: UKYOU.C */
#define G_BEGINS	2				/* the ball has not grown yet */
#define G_RISES		4
#define G_BIG		8				/* the big ball */
#define G_HIT		16				/* nothing can hurt him for a moment */
#define G_LOUD		32				/* the sound of the ring has begun */

/* e->count = ticks of what he does now, hop = how high he jumps, and in the end the age of the ring,
   order = how big his aura is, repeats = how often he does it again, told = how white the ring is,
   slash = what hit him. e->timer = ticks until he thinks or begins */

static ANIM		aura, ball, sparks, ring;	/* aura: also the ring he goes up in */
static int		safe;						/* ticks until he can be hurt again */
static int		size;						/* of that ring, 65536 = as it is */
static int		half_x, half_y;
static u_short	usual[2][16], now[2][16];	/* his colours, and those of the ring */
static int		tint[2], shown[2];			/* red, green and blue added to them, 5 bits each */

static u_char health[3] = { 25, 30, 35 };

static int Abs(int n) { return n < 0 ? -n : n; }

/* ---- colours ------------------------------------------------------------------------------- */

/* in the original's steps: 8 = one of 31 */
static void Tint(int which, int red, int green, int blue)
{
	red = red >> 3 & 31;
	green = green >> 3 & 31;
	blue = blue >> 3 & 31;
	tint[which] = red | green << 5 | blue << 10;
}

static void ShowTint(int which, int clut)
{
	int i, k, v, c;

	if (tint[which] == shown[which]) return;
	shown[which] = tint[which];
	for (i = 1; i < 16; i++)
	{
		for (k = c = 0; k < 15; k += 5)
		{
			v = (usual[which][i] >> k & 31) + (tint[which] >> k & 31);
			c |= (v > 31 ? 31 : v) << k;
		}
		now[which][i] = c | 0x8000;
	}
	now[which][0] = 0;
	ColoursPut(clut, now[which]);
}

/* ---- what he can do -------------------------------------------------------------------------- */

/* looks at the hero. 1 = he had to turn around */
static int Face(ENEMY *e)
{
	int was = e->b.flags & F_LEFT;

	e->b.flags &= ~F_LEFT;
	if (g_hero.x < e->b.x) e->b.flags |= F_LEFT;
	return (e->b.flags & F_LEFT) != was;
}

static int Forward(ENEMY *e, int speed)
{
	return e->b.flags & F_LEFT ? -speed : speed;
}

static void Begin(ENEMY *e, int plan, int state)
{
	e->plan = plan;
	e->b.state = state;
}

static void Again(ENEMY *e)
{
	e->b.old_state = -1;
}

/* a flip backwards, if there is room behind him */
static int FlipsBack(ENEMY *e)
{
	int left = e->b.flags & F_LEFT;

	if (g_left_limit + PX(64) > e->b.x && !left) return 0;
	if (e->b.x > PX(g_stage->width - 64) && left) return 0;
	e->b.vy = 0x518c0;
	Begin(e, P_FLIP, M_BACKFLIP);
	return 1;
}

static int Walks(ENEMY *e)
{
	if (Face(e))
	{
		Begin(e, P_NOTHING, M_STANDS);
		e->b.vx = 0;
		return 1;
	}
	e->b.vx = e->b.a.step == 8 ? 0 : Forward(e, 0x18000);
	return 0;
}

/* the hero is near, and on the ground */
static int KicksNear(ENEMY *e)
{
	if (Abs(e->b.x - g_hero.x) >= PX(80) || (g_hero.flags & F_AIR)) return 0;
	Begin(e, P_NOTHING, M_NEAR_KICK);
	e->b.vx = 0;
	e->repeats = 0;
	return 1;
}

static int Number(void) { return (Rand() >> 8) / 10; }

/* the next plan, by how far away the hero is */
static void Think(ENEMY *e)
{
	static u_char	next[7][10] =
	{
		{ 2, 14, 14, 14, 2, 14, 2, 2, 14, 2 }, { 2, 7, 14, 6, 7, 14, 5, 2, 5, 6 }, { 1, 10, 1, 5, 10, 1, 5, 2, 3, 10 },
		{ 1, 5, 1, 4, 11, 1, 1, 11, 5, 4 }, { 1, 8, 1, 7, 7, 1, 7, 7, 8, 12 }, { 13, 7, 7, 1, 1, 7, 1, 13, 7, 7 },
		{ 1, 13, 8, 8, 8, 7, 7, 13, 7, 1 }
	};
	static u_char	limit[7] = { 5, 10, 15, 20, 30, 35, 100 };
	int				far = Abs(e->b.x - g_hero.x) >> 19, i;		/* 8 pixels */

	if (Abs(e->b.y - g_hero.y) >> 19 > 10)
	{
		if (far < 15) e->plan = P_LEAP;
		return;
	}
	for (i = 0; i < 7; i++) if (far < limit[i]) break;
	if (i < 7) e->plan = next[i][Number() % 10];
}

/* a moment later he begins with it */
static void Starts(ENEMY *e)
{
	int far;

	switch (e->plan)
	{
	case P_THROW:
		e->repeats = 0;
		e->b.state = M_THROWS;
		e->count = (Number() & 1) * 25 + 25;
		e->mode &= ~G_BIG;
		if (e->count == 50) e->mode |= G_BIG;
		e->mode |= G_BEGINS;
		AnimStart(&ball, e->b.a.spr, M_BALL);
		break;
	case P_KICK:
	case P_KICK2:
	case P_KICK3:
		e->count = e->repeats = 0;
		e->b.state = M_KICK_BEGINS;
		break;
	case P_JUMP:
		far = ((Abs(g_hero.x - e->b.x) >> 16) + 20) / 8 - 16;
		e->hop = far < 5 ? 5 : far > 10 ? 10 : far;
		e->repeats = 0;
		e->b.state = M_JUMPS;
		break;
	case P_RUN:
	case P_FAST_RUN:
		e->count = e->repeats = 0;
		e->b.state = M_RUN_BEGINS;
		if (e->plan == P_FAST_RUN) e->mode |= G_IMAGES;
		break;
	case P_FROM_ABOVE:
		e->count = e->repeats = 0;
		e->b.state = M_JUMPS;
		break;
	case P_WALK:
	case P_WALK2:
	case P_WALK3:
	case P_WALK5:
		e->count = 0;
		e->repeats = e->plan == P_WALK ? 1 : e->plan == P_WALK2 ? 2 : Number() % 3 + (e->plan == P_WALK3 ? 3 : 5);
		e->b.state = M_STEPS;
		break;
	case P_BACK:
		e->count = e->repeats = 0;
		if (!FlipsBack(e)) Begin(e, P_KICK, M_KICK_BEGINS);
		break;
	case P_LEAP:
		e->repeats = 0;
		e->b.state = M_LEAPS;
		e->mode |= G_IMAGES;
		break;
	}
}

/* he stands, and sees a shuriken or the sword coming. 1 = he does something about it */
static int Blocks(ENEMY *e)
{
	BODY *b = &e->b;

	/* the original takes the place across for the height as well. Here it is the same */
	if (StarAhead(b->x - PX(144), b->x - PX(64), b->x + PX(144), b->y + PX(16)))
	{
		Begin(e, P_BLOCK, M_BLOCKS);
		e->count = e->repeats = 0;
		return 1;
	}
	if (Abs(b->x - g_hero.x) >= PX(120) || Abs(b->y - g_hero.y) >= PX(80) || HeroSlash() == 6) return 0;
	e->repeats = 0;
	if (!(Number() & 1) || !FlipsBack(e)) Begin(e, P_BLOCK, M_BLOCKS);
	return 1;
}

/* ---- the end ------------------------------------------------------------------------------------ */

static void Dies(ENEMY *e)
{
	BODY *b = &e->b;

	e->plan = P_DIE;
	Sound(SND_MASTER_DIES);
	AnimStart(&aura, b->a.spr, M_RING);
	size = 0;
	if (e->slash >= 0 && e->slash <= 3)
	{
		b->state = M_CUT;
		AnimStart(&sparks, b->a.spr, M_SPARKS);
		half_x = b->x;
		half_y = b->y + PX(4);
	}
	else b->state = M_DIES;
	e->count = e->order = e->told = e->hop = 0;
	g_hero.signs |= SIGN_FROZEN;
}

/* the ring gets bigger, and what it reaches goes to pieces */
static void RingTick(ENEMY *e)
{
	int i, n, far;

	if ((aura.flags & 3) == 2)
	{
		size += e->hop * 36;
		RocksBreak(e->b.x, (size + 0x2000) * 64);
		if ((e->hop & 7) == 2)
		{
			n = (size + 0x2000) * 64 >> 20;
			for (i = 0; i < n; i++)
			{
				far = Number() & 7;
				ChipFlies(e->b.x - PX(i * 16) - PX(Number() & 7), e->b.y, far, 1, 1);
				far = Number() & 7;
				ChipFlies(e->b.x + PX(i * 16) + PX(Number() & 7), e->b.y, far, 1, 0);
			}
		}
		e->hop++;
		g_shake = 1;
		if (!(e->mode & G_LOUD)) Sound(SND_GOD_RISES);
		e->mode |= G_LOUD;
	}
	if ((aura.flags & 3) == 3)
	{
		Tint(1, e->told * 2, e->told * 2, e->told * 2);
		e->told++;
		g_shake = 0;
	}
	if (!aura.ended && ((aura.flags & 3) == 1 || (g_clock & 1))) AnimTick(&aura);
}

/* the upper half of him slides off the lower one, and fades */
static void HalfSlides(ENEMY *e)
{
	if (e->hop < 32 && (e->b.a.flags & 3) == 1)
	{
		half_x += e->b.flags & F_LEFT ? e->count * 0x200 : -e->count * 0x200;
		half_y += e->count * 0x200;
	}
	if ((e->b.a.flags & 3) == 1 && !sparks.ended) AnimTick(&sparks);
}

/* ---- each tick --------------------------------------------------------------------------------------- */

static void Start(ENEMY *e)
{
	BODY *b = &e->b;

	b->state = M_DROPS;
	AnimStart(&b->a, EnemySet(E_MASTER), M_STANDS);
	b->flags &= ~F_NEW;
	b->health = health[g_level];
	b->x = PX(248);
	b->y = g_view_y - PX(48);
	e->plan = P_FROM_ABOVE;
	e->mode = e->timer = e->count = e->hop = e->order = e->repeats = e->told = 0;
	e->slash = -1;
	safe = size = 0;
	ImagesEnd();
	AnimStart(&aura, b->a.spr, M_AURA);
	AnimStart(&ring, b->a.spr, M_RING);
	ColoursGet(b->a.spr->clut[0], usual[0]);
	ColoursGet(b->a.spr->clut[3], usual[1]);
	tint[0] = tint[1] = shown[0] = shown[1] = 0;
}

/* what he does in the middle of his animations. 1 = nothing else on this tick */
static int Act(ENEMY *e)
{
	BODY	*b = &e->b;
	ANIM	*a = &b->a;
	int		sign = a->flags & 3;

	if (e->plan == P_BLOCK && b->state == M_BLOCKS && sign == 1) Tint(0, 0, 0, (e->count++ & 7) * 10);
	if (e->plan == P_LEAP)
	{
		if (b->state == M_LEAPS)
		{
			if (sign == 1)
			{
				Sound(SND_ENEMY_JUMP);
				b->vy = 0xe6400;
				a->flags &= ~1;
			}
			if ((a->flags & 3) == 2)
			{
				b->state = M_LEAP_KICK;
				a->flags &= ~3;
				return 1;
			}
		}
		if (b->state == M_LEAP_KICK)
		{
			b->vx = Forward(e, 0x13300);
			if (b->vy < 0) { b->state = M_LEAP_LANDS; e->mode &= ~G_IMAGES; }
			e->count++;
		}
		if (b->state == M_LEAP_LANDS && (a->flags & 1) && (b->flags & F_LANDED))
		{
			a->step++;
			a->flags &= ~1;
			b->vx = 0;
		}
	}
	if (e->plan == P_JUMP)
	{
		if (b->state == M_JUMPS && (a->flags & 1))
		{
			Sound(SND_ENEMY_JUMP);
			b->vy = 0x39900;
			a->flags &= ~1;
			e->mode |= G_RISES;
		}
		if (e->mode & G_RISES)
		{
			if (b->air < e->hop) b->vy = 0x39900;
			else { b->state = M_JUMP_KICK; e->mode &= ~G_RISES; }
		}
		if (b->state == M_JUMP_KICK && (a->flags & 1) && (b->flags & F_LANDED))
		{
			a->flags &= ~1;
			b->state = M_LANDS;
			b->vx = 0;
			e->mode &= ~G_RISES;
			return 1;
		}
		if (b->state == M_LANDS) b->vx = 0;
		if (e->mode & G_RISES) b->vx = Forward(e, 0x73200);
	}
	if (e->plan == P_FROM_ABOVE)
	{
		if (b->state == M_JUMPS)
		{
			if (a->flags & 1)
			{
				b->vy = 0x110000;
				a->flags &= ~1;
				e->mode |= G_RISES;
				return 1;
			}
			if ((e->mode & G_RISES) && b->vy < 0)
			{
				b->state = M_DROPS;
				b->x = g_hero.x;
				LeavesFly(b->x, PX(g_stage->top + 48));
				e->mode &= ~G_RISES;
				return 1;
			}
		}
		if (b->state == M_DROPS && (b->flags & F_LANDED)) { Begin(e, P_NOTHING, M_CHARGE_ENDS); return 1; }
	}
	if (e->plan == P_THROW && (a->flags & 3) == 1)
	{
		if (e->count || !(e->mode & G_BEGINS))
		{
			if (!(e->count & 3)) Tint(0, 0, 0, (e->count & 15) * 8);
			e->count--;
		}
		else
		{
			e->mode &= ~G_BEGINS;
			ball.step = e->mode & G_BIG ? 6 : 10;		/* the steps behind its end */
			tint[0] = 0;
		}
	}
	if (e->plan == P_CHARGE)
	{
		if (sign == 2) b->vx = Forward(e, 0x73200);
		if (sign == 1 && e->order < 48) e->order++;
		Tint(0, 0, 0, (e->count++ & 7) * 10);
	}
	if (e->plan == P_FLIP && b->state == M_BACKFLIP)
	{
		if (a->flags & 1) b->vx = Forward(e, -0x4cc00);
		if (b->flags & F_LANDED)
		{
			a->step++;
			a->flags &= ~1;
			b->vx = 0;
		}
	}
	if (b->state == M_HURT) b->vx = Forward(e, -0x13300);
	if (e->plan >= P_WALK && e->plan <= P_WALK5 && b->state == M_STEPS && (Walks(e) || KicksNear(e))) return 1;
	if (e->plan >= P_KICK && e->plan <= P_KICK3 && b->state == M_KICK && a->step == 5) b->vx = Forward(e, 0x28c60);
	if (e->plan == P_FAST_RUN && b->state == M_RUNS)
	{
		if ((Abs(g_hero.x - b->x) > PX(96) && Face(e)) ||
			(b->flags & F_LEFT ? g_left_limit + PX(64) > b->x : PX(g_stage->width - 64) < b->x))
		{
			b->state = M_RUN_ENDS;
			e->repeats = 0;
			b->vx = 0;
			e->mode &= ~G_IMAGES;
			return 1;
		}
		b->vx = Forward(e, 0x4cc00);
	}
	if (e->plan == P_DIE && ((b->state == M_DIES && sign == 1) || (b->state == M_CUT && sign)))
	{
		Tint(0, e->count & 255, e->count & 255, e->count & 255);
		e->count++;
	}
	return 0;
}

/* an animation is over */
static void Ended(ENEMY *e)
{
	BODY *b = &e->b;

	b->vx = 0;
	e->timer = 0;
	b->a.ended = 0;
	if (e->plan == P_DIE && (b->state == M_DIES || b->state == M_CUT))
	{
		g_clear = 2;
		e->kind = 0;
		return;
	}
	if (e->plan == P_CHARGE && b->state == M_CHARGES)
	{
		e->mode &= ~(G_IMAGES | G_HIT);
		b->flags &= ~F_HURT;
		Begin(e, P_NOTHING, M_CHARGE_ENDS);
		e->count = 0;
		tint[0] = 0;
	}
	if (b->state == M_HURT)
	{
		if (b->flags & F_AIR) { Again(e); return; }
		if (b->health <= 0) { Dies(e); return; }
		if (Number() & 1)							/* now he gets angry */
		{
			Begin(e, P_CHARGE, M_CHARGES);
			AnimStart(&aura, b->a.spr, M_AURA);
			e->mode |= G_IMAGES;
			e->count = e->order = 0;
			Sound(SND_ITEM);
			return;
		}
	}
	if (b->state == M_KICK_BEGINS)
	{
		b->state = M_KICK;
		if (e->plan >= P_KICK && e->plan <= P_KICK3) e->repeats = e->plan - P_KICK;
		return;
	}
	if (b->state == M_KICK || (e->plan == P_FAST_RUN && b->state == M_RUNS))
	{
		if (e->repeats) { Again(e); e->repeats--; return; }
		b->state = M_RUN_ENDS;
		if (e->plan == P_FAST_RUN) e->mode &= ~G_IMAGES;
		return;
	}
	if (e->plan == P_RUN || e->plan == P_FAST_RUN)
	{
		if (b->state == M_RUN_BEGINS)
		{
			b->state = M_RUNS;
			if (e->plan == P_FAST_RUN) e->repeats = (Number() & 7) + 1;
			return;
		}
		if (b->state == M_RUNS) { b->state = M_RUN_ENDS; return; }
		if (b->state == M_RUN_ENDS && e->plan == P_FAST_RUN) { Begin(e, P_NOTHING, M_STANDS); return; }
	}
	if (e->repeats) { Again(e); e->repeats--; }
	else Begin(e, P_NOTHING, M_STANDS);
}

static void Decide(ENEMY *e)
{
	static u_char	waits[22] = { 0, 16, 2, 2, 2, 16, 5, 3, 6, 3, 8, 6, 5, 3, 2, 0, 0, 0, 0, 0, 0, 2 };
	BODY			*b = &e->b;
	int				hit;

	if (b->state == M_STANDS || b->state == M_STANDS2 || b->state == M_DROPS) Face(e);
	if (!(g_hero.flags & F_HURT) && EnemyTouch(e, b->state == M_CHARGES ? 2 : 1, 0)) Sound(SND_HERO_HIT);
	if (!(b->flags & F_HURT) && !(e->mode & G_HIT))
	{
		e->slash = -1;
		hit = HeroHitsEnemy(e);
		if (hit == 2) e->slash = HeroSlash();
	}
	if (e->plan < P_CHARGE || e->plan > P_DIE)
	{
		tint[0] = 0;
		if (!(e->mode & G_HIT) && (b->flags & F_HURT))
		{
			Begin(e, P_HURT, M_HURT);
			b->vx = 0;
			b->vy = 0x39900;
			e->repeats = 0;
			e->mode = (e->mode & ~(G_IMAGES | G_BEGINS)) | G_HIT;
			safe = 25;
			if (b->health > 0) Sound(SND_STAFF_HURT);
			return;
		}
		if (safe) safe--;
		else
		{
			e->mode &= ~G_HIT;
			b->flags &= ~F_HURT;
		}
	}
	if (b->state == M_STANDS || b->state == M_STANDS2)
	{
		if (!e->timer)
		{
			e->mode &= ~(G_IMAGES | G_BEGINS | G_RISES);
			Think(e);
			if (e->plan < 22 && waits[e->plan]) e->timer = waits[e->plan];
		}
		else if (!--e->timer) Starts(e);
	}
	if ((b->state == M_STANDS || b->state == M_STANDS2) && !(e->mode & G_HIT) && Blocks(e)) return;
	if (Act(e)) return;
	if (b->a.ended) Ended(e);
}

void MasterTick(ENEMY *e)
{
	BODY *b = &e->b;

	if (b->flags & F_NEW) Start(e);
	g_boss_full = health[g_level];
	g_boss = b->health > 0 ? b->health : 0;
	Decide(e);
	if (!e->kind) return;
	BodyMove(b);
	if (b->x < g_left_limit + PX(48)) b->x = g_left_limit + PX(48);
	if (b->x > PX(g_stage->width - 48)) b->x = PX(g_stage->width - 48);
	BodyGround(b, 3, 6);
	EnemyNewState(e);
	e->show = 1;

	if (e->plan == P_BLOCK && b->state == M_BLOCKS && (b->a.flags & 3) == 1) AnimTick(&ring);
	if (e->plan == P_CHARGE && (b->a.flags & 3) == 2 && (g_clock & 1)) AnimTick(&aura);
	if (e->plan == P_THROW && (b->a.flags & 1))
	{
		AnimTick(&ball);
		if (ball.ended)
		{
			WaveThrow(b->x + Forward(e, PX(51)), b->y - PX(46), e->mode & G_BIG, b->flags & F_LEFT);
			b->a.flags &= ~1;
			b->a.step++;
		}
	}
	if (e->plan == P_DIE)
	{
		if (b->state == M_DIES && (b->a.flags & 3) == 1) RingTick(e);
		if (b->state == M_CUT)
		{
			HalfSlides(e);
			if ((b->a.flags & 3) == 2) RingTick(e);
		}
	}
	ImagesTick(e);
	AnimTick(&b->a);
}

/* ---- the ball of force -------------------------------------------------------------------------- */
/* s->fire = the big one, over = its age, fade = it has hit him */

void WaveThrow(int x, int y, int big, int left)
{
	STAR *s = (STAR *)StarThrow(STAR_WAVE, x, y, 0, 0);

	if (!s) return;
	s->fire = big != 0;
	s->b.flags |= left;
}

void WaveTick(STAR *s)
{
	static signed char	place[6][4] = { { 0, 49, 55, 0 }, { 1, 47, 60, 1 }, { 2, 46, 65, 2 }, { 3, 48, 70, 3 }, { 0, 40, 50, 1 }, { 1, 43, 45, 0 } };
	HERO	*h = &g_hero;
	BODY	*b = &s->b;
	int		i, way, hurts = 0, x, y;

	if (b->flags & F_NEW)
	{
		AnimStart(&b->a, EnemySet(E_MASTER), s->fire ? M_BIG_WAVE : M_WAVE);
		b->flags &= ~F_NEW;
		b->vx = b->flags & F_LEFT ? -PX(6) : PX(6);
	}
	if (!s->fade)
	{
		if ((StageTouch(b->x, b->y) & 15) == 15) s->used = 0;
		if (!HitTest(h, BOX_WEAPON, b, BOX_WEAPON))
		{
			if (!s->fire && HitTest(h, BOX_GUARD, b, BOX_WEAPON))
			{
				Effect(FX_CLANK, g_hit_x, g_hit_y, (h->flags & F_LEFT) != 0, 0);
				Sound(SND_CLANK);
				h->signs |= SIGN_GUARDED;
				s->used = 0;
			}
			else if (StarTouchesHero(s, 1) >= 0)
			{
				Effect(FX_HIT, g_hit_x, g_hit_y, 0, 0);
				WeaponHurts(s->fire ? 2 : 1, g_hit_x, 0);
				hurts = 1;
			}
		}
		if (hurts)
		{
			if (!s->fire) s->used = 0;
			AnimStart(&b->a, b->a.spr, s->fire ? M_BIG_HIT : M_WAVE_HIT);
			s->fade = 1;
		}
		else if (b->a.flags & 1)
		{
			b->a.flags &= ~1;
			Sound(SND_WAVE);
		}
		else
		{
			b->x += b->vx;
			if (s->fire)
			{
				GrassGoes(b->x >> 20);
				RocksBreak(b->x, PX(32));
				if ((s->over & 3) == 1) GrassFlies(b->x, b->y + PX(42), 8, 0, b->flags & F_LEFT);
				if ((s->over & 7) == 1) for (i = 0; i < 6; i++)
				{
					way = Number() + place[i][0] & 3;
					GrassFlies(b->x, b->y + PX(Number() + place[i][1] & 15), way, place[i][3], b->flags & F_LEFT);
				}
			}
			s->over++;
		}
	}
	x = b->x - g_view_x;
	y = b->y - g_view_y;
	if (x < -PX(128) || x > PX(448) || y < -PX(128) || y > PX(448)) s->used = 0;
	if (!s->used) return;
	AnimTick(&b->a);
	if (b->a.ended) s->used = 0;
}

/* ---- drawing ------------------------------------------------------------------------------------- */
/* What the original shows on every second tick is half see-through here */

void WaveDraw(STAR *s, int x, int y)
{
	if (!s->b.a.spr) return;
	g_z = Z_NEAR;
	SpriteDraw(&s->b.a, x, y, (s->b.flags & F_LEFT) != 0, s->b.a.spr->clut[1], 1);
	g_z = Z_SPRITES;
}

static void Dust(ENEMY *e, int x, int y, int left, int angle)
{
	ANIM a;

	AnimStart(&a, e->b.a.spr, M_DUST);
	a.step = 1;
	AnimTick(&a);
	SpriteFree(&a, x, y, left, ONE, ONE, angle, e->b.a.spr->clut[1], 1);
}

void MasterDraw(ENEMY *e)
{
	BODY	*b = &e->b;
	SPRITES	*s = b->a.spr;
	ANIM	upper;
	int		x = (b->x >> 16) - g_cam_x, y = (b->y >> 16) - g_cam_y, left = (b->flags & F_LEFT) != 0;
	int		sign = b->a.flags & 3, fade = 0, big;

	ShowTint(0, s->clut[0]);
	ShowTint(1, s->clut[3]);
	ImagesDraw(e);
	if (e->plan == P_DIE)
	{
		if (e->hop < 32 && ((b->state == M_DIES && sign == 1) || (b->state == M_CUT && sign == 2))) fade = e->hop >> 4 & 3;
		if (b->state == M_CUT && e->hop < 32)
		{
			AnimStart(&upper, s, M_UPPER);
			AnimTick(&upper);
			SpriteDraw(&upper, (half_x >> 16) - g_cam_x, (half_y >> 16) - g_cam_y, left, s->clut[0], fade);
		}
		if (e->hop < 32) SpriteDraw(&b->a, x, y, left, s->clut[0], fade);
		g_z = Z_NEAR;
		if (b->state == M_CUT && sign == 1 && !sparks.ended) SpriteDraw(&sparks, x, y - 47, left, s->clut[5], 0);
		if ((b->state == M_DIES && sign == 1) || (b->state == M_CUT && sign == 2))
		{
			big = (aura.flags & 3) == 1 ? (g_clock & 2 ? 0x2000 : 0x1000) : size + 0x2000;
			if (aura.frame >= 0 && !aura.ended)
				SpriteFree(&aura, x + (b->state == M_DIES ? (left ? -24 : 24) : 0), y - (b->state == M_DIES ? 8 : 47), 0,
					big >> 4, big >> 4, 0, s->clut[3], e->told >> 4 & 3 ? e->told >> 4 & 3 : 1);
		}
		g_z = Z_SPRITES;
		return;
	}
	if (e->plan == P_CHARGE && sign == 2)			/* behind him */
		SpriteFree(&aura, x, y, left, e->order * 0x555 >> 4, e->order * 0x555 >> 4, 0, s->clut[2], 1);
	if (!(e->mode & G_HIT) || e->plan == P_CHARGE || (g_clock & 1)) SpriteDraw(&b->a, x, y, left, s->clut[0], 0);
	g_z = Z_NEAR;
	if (e->plan == P_BLOCK && b->state == M_BLOCKS && sign == 1) SpriteFree(&ring, x, y - 32, left, ONE * 3 / 4, ONE * 3 / 4, 0, s->clut[3], 1);
	if (e->plan == P_THROW && (b->a.flags & 1)) SpriteDraw(&ball, x + (left ? 15 : -15), y - 26, left, s->clut[1], 0);
	if (e->plan == P_FROM_ABOVE && b->state == M_DROPS) Dust(e, x + (left ? -16 : 16), y - 45, 0, 64);
	if (e->plan == P_NOTHING && b->state == M_NEAR_KICK && b->a.step == 8) Dust(e, x + (left ? -64 : 64), y - 58, left, 0);
	g_z = Z_SPRITES;
}
