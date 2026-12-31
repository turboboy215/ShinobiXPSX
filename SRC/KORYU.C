/*
	KORYU.C - Koryu, the boss of stage 1-2, enemy 6. The original's routine is at 0x0606A2A4.

	First he breaks a stone on his head. The hero can not move meanwhile. Then he fights with
	a chain, with his feet, and he breathes fire. While the hero is near he goes through his
	five attacks in a fixed order. After most hits he strikes back at once. In the end he goes
	up in his own fire.

	The original loads three sets of pictures for him one after another. Here they are all in
	video memory together.
*/
#include "GAME.H"

#define PX(n)		((n) << 16)

/* b.state, also the animation */
enum
{
	K_STANDS, K_STEPS, K_WALKS, K_CHARGES, K_LEAPS, K_CHAIN, K_KICKS, K_FIRE, K_SHOWS, K_HURT, K_BURNS,
	K_STONE, K_FLAMES, K_BLOOD, K_BURNS2, K_FLAMES2, K_FIRE2
};
/* e->plan is one of these too, or 0. e->next = the last plan that was picked, which = how far he is in the five */

#define G_IMAGES	1				/* he leaves images behind: UKYOU.C */

/* e->repeats = how often this animation still comes, timer = ticks until he begins,
   hop = how many ticks he rises in his leap, told = how red he is, count = ticks of the charge,
   slash = what hit him */

static int		quick;				/* every second time the fire is quick */
static int		fire_out;			/* the flames go out */
static int		red;				/* his colours now: how much red is added */
static u_short	usual[256], now[256], blood[16];
static int		have_colours;

static u_char	health[3] = { 30, 35, 40 };

static int Abs(int n) { return n < 0 ? -n : n; }

/* ---- colours --------------------------------------------------------------------------------------- */

/* n: 8 = one of 31 */
static void Redder(int n)
{
	RECT	r;
	int		i, c;

	n >>= 3;
	if (n == red) return;
	red = n;
	for (i = 1; i < 256; i++)
	{
		c = (usual[i] & 31) + n;
		now[i] = usual[i] ? (usual[i] & ~31) | (c > 31 ? 31 : c) : 0;
	}
	setRECT(&r, 0, EnemySet(E_KORYU)->clut[0] >> 6, 256, 1);
	LoadImage(&r, (u_long *)now);
}

static void KeepColours(SPRITES *s)
{
	RECT	r;
	int		i, k, v, c;

	if (!have_colours)
	{
		setRECT(&r, 0, s->clut[0] >> 6, 256, 1);
		StoreImage(&r, (u_long *)usual);
		ColoursGet(s->clut[1], blood);
		DrawSync(0);
		for (i = 1; i < 16; i++)					/* the fire's colours, but red */
		{
			for (k = c = 0; k < 15; k += 5)
			{
				v = (blood[i] >> k & 31) + (k ? -6 : 16);
				c |= (v < 0 ? 0 : v > 31 ? 31 : v) << k;
			}
			blood[i] = c | 0x8000;
		}
		ColoursPut(s->clut[2], blood);
		have_colours = 1;
		red = 0;
	}
	Redder(0);
}

/* the stage begins, the first time or again */
void KoryuStart(void)
{
	if (g_stage->number != STAGE_1_2) { have_colours = 0; return; }
	g_hero.signs |= SIGN_FROZEN;
}

/* ---- what he can do ----------------------------------------------------------------------------------- */

static int Forward(ENEMY *e, int speed)
{
	return e->b.flags & F_LEFT ? -speed : speed;
}

static void Face(ENEMY *e)
{
	e->b.flags &= ~F_LEFT;
	if (g_hero.x < e->b.x) e->b.flags |= F_LEFT;
}

static int Far(ENEMY *e) { return Abs(e->b.x - g_hero.x); }

static void Begin(ENEMY *e, int state, int repeats)
{
	e->b.state = e->plan = e->next = state;
	e->repeats = repeats;
}

/* he breathes fire. Every second time it is the quick one */
static int NextFire(void)
{
	quick = !quick;
	fire_out = 0;
	return quick ? K_FIRE2 : K_FIRE;
}

