/*
	FIGHTER.C - the bare-handed fighter, enemy 3. The original's routine is at
	0x0609E330. He takes three hits. He makes a plan from how far away the hero is,
	and jumps back when the hero swings the sword close to him.
*/
#include "GAME.H"

enum								/* e->b.state, also the animation */
{
	K_STAND = 0, K_WALK = 1, K_HOP = 2, K_FLIP_BACK = 3, K_DROP_DOWN = 4, K_HOP_FALL = 5,
	K_HIT = 6, K_DIES = 7, K_CUT = 10, K_KICK = 11, K_BACK_OFF = 12,
	K_JUMP_LAND = 13, K_JUMP_UP = 14, K_IN_AIR = 15
};
enum								/* e->plan */
{
	P_NONE = 0, P_HOP = 1, P_WALK = 2, P_BACK_OFF = 3, P_FLIP = 4, P_HIT = 5, P_DYING = 6,
	P_JUMP = 7, P_DROP = 8
};

#define WALK		0x17fc0
#define PX(n)		((n) << 16)

static int Abs(int n) { return n < 0 ? -n : n; }

/* a speed forwards */
static int Ahead(ENEMY *e, int speed)
{
	return e->b.flags & F_LEFT ? -speed : speed;
}

/* returns 1 if he had to turn */
static int Turn(ENEMY *e)
{
	int before = e->b.flags & F_LEFT;

	EnemyFace(e);
	return (e->b.flags & F_LEFT) != before;
}

static void NewPlan(ENEMY *e, int plan, int state)
{
	e->plan = plan;
	e->b.state = state;
	e->repeats = 0;
}

static void FlipBack(ENEMY *e)
{
	NewPlan(e, P_FLIP, K_FLIP_BACK);
	e->count = 0;
	e->b.vy = 0x4cc00;
}

/* hops forward and kicks */
static void Hop(ENEMY *e)
{
	e->hop = ((Abs(g_hero.x - e->b.x) - PX(16)) >> 16) / 2 / 4 - 5;
	if (e->hop < 2) e->hop = 2;
	if (e->hop > 12) e->hop = 12;
	NewPlan(e, P_HOP, K_HOP);
}

/* if the distance is right, he often does */
static void MaybeHop(ENEMY *e)
{
	int d;

	if (Abs(e->b.y - g_hero.y) >> 19 > 13) return;
	if ((Rand() >> 8) / 10 & 1) return;
	d = Abs(e->b.x - g_hero.x) >> 19;
	if (d < 15 || d >= 20) return;
	EnemyFace(e);
	Hop(e);
}

/* what is around him */
#define ROOF_ABOVE	1
#define END_RIGHT	2
#define END_LEFT	4
#define THIN_FLOOR	8

static int LookAround(ENEMY *e)
{
	int r = 0;

	if (StageKind(e->b.x, e->b.y - PX(64)) == 5) r |= ROOF_ABOVE;
	if (StageKind(e->b.x - PX(80), e->b.y) == 1) r |= END_LEFT;
	if (StageKind(e->b.x + PX(80), e->b.y) == 1) r |= END_RIGHT;
	if (StageKind(e->b.x, e->b.y + PX(4)) == 2) r |= THIN_FLOOR;
	return r;
}

static void MakePlan(ENEMY *e)
{
	int dx = Abs(e->b.x - g_hero.x) >> 19, dy = Abs(e->b.y - g_hero.y) >> 19;
	int around = LookAround(e), left = e->b.flags & F_LEFT;

	e->plan = P_NONE;
	if (dx < 20 && e->b.y - g_hero.y < -PX(64) && (around & THIN_FLOOR)) e->plan = P_DROP;
	else if (dy > 10)
	{
		if (dx < 20 && !(around & ROOF_ABOVE)) e->plan = P_JUMP;
	}
	else if (dx < 8) e->plan = around & (left ? END_LEFT : END_RIGHT) ? P_HOP : P_FLIP;
	else if (dx < 15) e->plan = P_BACK_OFF;
	else if (dx < 20) e->plan = (Rand() >> 8) / 10 & 1 ? P_HOP : P_BACK_OFF;
	else if (dx < 40) e->plan = around & (left ? END_RIGHT : END_LEFT) ? P_NONE : P_WALK;
}

/* returns 1 if he stopped because the hero is behind him */
static int Walk(ENEMY *e, int speed)
{
	int turned = Turn(e);

	if (turned)
	{
		e->plan = P_NONE;
		e->b.state = K_STAND;
		e->b.vx = 0;
	}
	else
	{
		e->b.vx = Ahead(e, speed);
		if (e->b.a.step == 8) e->b.vx = 0;
	}
	if (!(e->b.flags & F_AIR)) MaybeHop(e);
	return turned;
}

/* some animations wait on one picture until he lands */
static int Landed(ENEMY *e)
{
	if (!(e->b.a.flags & 1) || !(e->b.flags & F_LANDED)) return 0;
	e->b.a.flags &= ~1;
	return 1;
}

static void Gone(ENEMY *e)
{
	EnemyDrops(e);
	e->kind = 0;
}

