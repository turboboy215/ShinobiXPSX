/*
	GAME.H - everything the source files share.

	UNITS
	  positions : stage pixels, 0,0 is the top left corner of the stage
	  "fixed"   : 16.16 fixed point, so 65536 = 1 pixel
	  one tick  : 1/50 of a second, one PAL TV refresh. NTSC has 60 refreshes a
	              second, so there every sixth one has no tick
*/
#ifndef GAME_H
#define GAME_H

#include <sys/types.h>
#include <libetc.h>
#include <libgte.h>
#include <libgpu.h>
#include <libcd.h>
#include <libapi.h>
#include <libpad.h>
#include <strings.h>
#include <stdio.h>
#include <rand.h>
#include "DATAFMT.H"

/* ---- cheats: BUILD_PAL.BAT can set these to 1 ------------------------ */
#ifndef CHEAT_LIVES
#define CHEAT_LIVES		0				/* dying costs no life */
#endif
#ifndef CHEAT_HEALTH
#define CHEAT_HEALTH	0				/* hits cost no health. Falling out of the stage still kills */
#endif
#ifndef CHEAT_KNIVES
#define CHEAT_KNIVES	0				/* throwing costs no shuriken */
#endif
#ifndef CHEAT_MAGIC
#define CHEAT_MAGIC		0				/* his magic is always ready */
#endif
#ifndef MEMORY_CARD
#define MEMORY_CARD		0				/* the player can save after every stage, see CARD.C */
#endif
#ifndef TITLE_DEMOS
#define TITLE_DEMOS		1				/* the game plays by itself after a while on the title. 0 = the title stays */
#endif
#ifndef MOVIE_DEMO_7
#define MOVIE_DEMO_7	1				/* the movie DEMO_7 before stage 8-1. The original never plays it */
#endif
#ifndef PAUSE_QUIT
#define PAUSE_QUIT		0				/* SELECT in the pause goes back to the title. The original can not do that */
#endif
#ifndef START_SPLASH
#define START_SPLASH	1				/* our own two pictures when the game starts */
#endif
#ifndef START_LOGO
#define START_LOGO		1				/* the SEGA logo at the start too. The original leaves it to the Saturn there */
#endif
#ifndef TEST_KEYS
#define TEST_KEYS		1				/* SELECT, L2 and R2 do what MAIN.C says */
#endif

/* ---- VIDEO.C -------------------------------------------------------- */
#define SCREEN_W	320
#define SCREEN_H	240
#define PACKET_BYTES (40*1024)		/* drawing memory for one frame */

/* What is in front of what: a bigger number is drawn later. Each scroll layer
   needs one place for every texture page its tiles can be in. */
#define OT_LEN		64
#define Z_LAYER(n)	((n) * 10)		/* n = 0 (furthest) to 2 */
#define Z_HILLS		8				/* right in front of the furthest layer: tiles never need pages 8 and 9 */
#define Z_CLOUDS	9
#define Z_FAR		30				/* what is among the sprites, from far to near */
#define Z_BEHIND	31
#define Z_DOOR		32
#define Z_SPRITES	33				/* the hero, enemies, shurikens */
#define Z_ITEMS		34
#define Z_NEAR		35
#define Z_FRONT		40				/* tiles that hide the sprites */
#define Z_INSIDE	46				/* stage 3-1: the glass tubes, the dinosaur's neck, his head */
#define Z_TUBES		47
#define Z_NECK		48
#define Z_HEAD		57
#define Z_TEXT		60

extern int		g_pal;				/* 1 = PAL, 0 = NTSC */
extern int		g_hz;				/* ticks per second: 50 or 60 */
extern u_long	*g_ot;				/* ordering table being filled */
extern char		*g_prim;			/* next free drawing memory */
extern char		*g_prim_end;
extern int		g_ticks;			/* how many ticks the last frame took */
extern int		g_busy;				/* screen lines the last frame needed */
void VideoInit(int pal);
void VideoShow(void);				/* what was loaded into the upper half of video memory */
void VideoKeep(int page);			/* what is on the screen now stays until the next frame is drawn */
void ScreenFade(int dark);			/* 0 to 256 = black */
void FrameBegin(void);
void FrameEnd(void);
void PutPrim(int z, void *prim);
void AddTPage(int z, int tpage);

/* ---- PAD.C ---------------------------------------------------------- */
extern int g_pad, g_pad_hit;		/* held now, pressed just now */
void PadStart(void);
void PadsOff(void);					/* while the memory card is used */
void PadWait(void);
void PadUpdate(void);
#define PAD_UP		0x1000
#define PAD_RIGHT	0x2000
#define PAD_DOWN	0x4000
#define PAD_LEFT	0x8000
#define PAD_L2		0x0001
#define PAD_R2		0x0002
#define PAD_L1		0x0004
#define PAD_R1		0x0008
#define PAD_TRI		0x0010
#define PAD_CIRCLE	0x0020
#define PAD_X		0x0040
#define PAD_SQUARE	0x0080
#define PAD_SEL		0x0100
#define PAD_ST		0x0800

/* ---- CD.C ----------------------------------------------------------- */
void CdStart(void);
char *DiscName(char *name, char *ending);
int  CdFind(char *name, int *size);					/* returns the first sector */
void CdReadSectors(int sector, int count, void *dest);
int  CdLoad(char *name, void *dest, int max);		/* returns the size */
void DiscMusicStart(int track);		/* over and over. Nothing can be loaded meanwhile */
void DiscMusicOnce(int track);
void DiscMusicTick(void);
void DiscMusicStop(void);

/* ---- MOVIE.C -------------------------------------------------------- */
int  MoviePlay(char *name, int keep);	/* 0 = START ended it */
void MovieButton(int from, int to);	/* for the next one: START only works between these ticks */
void MovieSign(u_char *picture, u_short *colours);	/* a sign of 128 x 16 pixels on all pictures, 0 = none */
void MoviePicture(int x, int y);	/* the last picture, with 15 bits, to this place in video memory */

/* ---- STATUS.C ------------------------------------------------------- */
extern int g_lives;					/* how many are left after this one */
void Status(void);					/* health and so on, at the top of the screen */
void StatusStage(int n);			/* the stage select: n-1 */

/* ---- PAUSE.C -------------------------------------------------------- */
void PauseBegins(void);
int  PauseOn(void);
int  PauseTick(int now, int (*next)(int from, int way));	/* a stage to go to, or -1 */
int  PauseChosen(void);				/* what the stage select shows, -1 = it is not there */
void PauseEnds(void);
void PauseDraw(void);

