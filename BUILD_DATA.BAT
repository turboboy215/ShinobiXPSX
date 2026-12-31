@echo off
rem Makes everything in DATA and MOVIES from the player's own European Saturn disc.
rem Drag the disc's .img file onto this file, or run it without one if the disc
rem has been extracted already.
rem Needs Python 3 with:  pip install numpy pillow
rem Then run BUILD_PAL.BAT to put the new files on the disc.
cd /d "%~dp0"
if "%~1"=="" goto unpacked
python tools\extract_disc.py "%~1" extracted || goto failed
:unpacked
python tools\unpack_assets.py extracted converted || goto failed
python tools\convert_sprites.py extracted converted || goto failed
python tools\make_ps1_data.py extracted converted DATA 7_1 || goto failed
python tools\make_ps1_data.py extracted converted DATA 7_2 || goto failed
python tools\make_ps1_data.py extracted converted DATA 2_1 || goto failed
python tools\make_ps1_data.py extracted converted DATA 2_2 || goto failed
python tools\make_ps1_data.py extracted converted DATA 3_1 || goto failed
python tools\make_ps1_data.py extracted converted DATA 3_2 || goto failed
python tools\make_ps1_data.py extracted converted DATA 4_1 || goto failed
python tools\make_ps1_data.py extracted converted DATA 4_2 || goto failed
python tools\make_ps1_data.py extracted converted DATA 5_1 || goto failed
python tools\make_ps1_data.py extracted converted DATA 5_2 || goto failed
python tools\make_ps1_data.py extracted converted DATA 6_1 || goto failed
python tools\make_ps1_data.py extracted converted DATA 6_2 || goto failed
python tools\make_ps1_data.py extracted converted DATA 1_2 || goto failed
python tools\make_ps1_data.py extracted converted DATA 8_1 || goto failed
python tools\make_ps1_data.py extracted converted DATA 8_2 || goto failed
python tools\make_ps1_data.py extracted converted DATA 9_1 || goto failed
python tools\make_ps1_data.py extracted converted DATA 9_2 || goto failed
python tools\make_ps1_data.py extracted converted DATA 1_1 || goto failed
python tools\make_ps1_menu.py extracted converted DATA || goto failed
python tools\make_logos.py LOGOS DATA || goto failed
python tools\extract_sound.py extracted converted || goto failed
python tools\make_ps1_sound.py extracted converted DATA || goto failed
python tools\make_movies.py extracted MOVIES OPENING TITLE TOUJYOU STGSTRT1 DEMO_1 STGSTRT2 DEMO_2 STGSTRT3 DEMO_3 STGSTRT4 DEMO_4 STGSTRT5 DEMO_5 STGSTRT6 DEMO_6 STGSTRT7 DEMO_7 DEMO_8 STGSTRT8 DEMO_9 STGSTRT9 DEMO_10 ENDING GAMEOVER CNTCOUNT CONTINUE || goto failed
goto end
:failed
echo.
echo *** Something went wrong. The message is above. ***
:end
pause
