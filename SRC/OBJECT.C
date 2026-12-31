/*
	OBJECT.C - the list of objects, and the things in stage 1-1: signs, a van,
	crates, doors, boats, and the water. Those of stage 7-1 are in TEMPLE.C. Each kind has a Tick function (what it does) and a Draw function.
	They work like the original's routines from 0x06049F14 to 0x0604CB5E.

	Things you can stand on push the hero and the enemies out (BodyCarry). A crate
	that lies still is part of the stage's map instead, so it stops everything.
*/
#include "GAME.H"

#define PX(n)		((n) << 16)
#define GRAVITY		0x6f00

/* animations of the object set. Their steps are the different pictures */
#define A_SIGN		0
#define A_VAN	1
#define A_WATER		2
#define A_BOAT		3
#define A_CRATE		4
#define A_SPLASH	5

/* its colour tables */
#define CL_CRATE	0
#define CL_DOOR		1				/* 4 kinds of door */
#define CL_WATER	5
#define CL_SIGN		6
#define CL_SIGN_UP	7				/* the upright one */
#define CL_VAN	8
#define CL_BOAT		9
#define CL_BOAT2	10

/* its single pictures */
#define TEX_SIGN	16				/* two halves of each kind of sign: 16, 18, 20 */
#define TEX_DOOR	22

OBJECT g_object[NUM_OBJECTS];

static int Abs(int n) { return n < 0 ? -n : n; }

OBJECT *ObjectAdd(int kind, int x, int y, int way, int item)
{
	OBJECT	*o;
	int		i;

	for (i = 0, o = g_object; i < NUM_OBJECTS; i++, o++) if (!o->kind) break;
	if (i == NUM_OBJECTS) return 0;
	bzero((u_char *)o, sizeof(*o));
	o->kind = kind;
	o->way = way;
	o->item = item;
	o->b.x = o->b.old_x = x;
	o->b.y = o->b.old_y = y;
	o->b.flags = F_NEW;
	o->b.a.frame = -1;
	return o;
}

/* is it more than this many pixels from the middle of the screen? */
int ObjFar(OBJECT *o, int pixels)
{
	return Abs(o->b.x - g_view_x - PX(160)) > PX(pixels);
}

void ObjStart(OBJECT *o, int anim, int step)
{
	AnimStart(&o->b.a, StageSet(SET_OBJECTS), anim);
	o->b.a.step = step;
	o->b.flags &= ~F_NEW;
	o->timer = 0;
}

/* faster and faster down. Here vy is positive going DOWN */
static void Fall(OBJECT *o, int most)
{
	o->b.vy += GRAVITY;
	if (o->b.vy > most) o->b.vy = most;
	o->b.y += o->b.vy;
}

/* has the hero's sword hit it? */
int ObjSlashed(OBJECT *o)
{
	if (!HitTest(&o->b, BOX_BODY, &g_hero, BOX_WEAPON)) return 0;
	return 1;
}

/* ---- solid things ------------------------------------------------------ */

static int ox0, oy0, ox1, oy1;			/* where the object is that Overlap has looked at */

/* A body is w columns wide and h rows high. How far must it be pushed to get out
   of the object? Returns 0 if they do not touch */
static int Overlap(OBJECT *o, BODY *b, int w, int h, int *push_x, int *push_y)
{
	BOX	*k;
	int	x0, y0, x1, y1, wide, high;

	if (o->b.a.frame < 0) return 0;
	k = BOXES(o->b.a.spr, o->b.a.frame);
	x0 = b->x - PX((w >> 1) * 8);
	x1 = x0 + PX(w * 8);
	y0 = b->y - PX(h * 8);
	y1 = b->y;
	if ((o->b.flags & F_LEFT) && o->kind != OB_BRANCH) { ox0 = o->b.x - PX(k->x1); ox1 = o->b.x - PX(k->x0); }
	else { ox0 = o->b.x + PX(k->x0); ox1 = o->b.x + PX(k->x1); }
	oy0 = o->b.y + PX(k->y0) - 2;
	oy1 = o->b.y + PX(k->y1) - 2;
	if ((x0 - ox1 < 0) == (x1 - ox0 < 0) || (y0 - oy1 < 0) == (y1 - oy0 < 0)) return 0;

	wide = (x1 < ox1 ? x1 : ox1) - (x0 > ox0 ? x0 : ox0);
	high = (y1 < oy1 ? y1 : oy1) - (y0 > oy0 ? y0 : oy0);
	if (wide > high) wide = 0; else high = 0;		/* the shorter way out */
	*push_x = x0 < ox0 ? -wide : wide;
	*push_y = y0 < oy0 ? -high : high;
	return 1;
}

/* keeps the hero out of it. 0 = does not touch, 1 = touches, 2 = he stands on it */
int ObjHeroOn(OBJECT *o)
{
	HERO	*h = &g_hero;
	int		x, y;

	if (!Overlap(o, h, 4, h->height, &x, &y)) return 0;
	h->touch |= T_PUSHED;
	BodyCarry(h, x, -y);
	if (!x && y < 0 && !(h->flags & F_DROP)) { h->touch |= T_ONTOP; return 2; }
	if (!x && y > 0 && !(h->touch & T_ONTOP) && (h->flags & F_AIR) && h->vy >= 0) h->vy = -1;	/* his head */
	return 1;
}

