# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Host tests; run ./prepare.sh first. The QNX build is build-qnx.sh.
CXX ?= g++
FLAGS = -std=gnu++0x -O1 -g -Wall -Ibuild/src/src -I../milestone-7/src
UP = build/src

check: test-ours test-daemon test-link test-car test-upstream

build/test_our_hud: tests/test_our_hud.cpp src/our_hud.hpp $(UP)/src/cp_rgi_state.hpp
	cp src/our_hud.hpp $(UP)/src/
	$(CXX) $(FLAGS) $< $(UP)/hook/cp_bridge.cpp -lpthread -o $@
test-ours: build/test_our_hud
	@mkdir -p build/preview
	build/test_our_hud build/preview

build/test_daemon: tests/test_daemon.cpp src/our_hud.hpp $(UP)/src/hg_daemon.cpp
	cp src/our_hud.hpp $(UP)/src/
	$(CXX) $(FLAGS) $< $(UP)/hook/kombi/kombi_client.cpp -lpthread -ldl -o $@
test-daemon: build/test_daemon
	build/test_daemon

LINK_FLAGS = -std=gnu99 -O1 -g -w -fno-builtin -include src/link_compat.h -Ddlopen=h_dlopen -Ddlsym=h_dlsym
REJECTED = -DCP_REJECTED='"build/ident_rejected"'
build/test_link: tests/test_link.cpp src/link_compat.h build/link/src/rghook.c $(UP)/hook/cp_hook.c $(UP)/hook/cp_bridge.cpp
	$(CC) $(LINK_FLAGS) $(REJECTED) -c build/link/src/rghook.c -o build/rghook.o
	$(CC) -std=gnu99 -O1 -g -Wall -Wno-unused -D_GNU_SOURCE -DCP_LINK_HOOK -c $(UP)/hook/cp_hook.c -o build/cp_hook.o
	$(CXX) $(FLAGS) $(REJECTED) $< build/rghook.o build/cp_hook.o $(UP)/hook/cp_bridge.cpp -lpthread -ldl -o $@
test-link: build/test_link
	NBT_CARPLAY_HUD=1 NBT_CARPLAY_LOG=build/link.log build/test_link iap2_wifi

test-car:
	sh tests/test_car.sh

test-upstream:
	$(MAKE) -C $(UP) test

.PHONY: check test-ours test-daemon test-link test-car test-upstream
