/*
	MAIN.C - the Shinobi-X port: the logo, the intro, the title with its options, all the
	stages, the movies between them, and the ending.

	In a stage (the control type in the options changes the three buttons)
	D-pad		walk. Twice the same way = run. Down = crouch
	X			jump, higher if held
	SQUARE		sword. Hold it to guard
	CIRCLE		throw
	TRIANGLE	magic, when its sign is at the top of the screen
	R1 or L1	guard. In the air: kick
	START		pause. With PAUSE_QUIT SELECT then goes back to the title. The stage select: see PAUSE.C
	For testing (TEST_KEYS in GAME.H):
	SELECT		free camera: the D-pad moves it, R1 = fast.
				SELECT again drops the hero in the middle of the screen.
				START while the camera is free: the next stage
	L2			numbers on or off
	R2			hit areas on or off: green = body, blue = guard, red = weapon,
				yellow = weak spot
*/
#include "GAME.H"

#ifndef START_PAL
#define START_PAL 1
#endif

/* the stages that are here, in the order you play them, and the movies before them.
   first: where it goes on after a continue. number: of the stage, as the game counts.
   before: one more movie, before the other one. The original has DEMO_7 on its disc but never
   plays it (MOVIE_DEMO_7) */
static struct { char *name, *movie, *start; int first, number; char *before; } stage[] =
{
	{ "ST71", "\\MOVIES\\TOUJYOU.STR;1", "\\MOVIES\\STGSTRT1.STR;1", 0, 1 },
	{ "ST72", 0, 0, 0, 1 },
	{ "ST21", "\\MOVIES\\DEMO_1.STR;1", "\\MOVIES\\STGSTRT2.STR;1", 2, 2 },
	{ "ST22", 0, 0, 2, 2 },
	{ "ST31", "\\MOVIES\\DEMO_2.STR;1", "\\MOVIES\\STGSTRT3.STR;1", 4, 3 },
	{ "ST32", 0, 0, 4, 3 },
	{ "ST41", "\\MOVIES\\DEMO_3.STR;1", "\\MOVIES\\STGSTRT4.STR;1", 6, 4 },
	{ "ST42", 0, 0, 6, 4 },
	{ "ST51", "\\MOVIES\\DEMO_4.STR;1", "\\MOVIES\\STGSTRT5.STR;1", 8, 5 },
	{ "ST52", 0, 0, 8, 5 },
	{ "ST61", "\\MOVIES\\DEMO_5.STR;1", "\\MOVIES\\STGSTRT6.STR;1", 10, 6 },
	{ "ST62", 0, 0, 10, 6 },
	{ "ST11", "\\MOVIES\\DEMO_6.STR;1", "\\MOVIES\\STGSTRT7.STR;1", 12, 7 },
	{ "ST12", 0, 0, 12, 7 },
	{ "ST81", "\\MOVIES\\DEMO_8.STR;1", "\\MOVIES\\STGSTRT8.STR;1", 14, 8, "\\MOVIES\\DEMO_7.STR;1" },
	{ "ST82", 0, 0, 14, 8 },
	{ "ST91", "\\MOVIES\\DEMO_9.STR;1", "\\MOVIES\\STGSTRT9.STR;1", 16, 9 },
	{ "ST92", "\\MOVIES\\DEMO_10.STR;1", 0, 16, 9 }
};
#define NUM_STAGES	18
#define NUM_DEMOS	5
#define DEMO_TICKS	1800			/* a demo is never longer */
#ifndef START_STAGE
#define START_STAGE	0
#endif
/* compile with -DQUICK to begin in the stage at once, without movies and the title */

static int new_game;
static int continues;

/* puts the hero at the start, or after dying at the last START he reached.
   Then the enemies right around him stay away */
static void Begin(int again)
{
	START	*s = &g_stage->start[g_start];
	int		stars = g_hero.stars, scrolls = g_hero.scrolls, health = g_hero.health;
	int		second = !again && !new_game && (g_stage->number & 1);

	StageBegin();
	if ((!again && !g_demo && g_stage->number == STAGE_7_1) || g_stage->number == STAGE_7_2) HeroLeapsIn(s->x, 224);
	else if (g_stage->number == STAGE_5_1) HeroRises(s->x, s->y);
	else HeroStands(s->x, s->y);
	if (!new_game)								/* what he has stays, also after dying */
	{
		g_hero.stars = stars;
		g_hero.scrolls = scrolls;
		if (!again && (g_stage->number & 1))		/* before a boss there is no new health */
		{
			g_hero.health = health;
		}
	}
	MagicReset(second);
	if (!again && !second) g_magic_ready = 0;		/* it stays after dying, but not for the next stage */
	new_game = 0;
	FightStart();
	ItemsStart();
	ObjectsStart();
	if (g_start) EnemiesBack(); else EnemiesStart();
	MusicStart();
}

