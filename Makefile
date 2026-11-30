.SUFFIXES:
ifeq ($(strip $(DEVKITARM)),)
$(error Set DEVKITARM, e.g. export DEVKITARM=/opt/devkitpro/devkitARM)
endif
include $(DEVKITARM)/3ds_rules

TARGET   := ro3ds
CFILES   := $(wildcard *.c)
OFILES   := $(CFILES:.c=.o) shader.shbin.o
ARCH     := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CFLAGS   := -g -Wall -O2 -mword-relocations -ffunction-sections $(ARCH) -D__3DS__ \
	        -I$(DEVKITPRO)/libctru/include -I$(DEVKITPRO)/portlibs/3ds/include
LDFLAGS  := -specs=3dsx.specs -g $(ARCH) -Wl,-Map,$(TARGET).map
LIBPATHS := -L$(DEVKITPRO)/libctru/lib -L$(DEVKITPRO)/portlibs/3ds/lib
LIBS     := -llua -lcitro2d -lcitro3d -lctru -lm

all: $(TARGET).3dsx

$(TARGET).3dsx: $(TARGET).elf
	3dsxtool $< $@

$(TARGET).elf: $(OFILES)
	$(CC) $(LDFLAGS) $(OFILES) $(LIBPATHS) $(LIBS) -o $@

%.o: %.c ro3ds.h
	$(CC) $(CFLAGS) -c $< -o $@

shader.shbin: shader.v.pica
	picasso -o $@ $<

shader.shbin.o: shader.shbin
	bin2s $< | $(AS) -o $@

clean:
	rm -f *.o *.elf *.3dsx *.map *.shbin

.PHONY: all clean
