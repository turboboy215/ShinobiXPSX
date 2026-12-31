/*
	CAMERA.C - follows the hero, by the original's rules.

	The hero has a place on the screen where the camera likes him to be. He may
	move a few pixels around it. Walking slides that place towards the other side
	of the screen, so you see more of what is ahead. After standing still for a
	second, up and down look up and down.

	g_view_x and g_view_y are the original's 320 x 224 view, in 16.16 fixed point.
	The PlayStation shows 240 lines, so g_cam_y starts 8 lines above it.
*/
#include "GAME.H"

#define PX(n)		((n) << 16)
#define VIEW_H		224

/* where the hero may be on the screen */
#define LEFTMOST	g_leftmost
#define RIGHTMOST	(g_stage->number == STAGE_5_1 ? PX(192) : PX(210))
/* stages 4-1 and 5-1 show more of what is above him */
/* and in 6-1 it depends on whether he is in the air: HowHigh in STAGE.C. In the second half of 8-1 he is further down: CliffTick. And in the tunnels of 9-1: TunnelTick */
#define HIGHEST		(g_stage->number == STAGE_6_1 || g_stage->number == STAGE_8_1 || g_stage->number == STAGE_9_1 ? g_highest : g_stage->number == STAGE_4_1 || g_stage->number == STAGE_5_1 ? PX(160) : PX(110))
#define LOWEST		(g_stage->number == STAGE_9_1 ? g_highest + (g_moving ? PX(8) : PX(24)) : g_stage->number == STAGE_6_1 || (g_stage->number == STAGE_8_1 && g_highest > PX(170)) ? g_highest + PX(16) : g_stage->number == STAGE_4_1 ? PX(208) : g_stage->number == STAGE_5_1 ? PX(168) : PX(170))
#define LOOK_UP		PX(240)
#define LOOK_DOWN	PX(40)

int g_view_x, g_view_y;
int g_view_was;						/* g_view_x one tick ago */
int g_highest;						/* only for stages 6-1, 8-1 and 9-1 */
int g_leftmost;						/* 110 pixels, but in stage 5-1 it changes */
static int place_x, place_y;		/* where he should be on the screen now */
static int pan;

static int Clamp(int v, int low, int high)
{
	if (v < low) v = low;
	return v > high ? high : v;						/* if both are wrong, this one counts */
}

void CameraStart(int x, int y)
{
	g_leftmost = PX(110);
	place_x = PX(96);
	place_y = PX(177);
	pan = 0;
	g_view_x = x - place_x;
	if (g_view_x > PX(g_stage->width - SCREEN_W) - 1) g_view_x = PX(g_stage->width - SCREEN_W) - 1;
	g_view_y = y - place_y;
	g_view_was = g_view_x;
}

/* the hero is where he should be now */
void CameraHere(int x, int y)
{
	place_x = x - g_view_x;
	place_y = y - g_view_y;
}

/* pad = the buttons of the tick before, idle = ticks the hero has done nothing */
void CameraTick(int x, int y, int pad, int idle)
{
	static signed char	shake[4] = { -2, 0, 2, 0 };
	int					d = 0, sx = x - g_view_x, sy = y - g_view_y;

	g_view_was = g_view_x;
	if (sx < place_x - PX(6) && !(g_camera_lock & LOCK_LEFT)) { g_view_x = x - place_x + PX(6); d = PX(4); }
	else if (sx > place_x + PX(6) && !(g_camera_lock & LOCK_RIGHT)) { g_view_x = x - place_x - PX(6); d = -PX(4); }
	d = Clamp(place_x + d, LEFTMOST, RIGHTMOST) - place_x;
	if (g_frozen) pad = 0;
	if (pad & PAD_LEFT) pan = PX(4);
	if (pad & PAD_RIGHT) pan = -PX(4);
	if ((g_camera_lock & LOCK_RIGHT) && pan < 0) pan = 0;
	if ((g_camera_lock & LOCK_LEFT) && pan > 0) pan = 0;
	if (!g_frozen)
	{
		if (pan > 0 && place_x > RIGHTMOST - PX(32)) pan = pan * 7 >> 3;
		if (pan < 0 && place_x < LEFTMOST + PX(32)) pan = pan * 7 >> 3;
		if (pan > -0x800 && pan < 0x800) pan = 0;
		d += pan;
	}
	d = Clamp(d, -PX(4), PX(4));
	place_x += d;
	g_view_x -= d;

	d = 0;
	if (sy < place_y - PX(7) && !(g_camera_lock & LOCK_UP)) { g_view_y = y - place_y + PX(7); d = PX(3); }
	else if (sy > place_y + PX(2)) { g_view_y = y - place_y - PX(2); d = -PX(3); }
	d = Clamp(place_y + d, HIGHEST, LOWEST) - place_y;
	d = Clamp(d, -PX(3), PX(3));
	if (idle > 48)
	{
		if ((pad & PAD_UP) && !(g_camera_lock & (LOCK_UP | LOCK_LOOK_UP))) d = place_y < LOOK_UP ? PX(2) : 0;
		if ((pad & PAD_DOWN) && !(g_camera_lock & LOCK_LOOK_DOWN)) d = place_y > LOOK_DOWN ? -PX(2) : 0;
	}
	place_y += d;
	g_view_y -= d;

	g_view_x = Clamp(g_view_x, g_left_limit, PX(g_stage->width - SCREEN_W) - 1);
	g_view_y = Clamp(g_view_y, g_stage->number == STAGE_5_2 ? TowerTop() : PX(g_stage->top), g_bottom - PX(VIEW_H) - 1);
	if (g_shake) g_view_y += shake[g_clock & 3] << 16;
	g_cam_x = g_view_x >> 16;
	g_cam_y = (g_view_y >> 16) - (SCREEN_H - VIEW_H) / 2;
}
