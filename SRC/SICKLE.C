/*
	SICKLE.C - the man with the sickle on a chain, enemy 7, and what he throws. The
	original's routines are at 0x06099328 and 0x06099CB8.

	He never leaves his place. He whirls the chain around him, or sends the sickle
	along the floor. He takes six slashes. After one of them he may get angry: he glows
	blue, and until he has whirled the chain nothing can hurt him.
	In stage 4-1 two walls only open when he is dead (HOUSE.C).
*/
#include "GAME.H"

enum								/* e->b.state, also the animation */
{
	K_STAND, K_WHIRL, K_THROW, K_WAVE, K_HURT, K_DIES, K_CUT, K_UPPER, K_BLOOD, K_SHORT
};

#define K_ANGRY		0x1000			/* only for Begin */

/* e->mode */
#define M_ANGRY		1

/* e->timer = stands for so long, e->count = how often he still whirls,
   e->which = how blue he is, 0 to 9, e->hop and e->plan = where his upper half is,
   e->flame = what he has thrown */

#define PX(n)		((n) << 16)
#define BLUE_ROW	255
static int	made_colours;

static int Abs(int n) { return n < 0 ? -n : n; }

static void Begin(ENEMY *e, int state)
{
	static u_char	waits[7] = { 20, 30, 40, 50, 60, 70, 80 }, times[5] = { 2, 3, 4, 5, 6 };
	BODY			*b = &e->b;

	switch (state)
	{
	case K_STAND:
	case K_ANGRY:
		e->timer = waits[Rand() % 7];
		b->flags &= ~F_ATTACK;
		b->state = K_STAND;
		if (state == K_STAND) return;
		e->timer = 17;
		b->flags |= F_HURT;
		e->mode |= M_ANGRY;
		return;
	case K_WHIRL:
		e->count = times[Rand() % 5];
		if (e->mode & M_ANGRY) e->count >>= 1;
		b->flags |= F_ATTACK;
		break;
	case K_SHORT:
		e->count = 1;
		b->flags |= F_ATTACK;
		break;
	case K_THROW:
		e->flame = 0;
		break;
	}
	b->state = state;
}

static void Start(ENEMY *e)
{
	BODY *b = &e->b;

	Begin(e, K_STAND);
	b->health = 12;
	AnimStart(&b->a, EnemySet(E_SICKLE), b->state);
	b->flags &= ~(F_NEW | F_LEFT);
	if (b->x >= g_hero.x) b->flags |= F_LEFT;
	made_colours = 0;
}

static int Choose(ENEMY *e)
{
	u_long	dice = Rand();
	int		down = g_hero.y - e->b.y;

	if (e->mode & M_ANGRY) return K_WHIRL;
	if (Abs(g_hero.x - e->b.x) >= PX(160) || -down >= PX(160) || down >= PX(8)) return K_STAND;
	return dice & 2 ? K_WHIRL : K_THROW;
}

static void Act(ENEMY *e)
{
	BODY	*b = &e->b, *s;
	int		sign = b->a.flags & 3, d;

	switch (b->state)
	{
	case K_STAND:
		EnemyFace(e);
		d = b->flags & F_LEFT ? -PX(160) : PX(160);
		if (StarAhead(b->x + d, b->y - PX(64), b->x + (d >> 8), b->y)) Begin(e, K_SHORT);
		else if (--e->timer < 0) Begin(e, Choose(e));
		break;
	case K_WHIRL:
	case K_SHORT:
		if (sign != 1) break;
		b->a.flags &= ~3;
		if (--e->count > 0) break;
		Begin(e, K_STAND);
		if (!(e->mode & M_ANGRY)) break;
		b->flags &= ~F_HURT;
		e->mode &= ~M_ANGRY;
		break;
	case K_THROW:
		if (sign != 1) break;
		b->a.flags &= ~3;
		s = StarThrow(STAR_SICKLE, b->x + (b->flags & F_LEFT ? -PX(28) : PX(28)), b->y - PX(39), 0, 0);
		e->flame = s;
		if (!s) break;
		Sound(SND_CHAIN);
		s->flags = (s->flags & ~F_LEFT) | (b->flags & F_LEFT);
		break;
	}
}

