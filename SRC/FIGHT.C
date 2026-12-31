/*
	FIGHT.C - hit areas, shurikens, and the sparks when something is hit.

	Every picture of the hero and the enemies has a few hit areas (BOX). A sword
	only hurts when the BOX_WEAPON of one picture touches the BOX_BODY of another.
	The areas are the original's own.
*/
#include "GAME.H"

int g_hit_x, g_hit_y;

/* ---- the original's random numbers ----------------------------------- */
static u_long	seed;

void RandStart(int n)
{
	seed = n;
}

u_long Rand(void)
{
	seed = seed * 5 + 0x3573;
	return seed;
}

/* ---- hit areas ------------------------------------------------------- */

/* where a hit area is in the stage */
static void PlaceBox(BODY *b, BOX *k, int *r)
{
	if (b->flags & F_LEFT)
	{
		r[0] = b->x - (k->x1 << 16);
		r[2] = b->x - (k->x0 << 16);
	}
	else
	{
		r[0] = b->x + (k->x0 << 16);
		r[2] = b->x + (k->x1 << 16);
	}
	r[1] = b->y + (k->y0 << 16);
	r[3] = b->y + (k->y1 << 16);
}

int AreasTouch(int *a, int *b)
{
	return (a[0] - b[2] < 0) != (a[2] - b[0] < 0) && (a[1] - b[3] < 0) != (a[3] - b[1] < 0);
}

int HitTest(BODY *a, int kind_a, BODY *b, int kind_b)
{
	BOX		*p, *q, *first;
	int		n, m, count, ra[4], rb[4], low, high;

	if (a->a.frame < 0 || b->a.frame < 0) return 0;
	low = a->x - b->x;
	high = a->y - b->y;
	if (low > 512 << 16 || low < -(512 << 16) || high > 512 << 16 || high < -(512 << 16)) return 0;

	p = BOXES(a->a.spr, a->a.frame);
	first = BOXES(b->a.spr, b->a.frame);
	count = FRAMES(b->a.spr)[b->a.frame].boxes;
	for (n = FRAMES(a->a.spr)[a->a.frame].boxes; n > 0; n--, p++)
	{
		if (p->kind != kind_a) continue;
		PlaceBox(a, p, ra);
		for (m = count, q = first; m > 0; m--, q++)
		{
			if (q->kind != kind_b) continue;
			PlaceBox(b, q, rb);
			if (!AreasTouch(ra, rb)) continue;
			/* the middle of the part they share */
			low = ra[0] > rb[0] ? ra[0] : rb[0];
			high = ra[2] < rb[2] ? ra[2] : rb[2];
			g_hit_x = low + (high - low) / 2;
			low = ra[1] > rb[1] ? ra[1] : rb[1];
			high = ra[3] < rb[3] ? ra[3] : rb[3];
			g_hit_y = low + (high - low) / 2;
			return 1;
		}
	}
	return 0;
}

/* ---- angles: 256 = once around, 0 = right, 64 = up -------------------- */

/* 65536 * sin, for a quarter of the circle */
static u_long sines[65] =
{
	0, 1608, 3215, 4821, 6423, 8022, 9616, 11204, 12785, 14359,
	15923, 17479, 19024, 20557, 22078, 23586, 25079, 26557, 28020, 29465,
	30893, 32302, 33692, 35061, 36409, 37736, 39039, 40319, 41575, 42806,
	44011, 45189, 46340, 47464, 48558, 49624, 50660, 51665, 52639, 53581,
	54491, 55368, 56212, 57022, 57797, 58538, 59243, 59913, 60547, 61144,
	61705, 62228, 62714, 63162, 63571, 63943, 64276, 64571, 64826, 65043,
	65220, 65358, 65457, 65516, 65536
};

int Sin(int angle)
{
	angle &= 255;
	if (angle >= 192) return -(int)sines[256 - angle];
	if (angle > 128) return -(int)sines[angle - 128];
	if (angle > 64) return sines[128 - angle];
	return sines[angle];
}

/* a * b / 65536, rounded down. a is positive */
static int FixMul(int a, int b)
{
	u_long n = b < 0 ? -b : b, low;

	if (n == 65536) return b < 0 ? -a : a;
	low = (a & 0xffff) * n;
	if (b < 0) return -(int)((a >> 16) * n + (low >> 16) + ((low & 0xffff) != 0));
	return (a >> 16) * n + (low >> 16);
}

int Mul(int a, int b)
{
	return a < 0 ? FixMul(-a, -b) : FixMul(a, b);
}

/* dx, dy in pixels, y down. The original only knows 64 directions */
int AimAt(int dx, int dy)
{
	/* 65536 * how steep each half step up to 45 degrees is, the way the original rounds */
	static u_short	half[8] = { 3227, 9745, 16458, 23513, 31088, 39410, 48787, 59660 };
	int				a = dx < 0 ? -dx : dx, b = dy < 0 ? -dy : dy, low, high, i;

	if (!a && !b) return 224;
	low = a < b ? a : b;
	high = a < b ? b : a;
	for (i = 0; i < 8; i++) if (low * 65536 < high * half[i]) break;
	i *= 4;
	if (a < b) i = 64 - i;
	if (dx < 0) i = 128 - i;
	return (dy > 0 ? 256 - i : i) & 255;
}

