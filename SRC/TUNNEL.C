/*
	TUNNEL.C - what belongs to stage 9-1. The original's routines are at 0x0606E95C (the stage itself),
	0x0609F4B8 (enemy 25, the capsules), 0x0609FF7A (their explosions), 0x0605E7E0 (the posts),
	0x0605EB50 (the cans) and 0x0605ECD0 (the word Jump).

	Capsules rush through the tunnel, from the right to the left. The front kills whoever it hits, but
	he can stand on top of one and go along. A capsule starts when he passes certain places, and
	the light in the wall behind runs before it comes. Some posts stand in the way. A dive with the
	sword, or a landing on top, pushes them down for a while.
*/
#include "GAME.H"

#define PX(n)		((n) << 16)
#define SPEED		0x3bf60					/* of a capsule: 3.75 pixels a tick */

/* the ways of enemy 25. The others are all invisible: capsules start there */
#define W_CAPSULE	0
#define W_BURSTS	12
#define W_LIGHT		13						/* there is one. It changes the colours */

/* e->mode at the places where they start */
#define M_RUNS		1						/* he was there, and now one comes after another */
#define M_NEAR		2						/* he has come from the left */

/* the rows of colours in the stage's file */
#define L_DARK		0
#define L_GLOWS		1
#define L_WALL		2
#define L_RUNS		3						/* 16 times 128 */

static int		comes;						/* a capsule is on its way: the light runs */
static int		running;					/* the light has been on in the last tick */
static u_short	glow[256], wall[256];		/* the colours in video memory */
static int		glows, new_glow, new_wall;

/* the red lamps are one colour of the first layer, number 190: the 14th in the 11th group of 16 */
#define LAMPS		11
#define LAMP		14
static u_short	lamp[16];

static u_short *Colours(int which) { return (u_short *)((char *)g_stage + g_stage->boss_colours) + which * 256; }

/* ---- the stage ------------------------------------------------------------------------------- */

void TunnelStart(void)
{
	comes = running = glows = 0;
	if (g_stage->number != STAGE_9_1) return;
	memcpy(glow, Colours(L_DARK), sizeof(glow));
	memcpy(wall, Colours(L_WALL), sizeof(wall));
	new_glow = new_wall = 1;
	ColoursGet(g_stage->layer[0].clut + LAMPS, lamp);
}

void TunnelTick(void)
{
	HERO	*h = &g_hero;
	int		d;

	if (h->x > PX(12176) && h->y < PX(164)) h->signs |= SIGN_AUTO;
	g_camera_lock &= ~LOCK_LOOK_DOWN;
	if (h->y > PX(776)) g_camera_lock |= LOCK_LOOK_DOWN;
	/* down in the tunnel you see more of what is above him */
	d = (h->y >= PX(704) ? PX(200) : PX(100)) - g_highest;
	g_highest += d > PX(3) ? PX(3) : d < -PX(3) ? -PX(3) : d;
}

/* one step of 32 nearer. Returns 1 when they are the same */
static int Nearer(u_short *now, u_short *there)
{
	int i, k, a, b, c, same = 1;

	for (i = 1, now++, there++; i < 256; i++, now++, there++)
	{
		if (*now == *there) continue;
		for (k = 0, c = *now; k < 15; k += 5)
		{
			a = c >> k & 31;
			b = *there >> k & 31;
			if (a < b) c += 1 << k;
			else if (a > b) c -= 1 << k;
		}
		*now = c;
		if (c != *there) same = 0;
	}
	return same;
}

static void Lights(void)
{
	if (g_clock & 1)
	{
		if (Nearer(glow, Colours(glows ? L_DARK : L_GLOWS))) glows ^= 1;
		new_glow = 1;
	}
	if (comes)
	{
		memcpy(wall, Colours(L_RUNS) + (g_clock >> 1 & 15) * 128, 256);
		wall[0] = 0;
		comes = 0;
		running = new_wall = 1;
	}
	else if (running)
	{
		memcpy(wall, Colours(L_WALL), sizeof(wall));
		running = 0;
		new_wall = 1;
	}
}

static void RowPut(int clut, u_short *from)
{
	RECT r;

	setRECT(&r, (clut & 63) * 16, clut >> 6, 256, 1);
	LoadImage(&r, (u_long *)from);
}

void TunnelDraw(void)
{
	static u_char	red[4] = { 31, 24, 16, 8 };

	if (new_glow) RowPut(EnemySet(E_CAPSULE)->clut[0], glow);
	if (new_wall) RowPut(g_stage->layer[1].clut, wall);
	new_glow = new_wall = 0;
	lamp[LAMP] = red[g_clock & 3] | 0x8000;
	ColoursPut(g_stage->layer[0].clut + LAMPS, lamp);
}

