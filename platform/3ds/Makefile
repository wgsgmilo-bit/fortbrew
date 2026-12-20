# Fortbrew - Nintendo 3DS build (devkitARM + libctru)
# Usage:
#   make -C platform/3ds              -> fortbrew.3dsx + fortbrew.smdh
#   make -C platform/3ds cia          -> also fortbrew.cia (needs makerom + bannertool)
#   make -C platform/3ds cia-tools    -> download makerom/bannertool into build/tools

DEVKITPRO ?= /opt/devkitpro
DEVKITARM ?= $(DEVKITPRO)/devkitARM
TOOLS     ?= $(DEVKITPRO)/tools/bin
MAKEROM   ?= $(shell command -v makerom 2>/dev/null || echo makerom)
BANNERTOOL?= $(shell command -v bannertool 2>/dev/null || echo bannertool)

ROOT  := ../..
SRC   := $(ROOT)/src
BUILD ?= $(ROOT)/build/3ds
OUT   ?= $(ROOT)/dist/3ds
ICON  := $(ROOT)/assets/icon/icon_48.png
SMALLICON := $(ROOT)/assets/icon/icon_24.png
BANNER := $(ROOT)/assets/banner/banner_256x128.png
BANNER_AUDIO := $(ROOT)/assets/banner/banner_tune.wav
RSF   := fortbrew.rsf

CC := $(DEVKITARM)/bin/arm-none-eabi-gcc
ARCH := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CFLAGS := -g -O2 -Wall -mword-relocations -ffunction-sections -fdata-sections $(ARCH) \
          -I$(SRC) -I$(DEVKITPRO)/libctru/include -D__3DS__ -DFB_3DS
LDFLAGS := -specs=3dsx.specs -g $(ARCH) -Wl,-Map,$(BUILD)/fortbrew.map -L$(DEVKITPRO)/libctru/lib
LIBS := -lctru -lm

SRCS := api.c fb.c render.c hero.c audio.c generated_audio.c net.c transport_posix.c \
        game.c game_online.c game_render.c main_3ds.c
OBJS := $(addprefix $(BUILD)/obj/,$(SRCS:.c=.o))
TARGET := $(OUT)/fortbrew

all: $(TARGET).3dsx $(TARGET).smdh

$(BUILD)/obj/%.o: $(SRC)/%.c | $(BUILD)/obj
	$(CC) $(CFLAGS) -c $< -o $@

$(TARGET).elf: $(OBJS) | $(OUT)
	$(CC) $(LDFLAGS) $(OBJS) $(LIBS) -o $@

$(TARGET).3dsx: $(TARGET).elf
	$(TOOLS)/3dsxtool $< $@

$(TARGET).smdh: $(ICON) $(SMALLICON) | $(OUT)
	$(TOOLS)/smdhtool --create "Fortbrew" "Homebrew battle royale - online via relay" "wgsgmilo-bit" $(ICON) $@ $(SMALLICON)

$(BUILD)/banner.bin: $(BANNER) $(BANNER_AUDIO) | $(BUILD)
	$(BANNERTOOL) makebanner -i $(BANNER) -a $(BANNER_AUDIO) -o $@

cia: $(TARGET).cia

$(TARGET).cia: $(TARGET).elf $(TARGET).smdh $(BUILD)/banner.bin $(RSF) | $(OUT)
	$(MAKEROM) -f cia -o $@ -rsf $(RSF) -target t -exefslogo -elf $(TARGET).elf -icon $(TARGET).smdh -banner $(BUILD)/banner.bin

cia-tools:
	mkdir -p $(ROOT)/build/tools
	cd $(ROOT)/build/tools && \
	  (test -x makerom || (curl -fsSL -o makerom.zip https://github.com/3DSGuy/Project_CTR/releases/download/makerom-v0.18/makerom-v0.18-ubuntu_x86_64.zip && unzip -o -q makerom.zip -d makerom_x && cp makerom_x/makerom makerom && chmod +x makerom)) && \
	  (test -x bannertool || (curl -fsSL -o bannertool.zip https://github.com/diasurgical/bannertool/releases/download/1.2.0/bannertool.zip && unzip -o -q bannertool.zip -d bannertool_x && cp bannertool_x/linux-x86_64/bannertool bannertool && chmod +x bannertool))

$(BUILD)/obj $(BUILD) $(OUT):
	mkdir -p $@

clean:
	rm -rf $(BUILD) $(OUT)

.PHONY: all cia cia-tools clean
