/* SPRITE.C - animations, drawing sprites, and text. */
#include "GAME.H"

void AnimStart(ANIM *a, SPRITES *s, int anim)
{
	a->spr = s;
	a->anim = anim;
	a->step = 0;
	a->ended = 0;
	a->frame = -1;
	a->count = 0;
	a->flags = 0;
	a->skip_to = 0;
	a->wait = 0;
}

/* The original game keeps its times in 60ths of a second. The European version
   turns them into 50ths with this same sum. */
#define DURATION(d)	(((d) * 0xd5 + 0x80) >> 8)
#define FOREVER		0xffff

void AnimTick(ANIM *a)
{
	RANGE	*r = &ANIMS(a->spr)[a->anim];
	STEP	*first = STEPS(a->spr) + r->first, *s;
	int		tries;

	if ((a->flags & AF_SKIP) && a->step < a->skip_to) a->step = a->skip_to;
	s = first + a->step;
	if (s->op < 0xf000 && !a->ended)			/* a picture is showing: is its time over? */
	{
		if (!a->wait) a->count++;
		if (s->value != FOREVER && a->count > DURATION(s->value))
		{
			s++;
			a->count = 0;
		}
	}
	for (tries = 0; tries < 32 && s->op >= 0xf000 && !a->ended; tries++)	/* commands */
	{
		switch (s->op & 0xff00)
		{
		case OP_END:	a->ended = 1; a->count = 0; s -= 2; break;		/* stay on the last picture */
		case OP_GOTO:	a->count = 0; s = first + s->value - 1; break;
		case OP_SET:	a->flags = (a->flags & ~15) | (s->value & 15); break;
		case OP_ADD:	a->flags |= s->value; break;
		case OP_SKIP:	a->skip_to = s->value; break;
		case OP_SOUND:	AnimSound(s->value); break;
		}
		s++;
	}
	if (s < first) s = first;					/* an animation without pictures */
	a->step = s - first;
	a->flags &= ~(AF_TURN | AF_STEP);
	if (s->op >= OP_BLANK) { a->frame = -1; return; }
	a->frame = s->op & 0xfff;
	if (s->op & 0x8000) a->flags |= AF_STEP;
	if (s->op & 0x4000) a->flags |= AF_TURN;
}

/* ---- pictures that stay in main memory ---------------------------------- */
/* Some enemies have more pictures than fit into video memory. This half page is
   for what they need right now: 128 bytes wide and 256 lines high, filled in rows */
#define RAM_X	896
#define RAM_Y	256
#define NUM_HELD 32
static struct { TEX *t; int x, y, frame; } kept[NUM_HELD];
static int row_x, row_y, row_h, now;
static int in_the_way;				/* something did not fit between the others */

void PicturesForget(void)
{
	bzero((u_char *)kept, sizeof(kept));
	row_x = row_y = row_h = in_the_way = 0;
}

void PicturesNext(void)
{
	now++;
	if (in_the_way) PicturesForget();				/* all of them in a new order */
}

/* makes room for w x h. What this frame already uses must stay */
static int Room(int w, int h)
{
	TEX	*t;
	int	i, tries, busy;

	for (tries = 0; tries < 12; tries++)
	{
		if (row_x + w > 128) { row_x = 0; row_y += row_h; row_h = 0; }
		if (row_y + h > 256) row_x = row_y = row_h = 0;
		for (i = busy = 0; i < NUM_HELD; i++)
		{
			t = kept[i].t;
			if (!t || kept[i].x >= row_x + w || kept[i].x + t->bytes <= row_x ||
				kept[i].y >= row_y + h || kept[i].y + t->h <= row_y) continue;
			if (kept[i].frame == now)
			{
				row_x = 0;
				row_y = kept[i].y + t->h;
				row_h = 0;
				busy = 1;
				break;
			}
			kept[i].t = 0;
		}
		if (!busy) return 1;
	}
	return 0;
}

