CC = wcc
CFLAGS = -0 -ms -ox -w4 -zq -bt=dos

OBJS = build\main.obj build\st.obj build\wcwidth.obj

.c: src

all: neonterm.exe .SYMBOLIC

.c.obj:
	$(CC) $(CFLAGS) -fo=$@ -fr=$^*.err $[@

build\main.obj: src\main.c src\common.h src\st.h
build\st.obj: src\st.c src\st.h
build\wcwidth.obj: src\wcwidth.c src\st.h

neonterm.exe: $(OBJS)
	%create build\neonterm.lnk
	%append build\neonterm.lnk system dos
	%append build\neonterm.lnk option quiet
	%append build\neonterm.lnk option stack=8k
	%append build\neonterm.lnk name $@
	%append build\neonterm.lnk file { $(OBJS) }
	wlink @build\neonterm.lnk

clean: .SYMBOLIC
	-del build\*.obj
	-del build\*.err
	-del build\neonterm.lnk
	-del neonterm.exe