/* returns 1 if he is gone */
static int Think(ENEMY *e)
{
	BODY *b = &e->b;

	if (b->state == K_STAND)
	{
		e->mode = 0;
		if (!e->timer)
		{
			MakePlan(e);
			if (e->plan) e->timer = 8;
		}
		else if (--e->timer == 0) switch (e->plan)
		{
		case P_HOP:
			if (LookAround(e) & ROOF_ABOVE) b->state = K_STAND;
			else Hop(e);
			break;
		case P_WALK:		NewPlan(e, P_WALK, K_WALK); break;
		case P_BACK_OFF:	NewPlan(e, P_BACK_OFF, K_BACK_OFF); break;
		case P_FLIP:		FlipBack(e); break;
		case P_JUMP:		NewPlan(e, P_JUMP, K_JUMP_UP); break;
		case P_DROP:
			NewPlan(e, P_DROP, K_DROP_DOWN);
			b->y += PX(16);							/* through the thin floor */
			b->vy = -0x20000;
			return 0;
		}
	}
	if ((b->flags & F_AIR) && (b->state == K_WALK || b->state == K_BACK_OFF))
	{
		e->plan = P_DROP;
		b->state = K_DROP_DOWN;
		b->vx = 0;
	}
	if (e->plan == P_DROP && b->state == K_DROP_DOWN && Landed(e)) b->a.step++;
	if (e->plan == P_JUMP)
	{
		if (b->state == K_JUMP_UP)
		{
			if ((b->a.flags & 3) == 1) { b->vy = 0xb0000; b->a.flags &= ~1; }
			if ((b->a.flags & 3) == 2) { b->state = K_IN_AIR; b->a.flags &= ~2; return 0; }
		}
		if (b->state == K_IN_AIR)
		{
			b->vx = Ahead(e, 0x9000);
			if (b->vy < 0) b->state = K_JUMP_LAND;
			e->count++;
		}
		if (b->state == K_JUMP_LAND && Landed(e)) { b->a.step++; b->vx = 0; }
	}
	/* a sword close to him: away! */
	if (b->state == K_STAND && Abs(b->x - g_hero.x) < PX(120) && Abs(b->y - g_hero.y) < PX(80) && HeroSlash() != 6)
	{
		FlipBack(e);
		return 0;
	}
	if (e->plan == P_HOP)
	{
		if (b->state == K_HOP && (b->a.flags & 1))
		{
			b->vy = 0x26600;
			b->a.flags &= ~1;
			e->mode = 1;
		}
		if (e->mode)
		{
			if (b->air < e->hop) b->vy = 0x26600;
			else { b->state = K_HOP_FALL; e->mode = 0; }
		}
		if (b->state == K_HOP_FALL && Landed(e))
		{
			b->state = K_KICK;
			b->vx = 0;
			e->mode = 0;
			return 0;
		}
		if (b->state == K_KICK) b->vx = Ahead(e, 0x4000);
		if (e->mode) b->vx = Ahead(e, 0x73200);
	}
	if (e->plan == P_WALK && b->state == K_WALK && Walk(e, WALK)) return 0;
	if (e->plan == P_BACK_OFF && b->state == K_BACK_OFF && Walk(e, -WALK)) return 0;
	if (e->plan == P_FLIP && b->state == K_FLIP_BACK)
	{
		if (b->a.flags & 1) b->vx = Ahead(e, -0x43280);
		if (b->flags & F_LANDED) { b->a.step++; b->a.flags &= ~1; b->vx = 0; }
	}
	if (b->state == K_HIT && (b->flags & F_AIR)) b->vx = Ahead(e, -0x13300);
	if (b->state == K_CUT)
	{
		if (e->count >= 63) { Gone(e); return 1; }
		e->count++;
	}
	if (!b->a.ended) return 0;

	b->vx = 0;
	e->timer = 0;
	b->a.ended = 0;
	if (e->plan == P_DYING) { Gone(e); return 1; }
	if (b->state == K_HIT)
	{
		if (b->flags & F_AIR) { b->old_state = K_STAND; return 0; }
		if (b->health <= 0)
		{
			e->count = 0;
			e->plan = P_DYING;
			b->state = e->slash >= 0 && e->slash <= 3 ? K_CUT : K_DIES;
			return 0;
		}
		b->flags &= ~F_HURT;
	}
	if (!e->repeats)
	{
		b->state = K_STAND;
		e->plan = P_NONE;
		MaybeHop(e);
	}
	else { b->old_state = K_STAND; e->repeats--; }
	return 0;
}

void FighterTick(ENEMY *e)
{
	BODY	*b = &e->b;
	int		right = PX(g_stage->width - 32);

	if (b->flags & F_NEW)
	{
		b->state = b->old_state = K_STAND;
		AnimStart(&b->a, EnemySet(E_FIGHTER), K_STAND);
		b->flags &= ~F_NEW;
		b->health = 3;
		e->slash = -1;
	}
	if (EnemyFar(e, PX(256) + 1) && !(b->flags & F_HURT)) return;
	if (b->state == K_STAND) EnemyFace(e);
	if (!(g_hero.flags & F_HURT) && !(b->state == K_HOP_FALL && Abs(g_hero.x - b->x) < PX(24))) EnemyHitsHero(e, 1);
	if (!(b->flags & F_HURT))
	{
		e->slash = -1;
		if (HeroHitsEnemy(e) == 2) e->slash = HeroSlash();
	}
	if (e->plan != P_HIT && e->plan != P_DYING && (b->flags & F_HURT))
	{
		NewPlan(e, P_HIT, K_HIT);
		b->vx = 0;
		b->vy = 0x39900;
		e->mode = 0;
	}
	if (Think(e)) return;

	BodyMove(b);
	if (b->x < PX(32)) b->x = PX(32);
	if (b->x > right) b->x = right;
	BodyGround(b, 3, 6);
	EnemyNewState(e);
	e->show = 1;
	e->fade = b->state == K_DIES ? b->a.flags & 3 : b->state == K_CUT ? e->count >> 4 : 0;
	AnimTick(&b->a);
}
