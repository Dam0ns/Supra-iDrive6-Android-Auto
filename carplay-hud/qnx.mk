# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Runs inside the QNX SDP 6.5 image, started by build-qnx.sh. The three programs belong together: they share the
# state file's layout (src/hg_ipc.h, version 2), so never mix them with the ones of an ftojke release.
UP  = carplay-hud/build/src
OUT = carplay-hud/build/qnx
ARCH = -O2 -Wall -D_QNX_SOURCE -march=armv7-a -mfpu=vfpv3 -mfloat-abi=softfp
CXX = qcc -Vgcc_ntoarmv7le_cpp $(ARCH) -Wc,-std=gnu++0x -fno-rtti
CC  = qcc -Vgcc_ntoarmv7le $(ARCH) -Wc,-std=gnu99
INC = -I$(UP)/src -Imilestone-7/src

HOOK_C   = cp_hook
HOOK_CXX = cp_bridge cp_kombi kombi/kombi_client
HOOK_O   = $(patsubst %,$(OUT)/o/%.o,$(HOOK_C) $(HOOK_CXX) rghook)

all: $(OUT)/cphud-hg $(OUT)/cphud-waze $(OUT)/libnbt_carplay_hud_real.so

$(OUT)/cphud-hg: $(UP)/src/hg_daemon.cpp $(UP)/src/our_hud.hpp $(UP)/hook/kombi/kombi_client.cpp
	mkdir -p $(OUT)
	$(CXX) $(INC) $(UP)/src/hg_daemon.cpp $(UP)/hook/kombi/kombi_client.cpp -lsocket -lm -lang-c++ -o $@
$(OUT)/cphud-waze: $(UP)/src/waze_daemon.cpp
	mkdir -p $(OUT)
	$(CXX) $(INC) $< -lm -lang-c++ -o $@

$(patsubst %,$(OUT)/o/%.o,$(HOOK_C)): $(OUT)/o/%.o: $(UP)/hook/%.c
	mkdir -p $(@D)
	$(CC) -fPIC -DCP_LINK_HOOK -c $< -o $@
$(OUT)/o/rghook.o: carplay-hud/build/link/src/rghook.c carplay-hud/src/link_compat.h
	mkdir -p $(@D)
	$(CC) -fPIC -w -fno-builtin -Wc,-include,carplay-hud/src/link_compat.h -c $< -o $@
$(patsubst %,$(OUT)/o/%.o,$(HOOK_CXX)): $(OUT)/o/%.o: $(UP)/hook/%.cpp
	mkdir -p $(@D)
	$(CXX) -fPIC -DCP_KOMBI_REAL -c $< -o $@
$(OUT)/libnbt_carplay_hud_real.so: $(HOOK_O)
	$(CXX) -shared -Wl,-Bsymbolic $(HOOK_O) -lsocket -lang-c++ -o $@

.PHONY: all
