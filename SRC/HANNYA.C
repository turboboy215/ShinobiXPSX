/*
	HANNYA.C - stage 7-2: the Hannya, a mask that floats in the temple garden, and
	the garden's objects. They work like the original's routines from 0x060A01D2 to
	0x060A1C10 and from 0x0605C818 to 0x0605D1AE.

	He floats from side to side and then does one of three things:
	  turns once around and throws his two horns
	  spins and flies at the hero, and bounces off the edges of the garden
	  makes it dark and lets pillars of fire come out of the ground, everywhere
	  but below himself
	Only his mouth can be hurt. The rest of the face stops the sword from both sides.
*/
#include "GAME.H"

#define PX(n)		((n) << 16)

static int Abs(int n) { return n < 0 ? -n : n; }

/* ---- his colours ---------------------------------------------------------- */
/* all 256 of them fade to others, one step of 32 at a time */
#define HIS_USUAL	0
#define HIS_GHOST	1				/* when he comes, and when he dies */
#define HIS_DARK	2

static u_short	colours[256];
static int		new_colours;

static u_short *Colours(int which) { return (u_short *)((char *)g_stage + g_stage->boss_colours) + which * 256; }

static void SetColours(int which)
{
	memcpy(colours, Colours(which), sizeof(colours));
	new_colours = 1;
}

static void FadeColours(int which)
{
	u_short	*to = Colours(which);
	int		i, bit, d, c;

	for (i = 0; i < 256; i++)
	{
		c = colours[i];
		if (c == to[i]) continue;
		for (bit = 0; bit < 15; bit += 5)
		{
			d = (to[i] >> bit & 31) - (c >> bit & 31);
			if (d > 0) c += 1 << bit;
			else if (d < 0) c -= 1 << bit;
		}
		colours[i] = c;
		new_colours = 1;
	}
}

static void WhiteColours(void)
{
	int i;

	for (i = 0; i < 256; i++) colours[i] = Colours(HIS_USUAL)[i] ? 0xffff : 0;
	new_colours = 1;
}

/* ---- the Hannya --------------------------------------------------------------- */
enum								/* e->b.state, also the animation */
{
	H_COMES = 0, H_FLOATS = 1, H_HORNS = 2, H_HORNS_END = 3, H_FLIES = 4,
	H_TURNS = 5, H_FIRE = 6, H_DIES = 7,
	H_SMOKE = 10, H_BIT = 11		/* not he, but what is left of him: an ENEMY each */
};
#define A_HORN		8
#define A_PILLAR	9

/* there is only one of him */
static int	hidden;					/* 4 = not to be seen, 3 to 1 = see-through */
static int	angle;
static int	part;					/* of what he is doing */
static int	middle;					/* fixed: how high he floats */
static int	swing, swing_speed;		/* fixed: 128 = once up and down */
static int	hurt_time;
static int	plan;					/* 1 = only float, else what comes next */
#define PLAN_TURN	0x8000			/* he had to turn around for it */
static int	hurried;				/* he was hit: he does not only float next time */
static int	turn, turned;			/* the flight: how fast he spins, 256 = one step of angle */
static int	bounced;
static int	column, from, columns, shift;	/* the fire */

static int LookingLeft(ENEMY *e) { return e->b.flags & F_LEFT; }

/* a new swing, of a random length. Returns 1 if he is too near to the edge for it */
static int Swing(ENEMY *e)
{
	/* 128 in the time he needs for 80, 96, 112 or 128 pixels */
	static int speed[4] = { 0x3d666, 0x332aa, 0x2bdb6, 0x26600 };

	if (LookingLeft(e) ? e->b.x < PX(176) : e->b.x > PX(288)) return 1;
	swing_speed = swing_speed >= 0 ? -speed[Rand() >> 8 & 3] : speed[Rand() >> 8 & 3];
	swing = 0;
	return 0;
}

/* two horns, from the forehead at the hero */
static void ThrowHorns(ENEMY *e)
{
	static short	place[2][3] = { { 26, -33, -65 }, { 32, -40, -8 } };	/* from where, and how high he aims */
	BODY			*b;
	int				i, x, to;

	for (i = 0; i < 2; i++)
	{
		x = LookingLeft(e) ? -place[i][0] : place[i][0];
		to = AimAt((g_hero.x >> 16) - ((e->b.x + PX(x)) >> 16),
			((g_hero.y - PX(32)) >> 16) - ((e->b.y + PX(place[i][2])) >> 16));
		b = StarThrow(STAR_HORN, e->b.x + PX(x), e->b.y + PX(place[i][1]), to, 0x60000);
		if (b) b->flags |= e->b.flags & F_LEFT;
	}
	Sound(SND_ENEMY_THROW);
}