/* the same for something he can jump through from below, drop through, and hang from (but not from the platforms in 4-2).
   3 = he hangs from it */
int ObjHeroThin(OBJECT *o)
{
	HERO	*h = &g_hero;
	int		x, y, before = o->b.touch, on = 1, top;

	o->b.touch &= ~T_PUSHED;
	if (!Overlap(o, h, 4, h->height, &x, &y)) return 0;
	h->touch |= T_PUSHED;
	o->b.touch |= T_PUSHED;
	if (!x && y < 0 && ((!(before & T_PUSHED) && (h->flags & F_AIR)) || (h->old_touch & T_ONTOP))) h->touch |= T_ONEWAY;
	else x = y = 0;
	BodyCarry(h, x, -y);
	top = h->y - (h->height << 19);
	if (o->kind != OB_PLATFORM && !(h->touch & T_BARS) && h->x > ox0 && h->x < ox1 && top > oy0 && top < oy1)
	{
		h->touch |= T_BARS;
		if (h->flags & F_HANG) { h->touch |= T_HANGS; on = 3; }
	}
	if (!x && y < 0 && !(h->flags & F_DROP)) { h->touch |= T_ONTOP; on = 2; }
	return on;
}

/* the same for an enemy, but only returns 1 or 0 */
int ObjEnemyOn(OBJECT *o, ENEMY *e, int w, int h)
{
	int x, y;

	if (!Overlap(o, &e->b, w, h, &x, &y)) return 0;
	e->b.touch |= T_PUSHED;
	BodyCarry(&e->b, x, -y);
	if (!x && y < 0) e->b.touch |= T_ONTOP;
	return 1;
}

int ObjEnemyUnder(OBJECT *o, ENEMY *e, int w, int h)
{
	int x, y;

	if (!Overlap(o, &e->b, w, h, &x, &y)) return 0;
	ObjEnemyOn(o, e, w, h);
	if (!x && y > 0 && !(e->b.touch & T_ONTOP) && (e->b.flags & F_AIR) && e->b.vy >= 0) e->b.vy = -1;	/* his head */
	return 1;
}

int ObjHurts(OBJECT *o, int damage)
{
	HERO *h = &g_hero;

	if (h->safe || (h->flags & F_HURT) || (h->signs & (SIGN_AUTO | SIGN_FROZEN))) return 0;
	if (!HitTest(&o->b, BOX_WEAPON, h, BOX_BODY)) return 0;
	Effect(FX_HIT, g_hit_x, g_hit_y, 0, 0);
	HeroHurt(damage, h->flags & F_LEFT ? h->x - 1 : h->x, 0);		/* he does not turn around */
	return 1;
}

static void AllEnemiesOn(OBJECT *o)
{
	int i;

	for (i = 0; i < NUM_ENEMIES; i++) if (g_enemy[i].kind) ObjEnemyOn(o, &g_enemy[i], 2, 8);
}

/* one kind of enemy: a sliding gate kills those that have no way out */
void ObjCrushes(OBJECT *o, int kind)
{
	ENEMY	*e;
	int		i;

	for (i = 0, e = g_enemy; i < NUM_ENEMIES; i++, e++)
	{
		if (e->kind != kind || !ObjEnemyOn(o, e, 2, 8) || !(e->b.touch & T_STUCK)) continue;
		e->b.health = 0;
		e->b.flags |= F_HURT;
	}
}

/* his sword does not get through */
void ObjStopsSword(OBJECT *o)
{
	if ((g_hero.signs & SIGN_WALL) || !ObjSlashed(o)) return;
	g_hero.signs |= SIGN_WALL;
	Effect(FX_WALL, g_hit_x, g_hit_y, (g_hero.flags & F_LEFT) != 0, 0);
	Sound(SND_CLANK);
}

/* The hero's shurikens stop at these. 1 = at the object, 2 = at the dinosaur's teeth, or at a lift */
static int Stops(OBJECT *o)
{
	switch (o->kind)
	{
	case OB_VAN: case OB_BOAT: case OB_GATE: case OB_TREE_GATE:
	case OB_TUBE: case OB_DINO: case OB_PISTON: case OB_CART:						/* they fly past the guns of 6-1 */
		return !(o->b.flags & F_HURT);
	case OB_LIFT: case OB_WALL: case OB_TRAP: case OB_LEDGE: case OB_POST:
		return 1;
	}
	return 0;
}

int ObjectStops(BODY *star)
{
	OBJECT	*o;
	int		i;

	for (i = 0, o = g_object; i < NUM_OBJECTS; i++, o++)
	{
		if (o->kind == OB_FALLING ? (o->b.flags & F_HURT) || o->timer : !Stops(o)) continue;
		if (Abs(o->b.x - star->x) >= PX(160) || Abs(o->b.y - star->y) >= (o->kind == OB_LEDGE ? PX(240) : PX(112))) continue;
		if ((o->kind == OB_DINO || o->kind == OB_LIFT || o->kind == OB_FALLING) && HitTest(&o->b, BOX_WEAPON, star, BOX_WEAPON)) return 2;
		if (o->kind == OB_FALLING) continue;				/* the rest of it: StatueHit */
		if (HitTest(&o->b, BOX_BODY, star, BOX_WEAPON)) return 1;
	}
	return 0;
}

