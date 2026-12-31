/*
	DANCER.C - the dancer, the boss of stage 4-2, enemy 32. The original's routines are at
	0x06084640 to 0x06086F38, and her weapons at 0x06085DB8 and 0x06086B38.

	She stands on one of the platforms (SHAFT.C) and sinks with it. When she disappears she comes
	back on another one that is on the screen, but never where the hero is. In between she
	  - sends out her soul, a ball of light that turns until it has found the hero. The sword sends
	    it back, and that takes 4 of her health. Slashes and shurikens bounce off her,
	  - or sets the platform the hero is on on fire.
	With 16 left she becomes two with 8 each. From then on the second one does what the first one does.
	When the last one is dead everything stops, and she burns.
*/
#include "GAME.H"

enum								/* e->b.state, also the animation */
{
	D_COMES, D_THINKS, D_LEAVES, D_SHADOW, D_APPEARS, D_SOUL, D_RESTS, D_BALL, D_BALL_FLIES, D_BALL_HITS,
	D_BALL_GROWS, D_HURT, D_FIRE, D_AGAIN, D_WAITS, D_FLAMES, D_SPLITS, D_SPLIT, D_DIES, D_BURNS, D_FALLS
};

#define PX(n)		((n) << 16)
#define TOP			PX(g_stage->top)
#define FAST		0x47f40				/* the ball */
#define RETURNS		0x8fe80

/* e->next = what she does after this, e->repeats = how often still, e->told = she has a place,
   e->mode = 1: she has begun  2: there was no place  3: the last one is dead,
   e->hop = 1: she can not be seen, e->half = the shadow around her */

/* what is true for one of the two */
#define M_TWO		0x0001				/* there are two */
#define M_KEEP		0x0004				/* what is in later[] comes after this */
#define M_LEAVE		0x0008				/* her platform is about to sink out of the picture */
#define M_BALL		0x0010				/* her ball is out */
#define M_HURT		0x0020
#define M_REMEMBER	0x0040				/* put what she wanted to do into later[] */
#define M_ALONE		0x0080				/* the first one is dead: the second takes her place */
#define M_DEAD		0x0100				/* one of them is dead */
#define M_UNSEEN	0x0200				/* nothing about her hurts the hero now */
#define M_MORE		0x0400				/* it is clear what comes next */
#define M_BOTH		0x0800
static int	mode[2];
static int	place[2];					/* which platform, -1 = none */
static int	later[2], later_times[2];
static int	last[2];					/* what she did the last time */
static int	at_x[2], at_y[2];
static ENEMY *who[2];					/* who has sent the ball */

static int	me;							/* which one's turn it is */
static int	told;						/* what the second one has to do, -1 = nothing */
static int	half_health;
static int	fires;						/* ticks she still waits before she can set fire to another one */
static int	n_soul, n_leaves, n_fire, n_place;		/* where she is in these lists */
static u_char	souls[11] = { 2, 3, 4, 3, 2, 1, 1, 4, 3, 2, 2 };
static u_char	leaves[16] = { 1, 1, 2, 2, 1, 2, 1, 2, 2, 1, 2, 1, 2, 2, 1, 2 };
static u_char	burns[10] = { 1, 2, 1, 2, 1, 1, 2, 1, 1, 1 };
static u_char	places[11] = { 0, 2, 1, 3, 2, 1, 2, 4, 0, 2, 1 };

static int	turn[2], more_x[2], more_y[2], to_x[2], to_y[2];		/* the ball */

/* her shadow gets red when she is hit */
static u_short	red[2][16], shadow[16];

/* a platform's v[], see SHAFT.C */
#define ON_SCREEN	1
#define LOW			2
#define HERO_ON		3
#define FIRE		4

static int Abs(int n) { return n < 0 ? -n : n; }

static int Next(int *n, int count)
{
	int was = *n;

	*n = was >= count - 1 ? 0 : was + 1;
	return was;
}

/* ---- the platforms --------------------------------------------------------------------- */

/* she stands on hers. 1 = it is low */
static int Stands(ENEMY *e)
{
	OBJECT *o = &g_object[place[me]];

	if (place[me] < 0) { e->b.x = PX(2095); e->b.y = PX(2063); return 0; }
	e->b.x = o->b.x + PX(48);
	e->b.y = o->b.y + PX(16);
	return o->v[LOW] != 0;
}

