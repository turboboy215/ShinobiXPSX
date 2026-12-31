/*
	HEADS.C - the flying heads, enemy 34. The original's routines are from
	0x0608C16C to 0x0608E2E4.

	way 0: the big one. It appears when the hero is near, keeps some distance, stops
	       and spits a flame. After it died it comes back some time later.
	way 1: one of the four flames that circle around it, and their leader.
	way 2: the other three.
	When the leader dies the next one takes over.
*/
#include "GAME.H"

enum								/* e->b.state of the big head, also the animation */
{
	H_FLIES, H_SPITS, H_HURT, H_DIES, H_CUT, H_CUT_PART, H_FIRE = 7,
	H_HIDDEN, H_APPEARS, H_VANISHES, H_TURNS, H_CUT_HALF, H_TURNS_BACK, H_FLAME_END, H_TURNS_SLOW
};

#define PX(n)		((n) << 16)
#define FASTEST		0x1cc80
#define M_READY		1				/* e->mode: the hero has been away */
#define M_BACK_OFF	2				/* one of its flames is out */

/* the flames: e->order */
#define ORDER_HIDE	0
#define ORDER_COME	1
#define ORDER_FLY	2
#define ORDER_DEAD	3
#define ORDER_END	4				/* the big head is gone */

/* The big head uses: count = angle, or -1. next. hop = ticks to back off, repeats = ticks
   until it may come back, member[0] = the leader of its flames.
   The flames: count = place on the circle (4096 = once around), owner = the big head,
   member[0] to [2] = the leader's three others, member[3] = the leader, which = which of the three */

static int Abs(int n) { return n < 0 ? -n : n; }

static void Tell(ENEMY *e, int order)
{
	if (e->member[0]) e->member[0]->order = order;
}

/* the hero is bitten, and turns to it */
static int Bites(ENEMY *e, int damage)
{
	if (!EnemyTouch(e, damage, 1)) return 0;
	g_hero.flags |= F_LEFT;
	if (e->b.flags & F_LEFT) g_hero.flags &= ~F_LEFT;
	return 1;
}

/* ---- the big head --------------------------------------------------------- */

static void GoHome(ENEMY *e)
{
	e->b.state = H_HIDDEN;
	e->b.x = PX(e->home_x);
	e->b.y = PX(e->home_y);
	e->b.vx = e->b.vy = 0;
	e->b.health = 2;
	Tell(e, ORDER_END);
	e->member[0] = 0;
}

static void Died(ENEMY *e)
{
	EnemyDrops(e);
	GoHome(e);
	e->repeats = 400;
}

static void Start(ENEMY *e)
{
	e->b.state = H_HIDDEN;
	AnimStart(&e->b.a, EnemySet(E_HEAD), H_HIDDEN);
	e->b.flags = (e->b.flags & ~(F_NEW | F_LEFT)) | F_NOGRAVITY;
	e->b.health = 2;
	if (g_hero.x < e->b.x) e->b.flags |= F_LEFT;
	e->count = -1;
	e->home_x = e->b.x >> 16;
	e->home_y = e->b.y >> 16;
	e->mode = M_READY;
	e->member[0] = 0;
	e->timer = 50;
	e->repeats = 0;
}

static void Hurt(ENEMY *e, int hit)
{
	int slash = hit == 2 ? HeroSlash() : 4;

	e->b.vx = e->b.vy = 0;
	if (e->count != -1 && StarAnim(e->flame, STAR_FLAME) == H_FLAME) StarGone(e->flame);
	e->b.state = H_HURT;
	if (e->b.health <= 0)
	{
		e->b.state = H_DIES;
		if (slash != 4 && slash != 5)
		{
			e->b.state = H_CUT;
			e->timer = e->next = e->count = 0;
			AnimStart(&e->half, e->b.a.spr, H_CUT_HALF);
			Sound(SND_CUT);
		}
		Sound(SND_STAFF_HURT);
	}
	else e->count = 0;
	EnemyNewState(e);
}

