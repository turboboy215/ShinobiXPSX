/*
	DATAFMT.H - the files made by tools\make_ps1_data.py.
	If you change something here, change it there too.
*/
typedef struct { u_short x, y, w, h; u_long sector; } PICTURE;

typedef struct						/* first sector of a .STG file */
{
	char	magic[4];				/* "STG1" */
	u_short	num_pictures, num_sets;
	u_long	map_sector, map_bytes;
	PICTURE	pic[1];
} STGHEAD;

typedef struct
{
	u_short	blocks_w, blocks_h;		/* a block is 32 x 32 tiles, 512 x 512 pixels */
	short	x, y;					/* where the camera sees the layer at 0,0 */
	u_short	rate_x, rate_y;			/* 256 = moves with the camera, 128 = half speed */
	u_short	priority;				/* bigger is nearer */
	u_short	clut;
	u_long	layout;					/* block numbers, 255 = empty */
	u_long	blocks;					/* tile words */
	u_long	spare;
} LAYER;

/* a tile word */
#define TILE_NUM	0x0fff
#define TILE_FRONT	0x1000
#define TILE_VFLIP	0x4000
#define TILE_HFLIP	0x8000

/* page 255 = nothing to draw. solid: the low 4 bits are the solid quarters,
   the high 4 bits the kind of ground (see StageTouch) */
typedef struct { u_char u, v, page, solid; } TILEDEF;

typedef struct { short x, y, x0, y0, x1, y1; } START;	/* where to begin, and the area that turns it on */

typedef struct						/* the part of a stage kept in main memory */
{
	u_short	width, height;			/* what the camera may show, in pixels */
	LAYER	layer[3];				/* layer 0 is the one you walk on */
	u_long	tiles, num_tiles;
	u_long	num_sets;
	u_long	set[8];					/* SPRITES: the enemies, then objects, items, effects */
	u_short	font_tpage;
	u_char	font_u, font_v;
	u_short	font_clut;
	u_short	ground;					/* which layer he stands on */
	u_long	places, num_places;		/* PLACE: where the enemies and objects are */
	u_long	star_speed;				/* fixed: of the enemies' shurikens */
	u_short	crate[4];				/* the tile words of a crate */
	struct { u_short lines, speed, rate, spare; } drift[4];	/* bands of the furthest layer. rate: as rate_x.
								   speed: 65536 = one pixel a tick, by itself */
	START	start[4];
	short	lock_x;					/* once the camera is past this it does not go back */
	short	run_x;					/* from here the hero runs by himself */
	short	goal_x0, goal_y0, goal_x1, goal_y1;	/* the end of the stage */
	u_char	enemy_set[40];			/* enemy number -> which of set[] he is in, 255 = not in this stage */
	u_short	number;					/* STAGE_ in GAME.H */
	short	top;					/* the camera does not go further up */
	u_short	flicker_clut;			/* the furthest layer's other colours */
	u_short	drift_layer;			/* which layer has the bands */
	u_long	boss_colours;			/* HIS_ in HANNYA.C, or L_ in LAB.C: 256 each, 0 = there are none */
	u_short	hud_tpage;				/* the status display, see STATUS.C */
	u_char	hud_u, hud_v;
	u_short	hud_clut[4];
	struct { u_short tpage; u_char u, v; } pause[3];	/* PAUSE, SCORE and HIGH, digits: see PAUSE.C */
	u_short	pause_clut[2];
} STAGE;
typedef struct { u_short kind; short x, y; u_char way, item; } PLACE;

typedef struct
{
	u_short	tpage;
	u_char	u, v, w, h;				/* the empty edges are cut off */
	u_char	trim_x, trim_y;			/* how much was cut off */
	u_char	full_w, full_h;			/* the size before that */
	u_short	bytes;					/* only for pictures in main memory: of one row */
	u_long	data;					/* and where it is, from the start of its SPRITES. 0 = it is in video memory.
									   Plus TEX_ */
} TEX;
#define TEX_PACKED	0x80000000		/* the way HERO.C can unpack */
#define TEX_SLOT	0x40000000		/* a big one of the magic: see HeroPlace */
#define TEX_WHERE	0x00ffffff
typedef struct { u_short first, count; } RANGE;
typedef struct { u_short first, box; u_char count, boxes; u_short spare; } FRAME;	/* parts and hit areas */
typedef struct { short kind, x0, y0, x1, y1; } BOX;
typedef struct { u_short tex; short x, y; u_short flip; } PART;	/* flip: 1 = sideways, 2 = upside down */
typedef struct { u_short op, value; } STEP;

typedef struct
{
	u_short	num_tex, num_frames, num_anims, num_cluts;
	u_long	tex, frames, parts, anims, steps, boxes;	/* offsets from the start of this */
	u_short	clut[14];							/* colour variations */
} SPRITES;

/* animation commands. Below OP_BLANK: a frame number, + 0x4000 AF_TURN, + 0x8000 AF_STEP */
#define OP_BLANK	0xefff
#define OP_SOUND	0xfa00		/* see AnimSound */
#define OP_SKIP		0xfb00		/* where AF_SKIP goes */
#define OP_ADD		0xfc00		/* add to the animation's flags */
#define OP_SET		0xfd00		/* set the low 4 flags */
#define OP_GOTO		0xfe00
#define OP_END		0xff00
