# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Host tests; run ./prepare.sh first. The QNX build is build-qnx.sh.
CXX ?= g++
FLAGS = -std=gnu++0x -O1 -g -Wall -Ibuild/src/src -I../milestone-7/src
UP = build/src

check: test-ours test-daemon test-upstream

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

test-upstream:
	$(MAKE) -C $(UP) test

.PHONY: check test-ours test-daemon test-upstream
