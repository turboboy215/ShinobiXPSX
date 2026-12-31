/*
	MUTANT.C - the winged mutant, the boss of stage 3-2, enemy 26. The original's routine
	is at 0x0607B068.

	He breaks out of the glass at the start (ROOM.C). Then he thinks of something to do, by
	how far away the hero is and whether one of them hangs from the bar, waits 16 ticks, and
	does it. Two of his moves end with a jump to the bar. If the hero stands close to him with
	his sword out before he has made up his mind, he leaps over him at once.

	Shurikens bounce off him. After a hit with the sword he either strikes back or runs off, and can not be seen then.
	What flies around (his spit, and the bits of him at the end) is in FIGHT.C.
*/
#include "GAME.H"

enum								/* e->b.state, also the animation */
{
	X_STANDS, X_BREAKS_OUT, X_CROUCHES, X_READY, X_RISES, X_FALLS, X_AGAIN, X_FALLS2, X_JUMPS, X_HANGS,
	X_UNUSED1, X_UNUSED2, X_DROPS, X_WALKS, X_CHARGES, X_SPITS, X_CLAWS, X_DIES, X_HURT, X_LOSES_HEAD,
	X_BIT, X_SPIT, X_SMOKE, X_BACK, X_DROPPED, X_CHARGED, X_LEAPT, X_RAN, X_HEADLESS, X_SPLASH
};

enum								/* e->plan: what he is doing. Up to P_BACK he chooses from them */
{
	P_NOTHING, P_RUN, P_SPIT, P_CHARGE, P_TWO_LEAPS, P_CLAWS, P_CEILING, P_LEAP,
	P_WALK, P_WALK2, P_WALK3, P_WALK4, P_BACK,
	P_DROP, P_UNUSED, P_ARRIVE, P_DIE, P_HURT, P_JUMP, P_RUN_OFF
};

#define PX(n)		((n) << 16)
#define LEAP_UP		0xd3100
#define SPEED		0x1cc80

/* e->mode */
#define M_IMAGES	1				/* he leaves images behind: UKYOU.C */
#define M_BURSTS	2				/* he is dying, and bits come off him */
#define M_TO_RIGHT	4				/* where he runs off to */
#define M_SAFE		16				/* nothing can hit him for a moment */

/* e->timer = thinks for so long, e->count = ticks he has been doing it */

static int	again;					/* how many times more he does the same */
static int	far;					/* how fast he leaps, in pixels a tick */
static int	age;					/* of his spitting, or of his death */
static int	safe;
static int	last_slash;				/* what the hero hit him with, -1 = nothing */
static int	head_x, head_y;			/* fixed: where his head is, after it was cut off */
static ANIM	splash;

/* While he spits he gets greener and greener, eight steps over and over */
#define GREEN_ROW	255
static int	made_colours;

static int Abs(int n) { return n < 0 ? -n : n; }

/* the original's dice: 0 to n - 1 */
static int Dice(int n)
{
	return (Rand() / 7 >> 5) % n;
}

/* 1 = the hero is on the other side now */
static int Face(ENEMY *e)
{
	int was = e->b.flags & F_LEFT;

	EnemyFace(e);
	return (e->b.flags & F_LEFT) != was;
}

static int Ahead(ENEMY *e, int speed) { return e->b.flags & F_LEFT ? -speed : speed; }

/* ---- what he does next ----------------------------------------------------------- */

