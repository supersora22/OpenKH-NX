@echo off
rem Builds openkh-nx.nro with your devkitPro (needs switch-dev and switch-zlib)
set DEVKITPRO=/opt/devkitpro
C:\devkitPro\msys2\usr\bin\bash.exe -lc "cd \"$(cygpath -u '%~dp0')\" && make -j4"
pause