/* ---- shurikens ------------------------------------------------------- */
#define NUM_STARS	64
#define STAR_TURNS	0x1000			/* spins after it was hit back */
#define STAR_FOE	0x2000			/* hurts the hero, not the enemies */
#define STAR_FADES	0x4000			/* hit a wall */

static STAR	star[NUM_STARS];

BODY *StarThrow(int kind, int x, int y, int angle, int speed)
{
	STAR	*s;
	int		i;

	for (i = 0, s = star; i < NUM_STARS; i++, s++) if (!s->used) break;
	if (i == NUM_STARS) return 0;
	bzero((u_char *)s, sizeof(*s));
	s->used = 1;
	s->kind = kind;
	s->angle = angle & 255;
	s->b.x = x;
	s->b.y = y;
	s->b.vx = Mul(speed, Sin(angle + 64));
	s->b.vy = Mul(speed, Sin(angle));
	s->b.flags = F_NEW | (kind != STAR_HERO ? STAR_FOE : 0);
	s->b.a.frame = -1;
	s->fire = kind == STAR_HERO && MagicSword();
	return &s->b;
}

int StarsOf(int kind)
{
	int i, n = 0;

	for (i = 0; i < NUM_STARS; i++) n += star[i].used && star[i].kind == kind;
	return n;
}

/* which animation is this one showing? -1 = it is not there any more, or something else */
int StarAnim(BODY *b, int kind)
{
	STAR *s = (STAR *)b;

	return s && s->used && s->kind == kind ? s->b.a.anim : -1;
}

void StarsGone(int kind)
{
	int i;

	for (i = 0; i < NUM_STARS; i++) if (star[i].kind == kind) star[i].used = 0;
}

void StarGone(BODY *b) { ((STAR *)b)->used = 0; }

/* is one of the hero's shurikens inside this area? */
int StarAhead(int x1, int y1, int x2, int y2)
{
	STAR	*s;
	int		i;

	if (x1 > x2) { i = x1; x1 = x2; x2 = i; }
	for (i = 0, s = star; i < NUM_STARS; i++, s++)
		if (s->used && !(s->b.flags & (STAR_FOE | STAR_FADES)) &&
			s->b.x > x1 && s->b.x < x2 && s->b.y > y1 && s->b.y < y2) return 1;
	return 0;
}

static void StarFades(STAR *s)
{
	s->fade = 0;
	s->b.flags |= STAR_FADES;
	s->b.vx = -(s->b.vx / 2);
	s->b.vy = -(s->b.vy / 2);
}

/* what of this one does the shuriken touch? A BOX_ kind, or -1 */
static int Touches(BODY *who, STAR *s, int shielded)
{
	if (HitTest(who, BOX_WEAPON, &s->b, BOX_WEAPON)) return BOX_WEAPON;
	if (!shielded) if (HitTest(who, BOX_WEAK, &s->b, BOX_WEAPON)) return BOX_WEAK;
	if (HitTest(who, BOX_GUARD, &s->b, BOX_WEAPON)) return BOX_GUARD;
	if (!shielded) if (HitTest(who, BOX_BODY, &s->b, BOX_WEAPON)) return BOX_BODY;
	return -1;
}

/* is it impossible to hurt the hero now? */
static int Shielded(HERO *h)
{
	return (h->flags & F_HURT) || h->safe || (h->signs & (SIGN_AUTO | SIGN_FROZEN));
}

/* HeroHurt for what flies around. When it takes the last of his shield he turns to it as well */
void WeaponHurts(int damage, int from_x, int small)
{
	HERO	*h = &g_hero;
	int		shield = MagicShield();

	HeroHurt(damage, from_x, small);
	if (!shield || MagicShield()) return;
	h->flags &= ~F_LEFT;
	if (h->x > from_x) h->flags |= F_LEFT;
}

int StarTouchesHero(STAR *s, int body)
{
	HERO *h = &g_hero;

	if (Shielded(h)) return -1;
	if (!body && HitTest(h, BOX_WEAPON, &s->b, BOX_WEAPON)) return BOX_WEAPON;
	if (!body && HitTest(h, BOX_GUARD, &s->b, BOX_WEAPON)) return BOX_GUARD;
	return HitTest(h, BOX_BODY, &s->b, body == 2 ? BOX_BODY : BOX_WEAPON) ? BOX_BODY : -1;
}

int StarMeetsHero(STAR *s)
{
	return Touches(&g_hero, s, Shielded(&g_hero));
}

/* the enemies' shurikens bounce off a solid object */
int StarsStop(BODY *b)
{
	STAR	*s;
	int		i, n = 0;

	for (i = 0, s = star; i < NUM_STARS; i++, s++)
		if (s->used && (s->b.flags & (STAR_FOE | STAR_FADES)) == STAR_FOE && HitTest(b, BOX_BODY, &s->b, BOX_WEAPON))
		{
			StarFades(s);
			n++;
		}
	return n;
}