static int Choose(ENEMY *e)
{
	/* one row for each distance: up to 4, 9, 20, 25, 30, 35, 40, 100 pieces of 8 pixels */
	static u_char	level[8][10] =
	{
		{ 12, 12, 12, 12, 12, 12, 12, 12, 12, 12 },
		{ 2, 2, 5, 5, 2, 5, 2, 2, 5, 5 },
		{ 8, 2, 2, 3, 2, 2, 8, 6, 4, 3 },
		{ 1, 2, 3, 9, 2, 3, 9, 2, 2, 1 },
		{ 2, 9, 3, 2, 6, 9, 3, 3, 1, 2 },
		{ 1, 3, 3, 10, 2, 1, 2, 10, 2, 1 },
		{ 3, 2, 3, 10, 10, 3, 3, 2, 10, 3 },
		{ 3, 3, 3, 11, 3, 3, 3, 11, 11, 3 }
	};
	static u_char	above[8][10] =					/* the hero is much higher or lower */
	{
		{ 12, 12, 12, 12, 12, 12, 12, 12, 12, 12 },
		{ 1, 2, 2, 1, 1, 2, 1, 2, 1, 2 },
		{ 1, 8, 2, 7, 7, 8, 2, 7, 1, 8 },
		{ 9, 2, 2, 1, 1, 2, 2, 1, 1, 9 },
		{ 2, 9, 2, 1, 2, 2, 9, 1, 1, 9 },
		{ 1, 10, 1, 2, 2, 2, 10, 1, 10, 10 },
		{ 2, 10, 2, 10, 2, 10, 10, 10, 2, 2 },
		{ 11, 2, 2, 11, 2, 11, 2, 2, 11, 2 }
	};
	static u_char	upto[8] = { 4, 9, 20, 25, 30, 35, 40, 100 };
	int				d = Abs(e->b.x - g_hero.x) >> 19, high = Abs(e->b.y - g_hero.y) >> 19, i;

	for (i = 0; i < 8; i++) if (d < upto[i]) return high > 10 ? above[i][Dice(10)] : level[i][Dice(10)];
	return e->plan;
}

static void Do(ENEMY *e, int plan, int state)
{
	e->plan = plan;
	e->b.state = state;
}

static void Leap(ENEMY *e)
{
	far = (Abs(g_hero.x - e->b.x) >> 17) / 32 + 1;
	if (far > 3) far = 3;
	again = 0;
	Do(e, P_LEAP, X_READY);
}

/* he has thought about it long enough */
static void Begin(ENEMY *e)
{
	if (e->plan < P_RUN || e->plan > P_BACK) return;
	if (e->plan == P_LEAP) { Leap(e); return; }
	e->count = again = 0;
	switch (e->plan)
	{
	case P_RUN:			e->b.state = X_READY; break;
	case P_SPIT:		age = 0; e->b.state = X_SPITS; break;
	case P_CHARGE:		e->mode |= M_IMAGES; e->b.state = X_CHARGES; break;
	case P_TWO_LEAPS:	e->b.state = X_READY; break;
	case P_CLAWS:		again = Dice(2) + 1; e->b.state = X_CLAWS; break;
	case P_CEILING:		Do(e, P_JUMP, X_JUMPS); break;
	case P_WALK2:		again = Dice(3); e->b.state = X_WALKS; break;
	case P_WALK3:		again = Dice(3) + 1; e->b.state = X_WALKS; break;
	case P_WALK4:		again = Dice(5) + 2; e->b.state = X_WALKS; break;
	case P_WALK:		e->b.state = X_WALKS; break;
	case P_BACK:		e->b.state = X_BACK; break;
	}
}

static void Stand(ENEMY *e) { Do(e, P_NOTHING, X_STANDS); }

/* ---- his moves. They return 1 if that is all for this tick --------------------------- */

static void JumpsUp(BODY *b, int speed)
{
	Sound(SND_JUMP);
	b->vy = speed;
	b->a.flags &= ~1;
}

/* the top of a leap: he stays up there until the animation lets him fall */
static void Floats(BODY *b, int state)
{
	b->flags |= F_NOGRAVITY;
	b->vy = 0;
	b->state = state;
}

/* over the hero, or onto him */
static int Leaps(ENEMY *e, int sign)
{
	BODY *b = &e->b;

	switch (b->state)
	{
	case X_READY:
		if (sign != 1) break;
		b->a.flags &= ~1;
		b->state = X_CROUCHES;
		return 1;
	case X_CROUCHES:
		if (sign != 1) break;
		JumpsUp(b, LEAP_UP);
		b->state = X_RISES;
		return 1;
	case X_RISES:
		if (b->vy > 0) { b->vx = Ahead(e, PX(far)); break; }
		Floats(b, X_FALLS);
		b->a.flags &= ~1;
		return 1;
	case X_FALLS:
		if (sign == 1)
		{
			b->flags &= ~F_NOGRAVITY;
			b->a.flags &= ~1;
		}
		if (sign == 2 && (b->flags & F_LANDED))
		{
			b->a.flags &= ~2;
			Stand(e);
			b->vx = 0;
			Face(e);
			Sound(SND_LAND2);
			return 1;
		}
		b->vx = Ahead(e, PX(far));
		break;
	}
	return 0;
}

