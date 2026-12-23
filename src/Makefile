BLOCKSDS ?= /opt/wonderful/thirdparty/blocksds/core

SPECS := $(BLOCKSDS)/sys/crts/dsi_arm9.specs
ARCH := -mthumb -mcpu=arm946e-s+nofp
INC := -I$(BLOCKSDS)/libs/libnds/include -I$(BLOCKSDS)/libs/dswifi/include -I$(BLOCKSDS)/libs/libnds/include
CFLAGS := $(ARCH) -specs=$(SPECS) -std=gnu11 -O2 -g -Wall -Wno-unused-parameter -ffunction-sections -fdata-sections -DARM9 $(INC) $(EXTRA_CFLAGS)
LDFLAGS := $(ARCH) -specs=$(SPECS) -g -Wl,--gc-sections -L$(BLOCKSDS)/libs/dswifi/lib -L$(BLOCKSDS)/libs/libnds/lib $(EXTRA_LDFLAGS)
LIBS := -Wl,--start-group $(EXTRA_LIBS) -ldswifi9 -lnds9 -lc -Wl,--end-group
SRC := main.c tvcard.c screen.c gfx.c anim.c boot.c sfx.c swav.c plc.c romdata.c view.c cc.c arib.c si.c nftr.c stations.c chlist.c $(WEB_SRC) read_card.c encryption.c tonccpy.itcm.c
# The web remote is opt-in: make EXTRA_CFLAGS=-DDSTV_WEB WEB_SRC="web.c webapi.c"
WEB_SRC ?=
OBJ := $(SRC:%.c=build/%.o)
# key1.h is not in the repository. scripts/fetch-key1.sh creates it.
key1.h:
	@echo "key1.h is missing. Run ./scripts/fetch-key1.sh from the repository root first (see README, 'Building')." >&2
	@exit 1
build/encryption.o: key1.h
build/%.o: %.c $(wildcard *.h)
	@mkdir -p build
	arm-none-eabi-gcc $(CFLAGS) -c $< -o $@
build/dstv.nds: $(OBJ)
	arm-none-eabi-gcc $(LDFLAGS) $(OBJ) $(LIBS) -o build/dstv.elf
	$(BLOCKSDS)/tools/ndstool/ndstool -c $@ -7 $(BLOCKSDS)/sys/arm7/main_core/arm7_dswifi.elf -9 build/dstv.elf -b icon.bmp "DS TV;one-seg viewer;for DS TV card" >/dev/null
	@echo built $@

clean:
	$(RM) build/*.o build/*.elf build/*.nds
.PHONY: clean
