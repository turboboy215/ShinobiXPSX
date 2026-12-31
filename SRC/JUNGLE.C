/*
	JUNGLE.C - what belongs to stage 6-1. The original's routines are at 0x06058F64 (the gun), 0x06059806
	(the pods), 0x06059998 (the vines), 0x06059C70 and 0x06059DA4 (clouds and mist), 0x06059F0E (leaves),
	0x060596C4 (the shot), and JungleTick is its 0x0606E384.

	The hero can swing on three vines. While he hangs there the vine carries him, and he can only
	jump off or let go. The guns follow him, and nothing breaks them. His sword, and the snakes
	(SNAKE.C), make leaves fly where the trees are.
*/
#include "GAME.H"

#define PX(n)		((n) << 16)

/* the objects' animations. All but the clouds only stand for a list of pictures: the step picks one */
#define A_GUN		0			/* foot, barrel, eye, and the eye when it is red */
#define A_GUN_WHITE	1			/* the same, all white */
#define A_SHOT		2
#define A_POD		3
#define A_CLOUDS	4
#define A_LEAF		5
#define A_VINE		6
#define A_MIST		7

/* their colours, in the order of "colours" in make_ps1_data.py */
#define CL_SKY		0
#define CL_GROUND	1
#define CL_TREES	2
#define CL_WHITE	3

#define TREES		2			/* the layer with the leaves */
#define LENGTH		PX(96)		/* of a vine */

static int Abs(int n) { return n < 0 ? -n : n; }

/* ---- the stage ----------------------------------------------------------------------------------- */

void JungleTick(void)
{
	if (g_view_y > PX(1024)) g_stage->top = 1024;		/* he has climbed down, and there is no way back */
	g_bottom = PX(g_hero.x < PX(2880) ? 512 : 1536);
}

/* ---- leaves --------------------------------------------------------------------------------------- */
/* way 0 is only one, and looks if his sword is in the trees. way 1 is a leaf:
   v: 0 = where it flies, 1 = how far it is turned, 2 = which of two pictures */

void LeavesFly(int x, int y)
{
	static short	place[8][4] = { { 180, 10, 4, 0 }, { 192, 8, 0, 1 }, { 176, 4, 8, 0 }, { 174, 0, 10, 1 },
								{ 200, -4, -8, 0 }, { 208, -8, 0, 1 }, { 184, -10, -4, 0 }, { 196, -11, 0, 1 } };
	OBJECT			*o;
	int				i;

	Sound(SND_LEAVES);
	for (i = 0; i < 8; i++)
	{
		o = ObjectAdd(g_stage->number == STAGE_6_2 ? OB_GROVE_LEAF : OB_TREE_LEAF, x + PX(place[i][1]), y + PX(place[i][2]), 1, ITEM_NONE);
		if (!o) return;
		o->v[0] = place[i][0];
		o->v[1] = (o - g_object) * 16 & 255;
		o->v[2] = place[i][3];
	}
}

static void LeafTick(OBJECT *o)
{
	BODY	*b = &o->b;
	int		slash, x, y;

	if (b->flags & F_NEW) ObjStart(o, A_LEAF, o->v[2]);
	if (o->way & 1)
	{
		b->x += Mul(0x20000, Cos(o->v[0]));
		b->y -= Mul(0x20000, Sin(o->v[0]));
		b->y += Mul(0x16000, Sin(o->v[1]));
		o->v[1] += 2;
		if (++o->timer >= 96) o->kind = 0;
		else AnimTick(&b->a);
		return;
	}
	if (o->timer) { o->timer--; return; }
	slash = HeroSlash();
	if (slash == 4 || slash == 5 || slash == 6 || !HeroSwordAt(TREES, &x, &y)) return;
	LeavesFly(x, y);
	o->timer = 32;
}

/* ---- the gun -------------------------------------------------------------------------------------- */
/* v: 0 = where it points, 64 = 1 of 256   1 = ticks until it is ready again after a shot
   2 = ticks until it shoots   3 = GUN_   4 = shots after the first   5 = how fast it turns */
enum { GUN_WAITS, GUN_AIMS, GUN_SHOOTS };

static void GunAims(OBJECT *o)
{
	BODY	*b = &o->b;
	int		to, now = o->v[0] >> 6;

	to = AimAt((g_hero.x >> 16) - ((b->x + (b->flags & F_LEFT ? PX(20) : -PX(20))) >> 16),
		((g_hero.y - PX(32)) >> 16) - ((b->y - PX(43)) >> 16)) & 255;
	if (to >= 192) to -= 256;
	if (to > 136) to = 136;
	if (to < -20) to = -20;
	if (now == to) o->v[5] = 0;
	else if (now < to) { if ((o->v[5] += 2) > 64) o->v[5] = 64; }
	else if ((o->v[5] -= 2) < -64) o->v[5] = -64;
	o->v[0] += o->v[5];
}