/* ---- signs --------------------------------------------------------------- */
/* The sword cuts them in two. way 0: a long one, cut lengthwise. 1: an upright
   one. 2: a long one, cut across.
   v: 0, 1 = place of the second half   2, 3 = angles   timer: ticks since it hit the ground */

static struct
{
	short	x, y;					/* where the second half begins */
	short	item_x, item_y;
	short	floor1, floor2, hits;	/* where the halves stop, and when they bounce */
	int		bounce;
	short	turn;
	short	cx, cy, cx2, cy2;		/* the halves turn around these points: from their corners */
	short	colour;
} sign[3] =
{
	{  0, 16, 48, 16, 420, 420, 416, -0x50000, 2, 48, 16, 48,  0, CL_SIGN },
	{ 16,  0, 16, 48, 436, 372, 368, -0x30000, 1, 16, 48,  0, 48, CL_SIGN_UP },
	{ 48,  0, 48, 16, 452, 452, 416, -0x30000, 1, 48, 16,  0, 16, CL_SIGN }
};

static void SignTick(OBJECT *o)
{
	BODY	*b = &o->b;
	int		k = o->way & 31, slash;

	if (b->flags & F_NEW)
	{
		ObjStart(o, A_SIGN, k * 2);
		o->v[0] = b->x + PX(sign[k].x);
		o->v[1] = b->y + PX(sign[k].y);
	}
	if (ObjFar(o, 384) && !(b->flags & F_HURT)) return;
	if (!(b->flags & F_HURT) && ObjSlashed(o))
	{
		slash = HeroSlash();
		if (slash != 4 && slash != 5)
		{
			Effect(FX_HIT, g_hit_x, g_hit_y, 0, 0);
			b->flags |= F_HURT;
			b->vy = 0;
			Sound(SND_HIT);
			ItemDrop(o->item, b->x + PX(sign[k].item_x), b->y + PX(sign[k].item_y));
			Effect(FX_SMOKE, b->x + PX(sign[k].item_x), b->y + PX(sign[k].item_y), 0, 0);
		}
	}
	if (b->flags & F_HURT)
	{
		b->x -= b->vx;
		o->v[0] += b->vx;
		o->v[1] += b->vy;
		b->y += b->vy;
		if ((b->vx -= 0x1800) < 0) b->vx = 0;
		if ((b->vy += GRAVITY) > 0x80000) b->vy = 0x80000;
		if (b->y > PX(sign[k].floor1)) b->y = PX(sign[k].floor1);
		if (o->v[1] > PX(sign[k].floor2)) o->v[1] = PX(sign[k].floor2);
		if (!o->timer)
		{
			if (++o->v[2] > 64) o->v[2] = 64;
			o->v[3] = o->v[2];
			if (b->y > PX(sign[k].hits))
			{
				b->vx = 0x30000;
				b->vy = sign[k].bounce;
				o->timer = 1;
			}
		}
		else
		{
			o->v[2] += sign[k].turn;
			o->v[3] -= sign[k].turn;
			o->timer++;
		}
		if (o->timer >= 32) { o->kind = 0; return; }
	}
	AnimTick(&b->a);
}

static void SignDraw(OBJECT *o, SPRITES *s)
{
	int k = o->way & 31, clut = s->clut[sign[k].colour], fade = o->timer >> 3 & 3, x = (o->b.x >> 16) - g_cam_x, y = (o->b.y >> 16) - g_cam_y;

	PieceDraw(s, TEX_SIGN + k * 2, x + sign[k].cx, y + sign[k].cy, -sign[k].cx, -sign[k].cy, 0,
		k ? ONE * (32 - o->timer) / 32 : ONE, ONE, -o->v[2], clut, fade);
	x = (o->v[0] >> 16) - g_cam_x;
	y = (o->v[1] >> 16) - g_cam_y;
	PieceDraw(s, TEX_SIGN + k * 2 + 1, x + sign[k].cx2, y + sign[k].cy2, -sign[k].cx2, -sign[k].cy2, 0,
		k ? ONE * (64 - o->timer) / 64 : ONE, ONE, -o->v[3], clut, fade);
}

/* ---- the van ------------------------------------------------------------ */
/* Seven objects, one after another in the list. The first is what is hit, and each
   hit breaks off another one. The last hit frees the item, and the wreck stays.
   v[0] = the angle of a piece, v[1] = the first one shakes when it is hit */

static void VanStart(OBJECT *o)
{
	static signed char	part[7][3] =		/* left, up, picture */
	{
		{ 0, 0, 11 }, { -37, 42, 8 }, { 19, 40, 7 }, { -5, 62, 9 }, { 0, 0, 2 }, { -22, 40, 10 }, { -24, 23, 6 }
	};
	OBJECT	*p = o;
	int		i, left = o->way & 16;

	for (i = 0; i < 7; i++, p++)
	{
		p->b.x = o->b.x + PX(left ? part[i][0] : -part[i][0]);
		p->b.y = o->b.y - PX(part[i][1]);
		ObjStart(p, A_VAN, part[i][2]);
		if (left) p->b.flags |= F_LEFT;
		p->item = o->item;
		p->b.state = 0;
	}
}

