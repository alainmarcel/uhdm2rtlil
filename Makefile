# Top-level Makefile for uhdm2rtlil
.PHONY: all debug test test-read-sv test-all test-cores test-cva6 test-yosys frontends test-matrix clean plugin install help checkout checkout-dev require-tests

# Use bash as the default shell
SHELL := /usr/bin/env bash

ifeq ($(CPU_CORES),)
	CPU_CORES := $(shell nproc)
	ifeq ($(CPU_CORES),)
		CPU_CORES := $(shell sysctl -n hw.physicalcpu)
	endif
	ifeq ($(CPU_CORES),)
		CPU_CORES := 2  # Good minimum assumption
	endif
endif

# Default target
all: build
	@echo "Building uhdm2rtlil in Release mode..."
	@cd build && make -j$(CPU_CORES)

# Checkout modes (see docs/getting_started.md).
#   checkout      the user checkout: this repository without its test/
#                 directory (all but the one file the build installs,
#                 test/techmap_signed_shift.v, and the three example designs
#                 the README synthesizes), every submodule as a partial
#                 clone, and Surelog without its regression tests (tests/
#                 and third_party/tests/, most of its tree).  Enough to
#                 build, install and use the plugin.
#   checkout-dev  everything, as `git clone --recursive` gives: needed by
#                 every test target, test/VHDL/run_vhdl_tests.py, the
#                 checkrtl_cores black_parrot list and the sweeps.  The CI
#                 uses developer checkouts.
# Both run from a `git clone --sparse`, which checks out only the top-level
# files (this Makefile among them).  Surelog is cloned by hand (partial, no
# checkout), made sparse, then absorbed as the submodule, so its tests are
# never downloaded; a later `git submodule update` keeps honoring its
# sparse patterns.  `sparse-checkout set --no-cone` needs git 2.35, and
# `--filter` on `submodule update` 2.36 (older git clones in full).
SURELOG_DIR := third_party/Surelog
SURELOG_NO_TESTS := '/*' '!/tests/' '!/third_party/tests/'
NO_TESTS := '/*' '!/test/' '/test/techmap_signed_shift.v' \
	'/test/simple_counter/' '/test/vhdl_counter/' '/test/vhdl_mixed/'
SUBMODULES_UPDATE = git submodule update --init --recursive --filter=blob:none 2>/dev/null \
	|| git submodule update --init --recursive

checkout:
	@set -e; \
	git sparse-checkout set --no-cone $(NO_TESTS) 2>/dev/null \
	  || { git sparse-checkout init && git sparse-checkout set $(NO_TESTS); }; \
	if [ ! -e $(SURELOG_DIR)/.git ]; then \
	  url=$$(git config -f .gitmodules submodule.$(SURELOG_DIR).url); \
	  git clone --filter=blob:none --no-checkout "$$url" $(SURELOG_DIR); \
	  git submodule absorbgitdirs $(SURELOG_DIR); \
	fi; \
	git submodule init $(SURELOG_DIR); \
	git -C $(SURELOG_DIR) sparse-checkout set --no-cone $(SURELOG_NO_TESTS) 2>/dev/null \
	  || { git -C $(SURELOG_DIR) sparse-checkout init \
	       && git -C $(SURELOG_DIR) sparse-checkout set $(SURELOG_NO_TESTS); }
	$(SUBMODULES_UPDATE)
	@# The blobless update's errors are hidden, and a partial failure can
	@# leave Surelog registered but never checked out (user-checkout CI,
	@# PR #2033): check for its sources and retry the plain update loudly.
	@# --force: when the pin IS the tip the --no-checkout clone fetched,
	@# Surelog's HEAD already equals the pin and a plain update checks out
	@# nothing, leaving the tree empty (PR #2042, pinned to Surelog master).
	@if [ ! -e $(SURELOG_DIR)/CMakeLists.txt ]; then \
	  echo "$(SURELOG_DIR) was not checked out; retrying" >&2; \
	  git submodule update --init --recursive --force $(SURELOG_DIR); \
	  test -e $(SURELOG_DIR)/CMakeLists.txt; \
	fi

checkout-dev:
	git sparse-checkout disable
	@if [ -e $(SURELOG_DIR)/.git ]; then git -C $(SURELOG_DIR) sparse-checkout disable; fi
	$(SUBMODULES_UPDATE)

# Every test target needs the developer checkout.
require-tests:
	@if [ ! -e test/run_all_tests.sh ]; then \
	  echo "The tests are not checked out: run 'make checkout-dev' (see docs/getting_started.md)." >&2; \
	  exit 1; \
	fi