static int AnyBurns(void)
{
	OBJECT	*o;
	int		i;

	for (i = 0, o = g_object; i < NUM_OBJECTS; i++, o++) if (o->kind == OB_PLATFORM && o->v[FIRE]) return 1;
	return 0;
}

/* which platform the hero is on, -1 = none */
static int HerosPlace(void)
{
	OBJECT	*o;
	int		i;

	for (i = 0, o = g_object; i < NUM_OBJECTS; i++, o++) if (o->kind == OB_PLATFORM && o->v[HERO_ON]) return i;
	return -1;
}

/* looks for a platform. move: she stands on one already and wants another. -1 = there is none */
static int FindPlace(int move)
{
	OBJECT	*o;
	int		n = places[Next(&n_place, 11)], i, found = -1, spare = -1, was;

	for (i = 0, o = g_object; i < NUM_OBJECTS; i++, o++)
	{
		if (o->kind != OB_PLATFORM || o->v[HERO_ON] || !o->v[ON_SCREEN]) continue;
		was = spare;
		spare = i;
		if (TOP > o->b.y || (move && i == place[me])) continue;
		/* not where the other one is, if she stays there */
		if (!(mode[me ^ 1] & M_LEAVE) && i == place[me ^ 1]) { spare = was; continue; }
		found = i;
		if (n-- == 0) return i;
	}
	return found >= 0 ? found : spare;
}

/* ---- what comes next ------------------------------------------------------------------------ */

static int Choose(void)
{
	int dice = Rand() % 101, fire = AnyBurns(), next = D_SOUL;

	if (dice <= 60)
	{
		if (dice > 30 && last[me] != D_FIRE && !fire) next = D_FIRE;
		if (dice <= 30) next = last[me] != D_LEAVES ? D_LEAVES : fire ? D_SOUL : D_FIRE;
	}
	last[me] = next;
	return next;
}

static void Wants(ENEMY *e, int what)
{
	e->next = what;
	if (what == D_LEAVES) e->repeats = leaves[Next(&n_leaves, 16)];
	if (what == D_SOUL) e->repeats = souls[Next(&n_soul, 11)];
	if (what == D_FIRE) e->repeats = burns[Next(&n_fire, 10)];
}

/* now she thinks. next: what comes after that is clear already, -1 = it is not */
static void Think(ENEMY *e, int next)
{
	e->b.state = D_THINKS;
	if (next < 0) mode[me] &= ~M_MORE;
	else
	{
		e->next = next;
		mode[me] |= M_MORE;
	}
}

/* her platform sinks out of the picture: she has to leave. Then she goes on with what she wanted to do */
static void MustLeave(ENEMY *e)
{
	mode[me] |= M_REMEMBER | M_LEAVE | M_KEEP;
	if (me) mode[0] |= M_REMEMBER | M_LEAVE | M_KEEP;
}

static void Face(ENEMY *e)
{
	e->b.flags &= ~F_LEFT;
	if (e->b.x >= g_hero.x) e->b.flags |= F_LEFT;
}

static void ShadowBack(void)
{
	int i;

	for (i = 0; i < 16; i++) red[me][i] = shadow[i];
}

static int Health(void) { return 36 + g_level * 8; }

/* ---- she starts --------------------------------------------------------------------------------- */

static void Start(ENEMY *e)
{
	BODY	*b = &e->b;
	SPRITES	*s = EnemySet(E_DANCER);

	b->flags &= ~F_NEW;
	b->state = b->old_state = me ? D_SPLIT : D_COMES;
	AnimStart(&b->a, s, b->state);
	AnimStart(&e->half, s, D_SHADOW);
	b->vx = b->vy = e->next = 0;
	b->health = me ? half_health : Health();
	who[me] = e;
	if (me) return;
	mode[0] = mode[1] = n_soul = n_leaves = n_fire = n_place = fires = 0;
	last[0] = last[1] = 0;
	place[0] = place[1] = -1;
	g_hero.signs |= SIGN_FROZEN;
	ColoursGet(s->clut[1], shadow);
	ShadowBack();
	me = 1;
	ShadowBack();
	me = 0;
}

/* ---- the end of an animation --------------------------------------------------------------------------- */