/* the next piece comes off */
static int BreakNext(OBJECT *o)
{
	static u_char	order[7] = { 0, 4, 6, 1, 2, 3, 5 };
	int				n = order[++o->b.state];

	o[n].b.flags |= F_HURT;
	return n;
}

static void VanTick(OBJECT *o)
{
	BODY	*b = &o->b;
	int		n;

	if (b->flags & F_NEW) VanStart(o);
	if (ObjFar(o, 512)) return;
	ObjHeroOn(o);
	if (b->state >= 6) ObjStopsSword(o);
	StarsStop(b);
	if (b->state < 6 && !(b->flags & F_HURT) && ObjSlashed(o))
	{
		Effect(FX_HIT, g_hit_x, g_hit_y, 0, 0);
		b->flags |= F_HURT;
		o->timer = 0;
		Sound(SND_HIT);
		n = BreakNext(o);
		if (n == 1) n = BreakNext(o);				/* these two come off together */
		if (n == 3) b->a.step = 1;
	}
	o->v[1] = 0;
	if (b->flags & F_HURT)
	{
		o->timer++;
		o->v[1] = o->timer >> 2 & 1;
		if (o->timer > 16) { b->flags &= ~F_HURT; o->timer = 0; }
	}
	AnimTick(&b->a);
}

/* it falls to the ground, hops, and lies down */
static int FallDown(OBJECT *o, int ground)
{
	Fall(o, 0x80000);
	if (o->b.y < PX(ground)) return 0;
	o->b.y = PX(ground);
	return 1;
}

static void Hop(OBJECT *o)
{
	o->b.vy = -(o->b.vy / 2);
	if (Abs(o->b.vy) < 0x8000) o->b.vy = 0;
}

static void PieceTick(OBJECT *o)
{
	BODY	*b = &o->b;
	int		n = o->way & 15, d;

	if (ObjFar(o, 512) || (b->flags & F_NEW)) return;
	if (b->flags & F_HURT) switch (n)
	{
	case 1:											/* to the front */
		b->vx = 0;
		if (!FallDown(o, 462)) { o->v[0]--; b->vx = 0x10000; }
		else
		{
			Hop(o);
			if (o->v[0] > -64) { o->v[0] = (o->v[0] - 4) & ~1; b->vx = 0x8000; }
		}
		b->x += b->flags & F_LEFT ? -b->vx : b->vx;
		break;
	case 2:											/* to the back */
		b->vx = 0;
		if (!FallDown(o, 462)) { o->v[0]++; b->vx = -0x8000; }
		else
		{
			Hop(o);
			if (o->v[0] < 64) { o->v[0] = (o->v[0] + 4) & ~1; b->vx = -0x10000; }
		}
		b->x += b->flags & F_LEFT ? -b->vx : b->vx;
		break;
	case 3:											/* jumps up and rolls */
		b->vx = 0;
		d = FallDown(o, 456);
		if (!o->v[0]) b->vy = -0x60000;
		if (!d)
		{
			if (o->v[0] < 128) o->v[0] += 2;
			b->vx = -0x14000;
		}
		else
		{
			Hop(o);
			if (o->v[0] < 128) { o->v[0] = (o->v[0] + 8) & ~1; b->vx = -0x10000; }
		}
		b->x += b->flags & F_LEFT ? -b->vx : b->vx;
		break;
	case 4:											/* the front goes to pieces */
		if (++o->timer >= 16) { o->kind = 0; return; }
		break;
	case 5:											/* the rest: smoke, and the item is there */
		d = b->flags & F_LEFT ? -PX(1) : PX(1);
		Effect(FX_SMOKE, b->x + d * 12, b->y, 0, 0);
		Effect(FX_SMOKE, b->x + d * 20, b->y, 0, 4);
		Effect(FX_SMOKE, b->x - d * 16, b->y - PX(16), 0, 12);
		Effect(FX_SMOKE, b->x + d * 16, b->y - PX(16), 0, 8);
		ItemDrop(o->item, b->x, b->y + PX(16));
		Sound(SND_EXPLOSION);
		o->kind = 0;
		return;
	case 6:											/* a light piece */
		Fall(o, 0x40000);
		if (b->y < PX(464)) o->v[0]++;
		else
		{
			b->y = PX(464);
			if (o->v[0]) o->v[0] = (o->v[0] - 1) & ~1;
		}
		break;
	}
	AnimTick(&b->a);
}

