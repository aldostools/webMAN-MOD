@echo off
mkdir data
copy ..\..\data data
copy pkg\USRDIR\EBOOT.BIN .
..\..\scetool.exe -d EBOOT.BIN EBOOT.ELF
del EBOOT.BIN
..\..\scetool.exe -0 SELF -1 TRUE -t pkg/PS3_GAME/USRDIR/EBOOT.BIN -e EBOOT.ELF EBOOT.BIN
del EBOOT.ELF
move /Y EBOOT.BIN pkg\PS3_GAME\USRDIR\EBOOT.BIN
rd /s/q data
pause