/* again = after a continue: without the movie of the story */
static void LoadPart(int n, int again)
{
	int		i;

	SoundsStop();
	for (i = 0; i < 2; i++) { FrameBegin(); FrameEnd(); }
#ifndef QUICK
	if (!g_demo)
	{
		if (MOVIE_DEMO_7 && stage[n].before && !again) MoviePlay(stage[n].before, 0);
		if (stage[n].movie && !again) MoviePlay(stage[n].movie, 0);
		if (stage[n].start) MoviePlay(stage[n].start, 0);
	}
#endif
	NowLoading();
	StageLoad(DiscName(stage[n].name, ".STG;1"));
	SoundLoad(stage[n].name, StageWork());
	g_start = 0;
	if (!(g_stage->number & 1)) BonusStart();
	Begin(0);
	g_ticks = 1;
}

/* the stage select: from this stage to the next first part, forwards or back */
static int NextStage(int from, int way)
{
	do from = (from + way + NUM_STAGES) % NUM_STAGES; while (stage[from].first != from);
	return from;
}

#if MEMORY_CARD
static SAVE	saved;

static void SaveProgress(int now)
{
	SAVE *s = &saved;

	bzero((u_char *)s, sizeof(*s));
	strcpy(s->stage, stage[now].name);
	s->number = stage[now].number;
	s->score = g_score;
	s->high = g_high;
	s->lives = g_lives;
	s->continues = continues;
	s->stars = g_hero.stars;
	s->scrolls = g_hero.scrolls;
	s->level = g_level;
	s->knives = g_knives;
	s->control = g_control;
	s->mono = g_mono;
	CardSave(s);
}

/* returns the stage, or -1 */
static int LoadProgress(void)
{
	SAVE	*s = &saved;
	int		i;

	if (!CardLoad(s)) return -1;
	for (i = 0; i < NUM_STAGES; i++) if (!strcmp(stage[i].name, s->stage)) break;
	if (i == NUM_STAGES) i = 0;						/* from another version of the program */
	g_level = s->level;
	g_knives = s->knives;
	g_control = s->control;
	SetControls();
	if (g_mono != s->mono) SoundMono(g_mono = s->mono);
	if (g_high < s->high) g_high = s->high;
	return i;
}
#endif

/* Kazuma is dead: the last movie, and the names of everybody who made the game */
static void Ending(void)
{
	MoviePlay("\\MOVIES\\ENDING.STR;1", 0);
	StaffRoll();
}

/* Until the player goes back to the title, or to the end: then it returns 1.
   from = the stage of a saved game, or -1. In a demo it returns 1 at the end, and 2 after START */
