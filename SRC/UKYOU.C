/*
	UKYOU.C - Ukyou, the boss of stage 2-2, enemy 21. The original's routine is at
	0x06071EB4.

	He drops in when both heads are gone (STATUES.C). From where he stands he picks one of
	seven attacks, by how far away the hero is and what the hero is doing. He leaps past a
	slash that comes near him, and while he moves fast he leaves images of himself behind.
	The arcs of his swords are weapons of their own: they are only there in some pictures.

	The original loads three sets of pictures for him one after another. Here they are all
	in video memory together.
*/
#include "GAME.H"

enum								/* e->b.state, also the animation */
{
	U_COMES, U_LANDS, U_STANDS, U_STAB, U_SLASH, U_LEAP, U_LEAP_LANDS, U_KICK, U_KICK_LANDS, U_RUN,
	U_BACK, U_BACK_LANDS, U_WALK, U_HURT, U_DIES, U_PASS, U_CUT, U_CUT_LEGS, U_CUT_REST, U_SMOKE, U_SMOKE2, U_GONE,
	U_ARC_SLASH, U_ARC_LEAP, U_ARC_RUN
};
/* for Next: more than a state */
#define N_ONE_BACK	1000			/* one flip backwards */
#define N_BACK		1001			/* one to three */
#define N_REST		1002			/* stands, and thinks for a moment */
#define N_NOTHING	1003

#define PX(n)		((n) << 16)
#define FAST		0x73200

/* e->mode */
#define M_IMAGES	1				/* he leaves images behind */
#define M_USED		2				/* something has happened since the last flip backwards */
#define M_EVADED	4				/* has just leapt away */
#define M_GUARDED	8
#define M_THROUGH	16				/* the hero comes with a somersault: leap past him */

/* e->timer = thinks for so long, plan = ticks nothing can hurt him, count = how many flips,
   hop, order = how far the upper half of him has slid, in 1/4 pixels, half = that half */

static int arrives, wait;			/* the heads are gone: he comes after this many ticks */

static int Abs(int n) { return n < 0 ? -n : n; }

/* ---- his swords, and the smoke he goes up in -------------------------------------- */
typedef struct { BODY b; int used, delay, fade, high; } WEAPON;
static WEAPON	arc[2], smoke;

/* which picture of the arc goes with which step of his animation. 0 = none, 99 = that is all */
static u_char arc_slash[21] = { 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 0, 0, 0, 0, 0, 4, 5, 6, 7, 0, 99 };
static u_char arc_leap[20]  = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3 };
static u_char arc_land[4]   = { 4, 0, 0, 99 };
static u_char arc_run[15]   = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 0, 0, 0, 1 };

static void Weapon(WEAPON *w, ENEMY *e, int anim, int delay)
{
	bzero((u_char *)w, sizeof(*w));
	w->used = 1;
	w->delay = delay;
	w->high = 65536;
	w->b.x = e->b.x;
	w->b.y = e->b.y;
	w->b.flags = e->b.flags & F_LEFT;
	AnimStart(&w->b.a, e->b.a.spr, anim);
}

static void Arc(ENEMY *e, int anim)
{
	Weapon(arc[0].used ? &arc[1] : &arc[0], e, anim, 0);
}

static void ArcTick(WEAPON *w, ENEMY *e)
{
	int n = 99, step = e->b.a.step;

	if (e->kind == E_UKYOU && !e->b.a.ended) switch (e->b.state)
	{
	case U_SLASH:		n = arc_slash[step]; break;
	case U_LEAP:		n = arc_leap[step]; break;
	case U_LEAP_LANDS:	n = arc_land[step]; break;
	case U_RUN:			n = arc_run[step]; break;
	}
	if (n == 99) { w->used = 0; return; }
	w->fade = n == 0;								/* not to be seen now */
	w->b.a.step = n ? n - 1 : 0;
	if (n)
	{
		if ((n == 1 || (n == 4 && e->b.state == U_SLASH)) && !e->b.a.count) Sound(SND_SWISH);
		w->b.x = e->b.x;
		w->b.y = e->b.y;
		WeaponTouches(&w->b, 1);
	}
	AnimTick(&w->b.a);
}