/* ---- SCORE.C -------------------------------------------------------- */
extern int g_score, g_high;
extern int g_life_bonus, g_knife_bonus, g_damage_bonus;
void Score(int points);
void BonusStart(void);
void BonusThrown(void);
void BonusDied(void);
void BonusCount(void);				/* fills in the three bonuses. StageClear adds them */

/* ---- MENU.C --------------------------------------------------------- */
extern int g_level;					/* 0 = easy, 1 = normal, 2 = hard */
extern int g_knives;				/* shurikens at the start */
extern int g_control, g_mono;
extern int g_slash, g_jump, g_throw;	/* the buttons: PAD_ */
void SwiftLogos(void);				/* the two pictures of LOGOS.DAT */
void Logo(void);
void NowLoading(void);
void  StaffRoll(void);
void StageClear(int number);			/* 1 = the first stage you play. Adds the bonuses */
int  AskContinue(int credits);		/* 1 = START was pressed in time */
void FinalScore(void);				/* over the last picture of the movie before it */
int  Title(int movie);				/* 1 = the game begins, 2 = a saved one goes on, 0 = nobody is there */
void SetControls(void);				/* after g_control has changed */
int  MenuAsk(char *line1, char *line2, char *question, int yes);	/* 1 = YES. yes: it stands there first. Lines can be 0 */
void MenuShow(char *line1, char *line2);	/* stays on the screen */
void MenuTell(char *line);			/* for a moment */

/* ---- CARD.C --------------------------------------------------------- */
typedef struct						/* where the player goes on, and with what */
{
	char	magic[4];				/* CARD.C fills in these two */
	int		sum;
	char	stage[8];				/* its files: "ST31" */
	int		number;					/* 1 = the first stage you play */
	int		score, high, lives, continues, stars, scrolls;
	int		level, knives, control, mono;	/* the options */
} SAVE;
void CardSave(SAVE *s);
int  CardLoad(SAVE *s);				/* 1 = there was one */

/* ---- SOUND.C -------------------------------------------------------- */
void SoundStart(void);
void SoundLoad(char *name, u_long *work);	/* also after another stage */
void MusicStart(void);
void MusicSecond(void);				/* the one near the end of stage 2-1 */
void MusicStop(void);
void MusicPause(int on);
void SoundsStop(void);				/* all of them */
void SoundMono(int on);
void SoundFromDisc(int on);			/* a movie or a track */
void Sound(int id);
int  SoundPlays(int id);				/* is it to be heard now? */
void AnimSound(int value);
#define SND_THROW		0x100
#define SND_THROW_ALL	0x101
#define SND_JUMP		0x102
#define SND_HIT			0x104
#define SND_CLANK		0x105
#define SND_ITEM		0x106
#define SND_LIFE		0x107
#define SND_HEALTH		0x108
#define SND_HERO_HIT	0x10c
#define SND_FLASH		0x109			/* the magic, from here */
#define SND_ROAR		0x10a
#define SND_IMAGES		0x10d
#define SND_GOD_RISES	0x10e
#define SND_LIGHT		0x10f
#define SND_SHADOW		0x111
#define SND_POSE		0x116
#define SND_THUNDER		0x117
#define SND_DRAGON		0x118
#define SND_GHOST		0x119
#define SND_SHIELD		0x11a
#define SND_GOD			0x11b
#define SND_LAND		0x112
#define SND_BOUNCE		0x114
#define SND_BURST		0x115
#define SND_HURT		0x11d			/* his voice */
#define SND_DYING		0x11e
#define SND_SOMERSAULT	0x120
#define SND_EXPLOSION	0x121
#define SND_CRATE		0x122
#define SND_ENEMY_THROW	0x125
#define SND_ENEMY_JUMP	0x126
#define SND_SWISH		0x127
#define SND_DEAD_TUNE	0x13e
#define SND_CLEAR_TUNE	0x13f
#define SND_SPLASH		0x204
#define SND_LEAVES		0x20a			/* stage 7-1 */
#define SND_LANTERN		0x213
#define SND_TREE		0x21c
#define SND_DARK		0x21e			/* the Hannya's fire */
#define SND_CUT			0x10b
#define SND_FLAME_HIT	0x201			/* stage 2-1 */
#define SND_GATE		0x219
#define SND_SAKYOU_DIES	0x224
#define SND_BEAM		0x20d			/* stage 2-2 */
#define SND_FLOOR_BURNS	0x209
#define SND_UKYOU_DIES	0x223
#define SND_BAZOOKA		0x124			/* stage 3-1 */
#define SND_GLASS		0x22d
#define SND_WINGED_DIES	0x235
#define SND_DINO		0x237
#define SND_BAR			0x220			/* stage 3-2 */
#define SND_MUTANT		0x236
#define SND_CHAIN		0x113			/* stage 4-1 */
#define SND_LIFT		0x210
#define SND_STONE		0x211
#define SND_LAND2		0x212
#define SND_PANEL		0x21b
#define SND_BALL_HITS	0x110			/* stage 4-2 */
#define SND_RAILS		0x20e			/* stage 5-1 */
#define SND_RAILS2		0x21a
#define SND_NINJA_HURT	0x205
#define SND_STAFF_HURT	0x206
#define SND_WAVE		0x215			/* stage 6-2 */
#define SND_MASTER_DIES	0x226
#define SND_HAWK		0x207			/* stage 8-1 */
#define SND_BALL_MAN	0x208
#define SND_BALL		0x217
#define SND_SPARK		0x123			/* stage 8-2 */
#define SND_WINGS		0x20c			/* stage 9-2 */
#define SND_KAZUMA_RUSH	0x228
#define SND_KAZUMA_SLASH 0x229
#define SND_KAZUMA_HURT	0x22a
#define SND_KAZUMA_DIES	0x22b
#define SND_NYORAI		0x11c
#define SND_NYORAI_COMES 0x22c
#define SND_NYORAI_TURNS 0x22e
#define SND_NYORAI_TURNS2 0x22f
#define SND_NYORAI_INSIDE 0x230
#define SND_NYORAI_SINGS 0x231
#define SND_NYORAI_STORM 0x232
#define SND_NYORAI_ENDS	0x234
#define SND_KORYU_RUNS	0x200			/* stage 1-2 */
#define SND_KORYU_DIES	0x222