/* a picture that is about to be drawn */
static TEX *Picture(SPRITES *s, int n)
{
	static TEX	none;
	TEX			*t = &TEXS(s)[n];
	char		*data = (char *)s + (t->data & TEX_WHERE);
	RECT		r;
	int			i;

	if (!t->data || !t->w) return t;
	if (t->data & TEX_SLOT) return HeroPlace(t, data);
	for (i = 0; i < NUM_HELD; i++) if (kept[i].t == t) { kept[i].frame = now; return t; }
	for (i = 0; i < NUM_HELD; i++) if (!kept[i].t) break;
	if (i == NUM_HELD || !Room(t->bytes, t->h)) { in_the_way = 1; return &none; }
	for (i = 0; i < NUM_HELD - 1; i++) if (!kept[i].t) break;
	kept[i].t = t;
	kept[i].x = row_x;
	kept[i].y = row_y;
	kept[i].frame = now;
	setRECT(&r, RAM_X + row_x / 2, RAM_Y + row_y, t->bytes / 2, t->h);
	if (t->data & TEX_PACKED) data = (char *)HeroUnpack(data);
	LoadImage(&r, (u_long *)data);
	t->u = t->tpage & 0x80 ? row_x : row_x * 2;		/* 8-bit or 4-bit */
	t->v = row_y;
	row_x += t->bytes;
	if (t->h > row_h) row_h = t->h;
	return t;
}

/* one piece of a texture page on the screen, x and y are its top left corner */
int g_z = Z_SPRITES;
static int see_through;			/* 1 to 3: draw it blended with what is behind */

int g_clut8;						/* if not 0: the colours of the 8-bit pictures */
#define COLOURS(t,c)	(g_clut8 && ((t)->tpage & 0x80) ? g_clut8 : (c))

void PictureBlend(int on) { see_through = on; }

void PictureDraw(int z, int tpage, int clut, int u, int v, int w, int h, int x, int y, int flip)
{
	if (x >= SCREEN_W || y >= SCREEN_H || x + w <= 0 || y + h <= 0) return;
	if (g_prim > g_prim_end) return;
	if (!flip)
	{
		SPRT *s = (SPRT *)g_prim;
		setSprt(s);
		setShadeTex(s, 1);
		setSemiTrans(s, see_through);
		setXY0(s, x, y);
		setUV0(s, u, v);
		setWH(s, w, h);
		s->clut = clut;
		PutPrim(z, s);
		g_prim = (char *)(s + 1);
		AddTPage(z, tpage);
	}
	else
	{
		POLY_FT4	*p = (POLY_FT4 *)g_prim;
		int			u0 = u, u1 = u + w, v0 = v, v1 = v + h;

		if (flip & 1) { u1 = u ? u - 1 : 0; u0 = u + w - 1; }	/* there is nothing before the edge of the page */
		if (flip & 2) { v1 = v ? v - 1 : 0; v0 = v + h - 1; }
		if (u1 > 255) u1 = 255;
		if (v1 > 255) v1 = 255;
		setPolyFT4(p);
		setShadeTex(p, 1);
		setSemiTrans(p, see_through);
		setXY4(p, x, y, x + w, y, x, y + h, x + w, y + h);
		setUV4(p, u0, v0, u1, v0, u0, v1, u1, v1);
		p->tpage = tpage;
		p->clut = clut;
		PutPrim(z, p);
		g_prim = (char *)(p + 1);
	}
}

void PictureTurned(int z, int tpage, int clut, int u, int v, int w, int h, int cx, int cy, int x, int y, int flip, int angle)
{
	POLY_FT4	*p = (POLY_FT4 *)g_prim;
	int			c = rcos(angle << 4), s = rsin(angle << 4);
	int			u0 = u, u1 = u + w - 1, v0 = v, v1 = v + h - 1, i;

	if (g_prim > g_prim_end) return;
	/* stay one pixel inside: a turned polygon may look just past the edge */
	if (flip & 1) { i = u0; u0 = u1; u1 = i; }
	if (flip & 2) { i = v0; v0 = v1; v1 = i; }
	setPolyFT4(p);
	setShadeTex(p, 1);
	setSemiTrans(p, see_through);
#define TURN_X(a,b)	(cx + (((a) * c - (b) * s) >> 12))
#define TURN_Y(a,b)	(cy + (((a) * s + (b) * c) >> 12))
	setXY4(p, TURN_X(x, y), TURN_Y(x, y), TURN_X(x + w, y), TURN_Y(x + w, y),
		TURN_X(x, y + h), TURN_Y(x, y + h), TURN_X(x + w, y + h), TURN_Y(x + w, y + h));
	setUV4(p, u0, v0, u1, v0, u0, v1, u1, v1);
	p->tpage = tpage;
	p->clut = clut;
	PutPrim(z, p);
	g_prim = (char *)(p + 1);
}