/* it stays with him, and rises once he is gone */
static void SmokeTick(ENEMY *e)
{
	BODY *b = &smoke.b;

	if (smoke.delay) { smoke.delay--; return; }
	if (e->kind == E_UKYOU && (e->b.state == U_DIES || e->b.state == U_CUT) && !(b->a.flags & 3))
	{
		b->x = e->b.x;
		b->y = e->b.y;
	}
	else
	{
		b->y -= 0x2a00;
		smoke.high -= 208;
	}
	if ((b->a.flags & 3) == 1)						/* the pictures have been shown once more */
	{
		b->a.flags &= ~3;
		if (smoke.fade < 3) smoke.fade++; else smoke.used = 0;
	}
	AnimTick(&b->a);
}

static ENEMY *Find(void)
{
	int i;

	for (i = 0; i < NUM_ENEMIES - 1; i++) if (g_enemy[i].kind == E_UKYOU) break;
	return &g_enemy[i];
}

/* called with the shurikens */
void UkyouWeapons(void)
{
	int i;

	if (g_stage->number != STAGE_2_2) return;
	for (i = 0; i < 2; i++) if (arc[i].used) ArcTick(&arc[i], Find());
	if (smoke.used) SmokeTick(Find());
}

/* ---- the images behind him. The mutant of stage 3-2 has them too ------------------- */
#define NUM_IMAGES	8
static struct { int x, y; short frame, left; } image[NUM_IMAGES];
static int image_wait;

void ImagesEnd(void)
{
	int i;

	for (i = 0; i < NUM_IMAGES; i++) image[i].frame = -1;
	image_wait = 0;
}

/* a new one on every fourth tick, or one less */
void ImagesTick(ENEMY *e)
{
	int i;

	if (image_wait) { image_wait--; return; }
	image_wait = 3;
	for (i = NUM_IMAGES - 1; i > 0; i--) image[i] = image[i - 1];
	image[0].frame = e->mode & M_IMAGES ? e->b.a.frame : -1;
	image[0].x = e->b.x;
	image[0].y = e->b.y;
	image[0].left = (e->b.flags & F_LEFT) != 0;
}

/* ---- what he does next -------------------------------------------------------------- */

/* 50 pixels from both ends of the place */
static int AwayFromWalls(ENEMY *e)
{
	return e->b.x > g_left_limit + PX(50) && e->b.x < PX(g_stage->width - 50);
}

static void Face(ENEMY *e)
{
	e->b.flags &= ~F_LEFT;
	if (g_hero.x < e->b.x) e->b.flags |= F_LEFT;
}

static void Forward(ENEMY *e, int speed)
{
	e->b.vx = e->b.flags & F_LEFT ? -speed : speed;
}