/* ---- the capsules ------------------------------------------------------------------------------ */

static void Blast(ENEMY *e, int dx, int dy, int delay) { StarThrow(STAR_BIG_BLAST, e->b.x + PX(dx), e->b.y + PX(dy), delay, 0); }

static void CapsuleTick(ENEMY *e)
{
	static signed char	blast[11][3] =				/* where, and how many ticks later */
	{
		{ 0, 48, 1 }, { 0, -48, 8 }, { 64, 48, 8 }, { -64, -48, 8 }, { 64, 0, 16 }, { -64, 0, 16 }, { 64, 48, 1 },
		{ -64, -48, 1 }, { -80, -16, 16 }, { -80, 64, 1 }, { -96, 80, 1 }
	};
	static OBJECT		solid;						/* the same rules as for objects */
	BODY				*b = &e->b;
	HERO				*h = &g_hero;
	int					d = b->x - g_view_x - PX(160), i, on = 0;

	if (b->x < g_view_x - PX(512) || b->x > g_view_x + PX(1024)) { e->kind = 0; return; }
	if (d > PX(640) || d < -PX(640)) { b->x -= SPEED; return; }
	if (d > PX(160)) comes = 1;
	if (h->health > 0)
	{
		solid.b = *b;
		on = ObjHeroOn(&solid);
	}
	b->x -= SPEED;
	if (on == 2) h->slide -= SPEED;
	if (HitTest(b, BOX_WEAPON, h, BOX_BODY))
	{
		for (i = 0; i < 11; i++) Blast(e, blast[i][0], blast[i][1], blast[i][2]);
		e->way = W_BURSTS;
		e->timer = 0;
		g_shake = 1;
	}
	e->show = 1;
	AnimTick(&b->a);
}

/* He has to come from the left. When he gets past the place one starts, and another one every few
   ticks as long as he stays near. The next one like this is only there when he comes back */
static void PlaceTick(ENEMY *e)
{
	HERO	*h = &g_hero;
	int		d = h->x - e->b.x, way = e->way;

	if (!(e->mode & M_NEAR))
	{
		if (way == 3 ? d <= -PX(208) || d >= -PX(192) : d <= -PX(32) || d >= 0) return;
		e->mode |= M_NEAR;
	}
	if (way == 3 && (d < -PX(208) || d > PX(85))) { e->mode = 0; return; }
	if (!(e->mode & M_RUNS) && (way == 3 ? d > -PX(128) && d < 0 && h->y < PX(585) : d > 0 && d < PX(16)))
	{
		e->timer = 0;
		e->mode |= M_RUNS;
	}
	if (!(e->mode & M_RUNS)) return;
	if (!(e->timer & (way >= 3 && way <= 5 ? 127 : 255)))
	{
		Sound(SND_LIFT);
		EnemyAdd(E_CAPSULE, e->b.x + PX(way == 2 ? 704 : 416), e->b.y, W_CAPSULE, ITEM_NONE);
	}
	if (d < -(way == 3 ? PX(208) : way == 4 || way == 5 ? PX(256) : PX(64)) || (way != 5 && d > (way == 3 ? PX(85) : PX(128)))) e->mode = 0;
	e->timer++;
}

void TankTick(ENEMY *e)
{
	BODY *b = &e->b;

	if (b->flags & F_NEW)
	{
		AnimStart(&b->a, EnemySet(E_CAPSULE), 0);
		b->flags &= ~F_NEW;
		if (e->way) comes = 0;
	}
	if (e->way == W_CAPSULE) CapsuleTick(e);
	else if (e->way == W_LIGHT) Lights();
	else if (e->way != W_BURSTS) PlaceTick(e);
	else if (++e->timer >= 16)
	{
		e->kind = 0;
		g_shake = 0;
	}
	else
	{
		e->show = 1;
		AnimTick(&b->a);
	}
}

void TankDraw(ENEMY *e)
{
	BODY *b = &e->b;

	if (e->way != W_CAPSULE && e->way != W_BURSTS) return;
	g_z = Z_NEAR;
	SpriteDraw(&b->a, (b->x >> 16) - g_cam_x, (b->y >> 16) - g_cam_y, 0, b->a.spr->clut[0], e->way == W_BURSTS ? e->timer >> 2 & 3 : 0);
	g_z = Z_SPRITES;
}