/* where he flies now */
#define AT_HERO		0
#define TO_MIDDLE	1
#define OFF_GROUND	2
static void Aim(ENEMY *e, int how)
{
	int x = g_hero.x, y = g_hero.y - PX(32), a;

	if (how == TO_MIDDLE) { x = PX(192); y = middle; }
	a = AimAt((x >> 16) - (e->b.x >> 16), (y >> 16) - (e->b.y >> 16));
	if (how == OFF_GROUND && !(g_hero.flags & F_AIR)) a = e->b.vx >= 0 ? 25 : 89;
	e->b.vx = Mul(0x39900, Cos(a));
	e->b.vy = Mul(0x39900, Sin(a));
}

static void Turn(void)
{
	turned = (short)(turned + turn);				/* once around and further */
	angle = turned >> 8;
}

static void Next(ENEMY *e, int state)
{
	e->b.state = state;
	part = 0;
}

static void Comes(ENEMY *e)
{
	e->timer++;
	switch (part)
	{
	case 0: if (e->timer > 50) { part++; e->timer = 0; } break;
	case 1:
		if (!(e->timer & 15)) hidden--;
		if (!hidden) { part++; e->timer = 0; }
		break;
	case 2: if (e->timer > 40) { part++; e->timer = 0; } break;
	case 3:
		FadeColours(HIS_USUAL);
		if (e->timer <= 33) break;
		e->timer = 0;
		e->b.state = H_FLOATS;
		part = 1;
		Swing(e);
		g_hero.signs &= ~SIGN_FROZEN;
		break;
	}
}

