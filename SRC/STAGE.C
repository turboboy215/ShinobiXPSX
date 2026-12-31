/*
	STAGE.C - loading a stage, its three scroll layers, and its ground.

	The Saturn drew these layers with its background chip. Here every visible
	tile is a 16 x 16 sprite. The PlayStation can not flip a sprite, so flipped
	tiles are drawn as polygons instead.
*/
#include "GAME.H"

#define STAGE_BYTES	(428*1024)			/* the biggest one, 2-1, has 426 */

STAGE	*g_stage;
int		g_cam_x, g_cam_y;
int		g_bottom, g_camera_lock, g_open_top;
int		g_no_ground;
int		g_clock, g_moving, g_left_limit, g_clear, g_start, g_intro;

static u_long	stagemem[STAGE_BYTES/4];
static TILEDEF	*tiles;

u_long *StageMemory(void) { return stagemem; }

static u_long	headmem[2048/4];

void PicturesLoad(char *name, int from, int to)
{
	STGHEAD	*head = (STGHEAD *)headmem;
	PICTURE	*p;
	RECT	r;
	u_long	*picmem = StageWork();
	int		start = CdFind(name, 0);

	CdReadSectors(start, 1, head);
	for (p = head->pic + from; from < to && from < head->num_pictures; from++, p++)
	{
		CdReadSectors(start + p->sector, (p->w * p->h * 2 + 2047) / 2048, picmem);
		setRECT(&r, p->x, p->y, p->w, p->h);
		LoadImage(&r, picmem);
		DrawSync(0);
	}
}

void StageLoad(char *name)
{
	STGHEAD	*head = (STGHEAD *)headmem;
	int		start = CdFind(name, 0);

	PicturesLoad(name, 0, 1000);
	if (head->map_bytes > STAGE_BYTES) printf("The stage is too big: %d\n", (int)head->map_bytes);
	CdReadSectors(start + head->map_sector, (head->map_bytes + 2047) / 2048, stagemem);
	g_stage = (STAGE *)stagemem;
	PicturesForget();
	NyoraiForget();
	MagicColours();
	tiles = (TILEDEF *)((char *)g_stage + g_stage->tiles);
}

SPRITES *StageSet(int n)
{
	return (SPRITES *)((char *)g_stage + g_stage->set[g_stage->num_sets - n]);
}

SPRITES *EnemySet(int kind)
{
	return (SPRITES *)((char *)g_stage + g_stage->set[g_stage->enemy_set[kind]]);
}

/* the hero is about to start, the first time or again after dying */
void StageBegin(void)
{
	g_clock = g_moving = g_left_limit = g_clear = g_intro = g_camera_lock = g_open_top = 0;
	g_bottom = g_stage->height << 16;
	if (g_stage->number == STAGE_7_1 || g_stage->number == STAGE_2_2 || g_stage->number == STAGE_3_1 || g_stage->number == STAGE_4_2 || g_stage->number == STAGE_8_1 || g_stage->number == STAGE_9_2) g_open_top = 1;
	if (g_stage->number == STAGE_5_1)
	{
		g_stage->top = 512;							/* two parts of the cave are higher: MineTick */
		g_camera_lock = LOCK_LOOK_DOWN;
	}
	if (g_stage->number == STAGE_1_2) g_left_limit = 16 << 16;		/* nothing is painted there */
	if (g_stage->number == STAGE_8_1) g_highest = 110 << 16;
	if (g_stage->number == STAGE_9_1) g_highest = 168 << 16;
	if (g_stage->number == STAGE_6_1)					/* JungleTick changes these */
	{
		g_stage->top = 0;
		g_highest = 144 << 16;
	}
	if (g_stage->number == STAGE_7_1 && g_start) g_left_limit = (g_start == 1 ? 1984 : 6352) << 16;
}

/* where the camera can not go back any more */
static void LeftLimit(void)
{
	int x = g_hero.x >> 16;

	if (g_view_x > g_stage->lock_x << 16) g_left_limit = g_stage->lock_x << 16;
	if (g_stage->number == STAGE_7_1)
	{
		if (g_start == 1 && x > 2304) g_left_limit = 1984 << 16;
		if (g_start == 2 && x > 6656) g_left_limit = 6352 << 16;
	}
}

