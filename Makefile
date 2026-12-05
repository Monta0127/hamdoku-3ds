#---------------------------------------------------------------------------------
# Hamdoku - Nintendo 3DS
#
#   make          -> out/hamdoku.3dsx   (Homebrew Launcher)
#   make cia      -> out/hamdoku.cia    (installable with FBI etc.; needs makerom + bannertool)
#   make release  -> cia + signed out/update.json   (needs UPDATE_BASE_URL; NOTES / NOTES_EN = release notes ja / en)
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
# The name is fixed to "Hamdoku" in every language. The description is English, and
# tools/patch_smdh.py puts a Japanese one into the Japanese slot of the SMDH.
APP_TITLE   := Hamdoku
APP_DESC    := Hamster Queens puzzle
APP_DESC_JA := ハムスターならべパズル
APP_AUTHOR  := Hamdoku
VERSION     := $(strip $(shell cat VERSION))
# The CIA's title version (TMD) must rise with every release: AM refuses to install the
# same or an older number (error 0xC8E083FC "already exists"). This makerom ignores the
# "minor" bits, so VERSION 1.M.P is stored as  M*1024 + P  (M <= 63, P <= 15):
#   1.1.3 -> 1027,  1.1.15 -> 1039,  1.2.0 -> 2048   (FBI shows them as 1.0.3, 2.0.0 ...)
# Installed builds up to 1.1.2 carry 1024, so 1.1.3 is the first that can update them.
VER_MAJOR   := $(word 1,$(subst ., ,$(VERSION)))
VER_MINOR   := $(word 2,$(subst ., ,$(VERSION)))
VER_MICRO   := $(word 3,$(subst ., ,$(VERSION)))
TITLE_VER   := $(shell expr $(VER_MINOR) '*' 1024 + $(VER_MICRO))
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

# VERSION is a prerequisite because it is compiled in (-DAPP_VERSION)
$(BUILD)/%.o: $(SRCDIR)/%.c VERSION | $(BUILD)
	@echo compiling $(notdir $<)
	@$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/$(TARGET).elf: $(OBJECTS)
	@echo linking $(notdir $@)
	@$(CC) $(LDFLAGS) $(OBJECTS) $(LIBS) -o $@

$(BUILD)/$(TARGET).smdh: $(ICON_PNG) Makefile VERSION tools/patch_smdh.py | $(BUILD)
	@$(SMDHTOOL) --create "$(APP_TITLE)" "$(APP_DESC) v$(VERSION)" "$(APP_AUTHOR)" $(ICON_PNG) $@
	@python3 tools/patch_smdh.py $@ "$(APP_TITLE)" "$(APP_DESC_JA) v$(VERSION)" "$(APP_AUTHOR)"

$(OUT)/$(TARGET).3dsx: $(BUILD)/$(TARGET).elf $(BUILD)/$(TARGET).smdh | $(OUT)
	@$(TOOL3DSX) $< $@ --smdh=$(BUILD)/$(TARGET).smdh
	@echo built ... $@

#---------------------------------------------------------------------------------
# CIA
#---------------------------------------------------------------------------------
$(BUILD)/icon.icn: $(ICON_PNG) Makefile VERSION tools/patch_smdh.py | $(BUILD)
	$(BANNERTOOL) makesmdh -s "$(APP_TITLE)" -l "$(APP_DESC)" -p "$(APP_AUTHOR)" -i $(ICON_PNG) -o $@
	@python3 tools/patch_smdh.py $@ "$(APP_TITLE)" "$(APP_DESC_JA)" "$(APP_AUTHOR)"

$(BUILD)/banner.bnr: $(BANNER_PNG) $(BANNER_WAV) | $(BUILD)
	$(BANNERTOOL) makebanner -i $(BANNER_PNG) -a $(BANNER_WAV) -o $@

cia: $(OUT)/$(TARGET).cia

$(OUT)/$(TARGET).cia: $(BUILD)/$(TARGET).elf $(RSF) $(BUILD)/icon.icn $(BUILD)/banner.bnr VERSION | $(OUT)
	@test $(VER_MAJOR) -eq 1 -a $(VER_MINOR) -le 63 -a $(VER_MICRO) -le 15 || \
	    { echo "VERSION $(VERSION) must be 1.M.P with M <= 63 and P <= 15 (CIA title version)"; exit 1; }
	@grep -aq "Hamdoku-3DS/$(VERSION)" $(BUILD)/$(TARGET).elf || \
	    { echo "build/$(TARGET).elf does not contain version $(VERSION) - run: make clean"; exit 1; }
	$(MAKEROM) -f cia -o $@ -elf $(BUILD)/$(TARGET).elf -rsf $(RSF) -target t -exefslogo \
	        -icon $(BUILD)/icon.icn -banner $(BUILD)/banner.bnr \
	        -ver $(TITLE_VER) \
	        -DAPP_UNIQUE_ID=$(UNIQUE_ID) -DAPP_PRODUCT_CODE=CTR-P-HDKU
	@python3 tools/cia_info.py $@
	@echo built ... $@

# Signed update manifest (see README "アップデートの配信")
#   make release UPDATE_BASE_URL=https://github.com/USER/REPO/releases/download/v$(VERSION)
release: cia
ifeq ($(strip $(UPDATE_BASE_URL)),)
	$(error "UPDATE_BASE_URL is empty. e.g. make release UPDATE_BASE_URL=https://github.com/USER/REPO/releases/download/v$(VERSION)")
endif
	python3 tools/make_update_json.py --cia $(OUT)/$(TARGET).cia --version $(VERSION) \
	        --url "$(UPDATE_BASE_URL)/$(TARGET).cia" --notes "$(NOTES)" --notes-en "$(NOTES_EN)" -o $(OUT)/update.json

assets:
	python3 tools/gen_assets.py

test:
	sh tests/run_tests.sh

clean:
	@rm -rf $(BUILD) $(OUT)

-include $(OBJECTS:.o=.d)