/* faster and faster, and as soon as he is down he goes up once more */
static int LeapsTwice(ENEMY *e, int sign)
{
	BODY	*b = &e->b;
	int		more = Ahead(e, 0xe64);

	switch (b->state)
	{
	case X_READY:
	case X_CROUCHES:
		return Leaps(e, sign);
	case X_RISES:
		if (b->vy > 0) break;
		Floats(b, X_FALLS);
		b->a.flags &= ~1;
		b->vx = 0;
		return 1;
	case X_AGAIN:
		if (sign == 1) { JumpsUp(b, LEAP_UP); return 1; }
		if (sign != 2 || b->vy > 0) break;
		Floats(b, X_FALLS2);
		b->a.flags &= ~2;
		b->vx = 0;
		return 1;
	case X_FALLS:
	case X_FALLS2:
		if (sign == 1)
		{
			b->flags &= ~F_NOGRAVITY;
			b->a.flags &= ~1;
			return 1;
		}
		if (sign != 2 || !(b->flags & F_LANDED)) break;
		b->a.flags &= ~2;
		b->state = b->state == X_FALLS ? X_AGAIN : X_LEAPT;
		b->vx = 0;
		Sound(SND_LAND2);
		return 1;
	default:
		return 0;
	}
	b->vx += more;
	return 0;
}

/* to the bar above him, if there is one */
static int JumpsToBar(ENEMY *e, int sign)
{
	BODY	*b = &e->b;
	int		kind;

	Face(e);
	if (b->state == X_JUMPS)
	{
		if (sign == 1) { JumpsUp(b, 0xf9700); return 1; }
		kind = StageKind(b->x, b->y - PX(95));
		if (kind != 15 && (kind & 1)) { Floats(b, X_HANGS); return 1; }
	}
	else if (b->state == X_HANGS && sign == 1)
	{
		Do(e, P_DROP, X_DROPS);
		e->count = 0;
		b->flags &= ~F_NOGRAVITY;
		Sound(SND_BAR);
		return 1;
	}
	return 0;
}

static int Dies(ENEMY *e, int sign);

static void Spit(ENEMY *e)
{
	int		kind = Dice(8);
	BODY	*b = StarThrow(STAR_SPIT, e->b.x + Ahead(e, PX(33)), e->b.y - PX(46), 0, 0);

	if (!b) return;
	b->state = kind;								/* how fast */
	b->flags |= e->b.flags & F_LEFT;
}

