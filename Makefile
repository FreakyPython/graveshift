TARGET = graveshift
OBJS = main.o gfx.o sound.o world.o zombie.o player.o shop.o hud.o data.o

# -ftrapping-math: never do a division early, before the check that it is safe.
CFLAGS = -O2 -G0 -Wall -ffast-math -fno-associative-math -ftrapping-math $(EXTRA)
ASFLAGS = $(CFLAGS)
LIBS = -lpspgum -lpspgu -lpspaudiolib -lpspaudio -lpsppower -lm

# Let the PSP or Vita choose where the game goes in memory.
BUILD_PRX = 1
# Ask only for the normal 24 MB that every PSP has.
PSP_LARGE_MEMORY = 0

EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = Grave Shift
PSP_EBOOT_ICON = ICON0.PNG
PSP_EBOOT_PIC1 = PIC1.PNG

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak

data.o: assets.bin
$(filter-out data.o,$(OBJS)): game.h assets.h