static void IsHit(ENEMY *e, int slash)
{
	BODY *b = &e->b;

	if (b->state == K_THROW && e->flame)
	{
		if (StarAnim(e->flame, STAR_SICKLE) >= 0) StarGone(e->flame);
		e->flame = 0;
	}
	if (b->health > 0) Begin(e, K_HURT);
	else if (slash == 4 || slash == 5) Begin(e, K_DIES);
	else
	{
		Begin(e, K_CUT);
		e->hop = e->plan = 0;
		AnimStart(&e->half, b->a.spr, K_BLOOD);
		Sound(SND_CUT);
	}
	Sound(SND_STAFF_HURT);
}

static void Dead(ENEMY *e)
{
	EnemyDrops(e);
	e->kind = 0;
}

void SickleTick(ENEMY *e)
{
	BODY	*b = &e->b;
	int		hit;

	if (b->flags & F_NEW) Start(e);
	if (EnemyFar(e, PX(256)) && !(b->flags & F_HURT)) return;
	if (EnemyTouch(e, 1, 1))						/* he turns to him, also after a guard */
	{
		g_hero.flags &= ~F_LEFT;
		if (!(b->flags & F_LEFT)) g_hero.flags |= F_LEFT;
	}
	hit = HeroHitsEnemy(e);
	if ((b->flags & F_HURT) && !(e->mode & M_ANGRY) && b->state != K_HURT && b->state != K_DIES && b->state != K_CUT)
		IsHit(e, hit == 2 ? HeroSlash() : 4);
	if (b->a.ended)
	{
		if (b->state == K_DIES) { Dead(e); return; }
		if (b->state == K_HURT)
		{
			b->flags &= ~F_HURT;
			Begin(e, g_clock & 1 ? K_STAND : K_ANGRY);
		}
		else Begin(e, K_STAND);
	}
	else Act(e);
	EnemyNewState(e);
	if (e->mode & M_ANGRY) { if (e->which < 9) e->which++; }
	else if (e->which) e->which--;
	e->show = 1;
	e->fade = b->state == K_DIES ? b->a.flags & 3 : 0;
	if (b->state == K_CUT)
	{
		AnimTick(&e->half);
		if (e->half.ended) { Dead(e); return; }
		e->fade = e->half.flags & 3;
		e->hop += b->flags & F_LEFT ? 1 : -1;
		e->plan++;
	}
	AnimTick(&b->a);
}

/* ---- drawing ------------------------------------------------------------------- */

/* his colours, from as they are to very blue */
static void MakeColours(int clut)
{
	static u_short	from[16], to[160];
	RECT			r;
	int				i, k, blue;

	setRECT(&r, (clut & 63) * 16, clut >> 6, 16, 1);
	StoreImage(&r, (u_long *)from);
	DrawSync(0);
	for (k = 0; k < 10; k++) for (i = 0; i < 16; i++)
	{
		blue = (from[i] >> 10 & 31) + k * 2;
		to[k * 16 + i] = from[i] ? (from[i] & ~0x7c00) | (blue > 31 ? 31 : blue) << 10 : 0;
	}
	setRECT(&r, 0, BLUE_ROW, 160, 1);
	LoadImage(&r, (u_long *)to);
	DrawSync(0);
	made_colours = 1;
}

/* what belongs to him. Returns the colours of the rest */
int SickleDraw(ENEMY *e, int x, int y)
{
	SPRITES	*s = e->b.a.spr;
	int		left = (e->b.flags & F_LEFT) != 0;
	ANIM	upper;

	if (!made_colours) MakeColours(s->clut[0]);
	if (e->b.state == K_CUT)
	{
		SpriteDraw(&e->half, x, y, left, s->clut[2], e->half.flags & 3);
		AnimStart(&upper, s, K_UPPER);
		AnimTick(&upper);
		SpriteDraw(&upper, x + (e->hop >> 1), y + (e->plan >> 1), left, s->clut[0], e->fade);
	}
	return e->which ? getClut(e->which * 16, BLUE_ROW) : s->clut[0];
}