/* speeds up towards the hero in x, and slows down when it is close enough. side: 1 = he is to the right */
static int SteerX(ENEMY *e, int side)
{
	BODY	*b = &e->b;
	int		v = b->vx * side, d = (g_hero.x - b->x) * side, left = b->flags & F_LEFT ? 1 : -1;
	int		stays = (b->a.flags & 3) == 2;

	/* everything here is as if the hero were to the right */
	if (v < 0)										/* backing off */
	{
		if (d > PX(80))
		{
			v += 0x1100;
			if (v >= 0)
			{
				if (!stays) v = -0x8000;
				else if (left == side) { b->state = H_TURNS_BACK; e->next = H_TURNS_SLOW; }
				else b->state = H_TURNS_SLOW;
			}
		}
	}
	else v += 0x1cc8;
	b->vx = v * side;
	if (stays && e->timer <= 0 && d < PX(200) && d >= PX(80) && Abs(g_hero.y - b->y) < PX(120))
	{
		if (left == side) { b->state = H_TURNS_BACK; e->next = H_SPITS; }
		else b->state = H_SPITS;
		return 1;
	}
	if (v > FASTEST) b->vx = FASTEST * side;
	return 0;
}

static void Fly(ENEMY *e)
{
	BODY	*b = &e->b;
	int		sign = b->a.flags & 3, middle = (g_hero.y * 2 - PX(g_hero.height * 8)) >> 1;

	if ((e->mode & M_BACK_OFF) && e->hop)
	{
		if (--e->hop == 0) e->mode &= ~M_BACK_OFF;
		b->vx = b->x < g_hero.x ? -FASTEST : FASTEST;
		b->vy = 0;
	}
	else e->timer--;
	if (SteerX(e, b->x < g_hero.x ? 1 : -1)) return;

	if (sign == 1 && (b->vx > 0) == ((b->flags & F_LEFT) != 0))		/* now the other way */
	{
		b->flags ^= F_LEFT;
		b->a.step = 0;
	}
	if (b->y < middle)								/* vy is positive going up */
	{
		b->vy -= b->vy > 0 ? 0x22c0 : 0x34c0;
		if (b->vy < -0x15960) b->vy = -0x15960;
	}
	else
	{
		b->vy += b->vy < 0 ? 0x22c0 : 0x34c0;
		if (b->vy > 0x15960) b->vy = 0x15960;
	}
}

/* returns 1 when it stands still */
static int Brake(int *v, int by)
{
	if (Abs(*v) < by) { *v = 0; return 1; }
	*v += *v > 0 ? -by : by;
	return 0;
}

static void Spit(ENEMY *e)
{
	BODY	*b = &e->b;
	int		sign = b->a.flags & 3, still, anim;

	still = !b->vx || Brake(&b->vx, 0x1800);
	still &= !b->vy || Brake(&b->vy, 0x2660);
	if (!still) return;
	if (sign == 1)
	{
		b->a.flags = (b->a.flags & ~3) | 2;
		e->timer = 100;
		e->flame = StarThrow(STAR_FLAME, b->x, b->y, b->flags & F_LEFT ? 128 : 0, 0);
		e->count = e->flame ? 0 : -1;
		if (!e->flame) b->state = H_FLIES;
	}
	else if (sign == 2)
	{
		anim = StarAnim(e->flame, STAR_FLAME);
		if (anim >= 0 && !e->flame->a.ended) return;
		if (anim == H_FLAME) AnimStart(&e->flame->a, b->a.spr, H_FLAME_END);
		e->count = -1;
		b->a.flags &= ~3;
		b->state = H_TURNS;
	}
}

/* thrown back by a blow */
static void Reel(ENEMY *e)
{
	int side = e->b.flags & F_LEFT ? 1 : -1, n = e->count * side;

	if ((e->b.a.flags & 3) == 1) { if (++n > 0) n = 0; }
	else if ((n -= 3) < -25) n = -25;
	e->count = n * side;
}

/* an animation has ended. Returns 1 if it is dead */
static int WhatNext(ENEMY *e)
{
	switch (e->b.state)
	{
	case H_HURT:
		e->count = -1;
	case H_APPEARS:
		e->b.state = H_FLIES;
		e->b.flags &= ~F_HURT;
		Tell(e, ORDER_FLY);
		break;
	case H_DIES:
		Died(e);
		e->b.flags |= F_NOGRAVITY;
		return 1;
	case H_VANISHES:
		e->b.flags &= ~F_HURT;
		GoHome(e);
		e->mode |= M_READY;
		break;
	case H_TURNS:
	case H_TURNS_SLOW:
		e->b.state = H_FLIES;
		break;
	case H_TURNS_BACK:
		e->b.state = e->next;
		e->b.flags ^= F_LEFT;
		break;
	}
	return 0;
}