/* has the hero come to another START? Before the objects have their turn */
void StageStarts(void)
{
	int		x = g_hero.x, y = g_hero.y, i;
	START	*s;

	for (i = 1, s = g_stage->start + 1; i < 4; i++, s++)
		if (s->x1 && x >= s->x0 << 16 && x <= s->x1 << 16 && y >= s->y0 << 16 && y <= s->y1 << 16) g_start = i;
}

/* stage 6-1 shows more of what is above him, but not while he is in the air */
static void HowHigh(void)
{
	if (g_stage->number == STAGE_6_1) g_highest = g_hero.flags & F_AIR ? 144 << 16 : 192 << 16;
}

/* what the stage itself does each tick */
void StageTick(void)
{
	HERO	*h = &g_hero;
	int		x = h->x >> 16, y = h->y >> 16;

	g_clock++;
	if (g_frozen)
	{
		if (g_stage->number == STAGE_8_1) { CliffTick(); g_moving++; }		/* the clouds go on, too */
		if (g_stage->number == STAGE_9_1) TunnelTick();
		if (g_stage->number == STAGE_9_2) KazumaStage();
		HowHigh();
		return;
	}
	g_moving++;
	if (g_intro && !(h->flags & F_AIR)) { g_intro = 0; h->signs &= ~SIGN_AUTO; }
	LeftLimit();
	if (g_stage->number == STAGE_2_1) ForestTick();
	if (g_stage->number == STAGE_3_1) LabTick();
	if (g_stage->number == STAGE_3_2) RoomTick();
	if (g_stage->number == STAGE_4_1) HouseTick();
	if (g_stage->number == STAGE_4_2) ShaftTick();
	if (g_stage->number == STAGE_5_1) MineTick();
	if (g_stage->number == STAGE_5_2) TowerTick();
	if (g_stage->number == STAGE_6_1) JungleTick();
	if (g_stage->number == STAGE_8_1) CliffTick();
	if (g_stage->number == STAGE_9_1) TunnelTick();
	if (g_stage->number == STAGE_9_2) KazumaStage();
	if (h->x > g_stage->run_x << 16) h->signs |= SIGN_AUTO;
	/* fell out of the stage. Without a ground it takes less */
	if (h->y > g_view_y + ((g_stage->number == STAGE_4_2 || g_stage->number == STAGE_5_2 ? 480 : 736) << 16))
	{
		h->flags = (h->flags & ~F_AIR) | F_HURT;
		h->health = 0;
	}
	HowHigh();
	if (x >= g_stage->goal_x0 && x <= g_stage->goal_x1 && y >= g_stage->goal_y0 && y <= g_stage->goal_y1) g_clear = 1;
}

void CameraClamp(void)
{
	int height = g_stage->height;

	if (g_stage->number == STAGE_5_2 && TowerWallMoves()) height = 11168;		/* down there he is in the shaft */
	if (g_stage->number == STAGE_8_1) height = g_bottom >> 16;					/* or he can not go back there */
	if (g_stage->number == STAGE_6_1) height = 1536;							/* there is nothing below */

	if (g_cam_x > g_stage->width - SCREEN_W) g_cam_x = g_stage->width - SCREEN_W;
	if (g_cam_y > height - SCREEN_H) g_cam_y = height - SCREEN_H;
	if (g_cam_x < 0) g_cam_x = 0;
	if (g_cam_y < 0) g_cam_y = 0;
	if (g_stage->number == STAGE_9_2) g_cam_y = -(SCREEN_H - 224) / 2;		/* only as high as the original's screen */
}

/* a tile that is mirrored sideways and/or upside down. grey: see LayerDraw */
static void FlippedTile(int z, TILEDEF *t, int w, int x, int y, int clut, int grey)
{
	POLY_FT4	*p = (POLY_FT4 *)g_prim;
	int			px = 320 + 128 * (t->page >> 1), py = (t->page & 1) << 8;
	int			u0 = t->u, u1 = u0 + 16, v0 = t->v, v1 = v0 + 16;

	/* going backwards, the first pixel is 15 and the one after the last is -1 */
	if (w & TILE_HFLIP) { u1 = u0 - 1; u0 += 15; }
	if (w & TILE_VFLIP) { v1 = v0 - 1; v0 += 15; }
	if (u1 > 255) u1 = 255;
	if (v1 > 255) v1 = 255;
	setPolyFT4(p);
	setShadeTex(p, !grey);
	setSemiTrans(p, grey != 0);
	setRGB0(p, grey, grey, grey);
	setXY4(p, x, y, x + 16, y, x, y + 16, x + 16, y + 16);
	setUV4(p, u0, v0, u1, v0, u0, v1, u1, v1);
	p->tpage = getTPage(1, grey ? MagicShade() < 0 ? 2 : 1 : 0, px, py);
	p->clut = clut;
	PutPrim(z, p);
	g_prim = (char *)(p + 1);
}