/* he stands, and has nothing to do */
static void Think(ENEMY *e)
{
	static u_char next[5] = { K_CHARGES, K_FIRE, K_CHAIN, K_FIRE, K_LEAPS };

	if (!e->timer)
	{
		e->timer = 8;
		if (e->plan != K_SHOWS)
		{
			if (Far(e) < PX(96))
			{
				e->plan = next[e->which] == K_FIRE ? NextFire() : next[e->which];
				if (++e->which == 5) e->which = 0;
			}
			else
			{
				e->timer = 1;
				e->plan = Far(e) >= PX(192) ? K_LEAPS : e->next == K_WALKS ? K_STEPS : K_WALKS;
			}
			e->next = e->plan;
		}
	}
	if (e->timer && --e->timer) return;

	e->repeats = 0;
	switch (e->plan)
	{
	case K_STEPS:	e->repeats = 2; break;
	case K_CHARGES:	e->repeats = 5; break;
	case K_CHAIN:	e->repeats = 2; break;
	case K_KICKS:	e->repeats = 1; break;
	case K_FIRE:
	case K_FIRE2:	e->count = e->told = 0; break;
	case K_LEAPS:
		e->hop = ((Far(e) >> 16) + 80) / 8 - 6;
		e->b.state = e->hop < 6 ? K_CHAIN : K_LEAPS;
		e->repeats = e->hop < 6 ? 2 : 1;
		return;
	}
	e->b.state = e->plan;
}

static void Breathes(ENEMY *e, int forward, int up, int burns)
{
	STAR *s = (STAR *)StarThrow(STAR_BREATH, e->b.x + Forward(e, PX(forward)), e->b.y - PX(up), 0, 0);

	fire_out = 0;
	if (!s) return;
	s->fire = burns;							/* out of himself: it hurts nobody */
	s->b.flags = (s->b.flags & ~F_LEFT) | (e->b.flags & F_LEFT);
}

/* what the signs in his animations mean, and how he moves */
static void Act(ENEMY *e)
{
	BODY	*b = &e->b, *stone;
	ANIM	*a = &b->a;
	int		sign = a->flags & 3;

	if (b->state == K_STEPS || b->state == K_WALKS || b->state == K_KICKS) b->flags |= F_ATTACK;
	else b->flags &= ~F_ATTACK;

	switch (b->state)
	{
	case K_BURNS:
	case K_BURNS2:
		if (sign != 1) break;
		if (b->state == K_BURNS) Breathes(e, -16, 68, 1);
		a->flags &= ~1;
		break;
	case K_KICKS:
		if (a->flags & 1) Redder(e->told++ * 16);
		if (a->flags & 2) Redder(e->told-- * 16);
		break;
	case K_SHOWS:
		if (a->flags & 2)
		{
			stone = StarThrow(STAR_STONE, b->x + Forward(e, PX(26)), b->y - PX(76), 0, 0);
			if (stone) stone->flags = (stone->flags & ~F_LEFT) | (b->flags & F_LEFT);
			a->flags &= ~2;
		}
		a->flags &= ~1;							/* here the original loads the next pictures */
		if (a->step == 35 && !StarsOf(STAR_STONE)) a->step = 36;		/* it lies there broken */
		break;
	case K_WALKS:
		if (Far(e) < PX(96)) b->state = a->step = 0;
		break;
	}
	switch (b->state)
	{
	case K_HURT:
		b->vx = !(b->flags & F_AIR) && (a->flags & 1) ? Forward(e, -0x9980) : 0;
		break;
	case K_WALKS:
		b->vx = Forward(e, b->health < 10 ? 0x1cc80 : 0x13300);
		break;
	case K_LEAPS:
		b->vx = Forward(e, 0x77ec0);
		if ((a->step == 2 || a->step == 3) && b->air < e->hop) b->vy = 0x30000;
		if (b->flags & F_AIR) break;
		if (a->step == 6) a->step = 7;
		b->vx = 0;
		break;
	case K_CHARGES:
		e->mode |= G_IMAGES;
		b->vx = Forward(e, 0x30000);
		if (!(e->told & 15)) Sound(SND_KORYU_RUNS);
		e->told++;
		break;
	case K_FIRE:
	case K_FIRE2:
		if (sign == 2) Redder(e->told++ * 16);
		if (sign == 1)
		{
			Breathes(e, 38, 38, 0);
			a->flags &= ~1;
		}
		if ((a->flags & 3) == 3) Redder(e->told-- * 16);
		break;
	case K_STANDS:
		b->vx = 0;
		a->step = 0;
		e->repeats = 0;
		if (Abs(b->y - g_hero.y) > PX(80) && Far(e) < PX(100)) b->state = K_KICKS;
		break;
	}
}