static void Appear(ENEMY *e)
{
	ENEMY *m;

	e->mode &= ~M_READY;
	e->b.state = H_APPEARS;
	EnemyNewState(e);
	e->b.flags &= ~F_LEFT;
	if (e->b.x >= g_hero.x) e->b.flags |= F_LEFT;
	m = e->member[0] = EnemyAdd(E_HEAD, e->b.x + PX(32), e->b.y, 1, ITEM_STAR);
	if (!m) return;
	m->order = ORDER_HIDE;
	m->count = 0;
	m->owner = e;
}

static void BigHead(ENEMY *e)
{
	BODY	*b = &e->b;
	int		hit = 0, sign, s, high, far;

	if (e->repeats) e->repeats--;
	if (b->flags & F_NEW) Start(e);
	high = Abs(b->y - g_view_y - PX(160));
	if (Abs(b->x - g_view_x - PX(160)) >= PX(384))
	{
		if (b->x > 0 && b->x < PX(g_stage->width) && e->count == -1 && (!(b->flags & F_HURT) || b->state == H_HIDDEN)) return;
		if (high >= PX(256) && b->state == H_HIDDEN) return;
	}
	if (b->state != H_HIDDEN) Bites(e, 2);

	s = b->state;
	sign = b->a.flags & 3;
	if (s == H_HIDDEN || ((s == H_APPEARS || s == H_VANISHES) && sign) || (s == H_APPEARS && !b->a.step))
		b->flags |= F_HURT;							/* it can not be hit now */
	else
	{
		if (s == H_APPEARS) b->flags &= ~F_HURT;
		hit = HeroHitsEnemy(e);
		if ((b->flags & F_HURT) && s != H_DIES && s != H_CUT && s != H_HURT) Hurt(e, hit);
	}

	if (b->a.ended) { if (WhatNext(e)) return; }
	else
	{
		if (b->state == H_FLIES && (Abs(g_hero.y - PX(e->home_y)) > PX(480) || g_hero.y < PX(480)))
		{
			b->state = H_VANISHES;
			Tell(e, ORDER_COME);
		}
		switch (b->state)
		{
		case H_FLIES:		Fly(e); break;
		case H_SPITS:		Spit(e); break;
		case H_HURT:		Reel(e); break;
		case H_DIES:
			if ((b->a.flags & 3) == 1) b->flags &= ~F_NOGRAVITY;
			Tell(e, ORDER_COME);
			break;
		case H_CUT:			e->timer++;
		case H_APPEARS:
		case H_VANISHES:	Tell(e, ORDER_COME); break;
		case H_HIDDEN:
			Tell(e, ORDER_HIDE);
			far = Abs(b->x - g_hero.x) >= PX(160) || Abs(b->y - g_hero.y) >= PX(160);
			if (far || !(e->mode & M_READY))
			{
				if (!e->repeats) e->mode |= M_READY;
				return;
			}
			Appear(e);
			break;
		case H_TURNS_BACK:
			b->vx = b->vy = 0;
			if (e->next == H_TURNS_SLOW) b->vx = b->flags & F_LEFT ? -0x8000 : 0x8000;
			break;
		case H_TURNS_SLOW:	b->vx = b->vy = 0; break;
		}
	}
	BodyMove(b);
	EnemyNewState(e);
	if (b->state == H_CUT)
	{
		AnimTick(&e->half);
		b->a.flags = (b->a.flags & ~3) | (e->half.flags & 3);
		if (e->half.ended)
		{
			Died(e);
			EnemyNewState(e);
			return;
		}
		e->count += b->flags & F_LEFT ? 1 : -1;
		e->next++;
	}
	s = b->state;
	e->show = !(s == H_HIDDEN || (s == H_APPEARS && !b->a.step));
	e->fade = s == H_DIES || s == H_CUT || s == H_APPEARS || s == H_VANISHES ? b->a.flags & 3 : 0;
	AnimTick(&b->a);
}

/* ---- the flames around it ------------------------------------------------------ */