static void GunShoots(OBJECT *o)
{
	int a = o->v[0] >> 6, x = (o->b.x >> 16) + (o->b.flags & F_LEFT ? 20 : -20), y = (o->b.y >> 16) - 43;

	x += Cos(a) * 44 >> 16;
	y -= Sin(a) * 44 >> 16;
	StarThrow(STAR_SHOT, PX(x), PX(y), a, 0x4cc00);
	x += Cos(a) * 16 >> 16;
	y -= Sin(a) * 16 >> 16;
	Effect(FX_MUZZLE, PX(x), PX(y), 0, 0);
	Sound(SND_BAZOOKA);
}

static void GunTick(OBJECT *o)
{
	BODY *b = &o->b;

	if (b->flags & F_NEW)
	{
		ObjStart(o, A_GUN, 0);
		if (o->way & 1) b->flags |= F_LEFT;
		o->v[0] = b->flags & F_LEFT ? 128 << 6 : 0;
	}
	if (ObjFar(o, 384)) return;
	AnimTick(&b->a);
	ObjHeroOn(o);
	ObjStopsSword(o);
	if (o->v[1]) ObjHurts(o, 1);						/* do not stand on it */
	b->flags &= ~F_HURT;								/* not even his magic breaks it */
	switch (o->v[3])
	{
	case GUN_WAITS:
		o->v[1] = o->v[2] = 0;
		if (Abs(g_hero.x - b->x) >= PX(240)) break;
		o->v[2] = (Rand() >> 8 & 127) + 50;
		o->v[3] = GUN_AIMS;
		o->v[5] = 0;
		break;
	case GUN_AIMS:
		if (--o->v[2] > 0) { GunAims(o); break; }
		o->v[1] = 26;
		o->v[4] = 0;
		o->v[3] = GUN_SHOOTS;
		break;
	case GUN_SHOOTS:
		if (--o->v[1] == 8) GunShoots(o);
		if (o->v[1] > 0) break;
		if (o->v[4] < 2 && !(Rand() >> 8 & 1)) { o->v[1] = 34; o->v[4]++; }
		else { o->v[1] = 0; o->v[3] = GUN_WAITS; }
		break;
	}
}

static void GunDraw(OBJECT *o, SPRITES *s, int x, int y)
{
	int		left = (o->b.flags & F_LEFT) != 0, a = o->v[0] >> 6, white = o->v[1] && (g_clock & 1);
	int		clut = s->clut[white ? CL_WHITE : CL_TREES], back = o->v[1] && o->v[1] < 8, i;
	ANIM	part;

	g_z = Z_SPRITES;
	/* what is drawn first is in front */
	for (i = 2; i >= 0; i--)
	{
		AnimStart(&part, s, white ? A_GUN_WHITE : A_GUN);
		part.step = i == 2 && o->v[1] && !white ? 3 : i;
		AnimTick(&part);
		if (i == 1) SpriteTurned(&part, x + (left ? 20 : -20) + (back ? Cos(a + 128) * 3 >> 16 : 0),
			y - 43 - (back ? Sin(a + 128) * 3 >> 16 : 0), -a & 255, clut, 0);
		else if (i == 2) SpriteDraw(&part, x + (left ? 20 : -20), y - 43, left, clut, 0);
		else SpriteDraw(&part, x, y, left, clut, 0);
	}
}

/* its shot. It goes off wherever it hits something */
void ShotTick(STAR *s)
{
	BODY	*b = &s->b;
	int		x, y, what, off = 0;

	if (b->flags & F_NEW)
	{
		AnimStart(&b->a, StageSet(SET_OBJECTS), A_SHOT);
		b->flags &= ~F_NEW;
	}
	b->x += b->vx;
	b->y -= b->vy;
	x = b->x - g_view_x;
	y = b->y - g_view_y;
	if (x < -PX(128) || x > PX(448) || y < -PX(128) || y > PX(448)) { s->used = 0; return; }
	if ((StageTouch(b->x, b->y) & 15) == 15) off = 1;
	what = StarMeetsHero(s);
	if (what == BOX_WEAPON) Sound(SND_CLANK);
	else if (what == BOX_GUARD)
	{
		Effect(FX_CLANK, g_hit_x, g_hit_y, (g_hero.flags & F_LEFT) != 0, 0);
		Sound(SND_CLANK);
		g_hero.signs |= SIGN_GUARDED;
	}
	else if (what >= 0) WeaponHurts(1, g_hit_x, 0);
	if (off || what >= 0)
	{
		s->used = 0;
		if (what == BOX_BODY || what == BOX_WEAK) Effect(FX_HIT, g_hit_x, g_hit_y, 0, 0);
		StarThrow(STAR_BOMB, b->x, b->y, 0, 0);
		return;
	}
	AnimTick(&b->a);
}

/* ---- pods and vines ------------------------------------------------------------------------------ */