# Debug build target
debug: build-debug
	@echo "Building uhdm2rtlil in Debug mode..."
	@cd build-debug && make -j$(CPU_CORES)

# Smoke test for the `read_sv` command (in-process Surelog compile, no .uhdm).
# Fast; run first in CI so a broken plugin entry point fails early.
test-read-sv: require-tests all
	@echo "Testing read_sv command..."
	@cd test && ./test_read_sv.sh

# Test target - runs our internal tests only
test: require-tests all test-read-sv
	@echo "Running tests..."
	@cd build && make test

# Test all target - runs internal tests + all Yosys tests + CVA6 equivalence.
# The CVA6 stage runs LAST because it is by far the slowest (146 modules, each
# its own Surelog elaboration plus a SAT miter).
test-all: require-tests all
	@echo "Running all tests (internal + Yosys + CVA6 equivalence)..."
	@echo "  note: the CVA6 stage runs last and is the slowest; --no-cva6 skips it"
	@cd test && ./run_all_tests.sh --all

# CVA6 per-module formal equivalence (read_uhdm vs the built-in read_slang).
# The CVA6 RTL is vendored under test/cva6_equiv/rtl (refresh it with
# test/cva6_equiv/vendor_cva6.sh <cva6-checkout>), so this needs no external
# checkout.  It is also run as part of `make test-all`.
test-cva6: require-tests all
	@echo "Running CVA6 per-module equivalence tests..."
	@cd test && ./run_all_tests.sh --cva6

# Test cores target - runs only the rp32 and Ibex core IP tests
test-cores: require-tests all
	@echo "Running core IP tests (rp32 + Ibex)..."
	@cd test && ./run_all_tests.sh --cores --no-cva6

# Test Yosys target - runs only Yosys tests
test-yosys: require-tests all preprocess-yosys-tests
	@echo "Running Yosys tests..."
	@cd test && ./run_all_tests.sh --yosys

# Build the external frontend(s) for the 4-frontend matrix.  Only sv2v is
# external now — slang (read_slang / sv-elab) is built into the yosys binary
# via YOSYS_ENABLE_SLANG=ON.  Requires Haskell Stack on PATH for sv2v.
frontends: require-tests all
	@echo "Building external frontends (sv2v)..."
	@cd test && ./build_frontends.sh

# Run the 4-frontend regression matrix over the internal tests.
test-matrix: require-tests all frontends
	@echo "Running 4-frontend regression matrix..."
	@cd test && python3 run_frontend_matrix.py

# XiangShan (香山) core.  The core is written in Chisel, so the sweep GENERATES
# its SystemVerilog with mill + firtool before reading it; the generation step
# lives in the manifest (test/ext_ip/xiangshan-core*.json) and is skipped once
# the RTL is there.  Both targets clone OpenXiangShan/XiangShan at the pinned
# commit under $EXT_IP_ROOT (default ~/ext) on first use.
#
# Needs a JDK (17+); mill is downloaded by the generate step if not on PATH.
xiangshan-core: require-tests all
	@echo "XiangShan MinimalConfig: generating RTL (first run only) and sweeping..."
	@cd test && python3 core_sweep.py xiangshan-core

# The COMPLETE Kunminghu core (CONFIG=DefaultConfig): the full out-of-order
# core with L2 and L3, ~1980 SystemVerilog files / 3.2 M lines / 2002 modules,
# every module swept with the parameterisation it has under XSTop (firtool
# emits one concrete module per file).  This is the nightly CI family
# (sweep-ext.yml, 16 shards): it fetches the generator's OUTPUT from the
# release asset xiangshan-rtl-e4566c29 instead of running the Chisel
# generator, and modules whose source closure exceeds the manifest's 16 MB cap
# (the 8 top-level blocks) are reported as skipped -- Surelog on XSTop needs
# ~36 GB.  Run it here the same way (no JDK needed).
xiangshan-core-full: require-tests all
	@echo "XiangShan DefaultConfig (complete Kunminghu core): fetching the generated RTL and sweeping every module..."
	@cd test && python3 core_sweep.py xiangshan-core-full

# Same core, but GENERATED locally (mill + firtool, ~40 GB JVM heap, ~45 min
# cold) and with the 42 hand-picked blocks of the original workstation
# manifest, top-level blocks included (they need ~36 GB of RAM for Surelog).
xiangshan-core-full-gen: require-tests all
	@echo "XiangShan DefaultConfig: generating RTL (needs ~40 GB JVM heap) and sweeping the hand-picked blocks..."
	@cd test && python3 core_sweep.py xiangshan-core-gen