/* the hit is over */
static void AfterHit(ENEMY *e)
{
	BODY *b = &e->b;

	if (b->health <= 0)
	{
		Sound(SND_KORYU_DIES);
		Begin(e, e->slash >= 0 && e->slash <= 3 ? K_BURNS2 : K_BURNS, 1);
		if (b->state == K_BURNS2)
		{
			e->told = 0;
			AnimStart(&e->half, b->a.spr, K_BLOOD);
		}
		g_hero.signs |= SIGN_FROZEN;
		return;
	}
	b->flags &= ~F_HURT;
	switch (e->plan)
	{
	case K_STEPS:
	case K_LEAPS:
		Begin(e, NextFire(), 1);
		e->count = e->told = 0;
		break;
	case K_KICKS:	e->repeats = 0; break;
	case K_FIRE:
	case K_FIRE2:	Begin(e, K_CHARGES, 2); break;
	default:		Begin(e, K_KICKS, 1); break;
	}
}

/* an animation is over. 1 = and so is he */
static int Ended(ENEMY *e)
{
	BODY *b = &e->b;

	b->vx = 0;
	e->told = 0;
	if (b->state == K_SHOWS) g_hero.signs &= ~SIGN_FROZEN;
	if (b->state == K_CHARGES && Far(e) < PX(32)) b->state = K_STANDS;
	if (b->state == K_BURNS || b->state == K_BURNS2)
	{
		g_clear = 2;
		e->kind = 0;
		return 1;
	}
	if (b->state != K_STANDS && e->repeats > 0) e->repeats--;
	e->count = 0;
	if (b->state == K_HURT) AfterHit(e);
	else
	{
		b->flags &= ~F_HURT;
		if (e->plan == K_WALKS)
		{
			if (Far(e) < PX(96)) e->repeats = 0;
			else if (Far(e) >= PX(200)) { e->timer = 1; Begin(e, K_WALKS, 1); }
			else if (e->next == K_WALKS) Begin(e, K_STEPS, 2);
			else Begin(e, K_WALKS, 1);
		}
	}
	if (b->state == K_CHAIN && Far(e) > PX(192)) { e->timer = 1; Begin(e, K_WALKS, 1); }
	b->a.ended = b->a.step = 0;
	if (e->repeats) Face(e);
	else
	{
		fire_out = 1;
		Begin(e, K_STANDS, 0);
	}
	return 0;
}

static void Start(ENEMY *e)
{
	BODY *b = &e->b;

	b->state = e->plan = e->next = K_SHOWS;
	AnimStart(&b->a, EnemySet(E_KORYU), K_SHOWS);
	b->old_state = K_SHOWS;
	b->flags &= ~F_NEW;
	b->health = health[g_level];
	e->hop = e->slash = -1;
	quick = 0;
	ImagesEnd();
	KeepColours(b->a.spr);
}

void KoryuTick(ENEMY *e)
{
	BODY *b = &e->b;

	if (b->flags & F_NEW) Start(e);
	g_boss_full = health[g_level];
	g_boss = b->health > 0 ? b->health : 0;

	if (!(g_hero.flags & F_HURT) && EnemyTouch(e, b->state == K_LEAPS ? 2 : 1, 1) == 1) Sound(SND_HERO_HIT);
	if (!(b->flags & F_HURT))
	{
		e->slash = -1;
		if (HeroHitsEnemy(e) == 2) e->slash = HeroSlash();
	}
	if (b->state == K_STANDS || b->state == K_WALKS || b->state == K_SHOWS) Face(e);
	if (b->state != K_HURT && b->state != K_BURNS && b->state != K_BURNS2 && (b->flags & F_HURT))
	{
		fire_out = 1;
		Redder(0);
		b->state = K_HURT;
		if (b->health > 0) Sound(SND_STAFF_HURT);
	}
	if (!(b->flags & F_AIR) && b->state == K_STANDS && !e->repeats) Think(e);
	Act(e);
	if (b->a.ended && Ended(e)) return;

	BodyMove(b);
	if (b->x > PX(g_stage->width)) b->x = PX(g_stage->width - 1);
	if (b->x < g_left_limit) b->x = g_left_limit + PX(1);
	BodyGround(b, 3, 10);
	EnemyNewState(e);
	e->show = 1;

	ImagesTick(e);
	e->mode &= ~G_IMAGES;
	if (b->state == K_BURNS2 && b->a.step < 4) AnimTick(&e->half);
	AnimTick(&b->a);
}

