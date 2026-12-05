#---------------------------------------------------------------------------------
# ハムドク (HamDoku) - Nintendo 3DS
#
#   make          -> out/hamdoku.3dsx   (Homebrew Launcher)
#   make cia      -> out/hamdoku.cia    (installable with FBI etc.; needs makerom + bannertool)
#   make release  -> cia + signed out/update.json   (needs UPDATE_BASE_URL, see README)
#   make test     -> host-side unit tests (no 3DS toolchain required)
#   make clean
#
# Requirements: devkitARM + libctru + citro2d/citro3d (dkp-pacman -S 3ds-dev) + mbedtls
#               (dkp-pacman -S 3ds-mbedtls, or: sh tools/build_mbedtls.sh),
#               DEVKITPRO / DEVKITARM set in the environment.
#---------------------------------------------------------------------------------
.SUFFIXES:

ifeq ($(strip $(DEVKITPRO)),)
$(error "DEVKITPRO is not set. e.g.  export DEVKITPRO=/opt/devkitpro DEVKITARM=/opt/devkitpro/devkitARM")
endif
DEVKITARM ?= $(DEVKITPRO)/devkitARM

# Tools are called by full path (make does not search an in-Makefile PATH for
# commands it runs directly). makerom / bannertool: tools/bin/ first, else your PATH.
SMDHTOOL    := $(DEVKITPRO)/tools/bin/smdhtool
TOOL3DSX    := $(DEVKITPRO)/tools/bin/3dsxtool
MAKEROM     := $(firstword $(wildcard $(CURDIR)/tools/bin/makerom) makerom)
BANNERTOOL  := $(firstword $(wildcard $(CURDIR)/tools/bin/bannertool) bannertool)

TARGET      := hamdoku
APP_TITLE   := ハムドク
APP_DESC    := ハムスターの数字パズル
APP_AUTHOR  := HamDoku
VERSION     := $(strip $(shell cat VERSION))
# keep UNIQUE_ID in sync with source/config.h
UNIQUE_ID   := 0x5A7C1

BUILD       := build
OUT         := out
SRCDIR      := source

CTRULIB     ?= $(DEVKITPRO)/libctru
PORTLIBS    := $(DEVKITPRO)/portlibs/3ds

PREFIX      := arm-none-eabi-
CC          := $(DEVKITARM)/bin/$(PREFIX)gcc

ARCH        := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CFLAGS      := -g -Wall -Wextra -O2 -std=gnu11 -mword-relocations -ffunction-sections -fdata-sections \
               $(ARCH) -D__3DS__ -DAPP_VERSION=\"$(VERSION)\" \
               -I$(SRCDIR) -I$(CTRULIB)/include -I$(PORTLIBS)/include -MMD -MP
ifneq ($(strip $(UPDATE_URL)),)
CFLAGS      += -DUPDATE_MANIFEST_URL=\"$(UPDATE_URL)\"
endif
LDFLAGS     := -specs=3dsx.specs -g $(ARCH) -Wl,--gc-sections -L$(CTRULIB)/lib -L$(PORTLIBS)/lib
LIBS        := -lmbedtls -lmbedx509 -lmbedcrypto -lcitro2d -lcitro3d -lctru -lm

SOURCES     := $(wildcard $(SRCDIR)/*.c)
OBJECTS     := $(patsubst $(SRCDIR)/%.c,$(BUILD)/%.o,$(SOURCES))

RSF         := resources/app.rsf
ICON_PNG    := resources/icon.png
BANNER_PNG  := resources/banner.png
BANNER_WAV  := resources/banner.wav

.PHONY: all 3dsx cia release test clean assets

all: 3dsx

3dsx: $(OUT)/$(TARGET).3dsx

#---------------------------------------------------------------------------------
$(BUILD) $(OUT):
	@mkdir -p $@

$(BUILD)/%.o: $(SRCDIR)/%.c | $(BUILD)
	@echo compiling $(notdir $<)
	@$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/$(TARGET).elf: $(OBJECTS)
	@echo linking $(notdir $@)
	@$(CC) $(LDFLAGS) $(OBJECTS) $(LIBS) -o $@

$(BUILD)/$(TARGET).smdh: $(ICON_PNG) Makefile VERSION | $(BUILD)
	@$(SMDHTOOL) --create "$(APP_TITLE)" "$(APP_DESC) v$(VERSION)" "$(APP_AUTHOR)" $(ICON_PNG) $@

$(OUT)/$(TARGET).3dsx: $(BUILD)/$(TARGET).elf $(BUILD)/$(TARGET).smdh | $(OUT)
	@$(TOOL3DSX) $< $@ --smdh=$(BUILD)/$(TARGET).smdh
	@echo built ... $@

#---------------------------------------------------------------------------------
# CIA
#---------------------------------------------------------------------------------
$(BUILD)/icon.icn: $(ICON_PNG) Makefile VERSION | $(BUILD)
	$(BANNERTOOL) makesmdh -s "$(APP_TITLE)" -l "$(APP_DESC)" -p "$(APP_AUTHOR)" -i $(ICON_PNG) -o $@

$(BUILD)/banner.bnr: $(BANNER_PNG) $(BANNER_WAV) | $(BUILD)
	$(BANNERTOOL) makebanner -i $(BANNER_PNG) -a $(BANNER_WAV) -o $@

cia: $(OUT)/$(TARGET).cia

$(OUT)/$(TARGET).cia: $(BUILD)/$(TARGET).elf $(RSF) $(BUILD)/icon.icn $(BUILD)/banner.bnr | $(OUT)
	$(MAKEROM) -f cia -o $@ -elf $(BUILD)/$(TARGET).elf -rsf $(RSF) -target t -exefslogo \
	        -icon $(BUILD)/icon.icn -banner $(BUILD)/banner.bnr \
	        -DAPP_UNIQUE_ID=$(UNIQUE_ID) -DAPP_PRODUCT_CODE=CTR-P-HDKU
	@echo built ... $@

# Signed update manifest (see README "アップデートの配信")
#   make release UPDATE_BASE_URL=https://github.com/USER/REPO/releases/download/v$(VERSION)
release: cia
ifeq ($(strip $(UPDATE_BASE_URL)),)
	$(error "UPDATE_BASE_URL is empty. e.g. make release UPDATE_BASE_URL=https://github.com/USER/REPO/releases/download/v$(VERSION)")
endif
	python3 tools/make_update_json.py --cia $(OUT)/$(TARGET).cia --version $(VERSION) \
	        --url "$(UPDATE_BASE_URL)/$(TARGET).cia" --notes "$(NOTES)" -o $(OUT)/update.json

assets:
	python3 tools/gen_assets.py

test:
	sh tests/run_tests.sh

clean:
	@rm -rf $(BUILD) $(OUT)

-include $(OBJECTS:.o=.d)