static void PodTick(OBJECT *o)
{
	static signed char	smoke[6][3] = { { 16, -16, 0 }, { -16, -24, 4 }, { 8, -32, 8 }, { -8, -40, 12 }, { 0, -32, 2 }, { -8, -24, 6 } };
	BODY				*b = &o->b;
	int					i;

	if (b->flags & F_NEW) ObjStart(o, A_POD, 0);
	if (ObjFar(o, 384)) return;
	if (ObjSlashed(o)) b->flags |= F_HURT;				/* his magic does the same */
	if (b->flags & F_HURT)
	{
		for (i = 0; i < 6; i++) Effect(FX_SMOKE, b->x + PX(smoke[i][0]), b->y + PX(smoke[i][1]), 0, smoke[i][2]);
		Sound(SND_BURST);
		ItemDrop(o->item, b->x, b->y);
		o->kind = 0;
		return;
	}
	AnimTick(&b->a);
}

static int Most(int n)
{
	return n > PX(6) ? PX(6) : n < -PX(6) ? -PX(6) : n;
}

/* v: 0 = its angle now. 3 of 4 directions are not needed, it swings 43 of 256 to both sides */
static void VineTick(OBJECT *o)
{
	BODY	*b = &o->b;
	HERO	*h = &g_hero;
	int		x, y;

	if (b->flags & F_NEW) ObjStart(o, A_VINE, 0);
	o->timer += o->way & 1 ? 0x170 : 0x133;
	if (ObjFar(o, 384)) return;
	AnimTick(&b->a);
	o->v[0] = Sin(o->timer >> 8 & 255) * 43 >> 16;
	if (h->touch & T_BARS) return;
	x = b->x - Mul(LENGTH, Sin(o->v[0]));				/* its end */
	y = b->y + Mul(LENGTH, Cos(o->v[0]));
	if (Abs(h->x - x) >= PX(32) || Abs(h->y - y - PX(72)) >= PX(32)) return;
	h->touch |= T_BARS;
	if (!(h->flags & F_HANG)) return;
	h->touch |= T_HANGS;
	h->signs |= SIGN_VINE;
	g_vine = o->v[0];
	h->slide += Most(x - h->x);
	h->lift -= Most(y - h->y + PX(72));
}

/* ---- the sky ------------------------------------------------------------------------------------- */

static void CloudTick(OBJECT *o)
{
	static u_short	speed[6] = { 0x6000, 0x5000, 0x4000, 0x7000, 0x3000, 0x2000 };
	BODY			*b = &o->b;
	int				from = Mul(g_view_x, 0x2000);

	if (b->flags & F_NEW) ObjStart(o, A_CLOUDS, o->way & 31);
	b->x -= speed[(o->way & 31) % 6];
	if (from - b->x > PX(256)) b->x = from + PX(512);
	AnimTick(&b->a);
}

static void MistTick(OBJECT *o)
{
	if (o->b.flags & F_NEW) ObjStart(o, A_MIST, o->way & 31);
	AnimTick(&o->b.a);
}

/* ---- each tick, and drawing ------------------------------------------------------------------------ */

void JungleObject(OBJECT *o)
{
	switch (o->kind)
	{
	case OB_GUN:		GunTick(o); break;
	case OB_POD:		PodTick(o); break;
	case OB_SKY_CLOUD:	CloudTick(o); break;
	case OB_TREE_LEAF:	LeafTick(o); break;
	case OB_VINE:		VineTick(o); break;
	case OB_MIST:		MistTick(o); break;
	}
}

void JungleObjectDraw(OBJECT *o, SPRITES *s)
{
	int	x = (o->b.x >> 16) - g_cam_x, y = (o->b.y >> 16) - g_cam_y, way = o->way & 31;

	if (o->kind == OB_SKY_CLOUD || o->kind == OB_MIST)
	{
		/* they go up and down with the furthest layer, but each has its own speed sideways */
		y = (o->b.y >> 16) - LayerLine(&g_stage->layer[0]);
		if (o->kind == OB_SKY_CLOUD) x = (o->b.x - Mul(g_view_x, 0x2000)) >> 16;
		else x = (o->b.x >> 16) - (Mul(g_view_x, way ? 0x5000 : 0x2000) >> 16);
		if (x < -240 || x > SCREEN_W + 240) return;
		g_z = o->kind == OB_MIST && way ? Z_CLOUDS : Z_HILLS;
		SpriteDraw(&o->b.a, x, y, 0, s->clut[o->kind == OB_MIST && way ? CL_SKY : CL_TREES], o->kind == OB_MIST && way ? 0 : 2);
		return;
	}
	if (x < -160 || x > SCREEN_W + 160 || y < -160 || y > SCREEN_H + 160) return;
	switch (o->kind)
	{
	case OB_GUN:
		GunDraw(o, s, x, y);
		return;
	case OB_POD:
		g_z = Z_BEHIND;
		SpriteDraw(&o->b.a, x, y, 0, s->clut[CL_GROUND], 0);
		return;
	case OB_VINE:
		g_z = Z_SPRITES;
		SpriteTurned(&o->b.a, x, y, o->v[0] & 255, s->clut[CL_GROUND], 0);
		return;
	case OB_TREE_LEAF:
		if (!way) return;
		g_z = Z_BEHIND;
		SpriteTurned(&o->b.a, x, y, -o->v[1] & 255, s->clut[CL_GROUND], o->timer < 64 ? 0 : (o->timer - 64) >> 3);
		return;
	}
}