static int Play(int from)
{
	static int	numbers, boxes;
	static int	next_demo;
	int			played = 0, stopped = 0, freecam = 0, sixth = 0, wait = 0, now = START_STAGE, over = 0, n, used, dark = 0;

	new_game = 1;
	g_lives = 6 - g_level * 2;
	g_score = 0;
	continues = 3;
#if MEMORY_CARD
	if (from >= 0)
	{
		now = from;
		new_game = 0;								/* Begin leaves him what he has */
		g_score = saved.score;
		g_lives = saved.lives;
		continues = saved.continues;
		g_hero.stars = saved.stars;
		g_hero.scrolls = saved.scrolls;
	}
#endif
	if (g_demo) now = next_demo * 2;				/* 7-1, 2-1, 3-1, 4-1, 5-1 */
	LoadPart(now, 0);
	if (g_demo)
	{
		DemoStart(next_demo);
		next_demo = (next_demo + 1) % NUM_DEMOS;
		g_ticks = 1;
	}
	while (1)
	{
		PadUpdate();
		if (g_demo)
		{
			if ((g_pad_hit & PAD_ST) && !dark) stopped = 1;
			g_pad = g_pad_hit = 0;
		}
		if (PAUSE_QUIT && PauseOn() && (g_pad_hit & PAD_SEL)) break;
		if ((g_pad_hit & PAD_ST) && freecam)
		{
			freecam = wait = 0;
			now = (now + 1) % NUM_STAGES;
			LoadPart(now, 0);
			g_pad_hit = 0;
		}
		if ((g_pad_hit & PAD_ST) && !PauseOn() && !g_intro && !g_frozen && !g_clear && !g_hero.dead && !(g_hero.signs & SIGN_AUTO))
		{
			PauseBegins();
			g_pad_hit = 0;
		}
		if (TEST_KEYS && !PauseOn() && (g_pad_hit & PAD_L2)) numbers ^= 1;
		if (TEST_KEYS && !PauseOn() && (g_pad_hit & PAD_R2)) boxes ^= 1;
		if (TEST_KEYS && !PauseOn() && (g_pad_hit & PAD_SEL))
		{
			freecam ^= 1;
			if (!freecam) HeroStart(g_cam_x + SCREEN_W/2, g_cam_y + 60);	/* drop in here */
		}
		for (n = g_ticks; n > 0; n--)
		{
			/* the game does 50 ticks a second: on NTSC every sixth one is left out */
			if (!g_pal && ++sixth == 6) { sixth = 0; continue; }
			if (PauseOn())
			{
				if ((used = PauseTick(now, NextStage)) >= 0)
				{
					now = used;
					LoadPart(now, 0);
					n = 0;
				}
				g_pad_hit = 0;
				continue;
			}
			if (freecam)
			{
				int v = g_pad & PAD_R1 ? 12 : 3;
				if (g_pad & PAD_LEFT) g_cam_x -= v;
				if (g_pad & PAD_RIGHT) g_cam_x += v;
				if (g_pad & PAD_UP) g_cam_y -= v;
				if (g_pad & PAD_DOWN) g_cam_y += v;
			}
			else
			{
				if (g_demo && (stopped || played > DEMO_TICKS))
				{
					if ((dark += 16) >= 256) break;
					continue;						/* and nothing moves */
				}
				played++;
				if (g_clear)						/* everything goes on while it gets dark */
				{
					if ((dark += g_clear == 2 ? 2 : 16) >= 256) break;
				}
				else if (g_hero.dead && ++wait > 225)	/* a moment later it begins again */
				{
					wait = 0;
					if (g_demo) { played = DEMO_TICKS + 1; break; }
					BonusDied();
					if (!CHEAT_LIVES && --g_lives < 0) over = 1;
					else Begin(1);
					break;
				}
				if (CHEAT_MAGIC) g_magic_ready = 1;
				if (!g_hero.dead) HeroTick();		/* the camera goes with him */
				StageStarts();
				if (!g_frozen)						/* he is not using his magic */
				{
					EnemiesTick();
					ObjectsTick();
					StarsTick();
					EffectsTick();
				}
				else { EnemiesWait(); ObjectsWait(); }
				ItemsTick();
				MagicTick();
				StageTick();
			}
			g_pad_hit = 0;				/* a press only counts for one tick */
		}
		if (over)
		{
			SoundsStop();
			for (n = 0; n < 2; n++) { FrameBegin(); FrameEnd(); }
			if (!AskContinue(continues)) { FinalScore(); return 0; }
			continues--;
			over = 0;
			new_game = 1;							/* everything but the score */
			g_lives = 6 - g_level * 2;
			now = stage[now].first;
			LoadPart(now, 1);
		}
		if (dark >= 256 && g_demo) break;
		if (dark >= 256)
		{
			dark = wait = 0;
			for (n = 0; n < 2; n++) { FrameBegin(); FrameEnd(); }	/* all black while it loads */
			n = g_stage->number & 1;
			if (n) StageClear((g_stage->number >> 1) + 1);	/* after both of its sections */
			if (now == NUM_STAGES - 1) { Ending(); return 1; }
			now++;
#if MEMORY_CARD
			if (n) SaveProgress(now);
#endif
			LoadPart(now, 0);
		}
		CameraClamp();

		FrameBegin();
		FightDraw();
		HeroDraw();
		EnemiesDraw();
		ItemsDraw();
		ObjectsDraw();
		MagicDraw();
		if (boxes) BoxesDraw();
		Status();
		if (PauseOn()) PauseDraw();
		if (PauseChosen() >= 0) StatusStage(stage[PauseChosen()].number);
		StageDraw();
		if (dark && g_stage->number == STAGE_9_2) LightDraw(OT_LEN - 1, dark, dark, dark);		/* white, after the last boss */
		else if (dark) ScreenFade(dark);
		used = PACKET_BYTES - 64 - (g_prim_end - g_prim);
		if (numbers)
		{
			Text(12, 224, "X"); Text(24, 224, Num(g_cam_x));
			Text(68, 224, "Y"); Text(80, 224, Num(g_cam_y));
			Text(120, 224, "FPS"); Text(144, 224, Num(g_hz / g_ticks));
			Text(172, 224, "LINES"); Text(210, 224, Num(g_busy));
			Text(244, 224, "KB"); Text(262, 224, Num(used / 1024));
		}
		FrameEnd();
		if (g_stage->number == STAGE_9_2) NyoraiLoad();
	}
	PauseEnds();
	SoundsStop();
	for (n = 0; n < 2; n++) { FrameBegin(); FrameEnd(); }
	if (g_demo) return stopped ? 2 : 1;
	return 0;
}

int main(void)
{
	int intro = 1, movie = 1, logo = START_LOGO, n;

	VideoInit(START_PAL);
	PadStart();
	CdStart();
	SoundStart();
#ifdef QUICK
	HeroLoad();
	Play(-1);
#endif
#if START_SPLASH
	SwiftLogos();
#endif
	while (1)
	{
		if (!logo) HeroLoad();
		if (intro && logo) Logo();				/* every time before the intro */
		logo = 1;
		if (intro) MoviePlay("\\MOVIES\\OPENING.STR;1", 0);
		n = Title(movie);
		intro = movie = 0;
		if (!n)
		{
			int high = g_high;

			g_demo = 1;
			intro = Play(-1) == 1;					/* after START only the title comes again */
			movie = 1;
			g_demo = 0;
			g_high = high;							/* these points are nobody's */
			g_score = 0;
		}
		if (n == 1) intro = movie = Play(-1);				/* after the end it all begins again with the intro */
#if MEMORY_CARD
		if (n == 2 && (n = LoadProgress()) >= 0) intro = movie = Play(n);
#endif
	}
	return 0;
}
