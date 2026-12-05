@echo off
rem  C710 PC helpers - starts several of them AT THE SAME TIME, each in its own window.
rem  Put this file in the same folder as c710_sync.py, c710_mirror.py and c710_display.py.
rem  To stop one helper: click its window and press Ctrl+C (or just close that window). The others keep going.
cd /d "%~dp0"
title Mio C710 - PC helpers
echo.
echo  Mio C710 - what should run on the PC?
echo.
echo    1 = time + weather   AND   live screen mirror  (C710 screen on the PC)
echo    2 = time + weather   AND   PC screen on the C710  (tap the PC screen tile first)
echo    3 = time + weather only
echo    4 = live screen mirror only
echo    5 = PC screen on the C710 only
echo.
choice /c 12345 /n /m "  Press 1 to 5: "
if errorlevel 5 goto d_only
if errorlevel 4 goto m_only
if errorlevel 3 goto s_only
if errorlevel 2 goto s_d
goto s_m

:s_m
start "C710 time + weather" python c710_sync.py
start "C710 live mirror" python c710_mirror.py
goto done
:s_d
start "C710 time + weather" python c710_sync.py
start "C710 PC screen" python c710_display.py
goto done
:s_only
start "C710 time + weather" python c710_sync.py
goto done
:m_only
start "C710 live mirror" python c710_mirror.py
goto done
:d_only
start "C710 PC screen" python c710_display.py
goto done

:done
echo.
echo  Started. This window can be closed.
timeout /t 4 >nul