/* which line of a layer is at the top of the screen. The original only shows 224 lines, and in 5-1 the two
   layers in the back, and in 6-1 the sky, end right there: they stay a bit behind then */
int LayerLine(LAYER *l)
{
	int y = (g_cam_y * l->rate_y >> 8) + l->y, last = l->blocks_h * 512 - SCREEN_H;

	return (g_stage->number == STAGE_5_1 ? l != &g_stage->layer[0] : g_stage->number == STAGE_6_1) && y > last ? last : y;
}

/* half: it is half see-through */
static void LayerDraw(LAYER *l, int base, int half)
{
	u_char	*layout = (u_char *)g_stage + l->layout;
	u_short	*blocks = (u_short *)((char *)g_stage + l->blocks);
	u_short	*row;
	int		px;
	int		py = LayerLine(l);
	int		wide = l->blocks_w * 32, tx, ty, sx, sy, w, z, block, i, line, used = 0, front_used = 0;
	int		clut = l->clut, shade = MagicShade(), grey = shade < 0 ? -shade : shade;
	TILEDEF	*t;
	SPRT_16	*s;
	LAYER	*drifts = &g_stage->layer[g_stage->drift_layer];

	/* the lights of the town flicker: other colours on three of four ticks */
	if (l == &g_stage->layer[2] && g_stage->number == STAGE_7_1 && (g_clock & 3) != 3) clut = g_stage->flicker_clut;
	for (sy = -(py & 15), ty = py >> 4; sy < SCREEN_H; sy += 16, ty++)
	{
		if (ty < 0) continue;
		if (ty >= l->blocks_h * 32)
		{
			if (l != drifts || (g_stage->number != STAGE_6_2 && g_stage->number != STAGE_9_1)) { if (g_stage->number != STAGE_9_2 || l == &g_stage->layer[2]) continue; ty = 0; }
			else if (g_stage->number == STAGE_9_1) ty %= l->blocks_h * 32;	/* the tunnel's wall also goes around up and down */
			else ty = l->blocks_h * 32 - 1;			/* there the hills end right where the original's screen does */
		}
		row = 0;
		px = (g_cam_x * l->rate_x >> 8) + l->x;
		if (l == drifts)							/* it can have bands that move differently */
		{
			line = ty * 16 - l->y;
			for (i = 0; i < 4 && line >= g_stage->drift[i].lines; i++) line -= g_stage->drift[i].lines;
			if (i < 4 && line >= 0)
				px = (g_cam_x * g_stage->drift[i].rate >> 8) + l->x + (g_moving * g_stage->drift[i].speed >> 16);
		}
		for (sx = -(px & 15), tx = px >> 4; sx < SCREEN_W; sx += 16, tx++)
		{
			if (tx < 0) { row = 0; continue; }
			if (tx >= wide)
			{
				if (l != drifts) break;
				tx %= wide;							/* the drifting layer goes around */
				row = 0;
			}
			if (!row || !(tx & 31))				/* a new block starts here */
			{
				block = layout[(ty >> 5) * l->blocks_w + (tx >> 5)];
				if (l == drifts && (block == 255 || g_stage->number == STAGE_6_2 || g_stage->number == STAGE_8_1)) { tx &= 31; block = layout[(ty >> 5) * l->blocks_w]; }
				if (block == 255)
				{
					sx += (31 - (tx & 31)) * 16;	/* skip all of it */
					tx |= 31;
					row = 0;
					continue;
				}
				row = blocks + block * 1024 + (ty & 31) * 32;
			}
			w = row[tx & 31];
			if (!(w & TILE_NUM)) continue;
			t = &tiles[w & TILE_NUM];
			if (t->page == 255) continue;
			if (g_prim > g_prim_end) return;
			if (w & TILE_FRONT) { z = Z_FRONT + t->page; front_used |= 1 << t->page; }
			else                { z = base + t->page; used |= 1 << t->page; }
			/* The magic makes everything behind the sprites darker with one big rectangle. The tiles
			   in front of them are drawn once more, all in one grey, and that is taken away */
			if (shade && ((w & TILE_FRONT) || base > Z_FRONT))
			{
				if (w & (TILE_HFLIP | TILE_VFLIP)) FlippedTile(z, t, w, sx, sy, GREY_CLUT, grey);
				else
				{
					s = (SPRT_16 *)g_prim;
					setSprt16(s);
					setSemiTrans(s, 1);
					setRGB0(s, grey, grey, grey);
					setXY0(s, sx, sy);
					setUV0(s, t->u, t->v);
					s->clut = GREY_CLUT;
					PutPrim(z, s);
					g_prim = (char *)(s + 1);
				}
			}
			if (w & (TILE_HFLIP | TILE_VFLIP))
			{
				FlippedTile(z, t, w, sx, sy, clut, 0);
				continue;
			}
			s = (SPRT_16 *)g_prim;
			setSprt16(s);
			setShadeTex(s, 1);
			setSemiTrans(s, half);
			setXY0(s, sx, sy);
			setUV0(s, t->u, t->v);
			s->clut = clut;
			PutPrim(z, s);
			g_prim = (char *)(s + 1);
		}
	}
	for (i = 0; i < 10; i++)
	{
		w = getTPage(1, 0, 320 + 128 * (i >> 1), (i & 1) << 8);
		if ((used >> i & 1) && base < Z_FRONT) AddTPage(base + i, w);
		if (shade) w = getTPage(1, shade < 0 ? 2 : 1, 320 + 128 * (i >> 1), (i & 1) << 8);
		if ((used >> i & 1) && base > Z_FRONT) AddTPage(base + i, w);
		if (front_used >> i & 1) AddTPage(Z_FRONT + i, w);
	}
}