static int Act(ENEMY *e)
{
	static int	walk[4] = { 0x17fc0, 0x17fc0, 0x1a620, SPEED };
	BODY		*b = &e->b;
	int			sign = b->a.flags & 3;

	switch (e->plan)
	{
	case P_LEAP:		return Leaps(e, sign);
	case P_TWO_LEAPS:	return LeapsTwice(e, sign);
	case P_JUMP:		return JumpsToBar(e, sign);
	case P_DIE:			return Dies(e, sign);

	case P_RUN:							/* he can not be seen while he runs */
		Face(e);
		if (b->state == X_READY && sign == 1)
		{
			b->vx = Ahead(e, SPEED);
			if (Abs(b->x - g_hero.x) < PX(24))
			{
				Do(e, P_JUMP, X_JUMPS);
				b->vx = 0;
				return 1;
			}
		}
		if (e->count > 250)
		{
			Do(e, P_JUMP, X_JUMPS);
			b->vx = e->count = 0;
			return 1;
		}
		e->count++;
		break;

	case P_RUN_OFF:						/* the same after a hit, until he is at a wall */
		if (b->state != X_READY || sign != 1) break;
		b->vx = e->mode & M_TO_RIGHT ? 0x21940 : -0x21940;
		if (StageKind(b->x + (e->mode & M_TO_RIGHT ? PX(32) : -PX(32)), b->y) != 15 || e->count > 100)
		{
			Do(e, P_JUMP, X_JUMPS);
			b->vx = 0;
			Face(e);
			again = 0;
			return 1;
		}
		e->count++;
		break;

	case P_DROP:
		if (b->state != X_DROPS) break;
		b->vx += Ahead(e, 0x2ff8);
		if (sign == 1 && (b->flags & F_LANDED)) b->state = X_DROPPED;
		break;

	case P_SPIT:
		if (sign == 1)
		{
			if (!(e->count & 7)) Spit(e);
			if (e->count >= 128) b->a.flags &= ~1;
			e->count++;
		}
		age++;
		break;

	case P_CHARGE:
		if (b->state != X_CHARGES) break;
		b->vx += Ahead(e, 0x1cc8);
		if (sign == 1) { JumpsUp(b, 0x60000); Sound(SND_SWISH); }
		if (sign == 2 && (b->flags & F_LANDED))
		{
			b->state = X_CHARGED;
			b->vx = 0;
			Sound(SND_LAND2);
			return 1;
		}
		break;

	case P_ARRIVE:						/* out of the glass */
		if (sign == 1)
		{
			b->vx += 0x3000;
			b->vy += 0x1f28;
			b->flags |= F_LEFT;
		}
		if (sign == 2)
		{
			b->flags &= ~F_NOGRAVITY;
			b->a.flags &= ~2;
			b->vx = 0;
		}
		if (b->flags & F_LANDED)
		{
			Stand(e);
			g_hero.signs &= ~SIGN_FROZEN;
			Sound(SND_LAND2);
		}
		e->count++;
		break;

	case P_BACK:
		if (b->state == X_BACK) b->vx = Ahead(e, -SPEED);
		break;

	case P_WALK:
	case P_WALK2:
	case P_WALK3:
	case P_WALK4:
		if (b->state != X_WALKS) break;
		if (Face(e))					/* the hero has got past him */
		{
			Stand(e);
			b->vx = 0;
			return 1;
		}
		b->vx = Ahead(e, walk[e->plan - P_WALK]);
		break;
	}
	return 0;
}

/* ---- the end of him -------------------------------------------------------------------- */

static void Smoke(ENEMY *e, int dx, int dy)
{
	int x = Dice(16), y = Dice(16);

	StarThrow(STAR_MUTANT_SMOKE, e->b.x + PX(x + dx), e->b.y + PX(y + dy), 0, 0);
}

static void Bursts(ENEMY *e)
{
	if (age < 32 || age > 224)
	{
		Smoke(e, -9, -6);
		Smoke(e, 0, -20);
	}
	else
	{
		Smoke(e, -32, -6);
		Smoke(e, 0, -18);
		Smoke(e, -8, -10);
		Smoke(e, 32, -8);
	}
	Sound(SND_BURST);
}

static void Bits(ENEMY *e)
{
	BODY	*b;
	int		i, picture;

	for (i = 0; i < 4; i++)
	{
		picture = Dice(6);
		b = StarThrow(STAR_BIT, e->b.x, e->b.y, Dice(8), 0);
		if (b) b->state = picture;
	}
}

/* 1 = he is gone, and the stage is over */
static int gone;

static int Dies(ENEMY *e, int sign)
{
	BODY *b = &e->b;

	if (b->state == X_DIES)
	{
		if (sign == 1)
		{
			b->a.flags &= ~1;
			e->mode |= M_BURSTS;
			age = 0;
		}
		if (!(e->mode & M_BURSTS)) return 0;
		if (age < 256)
		{
			if (!(age & 7)) Bursts(e);
			if (!(age & 15)) Bits(e);
		}
		age++;
	}
	else if (b->state == X_HEADLESS)
	{
		if (e->count <= 32) { e->count++; return 0; }
		if (!(e->mode & M_BURSTS))
		{
			e->mode |= M_BURSTS;
			age = 0;
			return 1;
		}
		if (age > 384) { gone = 1; return 1; }
		if (age < 288 && !(age & 7)) { Bursts(e); Bits(e); }
		age++;
	}
	return 0;
}