/* x and y are the object's position on the screen, flip 1 = facing left */
void SpriteDraw(ANIM *a, int x, int y, int flip, int clut, int fade)
{
	FRAME	*r;
	PART	*p;
	TEX		*t;
	int		i, px, py, f;

	if (a->frame < 0) return;
	see_through = fade != 0;		/* 1, 2: half. 3: a quarter added on */
	r = &FRAMES(a->spr)[a->frame];
	p = PARTS(a->spr) + r->first + r->count - 1;
	/* the first part is the nearest: what is added last is drawn first */
	for (i = 0; i < r->count; i++)
	{
		p = PARTS(a->spr) + r->first + r->count - 1 - i;
		t = Picture(a->spr, p->tex);
		if (!t->w) continue;
		f = p->flip ^ flip;
		px = flip ? -p->x - t->full_w : p->x;
		py = p->y;
		px += (f & 1) ? t->full_w - t->trim_x - t->w : t->trim_x;
		py += (f & 2) ? t->full_h - t->trim_y - t->h : t->trim_y;
		PictureDraw(g_z, t->tpage | (fade == 3 ? 3 << 5 : 0), COLOURS(t, clut), t->u, t->v, t->w, t->h, x + px, y + py, f);
	}
	see_through = 0;
}

/* the same, turned around its own middle point. angle: 256 = once around, clockwise */
void SpriteTurned(ANIM *a, int x, int y, int angle, int clut, int fade)
{
	FRAME	*r;
	PART	*p;
	TEX		*t;
	int		i;

	if (a->frame < 0 || x < -64 || x > SCREEN_W + 64 || y < -64 || y > SCREEN_H + 64) return;
	see_through = fade != 0;
	r = &FRAMES(a->spr)[a->frame];
	p = PARTS(a->spr) + r->first;
	for (i = 0; i < r->count; i++, p++)
	{
		t = Picture(a->spr, p->tex);
		if (t->w) PictureTurned(g_z, t->tpage, COLOURS(t, clut), t->u, t->v, t->w, t->h, x, y,
			p->x + t->trim_x, p->y + t->trim_y, p->flip, angle);
	}
	see_through = 0;
}

static void Quad(TEX *t, int flip, int clut, int fade, short *xy)
{
	POLY_FT4	*p = (POLY_FT4 *)g_prim;
	int			u0 = t->u, u1 = u0 + t->w - 1, v0 = t->v, v1 = v0 + t->h - 1, i;

	if (g_prim > g_prim_end) return;
	if (flip & 1) { i = u0; u0 = u1; u1 = i; }
	if (flip & 2) { i = v0; v0 = v1; v1 = i; }
	setPolyFT4(p);
	setShadeTex(p, 1);
	setSemiTrans(p, fade != 0);
	setXY4(p, xy[0], xy[1], xy[2], xy[3], xy[4], xy[5], xy[6], xy[7]);
	setUV4(p, u0, v0, u1, v0, u0, v1, u1, v1);
	p->tpage = t->tpage | (fade == 3 ? 3 << 5 : 0);
	p->clut = clut;
	PutPrim(g_z, p);
	g_prim = (char *)(p + 1);
}