/* she becomes two */
static void Splits(ENEMY *e)
{
	OBJECT	*o;
	int		i;

	Sound(SND_IMAGES);
	e->b.health = 16;
	me = 1;
	i = FindPlace(0);
	me = 0;
	if (i < 0) return;
	o = &g_object[i];
	half_health = e->b.health /= 2;
	EnemyAdd(E_DANCER, o->b.x + PX(48), o->b.y + PX(16), 1, ITEM_NONE);
	place[1] = i;
	mode[0] |= M_TWO;
	mode[1] |= M_TWO;
	e->b.state = D_SPLIT;
}

static void ThinksOver(ENEMY *e)
{
	if (!(mode[me] & M_MORE)) Wants(e, Choose());
	if (me && (mode[1] & M_ALONE))					/* she is the only one now */
	{
		e->way = 0;
		place[0] = place[1];
		mode[0] = mode[1];
		me = 0;
	}
	if (!(mode[me] & M_TWO) && !me && e->b.health <= 16) e->next = D_SPLITS;
	if (mode[me ^ 1] & M_HURT) { Stands(e); return; }
	if (mode[me] & M_REMEMBER)
	{
		mode[me] &= ~M_REMEMBER;
		later[me] = e->next;
		later_times[me] = e->repeats;
	}
	if (mode[me] & M_LEAVE)
	{
		mode[me] &= ~M_LEAVE;
		e->next = D_LEAVES;
		e->repeats = 1;
	}
	if (e->next == D_FIRE && AnyBurns())
	{
		e->next = D_LEAVES;
		e->repeats = 1;
	}
	e->b.state = e->next;
	if (!me) told = e->next;
}

/* returns 0 when she is gone */
static int Ends(ENEMY *e)
{
	BODY *b = &e->b;

	switch (b->state)
	{
	case D_COMES:
		b->state = D_THINKS;
		g_hero.signs &= ~SIGN_FROZEN;
		Sound(SND_STONE);
		ShaftMoves(1);
		break;
	case D_THINKS:	ThinksOver(e); break;
	case D_LEAVES:
		fires = 0;
		b->state = D_APPEARS;
		mode[me] |= M_UNSEEN;
		break;
	case D_HURT:
		if (b->health <= 0)
		{
			b->state = D_DIES;
			if (mode[0] & M_DEAD) break;
			mode[0] |= M_DEAD;
			mode[1] |= M_DEAD;
			e->which = 1;							/* the first of the two */
			break;
		}
		ShadowBack();
		mode[me] &= ~M_HURT;
		b->flags &= ~F_HURT;
		b->state = D_THINKS;
		break;
	case D_RESTS:	Think(e, --e->repeats ? D_SOUL : -1); break;
	case D_FIRE:	b->state = D_AGAIN; break;
	case D_AGAIN:	Think(e, --e->repeats ? D_WAITS : -1); break;
	case D_WAITS:	Think(e, D_FIRE); break;
	case D_SPLITS:	Splits(e); break;
	case D_SPLIT:
		Think(e, D_SOUL);
		e->repeats = souls[Next(&n_soul, 11)];
		break;
	case D_DIES:
		ShadowBack();
		mode[me] &= ~M_HURT;
		if (!me)
		{
			mode[0] |= M_ALONE;
			mode[1] |= M_ALONE;
		}
		mode[0] |= M_BOTH;
		mode[1] |= M_BOTH;
	case D_FALLS:
		e->kind = 0;
		return 0;
	}
	return 1;
}

/* ---- while an animation runs --------------------------------------------------------------------------------- */

static void Comes(ENEMY *e, int sign)
{
	OBJECT	*o;
	int		i;

	Stands(e);
	if (sign == 3)
	{
		for (i = 0, o = g_object; i < NUM_OBJECTS; i++, o++) if (o->kind == OB_PLATFORM && (o->way & 4)) break;
		if (i == NUM_OBJECTS) return;
		place[me] = i;
		Stands(e);
		e->b.a.flags &= ~3;
	}
	else if ((e->b.a.flags & 15) == 4)
	{
		e->b.a.flags &= ~15;
		e->mode = 1;
		ShaftWaves();
	}
}

