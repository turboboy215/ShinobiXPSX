/*
	SNAKE.C - the snakes in the trees of stage 6-1, enemy 12. The original's routine is at 0x060A488C.

	A snake hides above the leaves until the hero is below. Then it comes down, follows him with its
	head, and bites forward, down or in between, or goes up again. It takes four hits.
	Its place (b.x, b.y) is where it hangs from, 100 pixels above the end of the leaves.
*/
#include "GAME.H"

#define PX(n)		((n) << 16)

/* b.state, also the animation */
enum
{
	S_HANGS, S_COMES, S_GOES, S_TURNS, S_BITES, S_BITES_LOW, S_BITES_DOWN, S_HURT, S_DIES, S_LOWER, S_UPPER, S_TAIL,
	S_CUT, S_LOOKS
};

/* e->mode: what it is about to do or does */
enum { M_NOTHING, M_COMES, M_TURNS, M_BITES, M_HURT, M_DIES, M_GOES, M_LOOKS };

/* e->next has these */
#define V_OUT		0x01			/* it hangs there */
#define V_THERE		0x02			/* has come or gone as far as it does */
#define V_BEFORE	0x04			/* not the first time */
#define V_FLASH		0x08			/* was hit a moment ago */
#define V_MOVED		0x10			/* some come out 160 pixels further on the first time */

/* e->count = ticks since the cut, e->hop = how far it has come, or how far the lower half has fallen,
   e->which = ticks to wait up there, or how fast that half falls, e->told = ticks of V_FLASH,
   e->slash = what hit it, e->plan = which bite, e->repeats = ticks it has been hanging */

static int Abs(int n) { return n < 0 ? -n : n; }

/* looks at the hero. The middle is where its head is. 1 = it had to turn around */
static int Face(ENEMY *e)
{
	BODY	*b = &e->b;
	int		was = b->flags & F_LEFT;

	b->flags &= ~F_LEFT;
	if (g_hero.x < b->x + (was ? -PX(72) : PX(72))) b->flags |= F_LEFT;
	return (b->flags & F_LEFT) != was;
}

static void Rustle(ENEMY *e)
{
	LeavesFly(PX(e->home_x), PX(e->home_y + 100));
}

static void ComesOut(ENEMY *e)
{
	e->mode = M_COMES;
	e->b.state = S_COMES;
	e->hop = 0;
	e->next |= V_MOVED;
}

static void GoesUp(ENEMY *e)
{
	e->mode = M_GOES;
	e->b.state = S_GOES;
	e->count = e->hop = 0;
	e->b.flags |= F_HURT;				/* nothing can hurt it */
	Rustle(e);
	e->next &= ~V_FLASH;
}

static void Start(ENEMY *e)
{
	BODY *b = &e->b;

	b->state = S_HANGS;
	AnimStart(&b->a, EnemySet(E_SNAKE), S_HANGS);
	b->flags = (b->flags & ~F_NEW) | F_NOGRAVITY | F_HURT;
	b->health = 4;
	e->slash = -1;
	e->home_x = b->x >> 16;
	e->home_y = b->y >> 16;
	Face(e);
	if (!(e->way & 1)) return;
	ComesOut(e);
	Rustle(e);
	e->way &= ~1;
	e->next |= V_BEFORE;
}

/* which bite? 0 = forward, 1 = lower, 2 = down, -1 = he is out of reach */
static int Reach(ENEMY *e)
{
	BODY	*b = &e->b;
	int		left = b->flags & F_LEFT, a;

	a = AimAt((g_hero.x >> 16) - ((b->x + (left ? -PX(72) : PX(72))) >> 16), (g_hero.y >> 16) - ((b->y + PX(112)) >> 16)) + 128 & 255;
	if (left)
	{
		a = a + 128 & 255;
		return a > 128 ? 2 : a > 96 ? 1 : a > 64 ? 0 : 1;
	}
	return a < 128 ? 2 : a < 160 ? 1 : a < 192 ? 0 : 1;
}

/* it has nothing to do: what next? */
static void Think(ENEMY *e)
{
	BODY	*b = &e->b;
	int		far = Abs(b->x - g_hero.x) >> 19;		/* 8 pixels */

	if (e->mode == M_GOES) return;
	if (!(e->next & V_OUT))
	{
		if (b->state != S_HANGS) return;
		if (!(e->next & V_BEFORE))
		{
			if (far >= 7) return;
			if (!(e->way & 2)) EnemyAdd(E_SNAKE, b->x - PX(80), b->y, 1, ITEM_NONE);	/* they are two */
			if (!(e->next & V_MOVED)) b->x += PX(160);
			ComesOut(e);
			e->home_x = b->x >> 16;
			e->next |= V_BEFORE;
			Rustle(e);
		}
		else if (e->which) e->which--;
		else if (far < 25)
		{
			ComesOut(e);
			Rustle(e);
		}
		return;
	}
	if (Face(e))
	{
		b->flags ^= F_LEFT;							/* first the pictures of turning */
		e->mode = M_TURNS;
	}
	else if (far < 25)
	{
		e->mode = M_LOOKS;
		if (((Rand() >> 8) / 10 & 15) >= 5)
		{
			e->plan = Reach(e);
			e->mode = M_BITES;
		}
	}
	else e->mode = far < 100 ? M_GOES : M_NOTHING;
}

/* hanging there: a moment later it does it */
static void Hangs(ENEMY *e)
{
	BODY *b = &e->b;

	if (!e->timer)
	{
		Think(e);
		if (e->mode == M_TURNS) e->timer = 1;
		else if (e->mode == M_BITES || e->mode == M_GOES || e->mode == M_LOOKS) e->timer = 32;
		return;
	}
	if (--e->timer) return;
	switch (e->mode)
	{
	case M_TURNS:	b->state = S_TURNS; e->count = 0; break;
	case M_BITES:	b->state = e->plan == 0 ? S_BITES : e->plan == 2 ? S_BITES_DOWN : S_BITES_LOW; e->count = 0; break;
	case M_GOES:	GoesUp(e); break;
	case M_LOOKS:	b->state = S_LOOKS; e->count = 0; break;
	}
}