/* ---- each tick --------------------------------------------------------------------------- */

static int Health(void)
{
	static u_char health[3] = { 20, 25, 30 };

	return health[g_level];
}

static void Start(ENEMY *e)
{
	BODY *b = &e->b;

	b->x = PX(243);
	b->y = PX(416);
	b->state = b->old_state = X_BREAKS_OUT;
	AnimStart(&b->a, EnemySet(E_MUTANT), X_BREAKS_OUT);
	b->flags = (b->flags & ~F_NEW) | F_NOGRAVITY;
	b->health = Health();
	e->mode = e->count = again = far = age = safe = gone = made_colours = 0;
	e->plan = P_ARRIVE;
	last_slash = -1;
	ImagesEnd();
	g_hero.signs |= SIGN_FROZEN;
}

/* the hit that made him fall over is done */
static void AfterHit(ENEMY *e)
{
	BODY *b = &e->b;

	if (b->health <= 0)
	{
		Do(e, P_DIE, last_slash >= 0 && last_slash <= 3 ? X_LOSES_HEAD : X_DIES);
		e->count = age = 0;
		Sound(SND_MUTANT);
		g_hero.signs |= SIGN_FROZEN;
		return;
	}
	if (Dice(2))
	{
		Do(e, P_CHARGE, X_CHARGES);
		e->mode |= M_IMAGES;
		return;
	}
	Do(e, P_RUN_OFF, X_READY);
	e->count = age = 0;
	if (Dice(2)) e->mode |= M_TO_RIGHT; else e->mode &= ~M_TO_RIGHT;
	if (b->x < g_left_limit + PX(96))
	{
		b->flags &= ~F_LEFT;
		e->mode |= M_TO_RIGHT;
	}
	if (b->x > PX(g_stage->width - 96))
	{
		b->flags |= F_LEFT;
		e->mode &= ~M_TO_RIGHT;
	}
}

/* an animation is over */
static void WhatNext(ENEMY *e)
{
	BODY *b = &e->b;

	b->vx = 0;
	e->timer = 0;
	b->a.ended = 0;
	if (e->plan == P_DIE && b->state == X_LOSES_HEAD)
	{
		e->count = 0;
		head_x = b->x;
		head_y = b->y - PX(48);
		b->state = X_HEADLESS;
		AnimStart(&splash, b->a.spr, X_SPLASH);
	}
	else if (b->state == X_HURT)
	{
		if (b->flags & F_AIR) b->old_state = 0;		/* once more */
		else AfterHit(e);
	}
	else if (e->plan == P_RUN_OFF && b->state == X_RAN && Abs(b->x - g_hero.x) < PX(80))
	{
		again = 0;
		Do(e, P_CLAWS, X_CLAWS);
	}
	else if (e->plan == P_DIE && b->state == X_DIES) gone = 1;
	else if (e->plan == P_ARRIVE)
	{
		Stand(e);
		g_hero.signs &= ~SIGN_FROZEN;
	}
	else if (!again) Stand(e);
	else
	{
		again--;
		b->old_state = 0;
	}
}