static void Appears(ENEMY *e, int sign)
{
	int i;

	mode[me] |= M_UNSEEN;
	if (sign != 3 && !e->told) return;
	if (!e->told)
	{
		i = FindPlace(1);
		if (i < 0)									/* she has to wait */
		{
			Stands(e);
			AnimStart(&e->b.a, e->b.a.spr, D_APPEARS);
			e->mode = 2;
			return;
		}
		e->mode = 1;
		place[me] = i;
		e->told = 1;
	}
	Stands(e);
	if (sign) return;
	e->told = 0;
	if (--e->repeats > 0) { Think(e, D_LEAVES); return; }
	if ((mode[me] & M_KEEP) && !(mode[me] & M_REMEMBER))
	{
		mode[me] &= ~M_KEEP;
		Think(e, later[me]);
		e->repeats = later_times[me];
	}
	else Think(e, -1);
	if (!me) told = D_THINKS;
}

/* the first one is dead, or both */
static void Dies(ENEMY *e, int sign)
{
	ENEMY *burns;

	Stands(e);
	if (!(mode[me] & M_DEAD) || e->which) return;
	if (e->mode != 3)
	{
		ShaftMoves(0);
		ShaftQuiet();
		e->mode = 3;
		g_hero.signs |= SIGN_FROZEN;
	}
	if (sign != 1) return;
	e->b.state = D_FALLS;
	burns = EnemyAdd(E_DANCER, e->b.x, e->b.y, 2, ITEM_NONE);
	if (burns) burns->next = me;
}

static void Acts(ENEMY *e)
{
	BODY	*b = &e->b;
	int		sign = b->a.flags & 3, i;

	switch (b->state)
	{
	case D_COMES:	Comes(e, sign); break;
	case D_APPEARS:	Appears(e, sign); break;
	case D_DIES:	Dies(e, sign); break;
	case D_THINKS:
		if (b->y < TOP + PX(70))				/* she is still too high */
		{
			if (me)
			{
				Wants(e, D_LEAVES);
				b->state = D_LEAVES;
				e->repeats = 1;
			}
			else if (fires > 0)
			{
				b->a.step = b->a.count = 0;
				fires--;
			}
			else
			{
				if (AnyBurns()) { fires = 0; break; }
				Wants(e, D_FIRE);
				b->state = D_FIRE;
				fires = 8;
				break;
			}
		}
	case D_RESTS:
		if (Stands(e) && e->next != D_LEAVES) MustLeave(e);
		break;
	case D_SOUL:
		if (Stands(e)) MustLeave(e);
		if (sign == 1)
		{
			if (mode[me] & M_BALL) { b->a.count = 0; break; }
			b->a.flags &= ~3;
			Face(e);
			mode[me] |= M_BALL;
			who[me] = e;
			StarThrow(STAR_SOUL, b->x, b->y, me | (b->flags & F_LEFT ? 128 : 0), 0);
		}
		else if (sign == 2 && !(mode[me] & M_BALL)) b->state = D_RESTS;
		break;
	case D_FIRE:
		Stands(e);
		if (sign != 1) break;
		i = HerosPlace();
		if (i < 0) break;
		b->a.flags &= ~3;
		if (!me) StarThrow(STAR_FLAMES, g_object[i].b.x + PX(48), g_object[i].b.y + PX(16), i, 0);
		break;
	case D_WAITS:
		if (Stands(e))
		{
			Think(e, D_FIRE);
			if (!me) told = D_THINKS;
		}
		break;
	case D_LEAVES:
		if (sign) mode[me] |= M_UNSEEN;
	default:
		Stands(e);
	}
}

/* ---- each tick ------------------------------------------------------------------------------------------------------- */

/* what is left of the last one burns, and then the stage is over */
static void Burns(ENEMY *e)
{
	if (e->b.flags & F_NEW)
	{
		e->b.state = D_BURNS;
		AnimStart(&e->b.a, EnemySet(E_DANCER), D_BURNS);
		e->b.flags &= ~F_NEW;
	}
	if (e->b.a.ended)
	{
		g_clear = 2;
		e->kind = 0;
		return;
	}
	e->show = 1;
	AnimTick(&e->b.a);
}

