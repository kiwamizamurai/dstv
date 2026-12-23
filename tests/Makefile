# Host-side unit tests for the hardware-independent modules. Run: make -C tests
CC ?= cc
CFLAGS ?= -std=c11 -Wall -Wextra -Werror -g -fsanitize=address,undefined -fno-sanitize-recover=undefined
SRC := ../src
TESTS := arib si chlist text cc anim swav gfx webapi plc

all: $(TESTS:%=run_%)
run_arib: test_arib; ./$<
run_si: test_si; ./$<
run_chlist: test_chlist; ./$<
run_text: test_text; ./$<
run_cc: test_cc; ./$<
run_anim: test_anim; ./$<
run_swav: test_swav; ./$<
run_gfx: test_gfx; ./$<
run_webapi: test_webapi; ./$<
run_plc: test_plc; ./$<
test_arib: test_arib.c $(SRC)/arib.c; $(CC) $(CFLAGS) $^ -o $@
test_si: test_si.c $(SRC)/si.c $(SRC)/arib.c; $(CC) $(CFLAGS) $^ -o $@
test_chlist: test_chlist.c $(SRC)/chlist.c; $(CC) $(CFLAGS) $^ -o $@
test_text: test_text.c $(SRC)/nftr.c $(SRC)/stations.c; $(CC) $(CFLAGS) $^ -o $@
test_cc: test_cc.c $(SRC)/cc.c; $(CC) $(CFLAGS) $^ -o $@
test_anim: test_anim.c $(SRC)/anim.c; $(CC) $(CFLAGS) $^ -o $@
test_swav: test_swav.c $(SRC)/swav.c; $(CC) $(CFLAGS) $^ -o $@
test_gfx: test_gfx.c $(SRC)/gfx.c $(SRC)/anim.c; $(CC) $(CFLAGS) $^ -o $@
test_plc: test_plc.c $(SRC)/plc.c; $(CC) $(CFLAGS) $^ -o $@ -lm
test_webapi: test_webapi.c $(SRC)/webapi.c $(SRC)/chlist.c $(SRC)/cc.c; $(CC) $(CFLAGS) $^ -o $@
clean:; $(RM) test_arib test_si test_chlist test_text test_cc test_anim test_swav test_gfx test_webapi test_plc
.PHONY: all clean run_arib run_si run_chlist run_text run_cc run_anim run_swav run_gfx run_webapi run_plc