/* ---- his fire, and the stone ------------------------------------------------------------------------------ */
/* s->over = its age */

void BreathTick(STAR *s)
{
	HERO	*h = &g_hero;
	BODY	*b = &s->b;

	if (b->flags & F_NEW)
	{
		AnimStart(&b->a, EnemySet(E_KORYU), !s->fire && quick ? K_FLAMES2 : K_FLAMES);
		b->flags &= ~F_NEW;
	}
	if (fire_out) s->used = 0;
	if (!(h->flags & F_HURT) && !s->fire && !HitTest(h, BOX_WEAPON, b, BOX_WEAPON) && StarTouchesHero(s, 1) >= 0)
	{
		Effect(FX_HIT, g_hit_x, g_hit_y, 0, 0);
		WeaponHurts(2, g_hit_x, 0);
	}
	s->over++;
	if (!s->used) return;
	AnimTick(&b->a);
	if (b->a.ended)
	{
		s->used = 0;
		fire_out = 1;
	}
}

void StoneTick(STAR *s)
{
	BODY *b = &s->b;

	if (b->flags & F_NEW)
	{
		AnimStart(&b->a, EnemySet(E_KORYU), K_STONE);
		b->flags &= ~F_NEW;
	}
	if (b->a.step < 8)
	{
		if (StageKind(b->x, b->y) != 15) b->a.step = 8;		/* it breaks */
		b->y += s->over * 0x2000 - 0x18000;
		b->x -= 0x8000;
	}
	s->over++;
	AnimTick(&b->a);
	if (b->a.ended) s->used = 0;
}

/* ---- drawing ------------------------------------------------------------------------------------------------ */

/* The original shows the flames in four sizes, one after another. Here the smallest is always there,
   and around it the others, half see-through */
void BreathDraw(STAR *s, int x, int y)
{
	static short	size[4] = { 0, ONE * 5 / 4, ONE * 3 / 2, ONE * 2 };
	int				left = (s->b.flags & F_LEFT) != 0, angle = s->fire ? (left ? 32 : -32) : 0, n = s->over & 3;

	if (!s->b.a.spr) return;
	g_z = Z_NEAR;
	if (n) SpriteFree(&s->b.a, x + (n == 2 ? -3 : 0), y + (n == 1 ? -3 : n == 3 ? 3 : 0), left, size[n], size[n], angle & 255, s->b.a.spr->clut[1], n == 3 ? 3 : 1);
	SpriteFree(&s->b.a, x + 3, y, left, ONE, ONE, angle & 255, s->b.a.spr->clut[1], 0);
	g_z = Z_SPRITES;
}

/* the original shows it on every second tick */
void StoneDraw(STAR *s, int x, int y)
{
	if (s->b.a.spr) SpriteDraw(&s->b.a, x, y, (s->b.flags & F_LEFT) != 0, s->b.a.spr->clut[0], s->b.a.flags & 3);
}

void KoryuDraw(ENEMY *e)
{
	BODY	*b = &e->b;
	SPRITES	*s = b->a.spr;
	int		x = (b->x >> 16) - g_cam_x, y = (b->y >> 16) - g_cam_y, left = (b->flags & F_LEFT) != 0;

	ImagesDraw(e);
	SpriteDraw(&b->a, x, y, left, s->clut[0], 0);
	if (b->state == K_BURNS2 && b->a.step < 4)
	{
		g_z = Z_NEAR;
		SpriteDraw(&e->half, x, y, left, s->clut[2], 0);
		g_z = Z_SPRITES;
	}
}