void DancerTick(ENEMY *e)
{
	BODY	*b = &e->b;
	HERO	*h = &g_hero;

	if (e->way == 2) { Burns(e); return; }
	me = e->way;
	at_x[me] = b->x;
	at_y[me] = b->y;
	if (b->flags & F_NEW) Start(e);
	if (!me) told = -1;
	else if (told >= 0 && b->state != D_APPEARS && b->state != D_LEAVES && b->state != D_HURT && b->state != D_DIES)
	{
		b->state = b->y < TOP + PX(70) && (told == D_SOUL || told == D_RESTS) ? D_THINKS : told;
		EnemyNewState(e);
	}

	if (!(mode[me] & M_UNSEEN) && !EnemyTouch(e, 1, 1) && !h->safe && !(h->flags & F_HURT) &&
		!(h->signs & (SIGN_AUTO | SIGN_FROZEN)) && HitTest(b, BOX_BODY, h, BOX_BODY)) HeroHurt(1, g_hit_x, 0);	/* only to touch her hurts */
	HeroHitsEnemy(e);
	mode[me] &= ~M_UNSEEN;
	if ((b->flags & F_HURT) && b->state != D_HURT && b->state != D_DIES && b->state != D_FALLS)
	{
		mode[me] &= ~M_MORE;
		if ((b->state == D_SOUL || b->state == D_RESTS) && e->repeats > 2)
		{
			mode[me] |= M_MORE;
			e->next = D_SOUL;
			e->repeats--;
		}
		b->state = D_HURT;
		mode[me] |= M_HURT;
		if (b->health > 0) Sound(SND_NINJA_HURT); else b->a.ended = 1;
	}
	if (b->health < 0) b->health = 0;
	if (b->state != D_SOUL && b->state != D_RESTS) Face(e);
	if (!b->a.ended) Acts(e);
	else if (!Ends(e)) return;
	EnemyNewState(e);

	/* while she has no place she can not be seen */
	e->hop = b->state == D_APPEARS && (b->a.flags & 3 ? e->mode == 2 : !e->told);
	if (b->flags & F_HURT)
	{
		static u_short blood[16] =
		{
			0x0000, 0x0813, 0x0015, 0x0415, 0x0015, 0x0c35, 0x1056, 0x0836,
			0x1877, 0x1058, 0x1c98, 0x24b9, 0x24da, 0x2d1a, 0x355b, 0x45bc
		};
		Towards(red[me], blood, 1);
		if (mode[me] & M_BOTH) Towards(red[me ^ 1], blood, 1);
	}
	e->fade = b->state == D_COMES || b->state == D_LEAVES || b->state == D_APPEARS || b->state == D_DIES ? b->a.flags & 3 : 0;
	e->show = 1;
	AnimTick(&e->half);
	AnimTick(&b->a);
}

/* both together */
void DancerBar(void)
{
	ENEMY	*e;
	int		i;

	g_boss_full = Health();
	for (i = g_boss = 0, e = g_enemy; i < NUM_ENEMIES; i++, e++) if (e->kind == E_DANCER && e->way < 2) g_boss += e->b.health;
}

/* ---- the ball --------------------------------------------------------------------------------------------------------------- */
/* s->angle = who has sent it, s->over = its age, or ticks to wait. s->b.state: */
#define S_FLIES		2
#define S_GOES		4
#define S_ENDS		12
#define S_ENDING	8
#define S_BACK		1				/* the sword sent it back */
#define S_WAITS		16
#define S_FOUND		32				/* it has turned towards the hero, and gets faster */

static void BallEnds(STAR *s)
{
	AnimStart(&s->b.a, s->b.a.spr, D_BALL_HITS);
	s->b.state |= S_ENDS;
}

static void BallGone(STAR *s)
{
	mode[s->angle] &= ~M_BALL;
	s->used = 0;
}

/* turns it by 4, on the shorter way */
static void BallTurns(STAR *s)
{
	int n = s->angle, a = AimAt((to_x[n] >> 16) - (s->b.x >> 16), (to_y[n] >> 16) - (s->b.y >> 16)), d;

	turn[n] &= 255;
	d = a - turn[n];
	if (Abs(d) <= 4 || Abs(d) >= 252)
	{
		s->b.state |= S_FOUND;
		turn[n] = a;
	}
	else if ((d > 0) == (Abs(d) < 128)) turn[n] += 4;
	else turn[n] -= 4;
}

static int Limit(int n) { return n > FAST ? FAST : n < -FAST ? -FAST : n; }