/* on the circle around the big one */
static void Place(ENEMY *e)
{
	e->b.x = e->owner->b.x + Mul(PX(32), Cos(e->count >> 4));
	e->b.y = e->owner->b.y + Mul(PX(32), Sin(e->count >> 4));
}

static void FlameStart(ENEMY *e)
{
	ENEMY	*m;
	int		i;

	e->b.state = H_FIRE;
	AnimStart(&e->b.a, EnemySet(E_HEAD), H_FIRE);
	e->b.flags = (e->b.flags & ~F_NEW) | F_NOGRAVITY | (e->owner->b.flags & F_LEFT);
	e->b.health = 1;
	Place(e);
	if (e->way == 2) return;
	for (i = 0; i < 3; i++)
	{
		m = e->member[i] = EnemyAdd(E_HEAD, e->b.x, e->b.y, 2, ITEM_STAR);
		if (!m) continue;
		m->order = ORDER_HIDE;
		m->member[3] = e;
		m->count = (i + 1) * 0x400;
		m->owner = e->owner;
		m->which = i;
	}
}

/* the next of the three becomes the leader */
static void NewLeader(ENEMY *e)
{
	ENEMY	*m = 0;
	int		i, k;

	e->owner->member[0] = 0;
	for (i = 0; i < 3 && !m; i++) m = e->member[i];
	if (!m) return;
	i--;
	e->owner->member[0] = m;
	for (k = 0; k < 3; k++) m->member[k] = e->member[k];
	m->way = 1;
	m->member[i] = 0;
	for (k = i + 1; k < 3; k++) if (e->member[k]) e->member[k]->member[3] = m;
}

static void Flame(ENEMY *e)
{
	ENEMY	*big = e->owner;
	int		i;

	if (e->b.flags & F_NEW) FlameStart(e);
	if (big->b.state == H_HIDDEN && e->order < ORDER_DEAD && Abs(e->b.x - g_view_x - PX(160)) >= PX(256)) return;
	if (e->order == ORDER_HIDE) return;
	if (e->order == ORDER_FLY)
	{
		Bites(e, 1);
		if (HeroHitsEnemy(e) && e->way == 1) Sound(SND_FLAME_HIT);
	}
	if (big->b.state != H_HIDDEN) Place(e);
	if (e->way == 1 && e->order != ORDER_DEAD)
		for (i = 0; i < 3; i++) if (e->member[i]) e->member[i]->order = e->order;
	if (e->b.flags & F_HURT) e->order = ORDER_DEAD;
	if (e->order >= ORDER_DEAD)
	{
		e->kind = 0;
		big->hop = 25;
		big->mode |= M_BACK_OFF;
		if (e->way == 1) NewLeader(e);
		else e->member[3]->member[e->which] = 0;
		return;
	}
	e->count = (e->count + 24) & 0xfff;
	e->show = big->show;
	e->fade = 1;
	if (e->order == ORDER_COME && (big->b.a.flags & 3)) e->fade = big->b.a.flags & 3;
	AnimTick(&e->b.a);
}

void HeadTick(ENEMY *e)
{
	if (e->way) Flame(e); else BigHead(e);
}

void HeadDraw(ENEMY *e)
{
	SPRITES	*s = e->b.a.spr;
	ANIM	a;
	int		x = (e->b.x >> 16) - g_cam_x, y = (e->b.y >> 16) - g_cam_y, left = (e->b.flags & F_LEFT) != 0;

	g_clut8 = s->clut[8];							/* some pictures have more colours */
	if (e->way) SpriteDraw(&e->b.a, x, y, left, s->clut[5], e->fade);
	else if (e->b.state == H_CUT)
	{
		SpriteDraw(&e->half, x, y, left, s->clut[7], e->fade);
		AnimStart(&a, s, H_CUT_PART);				/* only its first picture: 98 */
		a.frame = 98;
		SpriteDraw(&a, x + e->count / 3, y + e->next / 3, left, s->clut[0], e->fade);
	}
	else if (e->b.state == H_HURT) SpriteFree(&e->b.a, x, y, left, ONE, ONE, -e->count, s->clut[0], 0);
	else SpriteDraw(&e->b.a, x, y, left, s->clut[0], e->fade);
	g_clut8 = 0;
}