static void Next(ENEMY *e, int what)
{
	BODY	*b = &e->b;
	int		calm;

	switch (what)
	{
	case N_NOTHING:	return;
	case N_REST:
		calm = !(e->mode & (M_USED | M_EVADED));
		Next(e, U_STANDS);
		if (calm) e->timer = 50;
		return;
	case N_ONE_BACK:
		Face(e);
		e->count = 1;
		b->state = U_BACK;
		return;
	case N_BACK:
		Face(e);
		e->count = Rand() % 3 + 1;
		b->state = U_BACK;
		return;
	case U_STANDS:
		e->mode &= ~M_USED;
		e->timer = g_clock & 3 ? 20 : 5;
		break;
	case U_SLASH:	Arc(e, U_ARC_SLASH); break;
	case U_LEAP:	Arc(e, U_ARC_LEAP); break;
	case U_RUN:		ImagesEnd(); Arc(e, U_ARC_RUN); break;
	case U_LEAP_LANDS:
	case U_KICK_LANDS:
		b->vx = 0;
		break;
	case U_BACK:
		e->mode |= M_USED;
		Face(e);
		e->count = 100;
		break;
	case U_BACK_LANDS:
		b->flags |= F_HURT;
		e->plan = 100;
		b->vx = 0;
		break;
	case U_HURT:
		Face(e);
		Forward(e, -0x26600);
		b->vy = 0x4cc00;
		b->flags |= F_AIR;
		break;
	case U_DIES:	Weapon(&smoke, e, U_SMOKE, 88); break;
	case U_PASS:	Face(e); ImagesEnd(); break;
	case U_CUT:
		e->hop = e->order = 0;
		Weapon(&smoke, e, U_SMOKE2, 45);
		break;
	case U_GONE:	b->flags &= ~F_HURT; break;
	}
	if ((what >= U_STAB && what <= U_LEAP) || what == U_KICK || what == U_RUN || what == U_WALK) e->mode &= ~M_USED;
	if ((what >= U_STAB && what <= U_LEAP) || what == U_KICK || what == U_RUN) e->mode &= ~M_EVADED;
	b->state = what;
}

/* An attack for this distance. The random number may be negative, and the original's remainder
   is then negative too, which means the last one of these */
static int Choose(ENEMY *e)
{
	int		d = Abs(g_hero.x - e->b.x), r = Rand(), calm = HeroSlash() == 6;
	int		back = AwayFromWalls(e) && !(e->mode & M_EVADED);	/* may he flip backwards? */
	int		n;

	if (d < PX(24)) return !calm ? U_WALK : back && (r & 1) ? U_BACK : U_LEAP;
	if (d < PX(48))
	{
		if (!calm) return U_SLASH;
		n = back ? 3 : 2;
		switch (r % n)
		{
		case 0:	return U_STAB;
		case 1:	return g_hero.flags & F_AIR ? U_STAB : U_LEAP;
		case 2:	return U_BACK;
		}
		return n;
	}
	if (d < PX(80))
	{
		if (g_hero.flags & F_AIR) return U_SLASH;
		n = back ? 4 : 3;
		switch (r % n)
		{
		case 0:	return U_SLASH;
		case 1:	return U_LEAP;
		case 2:	return U_STAB;
		case 3:	return U_BACK;
		}
		return n;
	}
	if (d < PX(120))
	{
		n = back ? 4 : 3;
		switch (r % n)
		{
		case 0:	return U_LEAP;
		case 1:	return U_KICK;
		case 2:	return U_WALK;
		case 3:	return U_BACK;
		}
		return n;
	}
	if (d < PX(144))
	{
		n = back ? 3 : 2;
		switch (r % n)
		{
		case 0:	return U_KICK;
		case 1:	return U_WALK;
		case 2:	return U_BACK;
		}
		return n;
	}
	if (!back) return U_RUN;
	switch (r % 2)
	{
	case 0:	return U_RUN;
	case 1:	return U_BACK;
	}
	return e->b.x & 0xffff ? N_NOTHING : U_STANDS;	/* the original has forgotten this one: he waits */
}

/* the hero comes with a somersault and his sword, and is near */
static int Somersault(ENEMY *e)
{
	return HeroSlash() == 3 && Abs(g_hero.x - e->b.x) < PX(90) && Abs(g_hero.y - e->b.y) < PX(100);
}

/* out of the way */
static void Evade(ENEMY *e)
{
	e->b.flags |= F_HURT;							/* nothing can hit him for a moment */
	e->plan = 25;
	e->mode |= M_USED;
	Next(e, !(e->mode & M_THROUGH) && AwayFromWalls(e) ? N_ONE_BACK : U_PASS);
}