void PieceDraw(SPRITES *s, int tex, int cx, int cy, int dx, int dy, int flip, int sx, int sy, int angle, int clut, int fade)
{
	TEX		*t = Picture(s, tex);
	int		c = rcos(angle << 4), n = rsin(angle << 4), i, x, y;
	short	xy[8];

	if (!t->w || cx < -128 || cx > SCREEN_W + 128 || cy < -128 || cy > SCREEN_H + 128) return;
	dx += flip & 1 ? t->full_w - t->trim_x - t->w : t->trim_x;
	dy += flip & 2 ? t->full_h - t->trim_y - t->h : t->trim_y;
	for (i = 0; i < 4; i++)
	{
		x = (dx + (i & 1 ? t->w : 0)) * sx >> 4;	/* 256 = 1 pixel */
		y = (dy + (i & 2 ? t->h : 0)) * sy >> 4;
		xy[i * 2] = cx + ((x * c - y * n) >> 20);
		xy[i * 2 + 1] = cy + ((x * n + y * c) >> 20);
	}
	Quad(t, flip, COLOURS(t, clut), fade, xy);
}

void SpriteFree(ANIM *a, int x, int y, int flip, int sx, int sy, int angle, int clut, int fade)
{
	FRAME	*r;
	PART	*p;
	int		i;

	if (a->frame < 0) return;
	if (sx == ONE && sy == ONE && !(angle & 255)) { SpriteDraw(a, x, y, flip, clut, fade); return; }
	r = &FRAMES(a->spr)[a->frame];
	p = PARTS(a->spr) + r->first + r->count - 1;
	for (i = 0; i < r->count; i++, p--)
		PieceDraw(a->spr, p->tex, x, y, flip ? -p->x - TEXS(a->spr)[p->tex].full_w : p->x, p->y, p->flip ^ flip, sx, sy, angle, clut, fade);
}

void CornersDraw(SPRITES *s, int tex, short *at, int clut, int fade)
{
	TEX		*t = &TEXS(s)[tex];
	int		i, k, a, b, left, right;
	short	xy[8];

	if (!t->w) return;
	for (i = 0; i < 4; i++)							/* the empty rim of the picture was cut off */
	{
		a = t->trim_x + (i & 1 ? t->w : 0);
		b = t->trim_y + (i & 2 ? t->h : 0);
		for (k = 0; k < 2; k++)
		{
			left = at[k] * 256 + (at[4 + k] - at[k]) * 256 * b / t->full_h;
			right = at[2 + k] * 256 + (at[6 + k] - at[2 + k]) * 256 * b / t->full_h;
			xy[i * 2 + k] = (left + (right - left) * a / t->full_w) >> 8;
		}
	}
	Quad(t, 0, COLOURS(t, clut), fade, xy);
}

void DoorDraw(SPRITES *s, int tex, int x0, int top0, int bottom0, int x1, int top1, int bottom1, int clut)
{
	TEX		*t = &TEXS(s)[tex];
	int		i, a, b, top, high;
	short	xy[8];

	if (!t->w) return;
	for (i = 0; i < 2; i++)							/* its left side, its right side */
	{
		a = t->trim_x + (i ? t->w : 0);				/* how far across the whole door */
		b = t->full_w;
		top = top0 + (top1 - top0) * a / b;
		high = bottom0 + (bottom1 - bottom0) * a / b - top;
		xy[i * 2] = xy[i * 2 + 4] = x0 + (x1 - x0) * a / b;
		xy[i * 2 + 1] = top + high * t->trim_y / t->full_h;
		xy[i * 2 + 5] = top + high * (t->trim_y + t->h) / t->full_h;
	}
	Quad(t, 0, clut, 0, xy);
}

void Text(int x, int y, char *s)
{
	SPRT_8	*p;
	int		c;

	for (; *s; s++, x += 7)
	{
		c = *s - 32;
		if (c <= 0 || g_prim > g_prim_end) continue;
		p = (SPRT_8 *)g_prim;
		setSprt8(p);
		setShadeTex(p, 1);
		setXY0(p, x, y);
		setUV0(p, g_stage->font_u + (c & 15) * 8, g_stage->font_v + (c >> 4) * 8);
		p->clut = g_stage->font_clut;
		PutPrim(Z_TEXT, p);
		g_prim = (char *)(p + 1);
	}
	AddTPage(Z_TEXT, g_stage->font_tpage);
}

char *Num(int n)
{
	static char	t[12];
	int			i = 11, neg = n < 0;

	if (neg) n = -n;
	t[i] = 0;
	do { t[--i] = '0' + n % 10; n /= 10; } while (n && i > 1);
	if (neg) t[--i] = '-';
	return &t[i];
}