/* the front in twelve pieces */
static void ShatterDraw(OBJECT *o, SPRITES *s, int x, int y)
{
	static signed char	bit[12][4] =		/* place, direction / 4, picture */
	{
		{ 32, -54, 5, 3 }, { 8, -68, 7, 4 }, { 40, -50, 16, 5 }, { 50, -59, 32, 3 }, { 35, -65, 20, 4 }, { 0, -70, 24, 5 },
		{ 30, -69, 48, 4 }, { 27, -56, 35, 3 }, { 10, -65, 18, 5 }, { 20, -70, 22, 5 }, { 14, -64, 40, 4 }, { 47, -66, 38, 3 }
	};
	ANIM	a;
	int		i, n = PX(o->timer * 4), left = (o->b.flags & F_LEFT) != 0, bx, by;

	for (i = 0; i < 12; i++)
	{
		AnimStart(&a, s, A_VAN);
		a.step = bit[i][3];
		AnimTick(&a);
		bx = (Mul(n, Cos(bit[i][2])) >> 16) + bit[i][0];
		by = bit[i][1] - ((Mul(n, Sin(bit[i][2])) - o->timer * o->timer * 0x2000) >> 16);
		SpriteFree(&a, x + (left ? -bx : bx), y + by, left, ONE * (32 - o->timer) / 32, ONE * (32 - o->timer) / 32,
			-o->timer * 8, s->clut[CL_VAN], o->timer >> 2);
	}
}

static void VanDraw(OBJECT *o, SPRITES *s)
{
	int n = o->way & 15, x = (o->b.x >> 16) - g_cam_x, y = (o->b.y >> 16) - g_cam_y, left = (o->b.flags & F_LEFT) != 0;
	int angle = o->v[0], wide = ONE;

	if (n == 4 && (o->b.flags & F_HURT)) { ShatterDraw(o, s, x, y); return; }
	if (n != 4 && !(o->b.flags & F_HURT)) x += o[-n].v[1];
	if (n == 0) { x += o->b.flags & F_HURT ? o->v[1] : 0; angle = 0; }
	if (n == 1) wide = ONE * (112 + angle) / 112;
	if (n == 2) wide = ONE * (80 - angle) / 80;
	if (n == 1) g_z = Z_FAR;
	if (n == 5 && o[-5].b.state >= 5) g_z = Z_SPRITES;
	SpriteFree(&o->b.a, x, y, left, wide, ONE, left && n != 6 ? angle : -angle, s->clut[CL_VAN], 0);
}

/* ---- crates ------------------------------------------------------------------ */
/* While it lies still it is four tiles of the map, and what was there before is in v.
   Without anything below it falls. The sword breaks it. */
enum { C_LIES = 0, C_LOOSE = 1, C_FALLS = 3, C_BROKEN = 4, C_BITS = 6 };

static u_short *CrateTile(OBJECT *o, int i)
{
	return TileAt((o->b.x >> 16) + (i & 1) * 16, (o->b.y >> 16) + (i >> 1) * 16);
}

static void CratePut(OBJECT *o)						/* into the map */
{
	int		i;
	u_short	*t;

	o->b.x &= ~0xfffff;
	o->b.y &= ~0xfffff;
	for (i = 0; i < 4; i++)
	{
		t = CrateTile(o, i);
		if (!t) continue;
		o->v[i] = *t;
		*t = g_stage->crate[i];
	}
}

static void CrateLift(OBJECT *o)					/* out of it again */
{
	int		i;
	u_short	*t;

	for (i = 0; i < 4; i++) if ((t = CrateTile(o, i))) *t = o->v[i];
}

static void CrateTick(OBJECT *o)
{
	BODY	*b = &o->b;
	int		i;
	u_short	*t;

	if (b->flags & F_NEW)
	{
		ObjStart(o, A_CRATE, 0);
		CratePut(o);
	}
	if (b->state == C_LIES && ObjFar(o, 512)) return;
	switch (b->state)
	{
	case C_LIES:
		if (!(StageTouch(b->x, b->y + PX(32)) & 15)) { b->state = C_LOOSE; break; }
		if (!ObjSlashed(o)) break;
		Effect(FX_HIT, g_hit_x, g_hit_y, 0, 0);
		b->state = C_BROKEN;
		Sound(SND_CRATE);
		o->timer = 0;
		for (i = 0; i < 4; i++) if ((t = CrateTile(o, i))) *t = 0;
		break;
	case C_LOOSE:
		b->state++;
		AllEnemiesOn(o);
		break;
	case C_LOOSE + 1:
		CrateLift(o);
		b->vy = 0x10000;
		b->state++;
		AllEnemiesOn(o);
		break;
	case C_FALLS:
		if (StageTouch(b->x, b->y + PX(32)) & 15)
		{
			CratePut(o);
			b->vy = 0;
			b->state = C_LIES;
			break;
		}
		ObjHeroOn(o);
		Fall(o, 0xa0000);
		AllEnemiesOn(o);
		break;
	case C_BROKEN:
		b->state++;
		break;
	case C_BROKEN + 1:
		CrateLift(o);
		b->state++;
		o->timer = 0;
		ItemDrop(o->item, b->x + PX(16), b->y + PX(32));
		break;
	case C_BITS:
		if (++o->timer >= 32) { o->kind = 0; return; }
		break;
	}
	AnimTick(&b->a);
}