/* ---- STAGE.C -------------------------------------------------------- */
/* g_stage->number: the original's, which is the order you play them in */
#define STAGE_7_1	0
#define STAGE_7_2	1
#define STAGE_2_1	2
#define STAGE_2_2	3
#define STAGE_3_1	4
#define STAGE_3_2	5
#define STAGE_4_1	6
#define STAGE_4_2	7
#define STAGE_5_1	8
#define STAGE_5_2	9
#define STAGE_6_1	10
#define STAGE_6_2	11
#define STAGE_1_1	12
#define STAGE_1_2	13
#define STAGE_8_1	14
#define STAGE_8_2	15
#define STAGE_9_1	16
#define STAGE_9_2	17
extern STAGE	*g_stage;
extern int		g_cam_x, g_cam_y;	/* top left corner of the screen */
void StageLoad(char *name);
u_long *StageWork(void);				/* 64 KB for loading. Not between FrameBegin and FrameEnd: see VIDEO.C */
u_long *StageMemory(void);			/* 428 KB, free when there is no stage */
void PicturesLoad(char *name, int from, int to);	/* some pictures of a file into video memory, without the one at "to" */
void StageDraw(void);
int  LayerLine(LAYER *l);
int  Solid(int x, int y);			/* is there ground at this pixel? */
int  StageTouch(int x, int y);		/* fixed: which T_ kinds are at this point */
int  TileRail(int word);			/* only in stage 5-1: 0 = no rail there, 1 = level, 2 = sloping */
extern int		g_no_ground;		/* StageTouch finds nothing */
int  StageKind(int x, int y);		/* fixed: the original's kind of ground, 15 = none */
/* The sides a piece of stage stops. A thin floor has only T_FLOOR. */
#define T_ROOF		0x01
#define T_FLOOR		0x02
#define T_LEFT		0x04			/* a wall to the left of him */
#define T_RIGHT		0x08
#define T_BARS		0x10			/* he can hang from it */
#define T_HURTS		0x20
int  LayerTouch(int layer, int x, int y);	/* StageTouch for another layer */
u_short *TileAt(int x, int y);		/* the tile word at this pixel, 0 = none there */
SPRITES *StageSet(int n);			/* n counts from the last one: SET_ */
SPRITES *EnemySet(int kind);
#define SET_EFFECTS	1
#define SET_COMMON	2
#define SET_OBJECTS	3
void CameraClamp(void);
extern int		g_clock;			/* ticks since the stage began */
extern int		g_moving;			/* the same without the time that everything stood still */
extern int		g_bottom;			/* fixed: the end of what the camera shows. Gates can move it up */
extern int		g_camera_lock;		/* where the camera can not go now */
#define LOCK_RIGHT	1
#define LOCK_LEFT	2
#define LOCK_UP		8
#define LOCK_LOOK_DOWN 0x100
#define LOCK_LOOK_UP 0x200			/* only when the player wants to look up */
extern int		g_open_top;			/* the hero can jump out of the top of the screen */
extern int		g_left_limit;		/* the camera does not go further left */
extern int		g_clear;			/* the hero is at the end of the stage. 2 = it gets dark slowly */
extern int		g_start;			/* which START of the stage he begins at */
extern int		g_intro;			/* he jumps into the stage, the player has to wait */
void StageBegin(void);
void StageStarts(void);
void StageTick(void);

/* ---- CAMERA.C ------------------------------------------------------- */
extern int		g_view_x, g_view_y;	/* fixed: what the original showed */
extern int		g_view_was;			/* g_view_x one tick ago */
extern int		g_highest;			/* fixed: in stages 6-1, 8-1 and 9-1 he is not further up on the screen than this */
extern int		g_leftmost;			/* fixed: he is not further left on the screen than this */
void CameraStart(int x, int y);
void CameraHere(int x, int y);
void CameraTick(int x, int y, int pad, int idle);

/* ---- SPRITE.C ------------------------------------------------------- */
typedef struct
{
	SPRITES	*spr;
	short	anim, step;
	short	count;					/* ticks this step has been shown */
	short	frame;					/* what to draw, -1 = nothing */
	short	ended;
	short	flags;					/* set by the animation itself, and AF_SKIP */
	short	skip_to;				/* where AF_SKIP goes */
	short	wait;					/* 1 = time stands still */
} ANIM;
#define AF_TURN		0x20			/* he may turn around during this picture */
#define AF_STEP		0x40			/* this picture does its own moving */
#define AF_SKIP		0x80			/* go to skip_to */
#define BOXES(s,f)	((BOX *)((char *)(s) + (s)->boxes) + FRAMES(s)[f].box)
#define TEXS(s)		((TEX *)((char *)(s) + (s)->tex))
#define FRAMES(s)	((FRAME *)((char *)(s) + (s)->frames))
#define PARTS(s)	((PART *)((char *)(s) + (s)->parts))
#define ANIMS(s)	((RANGE *)((char *)(s) + (s)->anims))
#define STEPS(s)	((STEP *)((char *)(s) + (s)->steps))
extern int g_clut8;					/* if not 0: colours for the 8-bit pictures of what is drawn next */
void PicturesNext(void);			/* a new frame begins */
void PicturesForget(void);			/* another stage */
void AnimStart(ANIM *a, SPRITES *s, int anim);
void AnimTick(ANIM *a);
void SpriteDraw(ANIM *a, int x, int y, int flip, int clut, int fade);
void PictureBlend(int on);			/* the next PictureDraws are half see-through */
void PictureDraw(int z, int tpage, int clut, int u, int v, int w, int h, int x, int y, int flip);
/* turned around the point cx, cy. angle: 256 = once around, clockwise */
void PictureTurned(int z, int tpage, int clut, int u, int v, int w, int h, int cx, int cy, int x, int y, int flip, int angle);
void SpriteTurned(ANIM *a, int x, int y, int angle, int clut, int fade);
extern int g_z;						/* SpriteDraw and the next ones draw at this depth */
#define ONE			4096
/* a single picture: turned around cx, cy, scaled by sx and sy (ONE = as it is) */
void PieceDraw(SPRITES *s, int tex, int cx, int cy, int dx, int dy, int flip, int sx, int sy, int angle, int clut, int fade);
void SpriteFree(ANIM *a, int x, int y, int flip, int sx, int sy, int angle, int clut, int fade);
/* a picture with its corners in these places: x and y of the top left, top right, bottom left, bottom right */
void CornersDraw(SPRITES *s, int tex, short *at, int clut, int fade);
/* a picture as a door: the left side is upright at x0, the right side at x1 */
void DoorDraw(SPRITES *s, int tex, int x0, int top0, int bottom0, int x1, int top1, int bottom1, int clut);
void Text(int x, int y, char *s);
char *Num(int n);