static void Floats(ENEMY *e)
{
	static u_char	acts[16] = { 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
	static u_char	what[16] = { 2, 2, 2, 2, 2, 2, 3, 3, 3, 3, 3, 4, 4, 4, 4, 4 };
	int				d;

	if (!part)
	{
		if (!plan)
		{
			if (acts[Rand() >> 8 & 15] || hurried) { plan = what[Rand() >> 8 & 15]; hurried = 0; }
			else plan = 1;
		}
		if ((plan & 7) == 1)
		{
			if (Swing(e))
			{
				if (!e->b.a.step) e->b.state = H_TURNS;
				return;
			}
			part++;
		}
		else
		{
			if (e->b.a.step) return;				/* he first looks to the side again */
			d = g_hero.x - e->b.x;
			if (!(plan & PLAN_TURN) && ((d < 0 && !LookingLeft(e)) || (d > 0 && LookingLeft(e))))
			{
				plan |= PLAN_TURN;
				e->b.state = H_TURNS;
				return;
			}
			e->timer = 0;
			if ((plan & 7) == 2) Next(e, H_HORNS);
			else if ((plan & 7) == 3) { Next(e, H_FLIES); turn = turned = 0; }
			else if ((plan & 7) == 4) Next(e, H_FIRE);
			return;
		}
	}
	swing += swing_speed;
	if (Abs(swing) > PX(128)) part = plan = 0;
	e->b.x += LookingLeft(e) ? -0x26600 : 0x26600;
	e->b.y = middle - Mul(0x180000, Sin(swing >> 16));
}

/* he leans back, turns forward once, and on the way the horns fly off */
static void Horns(ENEMY *e)
{
	switch (part)
	{
	case 0:
		if (!(e->b.a.flags & 1)) break;
		angle += LookingLeft(e) ? -1 : 1;
		if (Abs(angle) >= 48) part++;
		break;
	case 1:
		angle += LookingLeft(e) ? 8 : -8;
		if (!angle) { e->b.a.step++; ThrowHorns(e); }
		if (Abs(angle) >= 304) part++;
		break;
	case 2:
		if (e->timer++ <= 16) break;
		e->timer = 0;
		angle = 0;
		Next(e, H_HORNS_END);
		break;
	}
}

/* has he reached the edge of the garden? 2 = the ground */
static int AtEdge(ENEMY *e)
{
	if (e->b.x < PX(15) || e->b.x > PX(465) || e->b.y < PX(64)) return 1;
	return e->b.y > PX(224) ? 2 : 0;
}

static void Flies(ENEMY *e)
{
	int edge;

	switch (part)
	{
	case 0: if (e->b.a.flags & 1) part++; break;
	case 1:											/* spins faster and faster */
		turn += LookingLeft(e) ? 64 : -64;
		Turn();
		if (Abs(turn) < 0x1000) break;
		Aim(e, AT_HERO);
		part++;
		bounced = e->timer = 0;
		break;
	case 2:
		Turn();
		if (e->timer++ > 32) { part++; e->timer = 0; }
		break;
	case 3:
		e->timer++;
		Turn();
		e->b.x += e->b.vx;
		e->b.y -= e->b.vy;
		edge = AtEdge(e);
		if (edge)
		{
			Sound(SND_BOUNCE);
			if (e->timer > 60) { Aim(e, TO_MIDDLE); bounced = 1; }
			else Aim(e, edge == 1 ? AT_HERO : OFF_GROUND);
		}
		if (bounced && Abs(e->b.y - middle) < 0xacb00) { part++; bounced = e->timer = 0; }
		break;
	case 4:
		Turn();
		if (Abs(turned) <= 0x1000) part++;
		break;
	case 5:											/* slower and slower, and upright again */
		if (e->b.y >> 16 < middle >> 16) e->b.y += PX(1);
		if (e->b.y >> 16 > middle >> 16) e->b.y -= PX(1);
		if (Abs(turn) >= 0x200) turn += LookingLeft(e) ? -64 : 64;
		Turn();
		if (Abs(turned) > 0x200) break;
		part++;
		e->b.a.step++;
		angle = 0;
		break;
	case 6:
		if (!e->b.a.ended) break;
		Next(e, H_FLOATS);
		plan = 1;
		angle = turn = turned = bounced = e->timer = 0;
		break;
	}
}

/* six columns, 75 pixels apart. One is exactly below him, and there nothing burns */
static void Fire(ENEMY *e)
{
	static u_char	order[8][6] =
	{
		{ 0, 5, 4, 3, 2, 1 }, { 4, 2, 0, 1, 3, 5 }, { 5, 3, 1, 0, 2, 4 }, { 0, 2, 4, 5, 3, 1 },
		{ 1, 3, 5, 4, 2, 0 }, { 3, 0, 4, 1, 5, 2 }, { 2, 5, 1, 4, 0, 3 }, { 5, 2, 0, 4, 3, 1 }
	};
	int				x = e->b.x >> 16, c;

	switch (part)
	{
	case 0:
		FadeColours(HIS_DARK);
		if (e->timer++ > 80) part++;
		if (e->timer == 1) Sound(SND_DARK);
		break;
	case 1:
		column = (x - 8) / 75;
		shift = column * 75 - x + 45;
		if (column < 0) column = 0;
		if (column > 5) column = 5;
		from = Rand() >> 8 & 7;
		part++;
		e->timer = columns = 0;
		break;
	case 2:
		if (!e->timer)
		{
			do
			{
				if (columns >= 6) { part++; return; }
				c = order[from][columns++];
			}
			while (c == column);
			StarThrow(STAR_FIRE, PX(45 + c * 75 - shift), PX(288), 0, 0);
			e->timer = 5;
		}
		e->timer--;
		break;
	case 3: if (e->timer++ > 94) { part++; e->timer = 0; } break;
	case 4:
		FadeColours(HIS_USUAL);
		if (e->timer++ > 32) part++;
		break;
	case 5:
		Next(e, H_FLOATS);
		plan = 1;
		e->timer = 0;
		break;
	}
}

static void Smoke(ENEMY *e, int x, int y, int wait)
{
	ENEMY *s = EnemyAdd(E_HANNYA, x, y, 1, ITEM_NONE);

	if (s) s->count = wait;
}

/* a bit of him flies off */
static void Bit(ENEMY *e)
{
	int		a = Rand() >> 8 & 255, c = Mul(0x20000, Cos(a)), s = Mul(0x20000, Sin(a)), far = (Rand() >> 8 & 31) + 7;
	ENEMY	*b;

	b = EnemyAdd(E_HANNYA, e->b.x + far * c, e->b.y - far * s, (Rand() >> 8 & 3) * 4 + 2, ITEM_NONE);
	if (!b) return;
	b->b.vx = c;
	b->b.vy = -s;									/* these go down with it */
}

static void Dies(ENEMY *e)
{
	static short	place[10][3] =
	{
		{ 0, 10, 0 }, { 26, 27, 16 }, { 40, -7, 8 }, { 9, -20, 32 }, { -10, 45, 24 },
		{ 50, 30, 4 }, { 32, 50, 12 }, { 25, -40, 20 }, { -14, 0, 28 }, { 20, 0, 36 }
	};
	int				i;

	if (!(g_clock & 1)) FadeColours(HIS_GHOST);
	if (e->b.a.flags & 1)
	{
		e->b.a.flags &= ~1;
		for (i = 0; i < 10; i++) Smoke(e, e->b.x + PX(place[i][0]), e->b.y + PX(place[i][1]), place[i][2]);
	}
	if (e->b.a.flags & 2) { Bit(e); Bit(e); }
	if (!e->b.a.ended) return;
	e->kind = 0;
	g_clear = 1;
}

/* the smoke, and the bits of him */
static void RestTick(ENEMY *e)
{
	int first = e->b.flags & F_NEW;

	if (first)
	{
		e->b.state = (e->way & 3) == 1 ? H_SMOKE : H_BIT;
		AnimStart(&e->b.a, EnemySet(E_HANNYA), e->b.state);
		e->b.flags &= ~F_NEW;
	}
	e->show = 0;
	if (e->b.state == H_SMOKE)
	{
		if (e->count-- > 0) return;
		if (e->b.a.ended) { e->kind = 0; return; }
		AnimTick(&e->b.a);
		e->fade = e->b.a.flags & 3;
	}
	else
	{
		e->b.x += e->b.vx;
		e->b.y += e->b.vy;
		e->b.vx = Mul(e->b.vx, 0xfd00);
		e->b.vy += 0x3000;
		if (e->b.vy > PX(5)) e->b.vy = PX(5);
		if (e->timer++ > 96) { e->kind = 0; return; }
		e->b.a.step = e->way >> 2 & 3;
		AnimTick(&e->b.a);
		e->fade = 1;								/* the original shows them on every second tick */
	}
	e->show = 1;
}

static void Hurt(ENEMY *e)
{
	if (g_clock & 1) WhiteColours(); else SetColours(HIS_USUAL);
	hurried = 1;
	if (hurt_time++ <= 32) return;
	hurt_time = 0;
	SetColours(HIS_USUAL);
	e->b.flags &= ~F_HURT;
	if (e->b.health > 0) return;
	angle = 0;
	e->b.flags |= F_HURT;
	e->b.state = H_DIES;
	EnemyNewState(e);
	StarsEnd();
	g_hero.signs |= SIGN_FROZEN;
}

/* what he touches with the horns gets hurt, and no guard helps */
static void Touch(ENEMY *e)
{
	HERO *h = &g_hero;

	if (h->safe || (h->flags & F_HURT) || (h->signs & (SIGN_AUTO | SIGN_FROZEN))) return;
	if (!HitTest(&e->b, BOX_WEAPON, h, BOX_BODY)) return;
	Effect(FX_HIT, g_hit_x, g_hit_y, 0, 0);
	HeroHurt(1, g_hit_x, 0);
	Sound(SND_HERO_HIT);
}

void HannyaTick(ENEMY *e)
{
	static u_char health[3] = { 15, 20, 25 };

	if (e->way & 3) { RestTick(e); return; }
	if (e->b.flags & F_NEW)
	{
		AnimStart(&e->b.a, EnemySet(E_HANNYA), H_COMES);
		AnimTick(&e->b.a);
		e->b.flags = F_LEFT;
		e->b.health = g_boss_full = health[g_level];
		SetColours(HIS_GHOST);
		hidden = 4;
		middle = e->b.y;
		angle = part = swing = swing_speed = hurt_time = plan = hurried = 0;
		turn = turned = bounced = 0;
		g_hero.signs |= SIGN_FROZEN;
	}
	g_boss = e->b.health;
	if (!(e->b.flags & F_HURT) && !(e->b.state == H_FLIES && (part == 1 || part == 5))) Touch(e);
	if (!(e->b.flags & F_HURT) && e->b.state != H_FIRE) HeroHitsEnemy(e);
	if ((e->b.flags & F_HURT) && e->b.state != H_DIES) Hurt(e);
	switch (e->b.state)
	{
	case H_COMES:		Comes(e); break;
	case H_FLOATS:		Floats(e); break;
	case H_HORNS:		Horns(e); break;
	case H_HORNS_END:	angle = 0; if (e->b.a.ended) { Next(e, H_FLOATS); plan = 1; } break;
	case H_FLIES:		Flies(e); break;
	case H_TURNS:		if (e->b.a.ended) { e->b.flags ^= F_LEFT; Next(e, H_FLOATS); } break;
	case H_FIRE:		Fire(e); break;
	case H_DIES:		Dies(e); break;
	}
	if (!e->kind) return;
	EnemyNewState(e);
	e->show = hidden < 4;
	e->fade = hidden;
	if (e->show) AnimTick(&e->b.a);
}

void HannyaDraw(ENEMY *e)
{
	SPRITES	*s = e->b.a.spr;
	RECT	r;
	int		x = (e->b.x >> 16) - g_cam_x, y = (e->b.y >> 16) - g_cam_y;

	if (new_colours)
	{
		setRECT(&r, 0, 255, 256, 1);
		LoadImage(&r, (u_long *)colours);
		new_colours = 0;
	}
	if (e->b.state == H_SMOKE)
	{
		g_z = Z_NEAR;
		SpriteDraw(&e->b.a, x, y, 0, s->clut[1], e->fade);
		g_z = Z_SPRITES;
	}
	else if (e->b.state == H_BIT) SpriteFree(&e->b.a, x, y, 0, ONE, ONE, e->timer * 8, s->clut[0], e->fade);
	else SpriteFree(&e->b.a, x, y, LookingLeft(e) != 0, ONE, ONE, angle, s->clut[0], e->fade);
}

/* ===================================================================== */
/* the garden                                                             */

/* animations of the object set */
#define A_BAMBOO	0				/* two steps: the pipe, and what it hangs on */
#define A_LAMP		1				/* two steps: the foot, the upper part */
#define A_CLOUD		2				/* two kinds */
#define A_LEAF		3
/* its colour tables */
#define CL_BAMBOO	0
#define CL_CLOUD	1
#define CL_LEAF		2
#define CL_FOOT		3
#define CL_LAMP		4				/* with light, and dark */

/* a bamboo pipe that fills with water, tips over, and knocks when it swings back.
   v: 0 = angle */
static void PipeTick(OBJECT *o)
{
	if (o->b.flags & F_NEW)
	{
		ObjStart(o, A_BAMBOO, 0);
		o->b.state = 0;
		o->v[0] = 24;
	}
	switch (o->b.state)
	{
	case 0: o->v[0] = 24; if (++o->timer > 900) { o->timer = 0; o->b.state++; } break;
	case 1: if (--o->v[0] < -24) { o->timer = 0; o->b.state++; } break;
	case 2: if (++o->timer > 24) { o->timer = 0; o->b.state++; } break;
	case 3:
		o->v[0] += 3;
		if (o->v[0] <= 24) break;
		o->timer = o->b.state = 0;
		Sound(SND_TREE);							/* bamboo on stone */
		break;
	}
}

/* a stone lantern. The sword cuts the upper part off: it slides down and leans over, and
   its light goes out. b.vy = speed. v: 0, 1 = place of the foot, 2 = angle * 256,
   3 = how long the light stays on and off, -1 = out, 4 = 1 or -1 (dark) */
static void LampTick(OBJECT *o)
{
	BODY	*b = &o->b;
	int		slash;

	if (b->flags & F_NEW)
	{
		ObjStart(o, A_LAMP, 0);
		o->v[0] = b->x >> 16;
		o->v[1] = b->y >> 16;
		o->v[4] = 1;
		b->state = 0;
	}
	switch (b->state)
	{
	case 0:
		b->a.step = 0;
		AnimTick(&b->a);
		if (!ObjSlashed(o)) break;
		slash = HeroSlash();
		if (slash == 4 || slash == 5) break;
		Effect(FX_HIT, g_hit_x, g_hit_y, 0, 0);
		Sound(SND_CRATE);
		b->flags |= F_HURT;
		b->vy = 0;
		o->v[3] = 0x100;
		b->state++;
		break;
	case 1:
		b->vy += 0x800;
		b->x -= b->vy;
		b->y += b->vy;
		if ((b->y >> 16) - o->v[1] <= 16) break;
		b->vy = o->v[2] = 0;
		b->state++;
		Sound(SND_LANTERN);
		break;
	case 2:
		b->vy -= 8;
		o->v[2] += b->vy;
		if (o->v[2] >= -0x2000) break;
		b->state++;
		Sound(SND_LANTERN);
		break;
	}
	if (o->v[3] < 0) { o->v[4] = -1; return; }
	if (++o->timer >= o->v[3] >> 8)
	{
		o->v[4] = -o->v[4];
		o->timer = 0;
		if (o->v[3] < 0x100) o->v[4] = 1;
	}
	if (o->v[3] && (o->v[3] += 24) > 0x1800) o->v[3] = -1;
}

static void LampDraw(OBJECT *o, SPRITES *s)
{
	ANIM	a;
	PART	*p;
	int		x = (o->b.x >> 16) - g_cam_x, y = (o->b.y >> 16) - g_cam_y;

	AnimStart(&a, s, A_LAMP);
	a.step = 1;
	AnimTick(&a);
	p = PARTS(s) + FRAMES(s)[a.frame].first;		/* it leans over to its lower left corner */
	PieceDraw(s, p->tex, x - 4, y - 16, p->x + 3, p->y + 20, p->flip, ONE, ONE, o->v[2] >> 8,
		s->clut[o->v[4] < 0 ? CL_LAMP + 1 : CL_LAMP], 0);
	a.step = 0;										/* the foot is in front, so it comes last */
	AnimTick(&a);
	SpriteDraw(&a, o->v[0] - g_cam_x, o->v[1] - g_cam_y, 0, s->clut[CL_FOOT], 0);
}

/* clouds do not move with the camera */
static void CloudTick(OBJECT *o)
{
	if (o->b.flags & F_NEW) ObjStart(o, A_CLOUD, o->way & 1);
	o->b.x -= o->way & 1 ? 0x3000 : 0x4000;
	if (o->b.x < -PX(160)) o->b.x = PX(640);
	AnimTick(&o->b.a);
}

/* way 0 lets four leaves go now and then, way 1 is a leaf. v: 0 = angle, 1 = behind the hero */
static void LeafTick(OBJECT *o)
{
	OBJECT	*n;
	int		i, a, speed;

	if (o->b.flags & F_NEW) ObjStart(o, A_LEAF, 0);
	if (o->way & 1)
	{
		o->b.x += o->b.vx;
		o->b.y += Mul(o->b.vy / 2, Sin(o->v[0]++)) - o->b.vy;
		if (o->b.x < -PX(16) || o->b.x > PX(512) || o->b.y < -PX(16) || o->b.y > PX(512)) o->kind = 0;
		else AnimTick(&o->b.a);
		return;
	}
	if (o->timer) { o->timer--; return; }
	for (i = 0; i < 4; i++)
	{
		a = Rand() >> 8 & 255;
		n = ObjectAdd(OB_LEAF, PX(g_stage->width), PX(a), 1, ITEM_NONE);
		if (!n) continue;
		a = (Rand() >> 8 & 15) + 140;
		speed = (Rand() >> 8 & 0x1fff) + 0xa000;
		n->b.vx = Mul(speed, Cos(a));
		n->b.vy = Mul(speed, Sin(a));
		n->v[0] = Rand() >> 8 & 255;
		n->v[1] = Rand() >> 8 & 1;
	}
	o->timer = (Rand() >> 8 & 31) + 32;
}

void GardenObject(OBJECT *o)
{
	switch (o->kind)
	{
	case OB_PIPE:	PipeTick(o); break;
	case OB_LAMP:	LampTick(o); break;
	case OB_CLOUD2:	CloudTick(o); break;
	case OB_LEAF:	LeafTick(o); break;
	}
}

void GardenObjectDraw(OBJECT *o, SPRITES *s)
{
	int		x = (o->b.x >> 16) - g_cam_x, y = (o->b.y >> 16) - g_cam_y;

	switch (o->kind)
	{
	case OB_PIPE:
		g_z = Z_FAR;
		o->b.a.step = 1;
		AnimTick(&o->b.a);
		SpriteDraw(&o->b.a, x, y, 0, s->clut[CL_BAMBOO], 0);
		o->b.a.step = 0;
		AnimTick(&o->b.a);
		SpriteFree(&o->b.a, x, y - 6, 0, ONE, ONE, o->v[0], s->clut[CL_BAMBOO], 0);
		break;
	case OB_LAMP: LampDraw(o, s); break;
	case OB_CLOUD2:
		g_z = Z_CLOUDS;
		SpriteDraw(&o->b.a, o->b.x >> 16, (o->b.y >> 16) + 8, 0, s->clut[CL_CLOUD], 2);
		break;
	case OB_LEAF:
		if (!(o->way & 1)) break;
		if (!o->v[1]) g_z = Z_NEAR;
		SpriteFree(&o->b.a, x, y, 0, ONE, ONE, o->v[0], s->clut[CL_LEAF], 0);
		break;
	}
}
