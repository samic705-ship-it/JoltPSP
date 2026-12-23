TARGET = JoltPSP

OBJS = src/main.o \
       src/performance.o src/jar.o src/classloader.o

CFLAGS = -O2 -G0 -Wall -std=gnu99
CXXFLAGS = $(CFLAGS)
ASFLAGS = $(CFLAGS)

LIBS = -lpsppower -lz -lm

EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = JoltPSP v0.3

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