/* ---- BODY.C --------------------------------------------------------- */
typedef struct						/* the hero, or an enemy */
{
	int		x, y;					/* fixed: between the feet */
	int		old_x, old_y;			/* one tick ago */
	int		vx, vy;					/* vy is positive going UP */
	int		slide;					/* pushed sideways, for one tick */
	int		state, old_state;		/* what he is doing: also the animation's number */
	int		flags;					/* F_ */
	int		touch;					/* T_ */
	int		air;					/* ticks in the air */
	int		height;					/* in rows of 8 pixels */
	int		health;
	int		carry_x, carry_y;		/* pushed by an object, for one tick. carry_y is positive going UP */
	int		lift;					/* what he stands on goes up, for one tick */
	ANIM	a;
	int		old_touch;				/* the hero: touch as it was before this tick */
	/* only the hero has the rest */
	int		spin;					/* angle of the somersault */
	int		signs;					/* SIGN_ */
	int		safe;					/* ticks that nothing can hurt him */
	int		stars;					/* how many shurikens he has */
	int		scrolls;
	int		dead;
} BODY;
typedef BODY HERO;

/* ---- BODY.flags ---------------------------------------------------- */
#define F_BOUNCE	0x0002			/* came off a dive: rises without the button */
#define F_LANDED	0x0010			/* touched down on the last tick */
#define F_DROP		0x0020			/* going down through a thin floor */
#define F_GUARD		0x0040
#define F_SPIN		0x0080			/* the picture is being turned */
#define F_NOGRAVITY	0x0100
#define F_RUN		0x0200
#define F_HANG		0x0400
#define F_CROUCH	0x0800
#define F_JUMP		0x1000			/* in the air because he jumped */
#define F_STEP		0x2000			/* this picture does its own moving */
#define F_AIR		0x4000
#define F_LEFT		0x8000
#define F_NEW		0x0001			/* an enemy that has not started yet */
#define F_ATTACK	0x0004			/* his sword can turn shurikens around */
#define F_HURT		0x0008			/* has been hit: nothing else can hit him now */

/* ---- BODY.touch: the T_ bits of STAGE.C, and these ------------------ */
#define T_LETGO		0x0100			/* has just let go of the bars */
#define T_STUCK		0x0400			/* no way out: pushed from two sides */
#define T_HANGS		0x0080			/* hangs from an object */
#define T_ONEWAY	0x0800			/* on an object he can drop through */
#define T_PUSHED	0x1000			/* touches a solid object */
#define T_ONTOP		0x2000			/* stands on a solid object */
#define T_THIN		0x4000			/* on a floor he can drop through */
#define T_LOW		0x8000			/* no room to stand up */

void BodyMove(BODY *h);
void BodyCarry(BODY *h, int x, int y);	/* an object pushes him. y is positive going UP */
void BodyGround(BODY *h, int width, int height);
void BodyFloats(BODY *h, int width, int height);	/* the same, but only objects are there for him */
int  TouchBelow(int x, int y, int columns, int *kinds);

/* ---- HERO.C --------------------------------------------------------- */
#define SIGN_AUTO		0x0010		/* runs to the end of the stage by himself */
#define SIGN_WALL		0x0020		/* his sword has just hit a wall */
#define SIGN_SMALL		0x0040		/* hurt by something small */
#define SIGN_VINE		0x0100		/* hangs from a vine that swings */
#define SIGN_FROZEN		0x0400		/* a boss comes or goes: he can not move or be hurt */
#define SIGN_HIT		0x0800		/* his sword hit something */
#define SIGN_GUARDED	0x1000		/* his guard stopped something */
#define HERO_HEALTH		(8 - g_level * 2)
extern HERO g_hero;
extern int g_unpacks;
void HeroLoad(void);
void HeroForget(void);				/* his place in video memory was used for something else */
void HeroStart(int x, int y);
void HeroStands(int x, int y);
void HeroLeapsIn(int x, int y);		/* the same, but he comes with a somersault */
void HeroRises(int x, int y);		/* and here out of the water */
void HeroTick(void);

/* DEMO.C */
extern int g_demo;
void DemoStart(int n);
void DemoRewind(void);
void DemoKeys(int *held, int *hit, int *hit_before);
void RandStart(int n);
void HeroDraw(void);
int  HeroSlash(void);
int  HeroSwordAt(int layer, int *x, int *y);	/* fixed. Is his sword in a wall of this layer, and where? */
extern int g_vine;					/* the angle of the one he hangs from */
void HeroHurt(int damage, int from_x, int small);
void HeroImage(int x, int y, int fade);		/* what he looks like now, there on the screen */
u_char *HeroUnpack(void *packed);
TEX *HeroPlace(TEX *t, void *packed);		/* a big picture of the magic goes to the half of his place that is free */

/* ---- MAGIC.C -------------------------------------------------------- */
extern int g_magic_ready;			/* he has his own magic. It takes a button */
extern int g_frozen;				/* everything stands still while he uses it */
extern int g_shake;					/* and the picture shakes */
void MagicLoad(void);
void MagicColours(void);			/* after a stage was loaded */
void MagicReset(int sections);
int  MagicBegins(int pose, int pressed);
void MagicPose(void);
void MagicTick(void);
void MagicDraw(void);
void MagicItem(int sword);
void MagicEnds(void);
void MagicNyorai(void);				/* Sho has all six spirits: the last magic */
int  MagicBusy(void);
int  MagicSword(void);				/* the sword burns */
int  MagicShield(void);
int  MagicSlash(void);
void MagicWeaker(int n);
void MagicStops(int damage);
int  MagicClut(int usual);
int  MagicShade(void);
#define GREY_CLUT	getClut(0, 251)	/* all colours are the same grey */
void GhostRises(void);
void GhostsTick(void);
void GhostsEnd(void);
int  GhostHits(BODY *b);

/* ---- FIGHT.C -------------------------------------------------------- */
/* kinds of hit area */
#define BOX_BODY	0
#define BOX_GUARD	1
#define BOX_WEAPON	2
#define BOX_WEAK	3
extern int	g_hit_x, g_hit_y;		/* fixed: where the last hit was */
int  AreasTouch(int *a, int *b);	/* fixed: left, top, right, bottom */
int  HitTest(BODY *a, int kind_a, BODY *b, int kind_b);		/* 1 = they touch */
u_long Rand(void);
int  Sin(int angle);				/* 65536 * sin. angle: 256 = once around */
#define Cos(a) Sin((a) + 64)
int  Mul(int a, int b);				/* a * b / 65536, rounded down. b is -65536 to 65536 */