static void CrateDraw(OBJECT *o, SPRITES *s)
{
	static signed char	bit[6][3] =			/* place, direction / 4 */
	{
		{ 0, 0, 24 }, { 9, 0, 12 }, { 18, -2, 8 }, { 0, 8, 28 }, { 5, 10, 20 }, { 17, 9, 4 }
	};
	ANIM	a;
	int		i, x, y, t = o->timer;

	if (o->b.state == C_LIES) return;				/* the map shows it */
	if (o->b.state < C_BROKEN)
	{
		SpriteDraw(&o->b.a, (o->b.x >> 16) - g_cam_x, (o->b.y >> 16) - g_cam_y, 0, s->clut[CL_CRATE], 0);
		return;
	}
	for (i = 0; i < 6; i++)
	{
		AnimStart(&a, s, A_CRATE);
		a.step = i + 1;
		AnimTick(&a);
		x = Mul(PX(t * 4), Cos(bit[i][2] * 4));
		y = t * t * 0x1000 - Mul(PX(t * 3), Sin(bit[i][2] * 4));
		/* these pictures are kept with their middle at 0,0 */
		x = ((o->b.x + x) >> 16) - g_cam_x + bit[i][0] - PARTS(s)[FRAMES(s)[a.frame].first].x;
		y = ((o->b.y + y) >> 16) - g_cam_y + bit[i][1] - PARTS(s)[FRAMES(s)[a.frame].first].y;
		SpriteFree(&a, x, y, 0, ONE, ONE, bit[i][2] * 4 >= 64 ? t * 2 : -t * 2, s->clut[CL_CRATE], t / 8);
	}
}

/* ---- doors --------------------------------------------------------------------- */
/* a fighter with a staff comes out when the hero is near. v[0] = it has been open,
   timer = the angle */
enum { D_SHUT = 0, D_OPENS = 1, D_OPEN = 2, D_SHUTS = 3 };

static void DoorTick(OBJECT *o)
{
	BODY *b = &o->b;

	if (b->flags & F_NEW) ObjStart(o, A_SIGN, 0);
	if (ObjFar(o, 384)) return;
	switch (b->state)
	{
	case D_SHUT:
		o->timer = 0;
		if (o->v[0] || Abs(g_hero.y - b->y) >= PX(112) || Abs(g_hero.x - b->x - PX(40)) >= PX(128)) break;
		EnemyAdd(E_STAFF, b->x + PX(40), b->y, o->way & 16 ? 1 : 0, o->item);
		b->state = D_OPENS;
		break;
	case D_OPENS:
		if ((o->timer += 4) > 56) { b->state = D_OPEN; o->v[1] = 0; }
		break;
	case D_OPEN:
		if (++o->v[1] > 16) b->state = D_SHUTS;
		break;
	case D_SHUTS:
		if ((o->timer -= 2) <= 0)
		{
			o->timer = 0;
			b->state = D_SHUT;
			o->v[0] = 1;
		}
		break;
	}
}

static void DoorsDraw(OBJECT *o, SPRITES *s)
{
	int x = (o->b.x >> 16) - g_cam_x, y = (o->b.y >> 16) - g_cam_y, clut = s->clut[CL_DOOR + (o->way & 3)];
	int wide = Mul(PX(40), Cos(o->timer)) >> 16, near = Mul(PX(8), Sin(o->timer)) >> 16;

	if (o->b.state == D_OPENS) g_z = Z_DOOR;
	DoorDraw(s, TEX_DOOR + (o->way & 3), x, y - 86, y, x + wide, y - 86 - near, y + near, clut);
	DoorDraw(s, TEX_DOOR + (o->way & 3), x + 80, y - 86, y, x + 80 - wide, y - 86 - near, y + near, clut);
}

/* ---- boats ------------------------------------------------------------------------ */
/* They sway on the water, and more when someone gets on or off.
   v: 0, 1 = how much it goes up and down, and tilts   2 = height of the water
   3, 4 = was the hero, the ninja on it?   5 = the tilt */

static void BoatTick(OBJECT *o)
{
	BODY	*b = &o->b;
	int		hero, ninja = 0, half, swing, d, n;

	if (b->flags & F_NEW)
	{
		ObjStart(o, A_BOAT, 0);
		o->v[2] = b->y & ~0xffff;
		if (o->way & 16) o->rider = EnemyAdd(E_NINJA, b->x, b->y - PX(24), 12, o->item);
	}
	if (ObjFar(o, 384)) { o->v[0] = o->v[1] = 0; return; }
	hero = ObjHeroOn(o) == 2;
	if (o->rider) ninja = ObjEnemyOn(o, o->rider, 4, 8);
	if (hero != o->v[3] || ninja != o->v[4])
	{
		o->timer = 0;
		o->v[0] = PX(4);
		o->v[1] = PX(3);
	}
	o->v[3] = hero;
	o->v[4] = ninja;
	b->old_y = b->y;

	b->y = o->v[2] + o->v[0] / 2 + Mul(o->v[0], Sin(o->timer * 4));
	o->v[5] = Mul(o->v[1], Sin(o->timer * 8)) >> 16;
	if (++o->timer * 4 >= 256)						/* once around: calmer now */
	{
		if ((o->v[0] = Mul(o->v[0], 0xa000)) < 0x8000) o->v[0] = 0;
		if ((o->v[1] = Mul(o->v[1], 0xa000)) < 0x8000) o->v[1] = 0;
		o->timer = 0;
	}
	/* the waves are not the same everywhere */
	d = Abs(b->x - PX(896)) * 2 >> 16;
	swing = Cos(g_clock);
	b->y -= Mul(Mul(PX(3), Cos(d)), swing);
	o->v[5] -= Mul(Mul(PX(2), Sin(d)), swing) >> 16;
	if (hero)
	{
		b->y += PX(3);
		n = (b->x - g_hero.x) / 48;					/* the side he stands on goes down */
		if (n > 65536) n = 65536;
		o->v[5] += n * 2 >> 16;
	}
	if (ninja) b->y += PX(2);
	half = b->y - b->old_y;
	if (hero) g_hero.lift -= half;
	if (ninja) o->rider->b.lift -= half;
	AnimTick(&b->a);
}