/* the Hannya's fire and horns, and explosions. Returns 1 if it touched something */
static int WeaponHits(STAR *s, int damage)
{
	HERO *h = &g_hero;

	if (s->kind == STAR_HORN && (StageTouch(s->b.x, s->b.y) & 15) == 15) return 1;
	if (Shielded(h) || HitTest(h, BOX_WEAPON, &s->b, BOX_WEAPON)) return 0;
	if (!HitTest(h, BOX_BODY, &s->b, BOX_WEAPON)) return 0;
	if (s->kind != STAR_BOMB) Effect(FX_HIT, g_hit_x, g_hit_y, 0, 0);
	WeaponHurts(damage, g_hit_x, 0);
	return 1;
}

static void StarHits(STAR *s)
{
	BODY	*who = 0;
	ENEMY	*e;
	int		what = -1, i, dx, dy;

	if (s->b.flags & STAR_FADES) return;
	if (s->kind == STAR_BOMB)						/* goes through everything */
	{
		WeaponHits(s, 2);
		return;
	}
	if ((StageTouch(s->b.x, s->b.y) & 15) == 15)
	{
		if (s->kind == STAR_BLADE) s->used = 0;
		else StarFades(s);
		return;
	}

	if (s->b.flags & STAR_FOE)
	{
		who = &g_hero;
		what = Touches(who, s, Shielded(who));
	}
	else
	{
		for (i = 0, e = g_enemy; i < NUM_ENEMIES && what < 0; i++, e++)
		{
			if (!e->kind || (e->b.flags & F_HURT)) continue;
			if (e->kind == E_KAZUMA && KazumaThin(e) > 3) continue;		/* he is not there now */
			dx = e->b.x - s->b.x;
			dy = e->b.y - s->b.y;
			if (dx >= 160 << 16 || dx <= -(160 << 16) || dy >= (e->kind == E_ROBOT ? 240 : 112) << 16 || dy <= -(112 << 16)) continue;
			who = &e->b;
			what = Touches(who, s, 0);
			if (what == BOX_BODY && (e->kind == E_MUTANT || e->kind == E_DANCER || e->kind == E_ROBOT)) what = BOX_GUARD;	/* his skin is too hard */
			if (what == BOX_BODY && (e->kind == E_CAPSULE || (e->kind == E_KAZUMA && KazumaThin(e)))) { StarFades(s); return; }
		}
		if (what < 0 && (i = ObjectStops(&s->b)))
		{
			if (i == 1) { StarFades(s); return; }
			Effect(FX_CLANK, g_hit_x, g_hit_y, 0, 0);
			Sound(SND_CLANK);
			s->used = 0;
			return;
		}
		if (what < 0 && StatueHit(&s->b, 1 + s->fire)) { s->used = 0; return; }
	}
	if (what < 0) return;

	if (what == BOX_WEAPON)
	{
		Effect(FX_CLANK, g_hit_x, g_hit_y, (who->flags & F_LEFT) != 0, 0);
		Sound(SND_CLANK);
		if (who->flags & F_ATTACK)					/* back to where it came from */
		{
			s->b.flags ^= STAR_FOE | F_LEFT;
			s->b.flags |= STAR_TURNS;
			s->b.vx = -s->b.vx;
			s->b.vy = -s->b.vy;
			s->angle = (s->angle + 128) & 255;
		}
		else s->used = 0;
	}
	else if (what == BOX_GUARD)
	{
		Effect(FX_CLANK, g_hit_x, g_hit_y, (who->flags & F_LEFT) != 0, 0);
		Sound(SND_CLANK);
		if (who == &g_hero) g_hero.signs |= SIGN_GUARDED;
		if (s->kind == STAR_BLADE) s->used = 0;
		else StarFades(s);
	}
	else
	{
		Effect(FX_HIT, g_hit_x, g_hit_y, 0, 0);
		s->used = 0;
		if (who == &g_hero) WeaponHurts(1 + s->fire, g_hit_x, s->kind != STAR_BLADE && s->kind != STAR_EDGE);
		else
		{
			Sound(SND_HIT);
			who->flags |= F_HURT;
			who->health -= 1 + s->fire;
		}
	}
}

void StarsRise(int speed)
{
	int i;

	for (i = 0; i < NUM_STARS; i++) if (star[i].used && star[i].kind != STAR_GRENADE) star[i].b.y -= speed;
}

void StarsWind(int speed)
{
	int i;

	for (i = 0; i < NUM_STARS; i++) if (star[i].used && star[i].kind == STAR_ENEMY) star[i].b.x += speed;
}

void StarsEnd(void)
{
	int i;

	for (i = 0; i < NUM_STARS; i++) if (star[i].kind == STAR_FIRE || star[i].kind == STAR_HORN) star[i].over = 1;
}

static void FireTick(STAR *s)
{
	if (s->b.a.flags & 4) WeaponHits(s, 1);			/* only once it is high enough */
	if (s->b.a.ended || s->over) s->used = 0;
	if (s->used) AnimTick(&s->b.a);
}

static void HornTick(STAR *s)
{
	int x, y;

	s->angle = (s->angle + (s->b.flags & F_LEFT ? 12 : -12)) & 255;
	s->b.x += s->b.vx;
	s->b.y -= s->b.vy;
	x = s->b.x - g_view_x;
	y = s->b.y - g_view_y;
	if (x < -(128 << 16) || x > 448 << 16 || y < -(128 << 16) || y > 448 << 16) { s->used = 0; return; }
	if (WeaponHits(s, 1) || s->over)
	{
		s->used = 0;
		StarThrow(STAR_BOMB, s->b.x, s->b.y, 0, 0);
	}
	else AnimTick(&s->b.a);
}