/* Stage 5-2, in the shaft: the wall far behind is nine columns of the same picture, and each has its own
   speed. Their edges can be in the middle of a tile. None of these tiles is mirrored or in front of anything */
static void TowerDraw(LAYER *l, int base)
{
	static struct { u_char tiles, rate; } column[9] =		/* 8 pixels each. rate: 256 = moves with the camera */
		{ { 4, 0 }, { 6, 192 }, { 2, 128 }, { 3, 80 }, { 10, 40 }, { 3, 80 }, { 2, 128 }, { 6, 192 }, { 4, 0 } };
	u_short	*blocks = (u_short *)((char *)g_stage + l->blocks);
	int		px = g_cam_x + l->x, clut = l->clut, i, sx, x, w, left, to = 0, py, sy, ty, n, used = 0;
	TILEDEF	*t;
	SPRT	*s;

	for (i = left = 0; i < 9; i++, left = to)
	{
		to = left + column[i].tiles * 8;
		py = ((g_view_y >> 16) * column[i].rate >> 8) + l->y - (SCREEN_H - 224) / 2;
		for (sx = left; sx < to; sx += w)
		{
			x = px + sx;
			w = 16 - (x & 15);
			if (w > to - sx) w = to - sx;
			if (((u_char *)g_stage + l->layout)[(x >> 9) & 1] == 255) continue;
			for (sy = -(py & 15), ty = py >> 4; sy < SCREEN_H; sy += 16, ty++)
			{
				n = blocks[(ty & 31) * 32 + (x >> 4 & 31)] & TILE_NUM;
				t = &tiles[n];
				if (!n || t->page == 255) continue;
				if (g_prim > g_prim_end) return;
				s = (SPRT *)g_prim;
				setSprt(s);
				setShadeTex(s, 1);
				setXY0(s, sx, sy);
				setUV0(s, t->u + (x & 15), t->v);
				setWH(s, w, 16);
				s->clut = clut;
				PutPrim(base + t->page, s);
				g_prim = (char *)(s + 1);
				used |= 1 << t->page;
			}
		}
	}
	for (i = 0; i < 10; i++)
		if (used >> i & 1) AddTPage(base + i, getTPage(1, 0, 320 + 128 * (i >> 1), (i & 1) << 8));
}