/* kinds of flying weapon */
#define STAR_HERO	0
#define STAR_ENEMY	1
#define STAR_BOMB	2				/* an explosion */
#define STAR_FIRE	3				/* the Hannya's pillar of fire */
#define STAR_HORN	4				/* his horn: explodes when it touches something */
#define STAR_BLADE	5				/* Sakyou's */
#define STAR_FLAME	6				/* of a flying head */
#define STAR_SMOKE	7				/* where Sakyou was: 2 kinds, 7 and 8 */
#define STAR_MISSILE 9				/* a soldier's. Bursts into five STAR_BLAST */
#define STAR_FLASH	10				/* behind his bazooka */
#define STAR_BLAST	11
#define STAR_BIT	12				/* the mutant's: bits of him, b.state = which one */
#define STAR_MUTANT_SMOKE 13
#define STAR_SPIT	14
#define STAR_SICKLE	15				/* runs along the floor */
#define STAR_SOUL	16				/* the dancer's ball, and the fire on a platform: DANCER.C */
#define STAR_FLAMES	17
#define STAR_GRENADE 18				/* BOMBER.C */
#define STAR_SHOT	19				/* of a gun, JUNGLE.C */
#define STAR_WAVE	20				/* the ball of force of the boss of 6-2, MASTER.C */
#define STAR_BREATH	21				/* Koryu's fire, and his stone: KORYU.C */
#define STAR_STONE	22
#define STAR_FEATHER 23				/* HAWK.C */
#define STAR_BEAM	24				/* the robot's, ROBOT.C */
#define STAR_IRON	25				/* his ball */
#define STAR_CURRENT 26				/* in the bar that carries it */
#define STAR_ROCK	27				/* falls from the roof */
#define STAR_BIG_BLAST	28				/* a capsule explodes, TUNNEL.C */
#define STAR_EDGE	29				/* Kazuma's, KAZUMA.C: a blade of light, a feather of the bird, the dragon */
#define STAR_PLUME	30
#define STAR_DRAGON	31
void StarsGone(int kind);			/* all of them */
int  StarsOf(int kind);				/* how many there are */
int  StarAnim(BODY *b, int kind);	/* the animation of this one, -1 = it is gone */
void StarGone(BODY *b);
#define H_FLAME		6				/* its two animations */
#define H_FLAME_OUT	14
BODY *StarThrow(int kind, int x, int y, int angle, int speed);	/* 0 = there are too many */
int  StarAhead(int x1, int y1, int x2, int y2);
int  StarsStop(BODY *b);			/* the enemies' shurikens do not get through this */
typedef struct { BODY b; int used, kind, angle, fade, over, fire; } STAR;	/* fire: the hero's while his sword burns */
int  StarTouchesHero(STAR *s, int body);	/* what of him, if he can be hurt now: a BOX_ kind, or -1. body = 1: only that.
												   2: the same, but the weapon has a BOX_BODY area */
int  StarMeetsHero(STAR *s);			/* the same, but he can always stop it */
void WeaponHurts(int damage, int from_x, int small);
int  AimAt(int dx, int dy);			/* the angle to there: 256 = once around, 64 = up */
void StarsTick(void);
void WeaponTouches(BODY *b, int damage);	/* one that nothing stops: does it hurt the hero? */
void StarsRise(int speed);			/* all but the grenades go up with the lift in stage 5-2 */
void StarsWind(int speed);			/* the enemies' shurikens go along with the cart */
void StarsEnd(void);				/* the boss is dead: his fire goes out */

/* kinds of effect */
#define FX_HIT		0
#define FX_CLANK	1
#define FX_BURST	2
#define FX_WALL		3			/* the sword against a wall */
#define FX_SMOKE	4
#define FX_STARS	5			/* from here: the shurikens and the bomb, in the order of STAR_ */
#define FX_GO		8			/* GO, with 3 kinds of arrow. Only in stage 2-1 */
#define FX_FIRE_STAR 11			/* the hero's shuriken while his sword burns */
#define FX_DUST		12
#define FX_SPARK	14			/* when Kazuma dies: KAZUMA.C */
#define FX_MUZZLE	13			/* smoke of a gun. Only in stage 6-1 */
void Effect(int kind, int x, int y, int flip, int delay);
void Burst(int x, int y);
void EffectsTick(void);
void EffectsEnd(void);
void FightStart(void);
void FightDraw(void);
void BoxesDraw(void);				/* shows all hit areas */

/* ---- ITEM.C --------------------------------------------------------- */
/* kinds of item */
#define ITEM_STAR	0				/* 1 shuriken */
#define ITEM_STARS	1				/* 5 shurikens */
#define ITEM_HEALTH	2
#define ITEM_FULL	3				/* all of his health */
#define ITEM_SCROLL	4
#define ITEM_MAGIC	5
#define ITEM_SWORD	6
#define ITEM_SHIELD	7
#define ITEM_BOMB	8				/* goes off when he comes near */
#define ITEM_NONE	255
void ItemsStart(void);
void ItemDrop(int kind, int x, int y);
void ItemsTick(void);
void ItemsRise(int speed);			/* in stage 5-2, with the lift */
void ItemsSink(void);				/* in stage 4-2, with the platforms */
void ItemsDraw(void);

