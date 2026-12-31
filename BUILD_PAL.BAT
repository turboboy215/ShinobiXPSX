@echo off
rem Compiles the PAL version and makes the disc image.

rem ---- change these as you like: 1 = on, 0 = off -------------------------------
rem CLEAR_WATER: the water in stages 1-1 and 5-1 is really see-through, 0 = it flickers like the original
set CLEAR_WATER=1
rem LIVES: dying costs no life.  HEALTH: hits cost no health.  KNIVES: throwing costs no
rem shuriken.  MAGIC: his magic is always ready.
set LIVES=0
set HEALTH=0
set KNIVES=0
set MAGIC=0
rem START: the stage a new game begins in. 0 = 7-1, 1 = 7-2, 2 = 2-1, 3 = 2-2, 4 = 3-1, 5 = 3-2, 6 = 4-1, 7 = 4-2, 8 = 5-1, 9 = 5-2, 10 = 6-1, 11 = 6-2, 12 = 1-1, 13 = 1-2, 14 = 8-1, 15 = 8-2, 16 = 9-1, 17 = 9-2
set START=0
rem SAVE: the player can save on a memory card after every stage, and the title has LOAD GAME
set SAVE=1
rem DEMOS: the game plays by itself after two and a half minutes on the title. 0 = the title
rem stays until the player chooses something
set DEMOS=1
rem MOVIE7: the movie DEMO_7 before stage 8-1. It is on the Saturn disc, but the original never
rem plays it. 0 = like the original
set MOVIE7=1
rem QUIT: SELECT in the pause goes back to the title. The original can not do that
set QUIT=0
rem SPLASH: the two pictures of the LOGOS folder come first, once, when the game starts
set SPLASH=1
rem LOGO: the SEGA logo at the start. 0 = only when the intro comes again, like the original, where
rem the Saturn shows its own at the start
set LOGO=1
rem KEYS: SELECT, L2 and R2 are for testing (free camera, numbers, hit areas)
set KEYS=1
rem -------------------------------------------------------------------------------
set CHEATS=-DCHEAT_LIVES=%LIVES% -DCHEAT_HEALTH=%HEALTH% -DCHEAT_KNIVES=%KNIVES% -DCHEAT_MAGIC=%MAGIC% -DSTART_STAGE=%START% -DTEST_KEYS=%KEYS% -DMEMORY_CARD=%SAVE% -DTITLE_DEMOS=%DEMOS% -DMOVIE_DEMO_7=%MOVIE7% -DPAUSE_QUIT=%QUIT% -DSTART_LOGO=%LOGO% -DSTART_SPLASH=%SPLASH%

cd /d "%~dp0"
if exist ..\..\PSPATHS.BAT call ..\..\PSPATHS.BAT
@echo off
if not exist TEMP mkdir TEMP
set TMPDIR=%~dp0TEMP
if exist SRC\MAIN.CPE del SRC\MAIN.CPE
if exist SRC\MAIN.EXE del SRC\MAIN.EXE
cd SRC
ccpsx -O2 -DSTART_PAL=1 -DCLEAR_WATER=%CLEAR_WATER% %CHEATS% -Xo$80010000 MAIN.C VIDEO.C PAD.C CD.C STAGE.C CAMERA.C SPRITE.C BODY.C HERO.C FIGHT.C ENEMY.C NINJA.C FIGHTER.C STAFF.C SWORD.C ITEM.C OBJECT.C TEMPLE.C HANNYA.C FOREST.C KUNAI.C HEADS.C SAKYOU.C UKYOU.C STATUES.C LAB.C WINGED.C SOLDIER.C ROOM.C MUTANT.C HOUSE.C SICKLE.C SHAFT.C DANCER.C MINE.C BOMBER.C TOWER.C JUNGLE.C SNAKE.C GROVE.C MASTER.C HALL.C KORYU.C CLIFF.C HAWK.C BALL.C ROBOT.C TUNNEL.C KAZUMA.C NYORAI.C DEMO.C SCORE.C STATUS.C PAUSE.C MAGIC.C SOUND.C MOVIE.C MENU.C CARD.C -oMAIN.CPE,MAIN.SYM,MAIN.MAP
if not exist MAIN.CPE goto failed
rem cpe2x can not be used here: it crashes when a program has more than 1028 pieces
python ..\tools\cpe2exe.py MAIN.CPE MAIN.EXE
if not exist MAIN.EXE py ..\tools\cpe2exe.py MAIN.CPE MAIN.EXE
if not exist MAIN.EXE goto noexe
copy /y MAIN.EXE ..\PAL.EXE >nul
cd ..
tools\mkpsxiso -y CD_PAL.XML
goto end
:noexe
cd ..
echo.
echo *** MAIN.EXE was not made, so the disc image was not changed. Python 3 is needed for it. ***
goto end
:failed
cd ..
echo.
echo *** It did not compile. The errors are above. ***
:end
pause