static void BoatDraw(OBJECT *o, SPRITES *s)
{
	int		x = (o->b.x >> 16) - g_cam_x, y = (o->b.y >> 16) - g_cam_y;
	ANIM	a;

	g_z = Z_SPRITES;
	SpriteFree(&o->b.a, x, y, 0, ONE, ONE, -o->v[5], s->clut[CL_BOAT], 0);
	if (!(o->way & 1)) return;
	AnimStart(&a, s, A_BOAT);						/* the roof */
	a.step = 1;
	AnimTick(&a);
	g_z = Z_BEHIND;
	SpriteFree(&a, x, y, 0, ONE, ONE, -o->v[5], s->clut[CL_BOAT2], 0);
}

/* ---- the water ----------------------------------------------------------------------- */
/* The original draws it in front of everything on one tick and behind on the next, which
   looks see-through on an old TV. The PlayStation can really draw it half see-through.
   That is a choice for the compiler, in BUILD_PAL.BAT: -DCLEAR_WATER=1 or 0 */
#define WATER_Z		(CLEAR_WATER || (g_clock & 1) ? Z_NEAR : Z_FAR)

static void WaterTick(OBJECT *o)
{
	if (o->b.flags & F_NEW) ObjStart(o, A_WATER, 0);
	AnimTick(&o->b.a);
}

static void WaterDraw(OBJECT *o, SPRITES *s)
{
	int view = g_view_x >> 16, i, x, high;

	if (g_view_y < PX(224) || view < 480 || view > 8416) return;
	x = ((view - 128) & ~127) + ((g_moving * 2 + 128 & 256) >> 2);
	high = ONE + Mul(ONE * 3 / 4, Cos(g_moving * 2));
	g_z = WATER_Z;
	for (i = 0; i < 5; i++, x += 128)
		SpriteFree(&o->b.a, x - g_cam_x, (o->b.y >> 16) - g_cam_y, 0, ONE, high, 0, s->clut[CL_WATER], CLEAR_WATER);
}

static void SplashTick(OBJECT *o)
{
	HERO *h = &g_hero;

	if (o->b.flags & F_NEW) ObjStart(o, A_SPLASH, 0);
	if (h->y > PX(494) && h->old_y < PX(494))
	{
		o->b.x = h->x;
		o->b.y = PX(494);
		Sound(SND_SPLASH);
		ObjStart(o, A_SPLASH, 0);
		o->timer = 1;
	}
	if (o->b.a.ended) o->timer = 0;
	if (o->timer) AnimTick(&o->b.a);
}

static void SplashDraw(OBJECT *o, SPRITES *s)
{
	if (!o->timer) return;
	g_z = WATER_Z;
	SpriteDraw(&o->b.a, (o->b.x >> 16) - g_cam_x, (o->b.y >> 16) - g_cam_y, 0, s->clut[CL_WATER], CLEAR_WATER);
}

/* ===================================================================== */

void ObjectsStart(void)
{
	PLACE	*p = (PLACE *)((char *)g_stage + g_stage->places);
	OBJECT	*o;
	int		i;

	/* the stage is about to begin again: the old crates must leave the map first */
	if (g_stage->number == STAGE_1_1) for (i = 0, o = g_object; i < NUM_OBJECTS; i++, o++)
		if (o->kind == OB_CRATE && !(o->b.flags & F_NEW) && o->b.state != C_FALLS && o->b.state != C_BITS) CrateLift(o);
	bzero((u_char *)g_object, sizeof(g_object));
	TempleStart();
	ForestStart();
	StatuesStart();
	LabStart();
	RoomStart();
	ShaftStart();
	MineStart();
	TowerStart();
	GroveStart();
	KoryuStart();
	CliffStart();
	TunnelStart();
	KazumaStart();
	for (i = g_stage->num_places; i > 0; i--, p++)
		if (p->kind >= 0x1000) ObjectAdd(p->kind, p->x << 16, p->y << 16, p->way, p->item);
}