/* ---- ENEMY.C, NINJA.C, FIGHTER.C, STAFF.C, SWORD.C --------------------------- */
typedef struct ENEMY
{
	BODY	b;
	int		kind;					/* E_, 0 = this place is free */
	int		way;					/* the original's number for how this one behaves */
	int		item;					/* what he leaves behind */
	int		mode, next, timer, count;
	int		home_x, home_y;
	int		show;					/* 0 = not on the screen now */
	int		fade;					/* 1 to 3 = see-through */
	int		plan, repeats, hop, slash;	/* the fighter. For others: see EnemyLeap */
	int		speed;					/* the swordsman: how fast he ran, 16 = 1 pixel a tick */
	int		dodged;					/* has seen the shuriken that is coming */
	struct ENEMY *owner, *member[4];	/* the squad */
	int		order, told, which;
	BODY	*flame;					/* what a flying head has spat out */
	ANIM	half;					/* the lower half of a ninja */
} ENEMY;
#define E_NINJA		1
#define E_SWORD		2
#define E_FIGHTER	3
#define E_STAFF		4
#define E_WINGED	5
#define E_KORYU		6				/* boss of 1-2 */
#define E_SICKLE	7
#define E_MASTER	9				/* boss of 6-2 */
#define E_BALL		10
#define E_HAWK		11
#define E_SNAKE		12
#define E_SWORD_B	15
#define E_UKYOU		21				/* boss of 2-2 */
#define E_SOLDIER	22
#define E_ROBOT		23				/* boss of 8-2 */
#define E_HANNYA	24				/* boss of 7-2. way 1, 2: smoke and bits of him */
#define E_CAPSULE	25				/* TUNNEL.C. Only way 0 is one, the others are places */
#define E_MUTANT	26				/* boss of 3-2 */
#define E_KAZUMA	31				/* the last boss */
#define E_DANCER	32				/* boss of 4-2. way 0 and 1: there can be two, 2: she burns */
#define E_SAKYOU	33				/* at the end of 2-1 */
#define E_HEAD		34				/* way 1, 2: the flames around it */
#define E_KUNAI		35
#define E_BOMBER	36
#define NUM_ENEMIES	120
extern ENEMY g_enemy[NUM_ENEMIES];
void  EnemiesStart(void);			/* puts everyone in his place */
void  EnemiesBack(void);			/* after the hero died */
void  EnemiesTick(void);
void  EnemiesWait(void);			/* instead of EnemiesTick while everything stands still */
void  EnemiesDraw(void);
ENEMY *EnemyAdd(int kind, int x, int y, int way, int item);
void  EnemyDrops(ENEMY *e);			/* smoke, and his item */
int   EnemyFar(ENEMY *e, int limit);	/* fixed: from the middle of the screen */
void  EnemyNewState(ENEMY *e);
void  EnemyFace(ENEMY *e);
int   EnemyHitsHero(ENEMY *e, int damage);		/* 0 = no, 1 = yes, 2 = he guarded */
int   EnemyTouch(ENEMY *e, int damage, int can_guard);	/* the same without the sound */
int   HeroHitsEnemy(ENEMY *e);		/* 0 = no, 1 = guarded, 2 = yes */
void  EnemyLeap(ENEMY *e, int low, int high, int top);
void  EnemyInside(ENEMY *e);		/* keeps him in the stage */
void  SwordTick(ENEMY *e);
int   SwordClut(ENEMY *e);
void  NinjaTick(ENEMY *e);
void  FighterTick(ENEMY *e);
void  StaffTick(ENEMY *e);
void  HannyaTick(ENEMY *e);
void  HannyaDraw(ENEMY *e);
void  KunaiTick(ENEMY *e);
void  HeadTick(ENEMY *e);
void  HeadDraw(ENEMY *e);
void  SakyouTick(ENEMY *e);
void  SakyouWait(void);
void  SakyouDraw(ENEMY *e);
void  WingedTick(ENEMY *e);
void  WingedDraw(ENEMY *e, int x, int y);	/* what belongs to him */
void  SoldierTick(ENEMY *e);
void  SoldierDraw(ENEMY *e, int x, int y);
void  UkyouTick(ENEMY *e);
void  UkyouDraw(ENEMY *e);
void  UkyouComes(void);				/* the heads are gone */
void  UkyouWeapons(void);
void  UkyouWeaponsDraw(void);
void  ImagesEnd(void);				/* what a fast boss leaves behind */
void  ImagesTick(ENEMY *e);
void  ImagesDraw(ENEMY *e);
void  SickleTick(ENEMY *e);
int   SickleDraw(ENEMY *e, int x, int y);
void  DancerTick(ENEMY *e);
void  DancerDraw(ENEMY *e);
void  DancerBar(void);
void  SoulTick(STAR *s);
void  SoulDraw(STAR *s, int x, int y);
void  FlamesTick(STAR *s);
void  BomberTick(ENEMY *e);
void  GrenadeTick(STAR *s);
void  GrenadeDraw(STAR *s, int x, int y);
void  MutantTick(ENEMY *e);
void  MutantDraw(ENEMY *e);
extern int g_boss, g_boss_full;		/* the boss's health, now and at first. 0 = no boss */

/* The water of 1-1 and 5-1: see WaterDraw in OBJECT.C */
#ifndef CLEAR_WATER
#define CLEAR_WATER 1
#endif

