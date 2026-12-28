CC = wcc
CFLAGS = -0 -mc -ox -w4 -zq -bt=dos

OBJS = &
    build\main.obj &
    build\bios.obj &
    build\colors.obj &
    build\config.obj &
    build\font.obj &
    build\kbd.obj &
    build\osd.obj &
    build\rune.obj &
    build\uart.obj &
    build\util.obj &
    build\vga.obj &
    build\vt.obj &
    build\ini.obj

.c: src;vendor\inih

all: neonterm.exe .SYMBOLIC

.c.obj:
	$(CC) $(CFLAGS) -fo=$@ -fr=$^*.err $[@

build\main.obj: src\main.c src\common.h src\vt.h
build\bios.obj: src\bios.c src\common.h src\vt.h
build\colors.obj: src\colors.c src\common.h src\vt.h
build\config.obj: src\config.c src\common.h src\vt.h vendor\inih\ini.h
build\font.obj: src\font.c src\common.h src\vt.h vendor\terminus\ter-u14n.h vendor\terminus\ter-u14b.h vendor\mona\mona12em.h vendor\fixed\8x13.h vendor\unifont\unifont.h vendor\fixed\6x13.h vendor\fixed\6x12.h vendor\cozette\cozette.h
build\kbd.obj: src\kbd.c src\common.h src\vt.h
build\osd.obj: src\osd.c src\common.h src\vt.h
build\rune.obj: src\rune.c src\common.h src\vt.h
build\uart.obj: src\uart.c src\common.h src\vt.h
	$(CC) $(CFLAGS) -zu -fo=$@ -fr=$^*.err $[@
build\util.obj: src\util.c src\common.h src\vt.h
build\vga.obj: src\vga.c src\common.h src\vt.h
build\vt.obj: src\vt.c src\vt.h
build\ini.obj: vendor\inih\ini.c vendor\inih\ini.h

neonterm.exe: $(OBJS)
	%create build\neonterm.lnk
	%append build\neonterm.lnk system dos
	%append build\neonterm.lnk option quiet
	%append build\neonterm.lnk option stack=8k
	%append build\neonterm.lnk name $@
	%append build\neonterm.lnk file { $(OBJS) }
	wlink @build\neonterm.lnk