/* nothing stops this weapon, and there is no guard against it */
void WeaponTouches(BODY *b, int damage)
{
	HERO *h = &g_hero;

	if (HitTest(h, BOX_WEAPON, b, BOX_WEAPON))
	{
		Effect(FX_CLANK, g_hit_x, g_hit_y, (h->flags & F_LEFT) != 0, 0);
		Sound(SND_CLANK);
	}
	else if (!Shielded(h) && (HitTest(h, BOX_WEAK, b, BOX_WEAPON) || HitTest(h, BOX_BODY, b, BOX_WEAPON)))
	{
		Effect(FX_HIT, g_hit_x, g_hit_y, 0, 0);
		WeaponHurts(damage, g_hit_x, 0);
	}
}

/* the flame of a flying head. It stands still, and burns until the head goes on */
static void FlameTick(STAR *s)
{
	WeaponTouches(&s->b, 1);
	if (s->b.a.ended && s->b.a.anim == H_FLAME_OUT) s->used = 0;
	else AnimTick(&s->b.a);
}

/* ---- the soldiers' missiles ---- */

static void MissileTick(STAR *s)
{
	static signed char	place[5][2] = { { 0, -16 }, { -18, -18 }, { 18, -18 }, { -18, 16 }, { 18, 16 } };
	HERO	*h = &g_hero;
	BODY	*b;
	int		what, i, x, y, burst = 0;

	if (s->kind == STAR_MISSILE)
	{
		s->b.x += s->b.vx;
		s->b.y += s->b.vy;
		burst = (StageTouch(s->b.x, s->b.y) & 15) == 15;
		if (!burst && (what = Touches(h, s, Shielded(h))) >= 0)
		{
			burst = 1;
			if (what == BOX_GUARD) h->signs |= SIGN_GUARDED;
			if (what == BOX_GUARD || what == BOX_WEAPON)
			{
				if (what == BOX_GUARD) Effect(FX_CLANK, g_hit_x, g_hit_y, (h->flags & F_LEFT) != 0, 0);
				Sound(SND_CLANK);
			}
			else
			{
				Effect(FX_HIT, g_hit_x, g_hit_y, 0, 0);
				WeaponHurts(1, g_hit_x, 0);
			}
		}
		if (!burst) burst = GlassStops(&s->b);
	}
	if (burst)
	{
		s->used = 0;
		for (i = 0; i < 5; i++)
		{
			/* the upper three are the ones that hurt. The outer ones come a bit later */
			b = StarThrow(STAR_BLAST, s->b.x + (place[i][0] << 16), s->b.y + (place[i][1] << 16), i < 3, 0);
			if (b) ((STAR *)b)->fade = i ? 8 : 0;
		}
		Sound(SND_FLOOR_BURNS);
		return;
	}
	x = s->b.x - g_view_x;
	y = s->b.y - g_view_y;
	if (x < -(128 << 16) || x > 448 << 16 || y < -(128 << 16) || y > 448 << 16 ||
		(s->kind == STAR_FLASH && s->b.a.ended)) s->used = 0;
	else AnimTick(&s->b.a);
}

/* An explosion gets bigger, and so does its hit area.
   fade = ticks until it begins, over = its age, fire = ticks until it can hurt again */
static void BlastTick(STAR *s)
{
	HERO	*h = &g_hero;
	BOX		*k;
	int		n, size = s->over * 0x380 + 0xa000, a[4], r[4];

	if (s->angle && s->b.a.frame >= 0 && !(h->flags & F_HURT) && !h->safe && !s->fire &&
		FRAMES(s->b.a.spr)[s->b.a.frame].boxes && (k = BOXES(s->b.a.spr, s->b.a.frame))->kind == BOX_WEAPON)
	{
		a[0] = s->b.x + k->x0 * size;
		a[1] = s->b.y + k->y0 * size;
		a[2] = s->b.x + k->x1 * size;
		a[3] = s->b.y + k->y1 * size;
		k = BOXES(h->a.spr, h->a.frame);
		if (h->a.frame >= 0) for (n = FRAMES(h->a.spr)[h->a.frame].boxes; n > 0; n--, k++)
		{
			if (k->kind != BOX_BODY && k->kind != BOX_WEAK) continue;
			PlaceBox(h, k, r);
			if (!AreasTouch(r, a)) continue;
			WeaponHurts(1, h->flags & F_LEFT ? h->x - 1 : h->x, 0);	/* he does not turn around */
			s->fire = 20;
			break;
		}
		GlassBlast(s->b.x, a);
	}
	if (s->b.a.ended) s->used = 0;
	s->over++;
	if (s->fire) s->fire--;
	AnimTick(&s->b.a);
}

/* ---- what comes out of the mutant ---- */

/* the animations of his set */
#define MUTANT_BIT		20
#define MUTANT_SPIT		21
#define MUTANT_SMOKE	22