/* ---- OBJECT.C ------------------------------------------------------- */
typedef struct						/* a crate, a door, a boat... */
{
	BODY	b;
	int		kind;					/* OB_, 0 = this place is free */
	int		way, item, timer;
	int		v[6];					/* each kind uses these for something else */
	ENEMY	*rider;
} OBJECT;
#define OB_SIGN		0x1000
#define OB_VAN		0x1001
#define OB_CRATE	0x1002
#define OB_DOOR		0x1003
#define OB_BOAT		0x1004
#define OB_WATER	0x1005
#define OB_SPLASH	0x1006
#define OB_FAR_LAMP	0x1007			/* HALL.C */
#define OB_FLOOR_LAMP 0x1008
#define IS_HALL(k)	((k) == OB_FAR_LAMP || (k) == OB_FLOOR_LAMP)
#define OB_LEAVES	0x1009
#define OB_GRASS	0x100a
#define OB_GRASS2	0x100b
#define OB_TREE_GATE 0x100c
#define OB_BRANCH	0x100d
#define OB_BIRD		0x100e			/* STATUES.C, from here */
#define OB_LEAF_FALLS 0x100f
#define OB_HEAD		0x1010
#define OB_HEAD2	0x1011
#define OB_BEAM		0x1012
#define OB_PLANT	0x1013			/* ROOM.C */
#define OB_SCREEN	0x1014
#define OB_BROKEN	0x1015
#define OB_PLANT_BIT 0x104b
#define OB_CLOUD	0x1016
#define OB_LANTERN	0x1017
#define OB_HILL		0x1018
#define OB_GATE		0x1019
#define OB_TREE		0x101a
#define OB_TUBE		0x1021			/* LAB.C */
#define OB_DINO		0x1022
#define OB_PISTON	0x1023
#define OB_GLASS_BIT 0x1024
#define OB_PLATFORM	0x1025			/* SHAFT.C */
#define OB_CHAINS	0x1026
#define OB_FLAMES	0x1027
#define OB_HANGING	0x1028
#define IS_SHAFT(k)	((k) >= OB_PLATFORM && (k) <= OB_HANGING)
#define OB_CANDLE	0x1029			/* HOUSE.C */
#define OB_LIFT		0x102a
#define OB_ROPE		0x102b
#define OB_TRAP		0x102c
#define OB_WALL		0x102d
#define OB_SPEARS	0x102e
#define OB_PANEL	0x102f
#define OB_FOLDING	0x1030
#define OB_ROPE_BIT	0x1037
#define IS_HOUSE(k)	((k) >= OB_CANDLE && (k) <= OB_FOLDING || (k) == OB_ROPE_BIT)
#define OB_PIPE		0x1031
#define OB_LAMP		0x1032
#define OB_CLOUD2	0x1033
#define OB_LEAF		0x1034
#define OB_CART		0x103d			/* MINE.C */
#define OB_ROCK		0x103e
#define OB_ROCK_SIGN 0x103f
#define OB_LAKE		0x1040
#define OB_LAKE_SPLASH 0x1041
#define OB_MINE_LAMP 0x1042
#define IS_MINE(k)	((k) >= OB_CART && (k) <= OB_MINE_LAMP)
#define OB_TOWER_LIFT 0x1043		/* TOWER.C */
#define OB_TOWER_LAMP 0x1044
#define IS_TOWER(k)	((k) == OB_TOWER_LIFT || (k) == OB_TOWER_LAMP)
#define OB_GUN		0x101b			/* JUNGLE.C */
#define OB_POD		0x101c
#define OB_SKY_CLOUD 0x101d
#define OB_TREE_LEAF 0x101e
#define OB_VINE		0x101f
#define OB_MIST		0x1020
#define IS_JUNGLE(k) ((k) >= OB_GUN && (k) <= OB_MIST)
#define OB_GROVE_LEAF 0x1038		/* GROVE.C */
#define OB_BOULDER	0x1039
#define OB_BLOWN	0x103a
#define OB_CHIP		0x103b
#define IS_GROVE(k) ((k) >= OB_GROVE_LEAF && (k) <= OB_CHIP)
#define OB_ROCK_BIT	0x103c			/* ROBOT.C */
#define OB_POST		0x1035			/* TUNNEL.C */
#define OB_CAN		0x1036
#define OB_JUMP		0x1050
#define IS_TUNNEL(k) ((k) == OB_POST || (k) == OB_CAN || (k) == OB_JUMP)
#define OB_SPIRIT	0x104c			/* KAZUMA.C */
#define OB_BURST	0x104d
#define OB_BIRD_BIT	0x104e
#define OB_DRAGON_BIT 0x104f
#define IS_KAZUMA(k) ((k) >= OB_SPIRIT && (k) <= OB_DRAGON_BIT)
#define OB_CAVE		0x1045			/* CLIFF.C */
#define OB_LEDGE	0x1046
#define OB_STONE	0x1047
#define OB_FALLING	0x1048
#define OB_RUBBLE	0x1049
#define IS_CLIFF(k) ((k) >= OB_CAVE && (k) <= OB_RUBBLE)
#define OB_GO		0x800a			/* 4 kinds of sign, but no stage has more than 3 */
#define NUM_OBJECTS	192
extern OBJECT g_object[NUM_OBJECTS];
void ObjectsStart(void);
OBJECT *ObjectAdd(int kind, int x, int y, int way, int item);	/* 0 = there are too many */
void ObjectsTick(void);
void ObjectsWait(void);
int  ObjectStops(BODY *star);		/* the hero's shuriken: does it hit something solid? */
void ObjectsDraw(void);
void ObjStart(OBJECT *o, int anim, int step);
int  ObjFar(OBJECT *o, int pixels);	/* is it more than this from the middle of the screen? */
int  ObjSlashed(OBJECT *o);			/* does the hero's sword touch it? */
int  ObjHeroOn(OBJECT *o);			/* keeps him out. 1 = he touches it, 2 = he stands on it */
int  ObjHeroThin(OBJECT *o);		/* the same for a thin one. 3 = he hangs from it */
int  ObjEnemyOn(OBJECT *o, ENEMY *e, int w, int h);	/* keeps an enemy out */
int  ObjEnemyUnder(OBJECT *o, ENEMY *e, int w, int h);	/* the same, and it can come down on him */
int  ObjHurts(OBJECT *o, int damage);	/* its weapon hurts the hero */
void ObjCrushes(OBJECT *o, int kind);	/* keeps one kind of enemy out, or kills them */
void ObjStopsSword(OBJECT *o);

/* ---- TEMPLE.C ------------------------------------------------------- */
void TempleStart(void);
void TempleTick(void);				/* the leaves and splashes */
void TempleDraw(void);
void TempleObject(OBJECT *o);		/* one of its objects */
void TempleObjectDraw(OBJECT *o, SPRITES *s);
void Splash(int x, int y);			/* fixed: a ninja leaps out of the water */
void GardenObject(OBJECT *o);		/* HANNYA.C: the same for stage 7-2 */
void GardenObjectDraw(OBJECT *o, SPRITES *s);

/* ---- FOREST.C ------------------------------------------------------- */
void ForestStart(void);
void ForestTick(void);				/* what happens in stage 2-1 */
void ForestDraw(void);				/* the leaves in the air */
void ForestObject(OBJECT *o);		/* one of its objects */
void ForestObjectDraw(OBJECT *o, SPRITES *s);

/* ---- LAB.C ---------------------------------------------------------- */
void LabStart(void);
void LabTick(void);					/* what happens in stage 3-1 */
void LabDraw(void);
void LabObject(OBJECT *o);
void LabObjectDraw(OBJECT *o, SPRITES *s);
int  GlassStops(BODY *b);			/* a missile */
void GlassBlast(int x, int *area);	/* an explosion around x */

/* ---- ROOM.C --------------------------------------------------------- */
void RoomStart(void);
void RoomTick(void);				/* what happens in stage 3-2 */
int  RoomGlass(void);				/* 1 = it is still whole */
void RoomObject(OBJECT *o);
void RoomObjectDraw(OBJECT *o, SPRITES *s);

/* ---- HOUSE.C -------------------------------------------------------- */
void HouseTick(void);				/* what happens in stage 4-1 */
void HouseObject(OBJECT *o);
void HouseObjectDraw(OBJECT *o, SPRITES *s);

