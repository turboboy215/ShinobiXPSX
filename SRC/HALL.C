/*
	HALL.C - what belongs to stage 1-2. The original's routines are at 0x0604CCD4 (the fires far
	behind), 0x0604CEBC (the lamps on the floor) and 0x0606C7E8 (the light).

	The sword cuts the top off a lamp and it goes out. That is all they do.
*/
#include "GAME.H"

#define PX(n)		((n) << 16)

/* the objects' animations */
#define A_SMOKE		0				/* two that are not at the same place in it */
#define A_FLAME		2				/* four */
#define A_FAR_FIRE	6
#define A_FOOT		7
#define A_TOP		8

/* the lamps: v: 0 = 1: the top flies, 2: it is gone, 1 = to the left. timer = how long it has been flying */

static void LampTick(OBJECT *o)
{
	BODY	*b = &o->b;
	int		slash;

	if (b->flags & F_NEW)
	{
		ObjStart(o, (o->way & 3) + A_FLAME, 0);
		o->v[2] = b->x;
		o->v[3] = b->y;
		o->timer = 0;
	}
	if (!o->v[0]) b->flags &= ~F_HURT;
	o->v[4]++;
	if (!(b->flags & F_HURT) && HitTest(b, BOX_BODY, &g_hero, BOX_WEAPON))
	{
		slash = HeroSlash();
		if (slash != 4 && slash != 5)
		{
			Sound(SND_CRATE);
			Effect(FX_HIT, g_hit_x, g_hit_y, 0, 0);
			b->flags |= F_HURT;
			o->v[0] = 1;
			o->v[1] = g_hero.x < b->x;
		}
	}
	if (o->v[0] == 1)
	{
		o->timer++;
		b->x += o->v[1] ? -(o->timer << 11) : o->timer << 11;
		b->y += (o->timer << 13) - 0x40000;
		if (o->timer == 48) o->v[0] = 2;
	}
	if (o->v[0]) b->flags |= F_HURT;
	else if (o->v[4] & 1) AnimTick(&b->a);
}

static void SmokeTick(OBJECT *o)
{
	if (o->b.flags & F_NEW) ObjStart(o, (o->way & 1) + A_SMOKE, 0);
	o->timer++;
	AnimTick(&o->b.a);
}

void HallObject(OBJECT *o)
{
	if (o->kind == OB_FAR_LAMP) SmokeTick(o); else LampTick(o);
}

/* what the original shows on every second tick is half see-through here */
void HallObjectDraw(OBJECT *o, SPRITES *s)
{
	ANIM	a;
	int		x = (o->b.x >> 16) - g_cam_x, y = (o->b.y >> 16) - g_cam_y, fade;

	if (o->kind == OB_FAR_LAMP)					/* between the wall and the pillars. They move with the wall */
	{
		g_z = Z_LAYER(1) + 8;
		x = (o->b.x >> 16) - (g_cam_x * g_stage->drift[0].rate >> 8);
		SpriteDraw(&o->b.a, x, y, 0, s->clut[0], 0);
		AnimStart(&a, s, A_FAR_FIRE);
		a.step = o->timer >> 1 & 1;
		AnimTick(&a);
		SpriteDraw(&a, x, y - 18, 0, s->clut[0], 1);
		return;
	}
	g_z = Z_NEAR;
	AnimStart(&a, s, A_FOOT);
	AnimTick(&a);
	SpriteDraw(&a, (o->v[2] >> 16) - g_cam_x, (o->v[3] >> 16) - g_cam_y, 0, s->clut[0], 0);
	if (!o->v[0]) SpriteDraw(&o->b.a, x, y, 0, s->clut[0], 1);
	if (o->v[0] == 2) return;
	AnimStart(&a, s, A_TOP);
	AnimTick(&a);
	fade = o->v[0] ? o->timer >> 4 : 0;
	SpriteFree(&a, x, y - 32, 0, ONE, ONE, -(o->timer * 8) & 255, s->clut[0], o->v[0] && !fade ? 1 : fade);
}

/* The light: the further up a line is in the hall the darker, by 1 of 256 for every 8 lines */
void HallDark(void)
{
	POLY_G4	*p = (POLY_G4 *)g_prim;
	int		up, down;

	if (g_stage->number != STAGE_1_2 || g_prim > g_prim_end) return;
	up = 60 - (((g_view_y >> 16) - g_stage->top) >> 1) - ((g_cam_y - (g_view_y >> 16)) >> 3);
	down = up - SCREEN_H / 8;
	if (up < 0) up = 0;
	if (down < 0) down = 0;
	setPolyG4(p);
	setSemiTrans(p, 1);
	setRGB0(p, up, up, up);
	setRGB1(p, up, up, up);
	setRGB2(p, down, down, down);
	setRGB3(p, down, down, down);
	setXY4(p, 0, 0, SCREEN_W, 0, 0, SCREEN_H, SCREEN_W, SCREEN_H);
	PutPrim(Z_TEXT - 1, p);
	g_prim = (char *)(p + 1);
	AddTPage(Z_TEXT - 1, getTPage(0, 2, 0, 0));		/* take it away */
}