static void BallFlies(STAR *s)
{
	int		n = s->angle, hit;
	HERO	*h = &g_hero;

	if (s->b.state & S_WAITS)						/* it goes on in its direction first, and longer when he is near */
	{
		if (--s->over == 0)
		{
			if (Abs(s->b.x - h->x) < PX(76) && Abs(s->b.y - h->y + PX(32)) < PX(76)) s->over = 1;
			else
			{
				s->b.state &= ~S_WAITS;
				to_x[n] = h->x;
				to_y[n] = h->y - PX(32);
			}
		}
	}
	else if (!(s->b.state & S_FOUND)) BallTurns(s);
	else
	{
		more_x[n] = Limit(more_x[n] + Mul(0x3990, Cos(turn[n])));
		more_y[n] = Limit(more_y[n] + Mul(0x3990, Sin(turn[n])));
	}
	s->b.vx = Mul(FAST, Cos(turn[n])) + more_x[n];
	s->b.vy = Mul(FAST, Sin(turn[n])) + more_y[n];
	s->b.x += s->b.vx;
	s->b.y -= s->b.vy;

	hit = StarTouchesHero(s, 0);
	if (hit == BOX_WEAPON)
	{
		Sound(SND_HIT);
		s->b.state |= S_BACK;
		s->b.flags ^= F_LEFT;
		turn[n] = AimAt((at_x[n] >> 16) - (s->b.x >> 16), ((at_y[n] - PX(16)) >> 16) - (s->b.y >> 16));
		s->b.vx = Mul(RETURNS, Cos(turn[n]));
		s->b.vy = Mul(RETURNS, Sin(turn[n]));
		more_x[n] = more_y[n] = 0;
		Effect(FX_CLANK, g_hit_x, g_hit_y, (h->flags & F_LEFT) != 0, 0);
	}
	else if (hit == BOX_GUARD)
	{
		Sound(SND_CLANK);
		Effect(FX_CLANK, g_hit_x, g_hit_y, (h->flags & F_LEFT) != 0, 0);
		BallEnds(s);
	}
	else if (hit == BOX_BODY)
	{
		Sound(SND_BALL_HITS);
		Effect(FX_HIT, g_hit_x, g_hit_y, 0, 0);
		HeroHurt(1, g_hit_x, 0);
		BallEnds(s);
	}
}

/* on its way back */
static void BallReturns(STAR *s)
{
	ENEMY	*e;
	OBJECT	*o;
	int		i;

	s->b.x += s->b.vx;
	s->b.y -= s->b.vy;
	for (i = 0, e = g_enemy; i < NUM_ENEMIES; i++, e++)
		if (e->kind && !(e->b.flags & F_HURT) && HitTest(&e->b, BOX_BODY, &s->b, BOX_WEAPON)) break;
	if (i == NUM_ENEMIES || e->kind != E_DANCER) return;
	/* the platforms and lanterns are between the two in the original's list: they protect the second one */
	if (i) for (i = 0, o = g_object; i < NUM_OBJECTS; i++, o++)
		if ((o->kind == OB_PLATFORM || (o->kind == OB_HANGING && !(o->way & 28))) && !(o->b.flags & F_HURT) && HitTest(&o->b, BOX_BODY, &s->b, BOX_WEAPON)) return;
	Sound(SND_HIT);
	Effect(FX_HIT, g_hit_x, g_hit_y, 0, 0);
	e->b.flags |= F_HURT;
	e->b.health -= 4;
	BallEnds(s);
}