static int WantsToEvade(ENEMY *e)
{
	int yes = 0;

	if (!((g_hero.flags ^ e->b.flags) & F_LEFT)) return 0;
	if (Abs(e->b.x - g_hero.x) < PX(88) && Abs(e->b.y - g_hero.y) < PX(40) && HeroSlash() != 6 &&
		!(Rand() & 3) && !(e->mode & M_EVADED))
	{
		e->mode |= M_EVADED;
		yes = 1;
	}
	if (Somersault(e)) { e->mode |= M_THROUGH; yes = 1; }
	return yes;
}

/* leaps past the hero: he is busy. Returns 1 if so */
static int Interrupted(ENEMY *e)
{
	if (!Somersault(e)) return 0;
	e->b.vx = 0;
	e->mode |= M_THROUGH;
	Evade(e);
	return 1;
}

static void Again(ENEMY *e)
{
	e->b.a.ended = e->b.a.step = e->b.a.count = 0;
}

static void CanBeHit(ENEMY *e)
{
	e->b.flags &= ~F_HURT;
	e->plan = 0;
}

/* an animation is over. Returns 1 if he does not do anything else on this tick */
static int WhatNext(ENEMY *e)
{
	BODY *b = &e->b;

	switch (b->state)
	{
	case U_LANDS:
		Next(e, U_STANDS);
		CanBeHit(e);
		break;
	case U_KICK_LANDS:
		b->vx = 0;
		Next(e, N_REST);
		break;
	case U_BACK_LANDS:
		b->vx = 0;
		Next(e, N_REST);
		CanBeHit(e);
		break;
	case U_HURT:
		if (b->flags & F_AIR) { Again(e); break; }
		b->flags |= F_HURT;
		e->plan = 25;
		if (e->mode & M_EVADED) Next(e, U_STANDS);
		else if ((g_clock & 3) == 3 && AwayFromWalls(e)) Next(e, N_BACK);
		else Next(e, Rand() & 3 ? U_PASS : N_REST);
		break;
	case U_DIES:
		Next(e, U_GONE);
		ImagesEnd();
		return 1;
	case U_PASS:
		e->mode &= ~M_IMAGES;
		b->vx = 0;
		Next(e, N_REST);
		break;
	case U_GONE:									/* the smoke has had its time */
		g_clear = 2;
		e->kind = 0;
		break;
	default:
		b->vx = 0;
		Next(e, U_STANDS);
	}
	return 0;
}