void StageDraw(void)
{
	int i, k, depth, front;

	PicturesNext();
	if (g_stage->number == STAGE_3_1) LabDraw();
	HallDark();
	CliffLight();
	if (g_stage->number == STAGE_9_1) TunnelDraw();
	if (g_stage->number == STAGE_9_2) KazumaStageDraw();
	if (g_stage->number == STAGE_4_2) { ShaftDraw(); return; }		/* it only has this one picture */
	for (i = 0; i < 3; i++)
	{
		/* depth = how many layers are behind this one */
		for (k = depth = 0; k < 3; k++)
			if (g_stage->layer[k].priority < g_stage->layer[i].priority ||
				(g_stage->layer[k].priority == g_stage->layer[i].priority && k > i)) depth++;
		/* these are in front of the sprites: the dinosaur's neck, in 3-2 the bar and the glass,
		   in 4-1 the walls and the pillars, in 6-2 the ground and the trees, in 8-2 the rock */
		front = (i == 2 && g_stage->number == STAGE_3_1) || (i != 1 && (g_stage->number == STAGE_3_2 || g_stage->number == STAGE_4_1)) || (!i && (g_stage->number == STAGE_6_2 || g_stage->number == STAGE_8_2));
		if (i == 2 && g_stage->number == STAGE_3_2 && !RoomGlass()) continue;
		if (g_stage->number == STAGE_9_2)
		{
			if (!KazumaLayer(i)) continue;
			if (i == 2) { BirdDraw(&g_stage->layer[2], tiles, Z_LAYER(depth)); continue; }
		}
		if (i == 1 && g_stage->number == STAGE_5_2 && TowerWallMoves()) { TowerDraw(&g_stage->layer[1], Z_LAYER(depth)); continue; }
		LayerDraw(&g_stage->layer[i], front ? Z_NECK : Z_LAYER(depth), i == 2 && g_stage->number == STAGE_3_2);
	}
}

/* where the tile at this pixel of the stage is kept */
u_short *TileAt(int x, int y)
{
	LAYER	*l = &g_stage->layer[g_stage->ground];
	int		block;

	x += l->x;
	y += l->y;
	if (x < 0 || y < 0 || x >= l->blocks_w * 512 || y >= l->blocks_h * 512) return 0;
	block = ((u_char *)g_stage + l->layout)[(y >> 9) * l->blocks_w + (x >> 9)];
	if (block == 255) return 0;
	return (u_short *)((char *)g_stage + l->blocks) + block * 1024 + (y >> 4 & 31) * 32 + (x >> 4 & 31);
}

static int SolidByte(int x, int y)
{
	u_short *t = TileAt(x, y);

	return t ? tiles[*t & TILE_NUM].solid : 0;
}

/* Each tile has one bit for each 8 x 8 quarter that is solid:
   4 = top left, 8 = top right, 1 = bottom left, 2 = bottom right */
static u_char quarter[4] = { 4, 8, 1, 2 };

int Solid(int x, int y)
{
	return SolidByte(x, y) & quarter[(y >> 3 & 1) * 2 + (x >> 3 & 1)];
}

int StageTouch(int x, int y)
{
	/* the original's 8 kinds of ground */
	static u_char	kind[8] =
	{
		T_ROOF | T_FLOOR | T_LEFT | T_RIGHT | T_BARS,		/* ordinary */
		T_FLOOR | T_BARS,
		T_FLOOR,											/* a thin floor */
		T_BARS,
		T_ROOF | T_FLOOR | T_LEFT | T_RIGHT | T_HURTS,
		T_ROOF | T_FLOOR | T_LEFT | T_RIGHT,				/* nothing to hold on to */
		0, 0
	};
	int		s;

	if (g_no_ground) return 0;
	x >>= 16;
	y >>= 16;
	s = SolidByte(x, y);
	return s & quarter[(y >> 3 & 1) * 2 + (x >> 3 & 1)] ? kind[s >> 4 & 7] : 0;
}

/* rails are not solid. The converter has put the kind of rail where the kind of ground is */
int TileRail(int word)
{
	int s = tiles[word & TILE_NUM].solid;

	return s & 15 ? 0 : s >> 4;
}

int LayerTouch(int layer, int x, int y)
{
	int was = g_stage->ground, t;

	g_stage->ground = layer;
	t = StageTouch(x, y);
	g_stage->ground = was;
	return t;
}

int StageKind(int x, int y)
{
	int s;

	x >>= 16;
	y >>= 16;
	s = SolidByte(x, y);
	return s & quarter[(y >> 3 & 1) * 2 + (x >> 3 & 1)] ? s >> 4 & 7 : 15;
}