/* s->angle = ticks until it begins. Whoever is there is dead */
void BigBlastTick(STAR *s)
{
	HERO *h = &g_hero;

	if (s->b.flags & F_NEW)
	{
		AnimStart(&s->b.a, EnemySet(E_CAPSULE), 1);
		s->b.flags &= ~F_NEW;
	}
	if (s->angle > 0)
	{
		if (!--s->angle) Sound(SND_EXPLOSION);
		return;
	}
	if (!(h->flags & F_HURT) && !h->safe && !(h->signs & (SIGN_AUTO | SIGN_FROZEN)) && !HitTest(h, BOX_WEAPON, &s->b, BOX_WEAPON) &&
		(HitTest(h, BOX_WEAK, &s->b, BOX_WEAPON) || HitTest(h, BOX_BODY, &s->b, BOX_WEAPON)))
	{
		Effect(FX_HIT, g_hit_x, g_hit_y, 0, 0);
		WeaponHurts(10, g_hit_x, 0);
	}
	AnimTick(&s->b.a);
	if (s->b.a.ended) s->used = 0;
}

void BigBlastDraw(STAR *s, int x, int y)
{
	if (s->angle > 0 || !s->b.a.spr) return;
	g_z = Z_NEAR + 1;
	SpriteDraw(&s->b.a, x, y, 0, s->b.a.spr->clut[0], 0);
	g_z = Z_SPRITES;
}

/* ---- posts, cans, and Jump --------------------------------------------------------------------- */

/* v: 0 = how far it still goes down, 1 = how deep it is, 2 = P_, 3 = ticks it waits, 4 = how far it still goes up */
#define P_DOWN		0
#define P_WAITS		1
#define P_UP		2
#define DEEPEST		64
#define STEP		32
#define PAUSE_TICKS	133

static void PostTick(OBJECT *o)
{
	BODY	*b = &o->b;
	HERO	*h = &g_hero;
	int		on, up = 0, d;

	if (b->flags & F_NEW) { ObjStart(o, 0, 0); o->v[2] = P_WAITS; }
	if (ObjFar(o, 384)) return;
	ObjStopsSword(o);
	on = ObjHeroOn(o);
	if (o->v[2] == P_WAITS)
	{
		if (ObjSlashed(o) && HeroSlash() == 5) { o->v[0] = STEP; o->v[2] = P_DOWN; }
		d = h->x - b->x;
		if (d > -PX(48) && d < PX(48) && (h->flags & F_LANDED))
		{
			o->v[0] = STEP;
			o->v[2] = P_DOWN;
			if (o->v[1] < DEEPEST) Sound(SND_STONE);
		}
	}
	switch (o->v[2])
	{
	case P_DOWN:
		if (o->v[1] >= DEEPEST || !o->v[0]) { o->v[2] = P_WAITS; o->v[3] = PAUSE_TICKS; break; }
		o->v[0]--;
		o->v[1]++;
		up = -PX(1);
		break;
	case P_WAITS:
		if (o->v[3]) { o->v[3]--; break; }
		if (o->v[1] <= 0) break;
		o->v[2] = P_UP;
		o->v[4] = STEP;
		Sound(SND_STONE);
		break;
	case P_UP:
		if (o->v[1] <= 0 || !o->v[4]) { o->v[2] = P_WAITS; o->v[3] = PAUSE_TICKS; break; }
		o->v[1]--;
		o->v[4]--;
		up = PX(1);
		break;
	}
	b->y -= up;
	if (on == 2) h->lift += up;
	AnimTick(&b->a);
}

static void CanTick(OBJECT *o)
{
	static signed char	smoke[6][3] = { { 16, -16, 0 }, { -16, -24, 4 }, { 8, -32, 8 }, { -8, -40, 12 }, { 0, -32, 2 }, { -8, -24, 6 } };
	BODY				*b = &o->b;
	int					i;

	if (b->flags & F_NEW) ObjStart(o, 1, 0);
	if (ObjFar(o, 384)) return;
	if (ObjSlashed(o))
	{
		Sound(SND_BURST);
		for (i = 0; i < 6; i++) Effect(FX_SMOKE, b->x + PX(smoke[i][0]), b->y + PX(smoke[i][1]), 0, smoke[i][2]);
		ItemDrop(o->item, b->x, b->y);
		o->kind = 0;
		return;
	}
	AnimTick(&b->a);
}

void TunnelObject(OBJECT *o)
{
	if (o->kind == OB_POST) PostTick(o);
	else if (o->kind == OB_CAN) CanTick(o);
	else
	{
		if (o->b.flags & F_NEW) ObjStart(o, 2, 0);
		if (!ObjFar(o, 384)) AnimTick(&o->b.a);
	}
}

void TunnelObjectDraw(OBJECT *o, SPRITES *s)
{
	if (o->kind == OB_POST) g_z = Z_NEAR;
	SpriteDraw(&o->b.a, (o->b.x >> 16) - g_cam_x, (o->b.y >> 16) - g_cam_y, 0, s->clut[0], 0);
}