/* ---- SHAFT.C -------------------------------------------------------- */
void ShaftStart(void);
void ShaftTick(void);				/* what happens in stage 4-2 */
void ShaftDraw(void);				/* the picture on the wall */
void ShaftObject(OBJECT *o);
void ShaftWait(OBJECT *o);			/* instead, while everything stands still */
void ShaftObjectDraw(OBJECT *o, SPRITES *s);
void ShaftMoves(int on);			/* the platforms sink, or stop */
void ShaftWaves(void);				/* the wall begins to move, */
void ShaftQuiet(void);				/* and it stops after a while */
int  Towards(u_short *now, u_short *there, int step);	/* 16 colours, one step nearer. 1 = they are the same */
void ColoursGet(int clut, u_short *to);
void ColoursPut(int clut, u_short *from);

/* ---- JUNGLE.C, SNAKE.C ---------------------------------------------- */
void JungleTick(void);				/* what happens in stage 6-1 */
void JungleObject(OBJECT *o);
void JungleObjectDraw(OBJECT *o, SPRITES *s);
void LeavesFly(int x, int y);		/* fixed */
void ShotTick(STAR *s);
void SnakeTick(ENEMY *e);
void SnakeDraw(ENEMY *e);

/* ---- GROVE.C, MASTER.C ---------------------------------------------- */
void GroveStart(void);
void GroveObject(OBJECT *o);		/* one of the objects of stage 6-2 */
void GroveObjectDraw(OBJECT *o, SPRITES *s);
void GrassGoes(int n);				/* this tile of the grass is torn out */
void GrassFlies(int x, int y, int way, int kind, int left);	/* and here it flies. left: 0 or F_LEFT */
void ChipFlies(int x, int y, int which, int front, int left);
void RocksBreak(int x, int near);	/* fixed */
void MasterTick(ENEMY *e);
void MasterDraw(ENEMY *e);
void WaveThrow(int x, int y, int big, int left);
void WaveTick(STAR *s);
void WaveDraw(STAR *s, int x, int y);

/* ---- HALL.C, KORYU.C ------------------------------------------------ */
void HallObject(OBJECT *o);			/* one of the objects of stage 1-2 */
void HallObjectDraw(OBJECT *o, SPRITES *s);
void HallDark(void);				/* it is darker further up */
void CliffStart(void);				/* CLIFF.C, HAWK.C, BALL.C */
void CliffTick(void);
void CliffLight(void);
void CliffObject(OBJECT *o);
void CliffObjectDraw(OBJECT *o, SPRITES *s);
void Rubble(int x, int y, int kind);
void RocksFall(int x, int y);
void HawkTick(ENEMY *e);
void HawkDraw(ENEMY *e);
void FeatherTick(STAR *s);
void FeatherDraw(STAR *s, int x, int y);
void BallTick(ENEMY *e);
void BallDraw(ENEMY *e);
void RobotTick(ENEMY *e);			/* ROBOT.C */
void RobotDraw(ENEMY *e);
void RayTick(STAR *s);
void IronTick(STAR *s);
void CurrentTick(STAR *s);
void RoofRockTick(STAR *s);
void RobotStarDraw(STAR *s, int x, int y);
void RockBit(int x, int y, int dx, int dy, int speed, int up);
void RockBitTick(OBJECT *o);
void RockBitDraw(OBJECT *o, int x, int y);
void TunnelStart(void);				/* TUNNEL.C */
void TunnelTick(void);				/* what happens in stage 9-1 */
void TunnelDraw(void);				/* its colours */
void TunnelObject(OBJECT *o);
void TunnelObjectDraw(OBJECT *o, SPRITES *s);
void TankTick(ENEMY *e);
void TankDraw(ENEMY *e);
void BigBlastTick(STAR *s);
void BigBlastDraw(STAR *s, int x, int y);
void KazumaStart(void);				/* KAZUMA.C */
void KazumaStage(void);				/* what happens in stage 9-2 */
void KazumaStageDraw(void);
int  KazumaLayer(int n);			/* is it there now? */
void BirdDraw(LAYER *l, TILEDEF *tiles, int z);
void KazumaTick(ENEMY *e);
void KazumaDraw(ENEMY *e);
int  KazumaThin(ENEMY *e);			/* 0 = he is there, 4 = not at all */
void KazumaWait(void);
void KazumaObject(OBJECT *o);
void KazumaObjectDraw(OBJECT *o, SPRITES *s);
void EdgeStart(STAR *s);
void PlumeTick(STAR *s);
void DragonTick(STAR *s);
void KazumaStarDraw(STAR *s, int x, int y);
void  KazumaFaced(void);
void SpiritLight(int which);		/* everything flashes in its colour, -1 = no more */
void SpiritDraw(int which, int x, int y, int there, int bright);
void LightDraw(int z, int red, int green, int blue);
void NyoraiStart(void);				/* NYORAI.C */
void NyoraiForget(void);			/* another stage is in video memory */
void NyoraiBegins(void);
int  NyoraiTick(void);				/* 1 = it is over */
void NyoraiFade(void);
void NyoraiDraw(void);
void NyoraiLoad(void);
int  NyoraiComes(void);
int  NyoraiHasSpirits(void);
int  NyoraiHidesStage(void);
int  NyoraiLight(void);
int  NyoraiShade(void);
void KoryuStart(void);
void KoryuTick(ENEMY *e);
void KoryuDraw(ENEMY *e);
void BreathTick(STAR *s);
void BreathDraw(STAR *s, int x, int y);
void StoneTick(STAR *s);
void StoneDraw(STAR *s, int x, int y);

/* ---- TOWER.C -------------------------------------------------------- */
void TowerStart(void);
void TowerTick(void);				/* what happens in stage 5-2 */
int  TowerRuns(void);				/* he runs by himself */
int  TowerTop(void);				/* fixed: the camera does not go further up */
int  TowerWallMoves(void);			/* he is in the shaft: its wall is nine columns now */
int  TowerStops(BODY *b);			/* a grenade has reached the lift */
void TowerObject(OBJECT *o);
void TowerObjectDraw(OBJECT *o, SPRITES *s);

/* ---- MINE.C --------------------------------------------------------- */
void MineStart(void);
void MineTick(void);				/* what happens in stage 5-1 */
void MineWind(void);				/* while everything stands still */
int  MineLeap(void);				/* he leaps out of the water */
int  CartStops(BODY *star);
void MineObject(OBJECT *o);
void MineObjectDraw(OBJECT *o, SPRITES *s);

/* ---- STATUES.C ------------------------------------------------------ */
void StatuesStart(void);
int  StatueHit(BODY *star, int damage);
void StatueObject(OBJECT *o);		/* one of the objects of stage 2-2 */
void StatueObjectDraw(OBJECT *o, SPRITES *s);

#endif