static void Act(ENEMY *e)
{
	static int	back_speed[4] = { 0, 0x26600, 0x35f70, 0x27930 };
	BODY		*b = &e->b;
	int			sign = b->a.flags & 3, d;

	switch (b->state)
	{
	case U_COMES:
		b->flags |= F_HURT;
		e->plan = 1;
		if (sign == 1)
		{
			Sound(SND_THROW_ALL);
			b->vx = -0x56580;
			b->vy = 0x26600;
			b->a.flags &= ~3;
		}
		else if (sign == 2 && !(b->flags & F_AIR)) { Next(e, U_LANDS); b->vx = 0; }
		break;
	case U_LANDS:
		b->flags |= F_HURT;
		e->plan = 1;
		if (sign == 1) b->a.flags &= ~3;
		break;
	case U_STANDS:
		Face(e);
		if (WantsToEvade(e)) Evade(e);
		else if (--e->timer <= 0) Next(e, Choose(e));
		break;
	case U_STAB:
		if (sign == 1)
		{
			b->a.flags &= ~3;
			Forward(e, FAST);
			e->mode |= M_IMAGES;
			ImagesEnd();
		}
		else if (sign == 2)
		{
			b->a.flags &= ~3;
			b->vx = 0;
			e->mode &= ~M_IMAGES;
		}
		else Interrupted(e);
		break;
	case U_SLASH:
		Forward(e, 0x20610);
		Interrupted(e);
		break;
	case U_WALK:
		Forward(e, 0x10ca0);
		Interrupted(e);
		break;
	case U_PASS:
		Forward(e, FAST);
		e->mode |= M_IMAGES;
		break;
	case U_RUN:
		Forward(e, 0x56580);
		e->mode |= M_IMAGES;
		if (g_clock % 7 == 0) Sound(SND_LAND);		/* his steps */
		if (b->flags & F_LEFT ? b->x <= g_left_limit + PX(40) : b->x >= PX(g_stage->width - 40))
		{
			b->vx = 0;
			Next(e, N_REST);
			e->mode &= ~M_IMAGES;
		}
		break;
	case U_LEAP:
	case U_KICK:
		if (sign == 1)
		{
			b->a.flags &= ~15;
			d = g_hero.x - b->x;
			if (b->state == U_LEAP) { b->vx = d / 44; b->vy = 0x99800; }
			else { b->vx = (d + (d < 0 ? -PX(40) : PX(40))) / 32; b->vy = FAST; }
			Sound(SND_ENEMY_JUMP);
		}
		else if (sign == 2 && !(b->flags & F_AIR)) Next(e, b->state + 1);
		break;
	case U_BACK:
		Forward(e, -back_speed[sign]);
		if ((b->a.flags & 15) == 4 && (!AwayFromWalls(e) || --e->count == 0)) Next(e, U_BACK_LANDS);
		else if (b->flags & F_HURT) e->mode |= M_IMAGES;
		else e->mode &= ~M_IMAGES;
		break;
	case U_HURT:
		if (!(b->flags & F_AIR)) b->vx = 0;
		break;
	case U_DIES:
	case U_CUT:
		if (b->flags & F_AIR) Again(e);
		if ((b->state == U_DIES ? b->a.flags & 15 : sign) == 1) b->a.flags &= ~(b->state == U_DIES ? 15 : 3);
		break;
	}
}

/* ---- each tick ------------------------------------------------------------------------ */

static void Start(ENEMY *e)
{
	static u_char	health[3] = { 15, 20, 25 };
	BODY			*b = &e->b;

	b->x = PX(420);
	b->y = PX(70);
	b->state = b->old_state = U_COMES;
	AnimStart(&b->a, EnemySet(E_UKYOU), U_COMES);
	b->flags = (b->flags & ~F_NEW) | F_LEFT | F_HURT;
	b->health = health[g_level];
	b->vx = b->vy = 0;
	e->mode = e->timer = 0;
	e->plan = 1;
	arrives = 0;
	arc[0].used = arc[1].used = smoke.used = 0;
	ImagesEnd();
}

void UkyouComes(void)
{
	arrives = 1;
	wait = 50;
}

static void Hurt(ENEMY *e, int hit)
{
	int slash = hit == 2 ? HeroSlash() : 4;

	e->b.vx = 0;
	e->mode &= ~M_IMAGES;
	if (e->b.health > 0) Next(e, U_HURT);
	else
	{
		g_hero.signs |= SIGN_FROZEN;
		if (slash == 4 || slash == 5) Next(e, U_DIES);
		else
		{
			Next(e, U_CUT);
			AnimStart(&e->half, e->b.a.spr, U_CUT_REST);
		}
		Sound(SND_UKYOU_DIES);
	}
	EnemyNewState(e);
}

