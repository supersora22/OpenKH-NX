@echo off
rem Compila openkh-nx.nro con tu devkitPro (necesita switch-dev y switch-zlib)
set DEVKITPRO=/opt/devkitpro
C:\devkitPro\msys2\usr\bin\bash.exe -lc "cd \"$(cygpath -u '%~dp0')\" && make -j4"
pause
