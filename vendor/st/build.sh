#!/bin/sh

set -v

gcc \
    -I/usr/X11R6/include \
    `pkg-config --cflags fontconfig` \
    `pkg-config --cflags freetype2` \
    -DVERSION=\"0.9.3\" -D_XOPEN_SOURCE=600 \
    st.c x.c \
    -L/usr/X11R6/lib -lm -lrt -lX11 -lutil -lXft \
    `pkg-config --libs fontconfig` \
    `pkg-config --libs freetype2` \
    -o st