void UkyouTick(ENEMY *e)
{
	static u_char	health[3] = { 15, 20, 25 };
	BODY			*b = &e->b;
	int				hit, touch, s;

	if (b->flags & F_NEW) Start(e);
	if (!arrives) return;
	if (wait) { wait--; return; }
	g_boss_full = health[g_level];
	g_boss = b->health > 0 ? b->health : 0;

	if (b->state != U_PASS && b->health > 0 && (touch = EnemyTouch(e, 1, 1)))
	{
		e->mode |= M_USED;
		if (touch == 1) Sound(b->state == U_KICK ? SND_HERO_HIT : SND_HIT);
	}
	hit = HeroHitsEnemy(e);
	if (hit && b->state != U_RUN) e->mode |= M_USED;
	if (hit == 1 && b->state == U_STANDS) { e->mode |= M_GUARDED; e->timer++; }
	if (!hit && (e->mode & M_GUARDED))
	{
		e->mode &= ~M_GUARDED;
		if (b->state == U_STANDS) Next(e, Choose(e));
	}
	s = b->state;
	if ((b->flags & F_HURT) && !e->plan && s != U_HURT && s != U_DIES && s != U_CUT) Hurt(e, hit);
	else if ((b->flags & F_HURT) && e->plan && --e->plan == 0) CanBeHit(e);

	if (b->a.ended) { if (WhatNext(e)) return; }
	else Act(e);
	BodyMove(b);
	if (b->x < g_left_limit + PX(24)) b->x = g_left_limit + PX(24);
	if (b->x > PX(g_stage->width - 24)) b->x = PX(g_stage->width - 24);
	BodyGround(b, 1, 1);
	EnemyNewState(e);

	e->show = 1;
	if (b->state != U_DIES && b->state != U_CUT) ImagesTick(e);
	if (b->state == U_CUT && (b->a.flags & 3) == 3)
	{
		AnimTick(&e->half);
		if (e->half.ended)
		{
			Next(e, U_GONE);
			ImagesEnd();
			return;
		}
		e->hop += b->flags & F_LEFT ? 1 : -1;
		e->order++;
	}
	AnimTick(&b->a);
}

/* ---- drawing ---------------------------------------------------------------------------- */

static void Part(ENEMY *e, int frame, int x, int y, int left, int fade)
{
	ANIM a;

	if (frame < 0) return;
	AnimStart(&a, e->b.a.spr, 0);
	a.frame = frame;
	SpriteDraw(&a, (x >> 16) - g_cam_x, (y >> 16) - g_cam_y, left, e->b.a.spr->clut[0], fade);
}

void ImagesDraw(ENEMY *e)
{
	int i;

	g_z = Z_DOOR;
	for (i = 0; i < NUM_IMAGES; i++) Part(e, image[i].frame, image[i].x, image[i].y, image[i].left, i / 2);
	g_z = Z_SPRITES;
}

void UkyouDraw(ENEMY *e)
{
	BODY	*b = &e->b;
	int		fade = 0, left = (b->flags & F_LEFT) != 0;

	if (b->state != U_DIES && b->state != U_CUT) ImagesDraw(e);
	if (b->state == U_GONE) return;
	if (b->state == U_CUT && (b->a.flags & 2))		/* cut in two: one half slides off the other */
	{
		if ((b->a.flags & 3) == 3) { fade = e->half.flags & 3; Part(e, e->half.frame, b->x, b->y, left, fade); }
		Part(e, 160, b->x + (e->hop >> 2 << 16), b->y + (e->order >> 2 << 16), left, fade);
	}
	if (b->state == U_DIES && (b->a.flags & 15) >= 2) fade = (b->a.flags & 15) - 1;
	Part(e, b->a.frame, b->x, b->y, left, fade);
}

void UkyouWeaponsDraw(void)
{
	WEAPON	*w;
	int		i;

	if (g_stage->number != STAGE_2_2) return;
	for (i = 0, w = arc; i < 2; i++, w++)
		if (w->used && !w->fade)
			SpriteDraw(&w->b.a, (w->b.x >> 16) - g_cam_x, (w->b.y >> 16) - g_cam_y, (w->b.flags & F_LEFT) != 0, w->b.a.spr->clut[1], 0);
	/* the original shows the smoke on every second tick */
	w = &smoke;
	if (w->used && !w->delay && w->high > 0)
		SpriteFree(&w->b.a, (w->b.x >> 16) - g_cam_x, (w->b.y >> 16) - g_cam_y, (w->b.flags & F_LEFT) != 0,
			ONE, w->high >> 4, 0, w->b.a.spr->clut[2], w->fade < 2 ? 1 : w->fade);
}
