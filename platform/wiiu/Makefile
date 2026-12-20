# Fortbrew - Wii U build (devkitPPC + wut + SDL2)
# Usage: make -C platform/wiiu

DEVKITPRO ?= /opt/devkitpro
DEVKITPPC ?= $(DEVKITPRO)/devkitPPC
WUT_ROOT  := $(DEVKITPRO)/wut
PORTLIBS  := $(DEVKITPRO)/portlibs/wiiu
TOOLS     ?= $(DEVKITPRO)/tools/bin

ROOT  := ../..
SRC   := $(ROOT)/src
BUILD ?= $(ROOT)/build/wiiu
OUT   ?= $(ROOT)/dist/wiiu
APP_NAME := Fortbrew
APP_SHORT := Fortbrew
APP_AUTHOR := wgsgmilo-bit
ICON  := $(ROOT)/assets/icon/wiiu_icon.png
TVIMG := $(ROOT)/assets/banner/wiiu_tv.png
DRCIMG := $(ROOT)/assets/banner/wiiu_drc.png

CC := $(DEVKITPPC)/bin/powerpc-eabi-gcc
ARCH := -mcpu=750 -meabi -mhard-float -DESPRESSO
CFLAGS := -O2 -Wall $(ARCH) -I$(SRC) -I$(WUT_ROOT)/include \
          -I$(PORTLIBS)/include -I$(PORTLIBS)/include/SDL2 -D__WIIU__ -D__WUT__
LDFLAGS := -specs=$(WUT_ROOT)/share/wut.specs $(ARCH) -Wl,-Map,$(BUILD)/fortbrew.map \
           -L$(WUT_ROOT)/lib -L$(PORTLIBS)/lib
LIBS := -lSDL2 -lwut -lm

SRCS := api.c fb.c render.c hero.c audio.c generated_audio.c net.c transport_posix.c \
        game.c game_online.c game_render.c main_wiiu.c
OBJS := $(addprefix $(BUILD)/obj/,$(SRCS:.c=.o))
TARGET := $(OUT)/fortbrew

all: $(TARGET).rpx $(TARGET).wuhb

$(BUILD)/obj/%.o: $(SRC)/%.c | $(BUILD)/obj
	$(CC) $(CFLAGS) -c $< -o $@

$(TARGET).elf: $(OBJS) | $(OUT)
	$(CC) $(LDFLAGS) $(OBJS) $(LIBS) -o $@

$(TARGET).rpx: $(TARGET).elf
	$(TOOLS)/elf2rpl $< $@

$(TARGET).wuhb: $(TARGET).rpx $(ICON) $(TVIMG) $(DRCIMG) | $(OUT)
	$(TOOLS)/wuhbtool $< $@ --name=$(APP_NAME) --short-name=$(APP_SHORT) --author=$(APP_AUTHOR) \
	  --icon=$(ICON) --tv-image=$(TVIMG) --drc-image=$(DRCIMG)

$(BUILD)/obj $(OUT):
	mkdir -p $@

clean:
	rm -rf $(BUILD) $(OUT)

.PHONY: all clean