/* s->over = its age */
static void MutantStar(STAR *s)
{
	static short	across[8] = { -0x100, 0x180, -0x120, 0x130, -0x140, 0x160, -0x1a0, 0x1c0 };
	static u_char	up[8] = { 0xd0, 0xd2, 0xd4, 0xce, 0xca, 0xc5, 0xd3, 0xca };
	/* the spit, in 1/32 pixels a tick */
	static u_char	far[8] = { 190, 176, 164, 165, 166, 178, 160, 180 }, high[8] = { 98, 94, 102, 106, 100, 92, 104, 122 };
	HERO			*h = &g_hero;
	int				first = !s->b.a.spr, turn;

	if (first) AnimStart(&s->b.a, EnemySet(E_MUTANT), s->kind == STAR_BIT ? MUTANT_BIT : s->kind == STAR_SPIT ? MUTANT_SPIT : MUTANT_SMOKE);
	s->b.flags &= ~F_NEW;
	switch (s->kind)
	{
	case STAR_BIT:
		if (first)
		{
			s->b.a.step = s->b.state;
			s->b.vy = -(up[s->angle & 7] << 12) - (Rand() / 7 >> 5 & 15) * 0x1000;
		}
		s->b.vx = across[s->angle & 7] * s->over;
		s->b.vy += 0x5000;
		s->b.x += s->b.vx;
		s->b.y += s->b.vy;
		s->over++;
		if (s->b.y > g_bottom) s->used = 0;
		else if (s->over & 1) AnimTick(&s->b.a);
		break;
	case STAR_MUTANT_SMOKE:
		if (first) s->b.y += 16 << 16;
		s->b.vy += 0x4000;
		s->b.y -= s->b.vy;
		s->over++;
		AnimTick(&s->b.a);
		if (s->b.a.ended) s->used = 0;
		break;
	case STAR_SPIT:									/* first down, then up. A sword stops it, but not a guard */
		if (!Shielded(h) && !HitTest(h, BOX_WEAPON, &s->b, BOX_WEAPON) &&
			(HitTest(h, BOX_WEAK, &s->b, BOX_WEAPON) || HitTest(h, BOX_BODY, &s->b, BOX_WEAPON)))
		{
			Effect(FX_HIT, g_hit_x, g_hit_y, 0, 0);
			WeaponHurts(1, g_hit_x, 0);
		}
		turn = s->over < 94 ? s->over - 36 : 56;
		s->b.vx = Mul(far[s->b.state] << 11, Cos(turn));
		s->b.vy = Mul(high[s->b.state] << 11, Sin(turn));
		if (!StageTouch(s->b.x, s->b.y)) s->b.x += s->b.flags & F_LEFT ? -s->b.vx : s->b.vx;
		s->b.y -= s->b.vy;
		s->over++;
		if (s->b.y < g_stage->top << 16) s->used = 0;
		else AnimTick(&s->b.a);
		break;
	}
}

/* the sickle of enemy 7 gets longer and longer. s->over = how much */
static void SickleStar(STAR *s)
{
	if (s->b.flags & F_NEW)
	{
		AnimStart(&s->b.a, EnemySet(E_SICKLE), 3);
		s->b.flags &= ~F_NEW;
	}
	WeaponTouches(&s->b, 2);
	if (s->b.a.ended) { s->used = 0; return; }
	if (!(s->b.a.flags & 3)) s->over++;
	AnimTick(&s->b.a);
}

/* spit and smoke: on every second tick in front, on the others behind and very thin */
static void MutantStarDraw(STAR *s)
{
	SPRITES	*set = s->b.a.spr;
	int		x = (s->b.x >> 16) - g_cam_x, y = (s->b.y >> 16) - g_cam_y, size = ONE, thin;

	if (!set) return;
	thin = !((s->kind == STAR_SPIT ? g_clock : s->over) & 1);
	g_z = thin && s->kind != STAR_BIT ? Z_BEHIND : Z_NEAR;
	if (s->kind == STAR_BIT) SpriteFree(&s->b.a, x, y, 0, ONE, ONE, s->over * 4 & 255, set->clut[0], 0);
	else
	{
		if (s->kind == STAR_SPIT) size = s->over * 0x40 + 0x280;
		if (size > ONE) size = ONE;
		SpriteFree(&s->b.a, x, y, 0, size, size, 0, set->clut[s->kind == STAR_SPIT ? 1 : 2], thin ? 3 : 0);
	}
	g_z = Z_SPRITES;
}

static void OwnStart(STAR *s)
{
	if (s->kind == STAR_MISSILE) AnimStart(&s->b.a, EnemySet(E_SOLDIER), 11);
	else if (s->kind == STAR_FLASH) AnimStart(&s->b.a, EnemySet(E_SOLDIER), 12);
	else if (s->kind == STAR_BLAST) AnimStart(&s->b.a, EnemySet(E_SOLDIER), 10);
	else if (s->kind == STAR_BLADE) AnimStart(&s->b.a, EnemySet(E_SAKYOU), 9);
	else if (s->kind >= STAR_SMOKE) AnimStart(&s->b.a, EnemySet(E_SAKYOU), 10 + s->kind - STAR_SMOKE);
	else if (s->kind == STAR_FLAME) AnimStart(&s->b.a, EnemySet(E_HEAD), H_FLAME);
	else AnimStart(&s->b.a, EnemySet(E_HANNYA), s->kind == STAR_FIRE ? 9 : 8);
	if (s->kind == STAR_FLAME && s->angle >= 64) s->b.flags |= F_LEFT;
}