# Preprocess Yosys test files to fix incompatible constructs
preprocess-yosys-tests: require-tests
	@echo "Preprocessing Yosys test files..."
	@cd test && ./preprocess_yosys_tests.sh

# Create release build directory and configure
build: | build/Makefile

build/Makefile:
	@echo "Configuring Release build..."
	@mkdir -p build
	@if [[ "$(CC)" == *"ccache"* ]]; then \
		cd build && cmake -DCMAKE_BUILD_TYPE=Release -DCPU_CORES=$(CPU_CORES) -DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER=g++ ..; \
	else \
		cd build && cmake -DCMAKE_BUILD_TYPE=Release -DCPU_CORES=$(CPU_CORES) -DCMAKE_C_COMPILER="$(CC)" -DCMAKE_CXX_COMPILER="$(CXX)" ..; \
	fi

# Create debug build directory and configure
build-debug: | build-debug/Makefile

build-debug/Makefile:
	@echo "Configuring Debug build..."
	@mkdir -p build-debug
	@if [[ "$(CC)" == *"ccache"* ]]; then \
		cd build-debug && cmake -DCMAKE_BUILD_TYPE=Debug -DCPU_CORES=$(CPU_CORES) -DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER=g++ ..; \
	else \
		cd build-debug && cmake -DCMAKE_BUILD_TYPE=Debug -DCPU_CORES=$(CPU_CORES) -DCMAKE_C_COMPILER="$(CC)" -DCMAKE_CXX_COMPILER="$(CXX)" ..; \
	fi

# Clean build artifacts.
#
# IMPORTANT: Yosys v0.67 builds out-of-tree under third_party/yosys/build/ (its
# own CMake build dir) and installs into out/.  Both survive `rm -rf build`, so
# a proper clean must remove the Yosys CMake build dir too — otherwise a stale
# build links against objects from a previous submodule pin and crashes at
# runtime (ABI mismatch, e.g. `std::out_of_range: Cell::getParam()`).
clean:
	@echo "Cleaning build artifacts (build dirs, out/, Yosys CMake build)..."
	rm -rf build build-debug out
	rm -rf third_party/yosys/build
	@echo "Clean complete. (Re-running 'make' will rebuild Yosys from scratch.)"

# Install target
install: all
	@echo "Installing uhdm2rtlil plugin..."
	cd build && make install

# Plugin target - build and show plugin location
plugin: all
	@echo "Plugin built at: $(shell pwd)/build/uhdm2rtlil.so"
	@echo "To use with Yosys: yosys -m $(shell pwd)/build/uhdm2rtlil.so"

# Help target
help:
	@echo "Available targets:"
	@echo "  all        - Build in Release mode (default)"
	@echo "  debug      - Build in Debug mode"
	@echo "  plugin     - Build and show plugin location"
	@echo "  test-read-sv - Smoke-test the read_sv command (in-process Surelog)"
	@echo "  test       - Run internal tests only (includes test-read-sv)"
	@echo "  test-all   - Run all tests (internal + Yosys + CVA6 equivalence)"
	@echo "  test-cva6  - Run the CVA6 per-module equivalence suite (vendored CVA6 RTL)"
	@echo "  test-yosys - Run Yosys tests only"
	@echo "  frontends  - Build sv2v for the 4-frontend matrix (slang is built into yosys)"
	@echo "  test-matrix - Run the 4-frontend regression matrix (internal tests)"
	@echo "  xiangshan-core      - Generate (Chisel) + sweep the XiangShan core, MinimalConfig"
	@echo "  xiangshan-core-full - the COMPLETE Kunminghu core (DefaultConfig), every module,"
	@echo "                        from the published generated RTL (the nightly CI family)"
	@echo "  xiangshan-core-full-gen - ... generated locally instead (~40 GB JVM heap),"
	@echo "                        hand-picked blocks incl. XSTop (~36 GB RAM for Surelog)"
	@echo "  clean      - Remove ALL build artifacts (build dirs, out/, in-tree Yosys/abc objects)"
	@echo "  install    - Install the plugin"
	@echo "  checkout   - Initialize submodules for a user (Surelog without its tests)"
	@echo "  checkout-dev - Initialize every submodule in full (developers, CI)"
	@echo "  help       - Show this help message"