void ObjectsTick(void)
{
	OBJECT	*o;
	int		i;

	for (i = 0, o = g_object; i < NUM_OBJECTS; i++, o++) switch (o->kind)
	{
	case OB_SIGN:	SignTick(o); break;
	case OB_VAN:	if (o->way & 15) PieceTick(o); else VanTick(o); break;
	case OB_CRATE:	CrateTick(o); break;
	case OB_DOOR:	DoorTick(o); break;
	case OB_BOAT:	BoatTick(o); break;
	case OB_WATER:	WaterTick(o); break;
	case OB_SPLASH:	SplashTick(o); break;
	case OB_PLANT: case OB_SCREEN: case OB_BROKEN: case OB_PLANT_BIT:
					RoomObject(o); break;
	default:		if (o->kind >= OB_LEAVES && o->kind <= OB_BRANCH || o->kind >= OB_GO) ForestObject(o);
					else if (IS_HOUSE(o->kind)) HouseObject(o);
					else if (IS_SHAFT(o->kind)) ShaftObject(o);
					else if (IS_MINE(o->kind)) MineObject(o);
					else if (IS_TOWER(o->kind)) TowerObject(o);
					else if (IS_JUNGLE(o->kind)) JungleObject(o);
					else if (IS_GROVE(o->kind)) GroveObject(o);
					else if (IS_HALL(o->kind)) HallObject(o);
					else if (IS_CLIFF(o->kind)) CliffObject(o);
					else if (IS_TUNNEL(o->kind)) TunnelObject(o);
					else if (IS_KAZUMA(o->kind)) KazumaObject(o);
					else if (o->kind == OB_ROCK_BIT) RockBitTick(o);
					else if (o->kind >= OB_BIRD && o->kind <= OB_BEAM) StatueObject(o);
					else if (o->kind >= OB_TUBE && o->kind <= OB_GLASS_BIT) LabObject(o);
					else if (o->kind >= OB_PIPE) GardenObject(o); else if (o->kind) TempleObject(o);
	}
	TempleTick();
}

/* while the hero uses his magic. Only the gates in stage 2-1 go on closing */
void ObjectsWait(void)
{
	OBJECT	*o;
	int		i;

	for (i = 0, o = g_object; i < NUM_OBJECTS; i++, o++)
		if (o->kind == OB_TREE_GATE) ForestObject(o);
		else if (IS_SHAFT(o->kind)) ShaftWait(o);
		else if (o->kind == OB_ROCK_SIGN && !(o->b.flags & F_NEW)) MineWind();
		else if (o->kind == OB_FALLING) g_shake = 1;
		else if (o->kind == OB_TOWER_LIFT) g_view_x &= ~0xffff;
	KazumaWait();
}

void ObjectsDraw(void)
{
	OBJECT	*o;
	SPRITES	*s = StageSet(SET_OBJECTS);
	int		i;

	for (i = 0, o = g_object; i < NUM_OBJECTS; i++, o++)
	{
		if (!o->kind || (o->b.flags & F_NEW)) continue;
		if (g_stage->number == STAGE_2_1 && Abs(o->b.y - g_view_y - PX(112)) > PX(200)) continue;
		if (o->kind != OB_WATER && o->kind != OB_CLOUD && o->kind != OB_HILL && o->kind != OB_CLOUD2 && o->kind != OB_SKY_CLOUD && o->kind != OB_MIST && o->kind < OB_ROCK_SIGN && Abs(o->b.x - g_view_x - PX(160)) > PX(o->kind == OB_SPEARS ? 400 : 300)) continue;
		g_z = Z_BEHIND;
		switch (o->kind)
		{
		case OB_SIGN:	SignDraw(o, s); break;
		case OB_VAN:	VanDraw(o, s); break;
		case OB_CRATE:	CrateDraw(o, s); break;
		case OB_DOOR:	DoorsDraw(o, s); break;
		case OB_BOAT:	BoatDraw(o, s); break;
		case OB_WATER:	WaterDraw(o, s); break;
		case OB_SPLASH:	SplashDraw(o, s); break;
		case OB_PLANT: case OB_SCREEN: case OB_BROKEN: case OB_PLANT_BIT:
						RoomObjectDraw(o, s); break;
		default:		if (o->kind >= OB_LEAVES && o->kind <= OB_BRANCH || o->kind >= OB_GO) ForestObjectDraw(o, s);
						else if (IS_HOUSE(o->kind)) HouseObjectDraw(o, s);
						else if (IS_SHAFT(o->kind)) ShaftObjectDraw(o, s);
						else if (IS_MINE(o->kind)) MineObjectDraw(o, s);
						else if (IS_TOWER(o->kind)) TowerObjectDraw(o, s);
						else if (IS_JUNGLE(o->kind)) JungleObjectDraw(o, s);
						else if (IS_GROVE(o->kind)) GroveObjectDraw(o, s);
						else if (IS_HALL(o->kind)) HallObjectDraw(o, s);
						else if (IS_CLIFF(o->kind)) CliffObjectDraw(o, s);
						else if (IS_TUNNEL(o->kind)) TunnelObjectDraw(o, s);
						else if (IS_KAZUMA(o->kind)) KazumaObjectDraw(o, s);
						else if (o->kind == OB_ROCK_BIT) RockBitDraw(o, (o->b.x >> 16) - g_cam_x, (o->b.y >> 16) - g_cam_y);
						else if (o->kind >= OB_BIRD && o->kind <= OB_BEAM) StatueObjectDraw(o, s);
						else if (o->kind >= OB_TUBE && o->kind <= OB_GLASS_BIT) LabObjectDraw(o, s);
						else if (o->kind >= OB_PIPE) GardenObjectDraw(o, s); else TempleObjectDraw(o, s);
		}
	}
	TempleDraw();
	ForestDraw();
	g_z = Z_SPRITES;
}