void StarsTick(void)
{
	STAR	*s;
	int		i, x, y;

	for (i = 0, s = star; i < NUM_STARS; i++, s++)
	{
		if (!s->used) continue;
		if (s->kind == STAR_SICKLE) { SickleStar(s); continue; }
		if (s->kind == STAR_SOUL) { SoulTick(s); continue; }
		if (s->kind == STAR_FLAMES) { FlamesTick(s); continue; }
		if (s->kind == STAR_GRENADE) { GrenadeTick(s); continue; }
		if (s->kind == STAR_SHOT) { ShotTick(s); continue; }
		if (s->kind == STAR_WAVE) { WaveTick(s); continue; }
		if (s->kind == STAR_BREATH) { BreathTick(s); continue; }
		if (s->kind == STAR_STONE) { StoneTick(s); continue; }
		if (s->kind == STAR_FEATHER) { FeatherTick(s); continue; }
		if (s->kind == STAR_BEAM) { RayTick(s); continue; }
		if (s->kind == STAR_IRON) { IronTick(s); continue; }
		if (s->kind == STAR_CURRENT) { CurrentTick(s); continue; }
		if (s->kind == STAR_ROCK) { RoofRockTick(s); continue; }
		if (s->kind == STAR_BIG_BLAST) { BigBlastTick(s); continue; }
		if (s->kind == STAR_PLUME) { PlumeTick(s); continue; }
		if (s->kind == STAR_DRAGON) { DragonTick(s); continue; }
		if (s->kind == STAR_EDGE)					/* like a shuriken, but it always turns */
		{
			if (s->b.flags & F_NEW) EdgeStart(s);
			s->b.x += s->b.vx;
			s->b.y -= s->b.vy;
			s->angle += 10;
			StarHits(s);
			x = s->b.x - g_view_x;
			y = s->b.y - g_view_y;
			if (x < -(128 << 16) || x > 448 << 16 || y < -(128 << 16) || y > 448 << 16) s->used = 0;
			if ((s->b.flags & STAR_FADES) && ++s->fade >= 16) s->used = 0;
			if (s->used) AnimTick(&s->b.a);
			continue;
		}
		if (s->kind >= STAR_BIT) { MutantStar(s); continue; }
		if (s->kind == STAR_BLAST && s->fade) { s->fade--; continue; }
		if (s->b.flags & F_NEW)
		{
			if (s->kind >= STAR_FIRE) OwnStart(s);
			else AnimStart(&s->b.a, StageSet(SET_EFFECTS), s->fire ? FX_FIRE_STAR : FX_STARS + s->kind);
			if (s->kind == STAR_HORN) s->angle = 0;
			s->b.flags &= ~F_NEW;
			if (s->kind == STAR_BOMB) Sound(SND_EXPLOSION);
		}
		if (s->kind == STAR_FIRE) { FireTick(s); continue; }
		if (s->kind == STAR_HORN) { HornTick(s); continue; }
		if (s->kind == STAR_FLAME) { FlameTick(s); continue; }
		if (s->kind == STAR_BLAST) { BlastTick(s); continue; }
		if (s->kind >= STAR_MISSILE) { MissileTick(s); continue; }
		if (s->kind >= STAR_SMOKE)					/* half as fast as the others */
		{
			if (++s->over & 1) AnimTick(&s->b.a);
			if (s->b.a.ended) s->used = 0;
			continue;
		}
		if (s->kind == STAR_BLADE) StarHits(s);		/* the original does this one the other way around */
		s->b.x += s->b.vx;
		s->b.y -= s->b.vy;
		if (s->kind != STAR_BLADE) StarHits(s);
		x = s->b.x - g_view_x;
		y = s->b.y - g_view_y;
		if (s->kind != STAR_BOMB && (x < -(128 << 16) || x > 448 << 16 || y < -(128 << 16) || y > 448 << 16)) s->used = 0;
		if (s->kind == STAR_BLADE) s->angle = (s->angle + 16) & 255;
		else if (s->b.flags & STAR_TURNS)
		{
			if (s->fire && s->kind == STAR_HERO) { s->fire = 0; s->b.flags |= F_NEW; }	/* hit back: the fire is out */
			else s->angle = (s->angle + 32) & 255;
		}
		if ((s->b.flags & STAR_FADES) && ++s->fade >= 16) s->used = 0;
		if (s->kind == STAR_BOMB && s->b.a.ended) s->used = 0;
		if (s->used) AnimTick(&s->b.a);
	}
	UkyouWeapons();
}

/* ---- effects --------------------------------------------------------- */
#define NUM_EFFECTS	64
typedef struct { int used, x, y, flip, delay, kind; ANIM a; } EFFECT;
static EFFECT	effect[NUM_EFFECTS];

void Effect(int kind, int x, int y, int flip, int delay)
{
	EFFECT	*f;
	int		i;

	for (i = 0, f = effect; i < NUM_EFFECTS; i++, f++) if (!f->used) break;
	if (i == NUM_EFFECTS) return;
	f->used = 1;
	f->kind = kind;
	f->x = x;
	f->y = y;
	f->flip = flip;
	f->delay = delay;
	if (kind == FX_SPARK) f->a.spr = 0; else AnimStart(&f->a, StageSet(SET_EFFECTS), kind);
}