void SoulTick(STAR *s)
{
	/* where her hand is, for each picture */
	static u_char	hand_x[11] = { 15, 15, 15, 15, 14, 14, 37, 37, 37, 37, 37 }, hand_y[11] = { 102, 102, 102, 102, 65, 65, 65, 65, 65, 65, 65 };
	int				n, x, y;

	if (s->b.flags & F_NEW)
	{
		if (s->angle & 128) s->b.flags |= F_LEFT;
		s->angle &= 1;
		n = s->angle;
		AnimStart(&s->b.a, EnemySet(E_DANCER), D_BALL);
		s->b.flags &= ~F_NEW;
		turn[n] = s->b.flags & F_LEFT ? 128 : 0;
		s->b.vx = s->b.vy = s->b.state = s->over = 0;
		more_x[n] = more_y[n] = 0;
	}
	n = s->angle;
	if (!(s->b.state & S_FLIES))
	{
		if (who[n]->b.flags & F_HURT)
		{
			if (who[n]->b.health <= 0) mode[0] &= ~M_BALL, mode[1] &= ~M_BALL;
			BallGone(s);
			return;
		}
		s->b.x = at_x[n] + (s->b.flags & F_LEFT ? -PX(hand_x[s->b.a.step]) : PX(hand_x[s->b.a.step]));
		s->b.y = at_y[n] - PX(hand_y[s->b.a.step]);
	}
	else if (s->b.state & S_GOES)
	{
		if (s->b.a.ended)
		{
			s->b.state &= ~S_GOES;
			AnimStart(&s->b.a, s->b.a.spr, D_BALL_GROWS);
		}
	}
	else if (s->b.state & S_ENDING)
	{
		if (s->b.a.ended) { BallGone(s); return; }
	}
	else if (s->b.state & S_BACK) BallReturns(s);
	else BallFlies(s);

	if (s->b.state & S_FLIES)
	{
		x = s->b.x - g_view_x;
		y = s->b.y - g_view_y;
		if (x < 0 || x > PX(320) || y < -PX(10) || y > PX(224)) { BallGone(s); return; }
	}
	else s->over++;
	AnimTick(&s->b.a);
	if (!(s->b.state & S_FLIES) && s->b.a.anim != D_BALL_FLIES && s->b.a.ended)
	{
		AnimStart(&s->b.a, s->b.a.spr, D_BALL_FLIES);
		s->b.state |= S_FLIES | S_WAITS;
		s->over = 14;
		Sound(SND_BEAM);
	}
}

void SoulDraw(STAR *s, int x, int y)
{
	SPRITES	*set = s->b.a.spr;
	int		size = ONE, angle = 0;

	if (!set) return;
	if (!(s->b.state & S_FLIES)) size = s->over * 0x888 >> 4;
	else
	{
		angle = AimAt(((s->b.x + s->b.vx) >> 16) - (s->b.x >> 16), ((s->b.y - s->b.vy) >> 16) - (s->b.y >> 16));
		if (s->b.a.anim == D_BALL_FLIES) angle += 64;
	}
	SpriteFree(&s->b.a, x, y, 0, size, size, -angle & 255, set->clut[s->b.state & S_BACK ? 6 : 3], 0);
}

/* ---- the fire on a platform ----------------------------------------------------------------------- */
/* s->angle = the platform, s->fade = 0: not yet  1 to 4: it gets thinner, s->over = ticks until the next */

void FlamesTick(STAR *s)
{
	OBJECT *o = &g_object[s->angle];

	if (s->b.flags & F_NEW)
	{
		AnimStart(&s->b.a, EnemySet(E_DANCER), D_FLAMES);
		s->b.flags &= ~F_NEW;
		s->fade = 0;
		s->over = 34;
		o->v[FIRE] = 1;
	}
	if (!s->fade)
	{
		if (--s->over) return;
		s->fade = 1;
		s->over = 25;
	}
	s->b.x = o->b.x + PX(48);
	s->b.y = o->b.y + PX(16);
	if (!--s->over)
	{
		if (s->fade == 4)
		{
			o->v[FIRE] = 3;
			s->used = 0;
			return;
		}
		s->fade++;
		s->over = 8;
	}
	if (s->fade < 4 && StarTouchesHero(s, 1) == BOX_BODY)
	{
		Effect(FX_HIT, g_hit_x, g_hit_y, 0, 0);
		HeroHurt(1, g_hit_x, 0);
	}
	AnimTick(&s->b.a);
}

/* ---- drawing ----------------------------------------------------------------------------------------- */

void DancerDraw(ENEMY *e)
{
	SPRITES	*s = e->b.a.spr;
	int		x = (e->b.x >> 16) - g_cam_x, y = (e->b.y >> 16) - g_cam_y, left = (e->b.flags & F_LEFT) != 0, i;

	/* the shadow is in front of her on every second tick */
	if (e->hop) return;
	g_z = g_clock & 1 ? Z_BEHIND + 1 : Z_NEAR;
	if (e->way == 2) SpriteDraw(&e->b.a, x, y, 0, s->clut[4 + e->next], 0);
	else
	{
		for (i = 0; i < 2; i++) ColoursPut(s->clut[4 + i], red[i]);
		SpriteFree(&e->half, x, y, left, ONE * 3 / 2, ONE, 0, s->clut[e->b.flags & F_HURT ? 4 + e->way : 1], e->fade);
		g_z = Z_SPRITES;
		SpriteDraw(&e->b.a, x, y, left, s->clut[0], e->fade);
	}
	g_z = Z_SPRITES;
}