static void Dead(ENEMY *e)
{
	int i;

	for (i = 1; i <= 7; i++) Burst(e->b.x, e->b.y + PX(24 * i));
	ItemDrop(e->item, e->b.x, e->b.y + PX(24));
	Score(800);
	e->kind = 0;
}

/* its picture has ended. 1 = it is gone */
static int Ended(ENEMY *e)
{
	BODY *b = &e->b;

	e->timer = 0;
	switch (e->mode)
	{
	case M_BITES:
		if (((Rand() >> 8) / 10 & 15) >= 8)
		{
			GoesUp(e);
			e->which = (((Rand() >> 8) / 10 & 1) + 1) * 64;
			return 0;
		}
		break;
	case M_COMES:
		if (!(e->next & V_THERE)) { b->old_state = -1; return 0; }
		e->next = (e->next | V_OUT) & ~V_THERE;
		b->flags &= ~F_HURT;
		break;
	case M_GOES:
		if (!(e->next & V_THERE)) { b->old_state = -1; return 0; }
		e->next &= ~(V_OUT | V_THERE);
		break;
	case M_DIES:
		Dead(e);
		return 1;
	case M_TURNS:
		if (b->state == S_TURNS) b->flags ^= F_LEFT;
		break;
	case M_LOOKS:
		break;
	default:
		return 0;
	}
	e->mode = M_NOTHING;
	b->state = S_HANGS;
	return 0;
}

static int Safe(ENEMY *e)
{
	return e->mode == M_COMES || e->mode == M_GOES || e->mode == M_HURT || e->mode == M_DIES;
}

void SnakeTick(ENEMY *e)
{
	BODY *b = &e->b;

	if (b->flags & F_NEW) Start(e);
	if (Abs(b->x - g_view_x - PX(160)) > PX(256) && !(b->flags & F_HURT)) return;
	if (!(e->next & V_OUT))
	{
		Think(e);
		if (b->state == S_HANGS) return;				/* it is not there */
	}
	if (!(g_hero.flags & F_HURT) && EnemyTouch(e, b->state >= S_BITES && b->state <= S_BITES_DOWN ? 2 : 1, 0)) Sound(SND_HERO_HIT);
	if (!(b->flags & F_HURT))
	{
		e->slash = -1;
		if (HeroHitsEnemy(e) == 2) e->slash = HeroSlash();
	}
	if (!Safe(e) && !(e->next & V_FLASH) && (b->flags & F_HURT))
	{
		e->next |= V_FLASH;
		e->told = 32;
		if (b->health <= 0)
		{
			e->count = e->hop = e->which = 0;
			e->mode = M_DIES;
			b->state = e->slash >= 0 && e->slash <= 3 ? S_CUT : S_DIES;
			goto moves;
		}
	}
	if (!Safe(e))
	{
		if (e->told) e->told--;
		else
		{
			e->next &= ~V_FLASH;
			b->flags &= ~F_HURT;
		}
	}
	if (b->state == S_HANGS) Hangs(e);
	if ((e->mode == M_COMES && b->state == S_COMES) || (e->mode == M_GOES && b->state == S_GOES))
	{
		if (e->hop < 55)
		{
			b->y += e->mode == M_COMES ? PX(2) : -PX(2);
			e->hop++;
		}
		else e->next |= V_THERE;
	}
	if (b->state == S_HANGS) e->repeats++;
	if (e->mode == M_DIES)
	{
		if (e->count >= 32) { Dead(e); return; }
		e->count++;
		e->hop += e->which;
		e->which += 80;
	}
	if (b->a.ended && Ended(e)) return;

moves:
	b->vx = 0;
	BodyMove(b);
	EnemyNewState(e);
	e->show = 1;
	e->fade = b->state == S_DIES ? b->a.flags & 3 : 0;
	AnimTick(&b->a);
}

static void PartDraw(ENEMY *e, int anim, int step, int x, int y, int clut, int fade)
{
	ANIM a;

	AnimStart(&a, e->b.a.spr, anim);
	a.step = step;
	AnimTick(&a);
	SpriteDraw(&a, x, y, (e->b.flags & F_LEFT) != 0, e->b.a.spr->clut[clut], fade);
}

/* two halves and blood, or the snake and the end of its tail, which always moves */
void SnakeDraw(ENEMY *e)
{
	SPRITES	*s = e->b.a.spr;
	int		x = (e->b.x >> 16) - g_cam_x, y = (e->b.y >> 16) - g_cam_y, left = (e->b.flags & F_LEFT) != 0, fade, step;

	if (e->b.state == S_CUT)
	{
		fade = e->count >> 3 & 3;
		SpriteDraw(&e->b.a, x + (left ? -15 : 15), y + 65, left, s->clut[1], fade);
		PartDraw(e, S_UPPER, 0, x, y, 0, fade);
		PartDraw(e, S_LOWER, 0, x, y + (e->hop >> 8), 0, fade);
		return;
	}
	SpriteDraw(&e->b.a, x, y, left, s->clut[(e->next & V_FLASH) && (g_clock & 1) ? 3 : 0], e->fade);
	if (e->b.state != S_HANGS) return;
	step = (e->repeats & 255) / 4 % 12;
	PartDraw(e, S_TAIL, step > 10 ? 10 : step, x + (left ? -78 : 78), y + 109, 2, 0);
}
