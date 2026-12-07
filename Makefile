ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment.")
endif

include $(DEVKITARM)/ds_rules

TARGET      := sega_nds
BUILD       := build
SOURCES     := .
INCLUDES    := .

ARCH        := -mthumb -mthumb-interwork
CFLAGS      := -O3 -Wall -Wno-unused-variable -Wno-unused-but-set-variable \
               -fomit-frame-pointer -march=armv5te -mtune=arm946e-s \
               $(ARCH) $(INCLUDE) -DARM9

CXXFLAGS    := $(CFLAGS) -fno-rtti -fno-exceptions
ASFLAGS     := $(ARCH)
LDFLAGS     := -specs=ds_arm9.specs $(ARCH) -Wl,-Map,$(notdir $*.map)

LIBS        := -lfat -lnds9
LIBDIRS     := $(LIBNDS)

CFILES      := $(wildcard *.c) $(wildcard *.C)
OFILES      := $(addsuffix .o,$(basename $(CFILES)))

export OUTPUT   := $(CURDIR)/$(TARGET)
export VPATH    := $(CURDIR)

.PHONY: all clean

all: $(OUTPUT).nds

$(OUTPUT).nds: $(OUTPUT).elf
	ndstool -c $@ -9 $<

$(OUTPUT).elf: $(OFILES)
	$(CC) $(LDFLAGS) $(OFILES) $(LIBPATH) $(LIBS) -o $@

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

%.o: %.C
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f *.o $(OUTPUT).elf $(OUTPUT).nds $(OUTPUT).map