/* an enemy goes up in smoke */
void Burst(int x, int y)
{
	static short	place[4][3] = { { 16, -16, 0 }, { -16, -24, 4 }, { 8, -32, 8 }, { -8, -40, 12 } };
	int				i;

	Sound(SND_BURST);
	for (i = 0; i < 4; i++) Effect(FX_BURST, x + (place[i][0] << 16), y + (place[i][1] << 16), 0, place[i][2]);
}

void EffectsEnd(void)
{
	int i;

	for (i = 0; i < NUM_EFFECTS; i++) effect[i].used = 0;
}

void EffectsTick(void)
{
	EFFECT	*f;
	int		i;

	for (i = 0, f = effect; i < NUM_EFFECTS; i++, f++)
	{
		if (!f->used) continue;
		if (f->delay) { f->delay--; continue; }
		if (!f->a.spr)								/* one of the two sparks of Kazuma's set */
		{
			AnimStart(&f->a, EnemySet(E_KAZUMA), Rand() >> 8 & 1 ? 29 : 30);
			Sound(SND_FLOOR_BURNS);
		}
		AnimTick(&f->a);
		if (f->a.ended) f->used = 0;
	}
}

void FightStart(void)
{
	bzero((u_char *)star, sizeof(star));
	bzero((u_char *)effect, sizeof(effect));
}

void FightDraw(void)
{
	SPRITES	*set = StageSet(SET_EFFECTS);
	EFFECT	*f;
	STAR	*s;
	int		i, n;

	for (i = 0, f = effect; i < NUM_EFFECTS; i++, f++)
		if (f->used && f->kind == FX_SPARK)
		{
			g_z = Z_ITEMS;
			if (f->a.spr) SpriteDraw(&f->a, (f->x >> 16) - g_cam_x, (f->y >> 16) - g_cam_y, 0, f->a.spr->clut[9], g_clock & 1);
			g_z = Z_SPRITES;
		}
		else if (f->used && !f->delay)
			SpriteDraw(&f->a, (f->x >> 16) - g_cam_x, (f->y >> 16) - g_cam_y, f->flip, set->clut[f->kind],
				f->kind == FX_BURST || f->kind == FX_SMOKE || f->kind >= FX_DUST ? f->a.flags & 3 : 0);
	for (i = 0, s = star; i < NUM_STARS; i++, s++)
		if (s->used && s->kind == STAR_SICKLE)
		{
			g_z = Z_NEAR;
			SpriteFree(&s->b.a, (s->b.x >> 16) - g_cam_x, (s->b.y >> 16) - g_cam_y, (s->b.flags & F_LEFT) != 0,
				ONE + s->over * 24, ONE, 0, s->b.a.spr->clut[1], s->b.a.flags & 3);
			g_z = Z_SPRITES;
		}
		else if (s->used && (s->kind == STAR_SOUL || s->kind == STAR_FLAMES))
		{
			g_z = Z_NEAR;
			if (s->kind == STAR_SOUL) SoulDraw(s, (s->b.x >> 16) - g_cam_x, (s->b.y >> 16) - g_cam_y);
			else if (s->fade) SpriteDraw(&s->b.a, (s->b.x >> 16) - g_cam_x, (s->b.y >> 16) - g_cam_y, 0, s->b.a.spr->clut[2], s->fade - 1);
			g_z = Z_SPRITES;
		}
		else if (s->used && s->kind == STAR_GRENADE) { if (s->b.a.spr) GrenadeDraw(s, (s->b.x >> 16) - g_cam_x, (s->b.y >> 16) - g_cam_y); }
		else if (s->used && s->kind == STAR_SHOT)
		{
			if (s->b.a.spr) SpriteDraw(&s->b.a, (s->b.x >> 16) - g_cam_x, (s->b.y >> 16) - g_cam_y, 0, s->b.a.spr->clut[2], 0);
		}
		else if (s->used && s->kind == STAR_WAVE) WaveDraw(s, (s->b.x >> 16) - g_cam_x, (s->b.y >> 16) - g_cam_y);
		else if (s->used && s->kind == STAR_BREATH) BreathDraw(s, (s->b.x >> 16) - g_cam_x, (s->b.y >> 16) - g_cam_y);
		else if (s->used && s->kind == STAR_STONE) StoneDraw(s, (s->b.x >> 16) - g_cam_x, (s->b.y >> 16) - g_cam_y);
		else if (s->used && s->kind == STAR_FEATHER) FeatherDraw(s, (s->b.x >> 16) - g_cam_x, (s->b.y >> 16) - g_cam_y);
		else if (s->used && s->kind >= STAR_EDGE) KazumaStarDraw(s, (s->b.x >> 16) - g_cam_x, (s->b.y >> 16) - g_cam_y);
		else if (s->used && s->kind == STAR_BIG_BLAST) BigBlastDraw(s, (s->b.x >> 16) - g_cam_x, (s->b.y >> 16) - g_cam_y);
		else if (s->used && s->kind >= STAR_BEAM) RobotStarDraw(s, (s->b.x >> 16) - g_cam_x, (s->b.y >> 16) - g_cam_y);
		else if (s->used && s->kind >= STAR_BIT) MutantStarDraw(s);
		else if (s->used && s->kind == STAR_FIRE)
			SpriteFree(&s->b.a, (s->b.x >> 16) - g_cam_x, (s->b.y >> 16) - g_cam_y, 0, ONE,
				s->b.a.flags & 4 ? ONE * 5 / 4 : ONE, 0, s->b.a.spr->clut[2], s->b.a.flags & 3);
		else if (s->used && s->kind == STAR_HORN)
			SpriteFree(&s->b.a, (s->b.x >> 16) - g_cam_x, (s->b.y >> 16) - g_cam_y, (s->b.flags & F_LEFT) != 0, ONE, ONE,
				s->angle, s->b.a.spr->clut[0], 0);
		else if (s->used && s->kind == STAR_BLADE)
			SpriteTurned(&s->b.a, (s->b.x >> 16) - g_cam_x, (s->b.y >> 16) - g_cam_y, -s->angle, s->b.a.spr->clut[0], 0);
		else if (s->used && s->kind == STAR_BLAST)
		{
			g_z = Z_BEHIND;
			SpriteFree(&s->b.a, (s->b.x >> 16) - g_cam_x, (s->b.y >> 16) - g_cam_y, 0,
				ONE + s->over * 0x70, ONE + s->over * 0x70, 0, s->b.a.spr->clut[3], s->b.a.flags & 3);
			g_z = Z_SPRITES;
		}
		else if (s->used && s->kind >= STAR_MISSILE)
		{
			n = s->kind == STAR_FLASH ? 0 : s->angle > 64 ? s->angle + 4 : s->angle - 4;
			g_z = Z_NEAR;
			SpriteFree(&s->b.a, (s->b.x >> 16) - g_cam_x, (s->b.y >> 16) - g_cam_y, (s->b.flags & F_LEFT) != 0, ONE, ONE,
				n, s->b.a.spr->clut[1], s->b.a.flags & 3);
			g_z = Z_SPRITES;
		}
		else if (s->used && s->kind >= STAR_FLAME)
		{
			g_z = Z_NEAR;
			SpriteDraw(&s->b.a, (s->b.x >> 16) - g_cam_x, (s->b.y >> 16) - g_cam_y, (s->b.flags & F_LEFT) != 0,
				s->b.a.spr->clut[s->kind == STAR_FLAME ? 6 : 0], s->kind == STAR_FLAME ? s->b.a.flags & 3 : 0);
			g_z = Z_SPRITES;
		}
		else if (s->used)
		{
			if (s->fire && !(s->b.flags & STAR_FADES)) for (n = 1; n < 5; n++)		/* a burning one leaves a trail */
				SpriteTurned(&s->b.a, ((s->b.x - s->b.vx * n) >> 16) - g_cam_x, ((s->b.y + s->b.vy * n) >> 16) - g_cam_y,
					-s->angle, set->clut[FX_STARS + s->kind], n < 4 ? 1 : 3);
			SpriteTurned(&s->b.a, (s->b.x >> 16) - g_cam_x, (s->b.y >> 16) - g_cam_y, -s->angle, set->clut[FX_STARS + s->kind], s->fade / 4);
		}
	UkyouWeaponsDraw();
}