/* everything he decides. The rest of MutantTick is how he moves */
static void Thinks(ENEMY *e)
{
	BODY	*b = &e->b;
	HERO	*h = &g_hero;

	if (e->plan == P_NOTHING) Face(e);
	if (!(h->flags & F_HURT) && EnemyTouch(e, 1, 0) == 1) Sound(SND_HERO_HIT);
	if (!(b->flags & F_HURT) && !(e->mode & M_SAFE))
	{
		last_slash = -1;
		if (HeroHitsEnemy(e) == 2) last_slash = HeroSlash();
	}
	if (e->plan != P_DIE && e->plan != P_HURT)
	{
		if (!(e->mode & M_SAFE) && (b->flags & F_HURT))
		{
			Do(e, P_HURT, X_HURT);
			b->vx = again = 0;
			b->vy = 0x39900;
			b->flags &= ~F_NOGRAVITY;
			e->mode = (e->mode & ~M_IMAGES) | M_SAFE;
			safe = 25;
			if (b->health > 0) Sound(SND_MUTANT);
		}
		else if (safe) safe--;
		else
		{
			e->mode &= ~M_SAFE;
			b->flags &= ~F_HURT;
		}
	}
	if (b->state == X_STANDS)
	{
		if (!e->timer)
		{
			e->plan = Choose(e);
			if (e->plan >= P_RUN && e->plan <= P_DROP) e->timer = 16;
		}
		else if (--e->timer == 0)
		{
			e->mode &= ~M_IMAGES;
			Begin(e);
		}
	}
	if (e->plan == P_HURT && b->state == X_HURT) b->vx = Ahead(e, -0x13300);
	if (e->plan == P_NOTHING && b->state == X_STANDS && Abs(b->x - h->x) < PX(160) && Abs(b->y - h->y) < PX(32) && HeroSlash() != 6)
	{
		e->count = e->timer = 0;
		Leap(e);
		return;
	}
	if (Act(e)) return;
	if (b->a.ended) WhatNext(e);
}

void MutantTick(ENEMY *e)
{
	BODY *b = &e->b;

	if (b->flags & F_NEW) Start(e);
	g_boss_full = Health();
	g_boss = b->health > 0 ? b->health : 0;
	Thinks(e);
	if (gone)
	{
		ImagesEnd();
		g_clear = 2;
		e->kind = 0;
		return;
	}
	BodyMove(b);
	BodyGround(b, 3, 6);
	EnemyNewState(e);
	ImagesTick(e);
	if (b->state == X_HEADLESS && age < 255)
	{
		head_x += Ahead(e, e->count * 128);
		head_y += e->count * 80;
		AnimTick(&splash);
	}
	e->show = 1;
	AnimTick(&b->a);
}

/* ---- drawing --------------------------------------------------------------------------------- */

static void MakeColours(int clut)
{
	static u_short	from[16], to[128];
	RECT			r;
	int				i, k, green;

	setRECT(&r, (clut & 63) * 16, clut >> 6, 16, 1);
	StoreImage(&r, (u_long *)from);
	DrawSync(0);
	for (k = 0; k < 8; k++) for (i = 0; i < 16; i++)
	{
		green = (from[i] >> 5 & 31) + k;
		to[k * 16 + i] = from[i] ? (from[i] & ~0x3e0) | (green > 31 ? 31 : green) << 5 : 0;
	}
	setRECT(&r, 0, GREEN_ROW, 128, 1);
	LoadImage(&r, (u_long *)to);
	DrawSync(0);
	made_colours = 1;
}

void MutantDraw(ENEMY *e)
{
	BODY	*b = &e->b;
	SPRITES	*s = b->a.spr;
	ANIM	head;
	int		x = (b->x >> 16) - g_cam_x, y = (b->y >> 16) - g_cam_y, left = (b->flags & F_LEFT) != 0;
	int		fade = 0, clut = s->clut[0];

	if (!made_colours) MakeColours(clut);
	ImagesDraw(e);
	if (e->plan == P_DIE)
	{
		if (age > 255) return;
		fade = age >> 6 & 3;
	}
	else
	{
		if ((b->flags & F_HURT) && (g_clock & 1)) return;
		if ((e->plan == P_RUN || e->plan == P_RUN_OFF) && b->state == X_READY && (b->a.flags & 3) == 1) return;
	}
	if (e->plan == P_SPIT) clut = getClut((age & 7) * 16, GREEN_ROW);
	if (b->state == X_HEADLESS)
	{
		AnimStart(&head, s, 0);
		head.frame = 153;
		SpriteDraw(&head, (head_x >> 16) - g_cam_x, (head_y >> 16) - g_cam_y, left, clut, fade);
	}
	SpriteDraw(&b->a, x, y, left, clut, fade);
	if (b->state == X_HEADLESS)
	{
		g_z = Z_NEAR;
		SpriteDraw(&splash, x, y, left, s->clut[1], fade);
		g_z = Z_SPRITES;
	}
}