/* ---- seeing the hit areas -------------------------------------------- */
static void BodyBoxes(BODY *b)
{
	static u_char	colour[4][3] = { { 40, 200, 40 }, { 40, 80, 255 }, { 255, 40, 40 }, { 255, 220, 0 } };
	LINE_F4			*l;
	BOX				*k;
	int				n, r[4], x0, y0, x1, y1;

	if (b->a.frame < 0) return;
	k = BOXES(b->a.spr, b->a.frame);
	for (n = FRAMES(b->a.spr)[b->a.frame].boxes; n > 0; n--, k++)
	{
		if (g_prim > g_prim_end) return;
		PlaceBox(b, k, r);
		x0 = (r[0] >> 16) - g_cam_x;
		y0 = (r[1] >> 16) - g_cam_y;
		x1 = (r[2] >> 16) - g_cam_x;
		y1 = (r[3] >> 16) - g_cam_y;
		l = (LINE_F4 *)g_prim;
		setLineF4(l);
		setRGB0(l, colour[k->kind & 3][0], colour[k->kind & 3][1], colour[k->kind & 3][2]);
		setXY4(l, x0, y0, x1, y0, x1, y1, x0, y1);
		PutPrim(Z_TEXT, l);
		g_prim = (char *)(l + 1);
		l = (LINE_F4 *)g_prim;
		setLineF4(l);
		setRGB0(l, colour[k->kind & 3][0], colour[k->kind & 3][1], colour[k->kind & 3][2]);
		setXY4(l, x0, y1, x0, y0, x0, y0, x0, y0);
		PutPrim(Z_TEXT, l);
		g_prim = (char *)(l + 1);
	}
}

void BoxesDraw(void)
{
	int i;

	BodyBoxes(&g_hero);
	for (i = 0; i < NUM_ENEMIES; i++) if (g_enemy[i].kind && g_enemy[i].show) BodyBoxes(&g_enemy[i].b);
	for (i = 0; i < NUM_STARS; i++) if (star[i].used) BodyBoxes(&star[i].b);
}
