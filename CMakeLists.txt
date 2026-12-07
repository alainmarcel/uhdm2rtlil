cmake_minimum_required(VERSION 3.20 FATAL_ERROR)

project(uhdm2rtlil VERSION 0.71.2)

# Set C++ standard.  Keep the TREE at C++17: third_party/Surelog (and its
# bundled antlr4) is added below via add_subdirectory and does NOT build under
# C++20 here — antlr4's toolchain rejects `-std=c++20`.  Yosys v0.66 itself
# requires C++20, but only OUR plugin includes Yosys headers, so C++20 is
# scoped to the `uhdm2rtlil` target (see set_target_properties below); the
# extract_clocks_resets plugin is built via `yosys-config --build`, which
# supplies Yosys's own C++20 flags.
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

set(INSTALL_DIR ${PROJECT_SOURCE_DIR}/out/current)

# Detect build type, fallback to release
if(NOT CMAKE_BUILD_TYPE)
  message(WARNING "Build type not set, falling back to Release mode.
 To specify build type use:
 -DCMAKE_BUILD_TYPE=<mode> where <mode> is Debug or Release.")
  set(CMAKE_BUILD_TYPE "Release" CACHE STRING "Choose the type of build, options are: Debug Release." FORCE)
endif()

# Optimization level of the three Yosys plugins this project builds:
# uhdm2rtlil.so (the reader), checkrtl.so and extract_clocks_resets.so.
#
# The reader is a CMake target and takes the level of the build type
# (Release: -O3).  The other two are built by `yosys-config --build`, which
# passes NO optimization level, so without a flag they are compiled at -O0:
# checkrtl ran several times slower that way.  They get -O2 (Debug: -O0 -g).
#
# Not set by default.  To override the level of all three, for example
#   cmake -DUHDM2RTLIL_PLUGIN_OPT_FLAGS="-O1 -g" ..
set(UHDM2RTLIL_PLUGIN_OPT_FLAGS "" CACHE STRING
    "Optimization flags of the Yosys plugins (reader, checkrtl, extract_clocks_resets); empty: by build type")
if(UHDM2RTLIL_PLUGIN_OPT_FLAGS)
  separate_arguments(PLUGIN_OPT_FLAGS UNIX_COMMAND "${UHDM2RTLIL_PLUGIN_OPT_FLAGS}")
  set(READER_OPT_FLAGS ${PLUGIN_OPT_FLAGS})
elseif(CMAKE_BUILD_TYPE STREQUAL "Debug")
  set(PLUGIN_OPT_FLAGS -O0 -g)
  set(READER_OPT_FLAGS "")
else()
  set(PLUGIN_OPT_FLAGS -O2)
  set(READER_OPT_FLAGS "")
endif()
message(STATUS "Plugin optimization: checkrtl / extract_clocks_resets '${PLUGIN_OPT_FLAGS}', reader '${READER_OPT_FLAGS}' after the ${CMAKE_BUILD_TYPE} flags")

# Build Surelog using CMake
# Surelog links tcmalloc when the system has it (SURELOG_WITH_TCMALLOC
# defaults ON), and the uhdm2rtlil plugin inherits that link from the
# surelog::surelog target -- while the yosys binary that dlopen()s the plugin
# uses glibc malloc.  Two allocators in one process: memory glibc handed out
# before the plugin loaded is later freed through tcmalloc's interposed free
# ("tcmalloc.cc:333] Attempt to free invalid pointer", nondeterministic --
# 4 to 6 co-sim rows per regression died in the netlist-generation yosys run
# under Yosys 0.69).  valgrind shows tcmalloc's own MallocExtension::Initialize
# freeing a glibc block at dlopen time.  Keep the whole build on one allocator.
set(SURELOG_WITH_TCMALLOC OFF CACHE BOOL "uhdm2rtlil: one allocator in the yosys process" FORCE)
# Surelog's CMakeLists links tcmalloc whenever the TCMALLOC_LIBRARY cache
# entry is set (the option only gates the find_library), so a build tree that
# was ever configured with the option ON keeps linking it: clear the entry too.
set(TCMALLOC_LIBRARY "TCMALLOC_LIBRARY-NOTFOUND" CACHE FILEPATH "uhdm2rtlil: tcmalloc deliberately not linked" FORCE)
add_subdirectory(third_party/Surelog)

# Custom target to build Yosys using its Makefile

if(UHDM2RTLIL_USE_HOST_YOSYS)
  message("Using HOST YOSYS")
  find_package(yosys)
  get_target_property(YOSYS_INCLUDE_DIR yosys::yosys
                      INTERFACE_INCLUDE_DIRECTORIES)
else()
  if(DEFINED YOSYS_CONFIG AND NOT YOSYS_CONFIG STREQUAL "")
    # Use the Yosys custom location given
    set(YOSYS_INCLUDE_DIR ${YOSYS_PATH})
    message("Using YOSYS from ${YOSYS_PATH}")
  else()
    message("Using Vendored YOSYS")
    set(VENDORED_YOSYS 1)
    set(Yosys_BuildTests
        OFF
        CACHE INTERNAL "")
    set(YOSYS_INCLUDE_DIR ${PROJECT_SOURCE_DIR}/third_party/yosys)
    # yosys-config is installed into the prefix by the CMake build/install.
    set(YOSYS_CONFIG ${INSTALL_DIR}/bin/yosys-config)
    set(YOSYS_SRC_DIR ${PROJECT_SOURCE_DIR}/third_party/yosys)
    set(YOSYS_BUILD_DIR ${YOSYS_SRC_DIR}/build)
    include(ProcessorCount)
    ProcessorCount(YOSYS_NPROC)
    if(YOSYS_NPROC EQUAL 0)
      set(YOSYS_NPROC 4)
    endif()
    # Build Vendored Yosys if not provided by upper cmake.
    #
    # Yosys v0.67 is CMake-only — the old top-level Makefile we used to invoke
    # (`make CONFIG=gcc PREFIX=… install`) was removed.  v0.67 also vendors the
    # sv-elab SystemVerilog frontend under frontends/slang; building it in
    # (YOSYS_ENABLE_SLANG=ON) makes `read_slang` part of the yosys binary so the
    # 4-frontend matrix's slang column uses the integrated frontend instead of a
    # standalone povik/yosys-slang plugin.  Slang compiles the bundled
    # MikePopoloski/slang library, which needs CMake >= 3.28 and gcc >= 11 — turn
    # it OFF (-DUHDM2RTLIL_ENABLE_SLANG=OFF) on hosts with an older toolchain.
    option(UHDM2RTLIL_ENABLE_SLANG
           "Build the sv-elab (read_slang) frontend into the vendored Yosys" ON)
    # Forward the toolchain THIS project was configured with to the nested Yosys
    # build.  Critically, when the top build uses ccache it configures a plain
    # CMAKE_CXX_COMPILER=g++ plus CMAKE_CXX_COMPILER_LAUNCHER=ccache; passing
    # those through (instead of letting yosys's cmake pick up a `CXX="ccache g++"`
    # from the environment) keeps the compiler yosys-config embeds CLEAN — a bare
    # `g++`, not `ccache g++`.  Otherwise `yosys-config --build` (used for the
    # extract_clocks_resets plugin) invokes `ccache g++ …` such that a compiler
    # flag is parsed by ccache itself → "ccache: invalid option -- 't'".
    set(YOSYS_TOOLCHAIN_ARGS "")
    foreach(v CMAKE_C_COMPILER CMAKE_CXX_COMPILER
              CMAKE_C_COMPILER_LAUNCHER CMAKE_CXX_COMPILER_LAUNCHER)
      if(${v})
        list(APPEND YOSYS_TOOLCHAIN_ARGS -D${v}=${${v}})
      endif()
    endforeach()
    file(GLOB SLANG_PATCHES ${PROJECT_SOURCE_DIR}/patches/slang/*.patch)
    add_custom_target(yosys DEPENDS ${INSTALL_DIR}/bin/yosys)
    add_custom_command(
      OUTPUT ${INSTALL_DIR}/bin/yosys
      COMMAND ${CMAKE_COMMAND} -E echo "Compiling Yosys v0.71 via CMake, slang=${UHDM2RTLIL_ENABLE_SLANG}"
      # Local fixes to the vendored slang not yet in a release (patches/slang/,
      # each file says why and when to drop it).  Idempotent, so a re-run on an
      # already patched tree is a no-op.
      COMMAND ${CMAKE_COMMAND} -DPATCH_DIR=${PROJECT_SOURCE_DIR}/patches/slang
              -DTARGET_DIR=${YOSYS_SRC_DIR}/libs/slang
              -P ${PROJECT_SOURCE_DIR}/cmake/apply_patches.cmake
      COMMAND ${CMAKE_COMMAND} -B ${YOSYS_BUILD_DIR} -S ${YOSYS_SRC_DIR}
              -DCMAKE_BUILD_TYPE=Release
              -DCMAKE_INSTALL_PREFIX=${INSTALL_DIR}
              -DYOSYS_ENABLE_SLANG=${UHDM2RTLIL_ENABLE_SLANG}
              ${YOSYS_TOOLCHAIN_ARGS}
      COMMAND ${CMAKE_COMMAND} --build ${YOSYS_BUILD_DIR} --parallel ${YOSYS_NPROC}
      COMMAND ${CMAKE_COMMAND} --install ${YOSYS_BUILD_DIR}
      WORKING_DIRECTORY "${YOSYS_SRC_DIR}"
      DEPENDS ${YOSYS_SRC_DIR}/kernel/yosys.cc ${SLANG_PATCHES})
  endif()
endif()

# The co-sim scripts lower $shift/$shiftx cells with a SIGNED amount before
# write_verilog (Verilator #8657) through test/techmap_signed_shift.v, a narrow
# lowering they reference as `+/techmap_signed_shift.v` -- Yosys's share
# directory.  Ship the file there with every build/install.
add_custom_command(
  OUTPUT ${INSTALL_DIR}/share/yosys/techmap_signed_shift.v
  COMMAND ${CMAKE_COMMAND} -E make_directory ${INSTALL_DIR}/share/yosys
  COMMAND ${CMAKE_COMMAND} -E copy ${PROJECT_SOURCE_DIR}/test/techmap_signed_shift.v
          ${INSTALL_DIR}/share/yosys/techmap_signed_shift.v
  DEPENDS ${PROJECT_SOURCE_DIR}/test/techmap_signed_shift.v)
add_custom_target(techmap_signed_shift ALL
  DEPENDS ${INSTALL_DIR}/share/yosys/techmap_signed_shift.v)


# Build our main frontend
set(UHDM_FRONTEND_SOURCES
    src/frontends/uhdm/uhdm2rtlil.cpp
    src/frontends/uhdm/module.cpp
    src/frontends/uhdm/expression.cpp
    src/frontends/uhdm/functions.cpp
    src/frontends/uhdm/process.cpp
    src/frontends/uhdm/process_helper.cpp
    src/frontends/uhdm/clocking.cpp
    src/frontends/uhdm/memory.cpp
    src/frontends/uhdm/memory_analysis.cpp
    src/frontends/uhdm/ref_module.cpp
    src/frontends/uhdm/primitives.cpp
    src/frontends/uhdm/package.cpp
    src/frontends/uhdm/interface.cpp
    src/frontends/uhdm/interpreter.cpp
    src/frontends/uhdm/tagged.cpp
    src/frontends/uhdm/assoc_eval.cpp
)

# Build as a shared library (Yosys plugin)
add_library(uhdm2rtlil SHARED ${UHDM_FRONTEND_SOURCES})

# Add dependency on both components
add_dependencies(uhdm2rtlil surelog yosys)

# Link against Surelog library only
target_link_libraries(uhdm2rtlil surelog)

# Include directories.
#
# Use the INSTALLED Yosys headers (out/current/share/yosys/include), not the
# source tree: v0.67's CMake build generates kernel/yosys_config.h (included by
# kernel/yosys_common.h) into its build dir, and `cmake --install` lays the full
# header set — generated + static — under share/yosys/include with the usual
# kernel/ … prefixes.  The source tree alone is missing yosys_config.h.  The
# `yosys` target (an add_dependencies below) installs these before this compiles.
target_include_directories(uhdm2rtlil PRIVATE
    src/frontends/uhdm
    third_party/Surelog/include
    ${INSTALL_DIR}/share/yosys/include
)

# An explicit override comes after the build type's flags, so it wins.
if(READER_OPT_FLAGS)
  target_compile_options(uhdm2rtlil PRIVATE ${READER_OPT_FLAGS})
endif()

# Add compiler warning flags - treat all warnings as errors
target_compile_options(uhdm2rtlil PRIVATE
    -Wall
    -Werror               # Treat all warnings as errors
    -Wno-unused-parameter # Yosys headers have many unused parameters
    -Wno-sign-compare     # Common in Yosys code
    -Wno-array-bounds     # False positive in Yosys io.h header
    # GCC 15 (Ubuntu 25.10) emits false-positive -Wmaybe-uninitialized inside
    # the inlined std::vector move-constructor of RTLIL::SigChunk/SigSpec (e.g.
    # `RTLIL::SigSig(RTLIL::SigSpec(), RTLIL::SigSpec())` in functions.cpp); the
    # code is correct, the warning is a known compiler analysis artefact, so
    # don't let -Werror reject it.  (issue #335)
    -Wno-maybe-uninitialized
)

# Add required Yosys defines.
#
# Only `_YOSYS_` here.  v0.67's generated kernel/yosys_config.h (pulled in via
# kernel/yosys.h) now defines the YOSYS_ENABLE_* feature macros itself — valueless
# `#define YOSYS_ENABLE_PLUGINS` etc. reflecting how the yosys binary was actually
# built — so defining them again here as `=1` triggers -Werror macro-redefinition.
# Matches what `yosys-config --cxxflags` passes for an external plugin.
target_compile_definitions(uhdm2rtlil PRIVATE
    _YOSYS_
)

# Set plugin properties
set_target_properties(uhdm2rtlil PROPERTIES
    PREFIX ""
    SUFFIX ".so"
    # Yosys v0.67 headers hard-require C++20; scope it to this target only so
    # the C++17 Surelog/antlr4 subtree keeps building.
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
)

# Link additional system libraries needed for the plugin
target_link_libraries(uhdm2rtlil dl pthread)

# Installation
install(TARGETS uhdm2rtlil DESTINATION ${INSTALL_DIR}/share/yosys/plugins)

# Auxiliary Yosys plugin: extract_clocks_resets.  Used by
# test/test_sim_equivalence.py to drive a Verilator co-simulation
# testbench against the synthesized netlist.  Built via `yosys-config
# --build` so we don't have to replicate the Yosys include / link
# flags here.
set(EXTRACT_CR_SRC
    ${CMAKE_CURRENT_SOURCE_DIR}/src/plugins/extract_clocks_resets/extract_clocks_resets.cc)
set(EXTRACT_CR_SO ${CMAKE_CURRENT_BINARY_DIR}/extract_clocks_resets.so)
# v0.67 is CMake-only and no longer generates an in-tree yosys-config; it is
# installed into the prefix by the yosys build/install.  Use the installed one
# (it knows where its own include/lib live).  The `yosys` dependency below
# guarantees the install has run before this command.
set(YOSYS_CONFIG ${INSTALL_DIR}/bin/yosys-config)
# DEPEND ON THE INSTALLED YOSYS BINARY, not just the `yosys` target: a target
# that is already built does not retrigger this command, so a YOSYS VERSION
# BUMP left the .so untouched and it kept resolving against the old ABI.  That
# rotted silently for as long as the symbols happened to still match -- the
# 0.70 bump changed `LogManager::formatted_string`'s signature and every
# Verilator co-simulation then died with
#   yosys: symbol lookup error: build/extract_clocks_resets.so:
#          undefined symbol: ..LogManager16formatted_string..
# which the suite counted as 1112 NEW sim-equiv warnings (one per test that
# runs a co-sim) with no other symptom.  A plugin dlopened into yosys must be
# rebuilt whenever the yosys it loads into changes.
add_custom_command(
    OUTPUT ${EXTRACT_CR_SO}
    COMMAND ${YOSYS_CONFIG} --build ${EXTRACT_CR_SO} ${EXTRACT_CR_SRC} ${PLUGIN_OPT_FLAGS}
    DEPENDS ${EXTRACT_CR_SRC} yosys ${INSTALL_DIR}/bin/yosys
    COMMENT "Building extract_clocks_resets Yosys plugin"
)
add_custom_target(extract_clocks_resets ALL DEPENDS ${EXTRACT_CR_SO})

# Yosys plugin: checkrtl.  Structural checks on word-level RTLIL, run after
# `hierarchy` and before synthesis (src/plugins/checkrtl/README.md).  Built
# like extract_clocks_resets, and for the same reason it depends on the
# installed yosys binary: the .so must be rebuilt whenever yosys changes.
set(CHECKRTL_DIR ${CMAKE_CURRENT_SOURCE_DIR}/src/plugins/checkrtl)
set(CHECKRTL_SOURCES
    ${CHECKRTL_DIR}/checkrtl.cc
    ${CHECKRTL_DIR}/models.cc
    ${CHECKRTL_DIR}/constants.cc
    ${CHECKRTL_DIR}/sdc.cc
    ${CHECKRTL_DIR}/checks/sdc_check.cc
    ${CHECKRTL_DIR}/check.cc
    ${CHECKRTL_DIR}/conn_graph.cc
    ${CHECKRTL_DIR}/liveness.cc
    ${CHECKRTL_DIR}/comb_graph.cc
    ${CHECKRTL_DIR}/loops.cc
    ${CHECKRTL_DIR}/clock_domains.cc
    ${CHECKRTL_DIR}/checks/connectivity.cc
    ${CHECKRTL_DIR}/checks/comb_loop.cc
    ${CHECKRTL_DIR}/checks/multi_driver.cc
    ${CHECKRTL_DIR}/checks/design_rules.cc
    ${CHECKRTL_DIR}/checks/rstsync.cc
    ${CHECKRTL_DIR}/checks/latch.cc
    ${CHECKRTL_DIR}/checks/clock_rules.cc
    ${CHECKRTL_DIR}/checks/reconv.cc
    ${CHECKRTL_DIR}/checks/cdc_style.cc
    ${CHECKRTL_DIR}/checks/reset_rules.cc
    ${CHECKRTL_DIR}/checks/xsource.cc
    ${CHECKRTL_DIR}/checks/stuck.cc
    ${CHECKRTL_DIR}/checks/portwidth.cc
    ${CHECKRTL_DIR}/checks/tristate.cc
    ${CHECKRTL_DIR}/checks/depth.cc
    ${CHECKRTL_DIR}/checks/fsm.cc
    ${CHECKRTL_DIR}/checks/dead.cc
    ${CHECKRTL_DIR}/checks/casepragma.cc
    ${CHECKRTL_DIR}/checks/testability.cc
    ${CHECKRTL_DIR}/checks/dft.cc
    ${CHECKRTL_DIR}/checks/connspec.cc
    ${CHECKRTL_DIR}/checks/power.cc)
set(CHECKRTL_HEADERS
    ${CHECKRTL_DIR}/version_guard.h
    ${CHECKRTL_DIR}/check.h
    ${CHECKRTL_DIR}/conn_graph.h
    ${CHECKRTL_DIR}/liveness.h
    ${CHECKRTL_DIR}/comb_graph.h
    ${CHECKRTL_DIR}/clock_domains.h
    ${CHECKRTL_DIR}/clock_elab.h
    ${CHECKRTL_DIR}/loops.h)
set(CHECKRTL_SO ${CMAKE_CURRENT_BINARY_DIR}/checkrtl.so)
# The models of checkrtl_models are the files of models/.  They are found at
# run time, so adding one needs no rebuild: the build copies them next to the
# plugin and into the share directory of yosys, and embeds them in the plugin
# (models_builtin.inc) as the last place looked in.
# The plugin itself is copied to the plugin directory of yosys, so
# `yosys -m checkrtl` finds it without a path.
file(GLOB CHECKRTL_MODEL_FILES CONFIGURE_DEPENDS ${CHECKRTL_DIR}/models/*.sv)
set(CHECKRTL_MODELS_INC ${CMAKE_CURRENT_BINARY_DIR}/checkrtl_gen/models_builtin.inc)
set(CHECKRTL_MODELS_STAMP ${CMAKE_CURRENT_BINARY_DIR}/checkrtl_gen/models.stamp)
add_custom_command(
    OUTPUT ${CHECKRTL_MODELS_INC} ${CHECKRTL_MODELS_STAMP}
    COMMAND ${CMAKE_COMMAND} -DSRC=${CHECKRTL_DIR}/models -DOUT=${CHECKRTL_MODELS_INC}
            -P ${CHECKRTL_DIR}/models_embed.cmake
    COMMAND ${CMAKE_COMMAND} -E remove_directory ${CMAKE_CURRENT_BINARY_DIR}/checkrtl_models
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CHECKRTL_DIR}/models ${CMAKE_CURRENT_BINARY_DIR}/checkrtl_models
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CHECKRTL_DIR}/models ${INSTALL_DIR}/share/yosys/checkrtl_models
    COMMAND ${CMAKE_COMMAND} -E touch ${CHECKRTL_MODELS_STAMP}
    DEPENDS ${CHECKRTL_MODEL_FILES} ${CHECKRTL_DIR}/models_embed.cmake yosys
    COMMENT "Installing the checkrtl models"
)
# The version line of the yosys the plugin is built for: a command of the
# plugin refuses to run in another one (version_guard.h).
set(CHECKRTL_BUILT_FOR_INC ${CMAKE_CURRENT_BINARY_DIR}/checkrtl_gen/yosys_built_for.inc)
add_custom_command(
    OUTPUT ${CHECKRTL_BUILT_FOR_INC}
    COMMAND ${CMAKE_COMMAND} -DYOSYS=${INSTALL_DIR}/bin/yosys -DOUT=${CHECKRTL_BUILT_FOR_INC}
            -P ${CHECKRTL_DIR}/version_guard.cmake
    DEPENDS ${CHECKRTL_DIR}/version_guard.cmake yosys ${INSTALL_DIR}/bin/yosys
    COMMENT "Recording the yosys version for checkrtl"
)
# The optimization level: see UHDM2RTLIL_PLUGIN_OPT_FLAGS at the top.
add_custom_command(
    OUTPUT ${CHECKRTL_SO}
    COMMAND ${YOSYS_CONFIG} --build ${CHECKRTL_SO} ${CHECKRTL_SOURCES} -Wall -Werror ${PLUGIN_OPT_FLAGS}
            -I${CMAKE_CURRENT_BINARY_DIR}/checkrtl_gen
    COMMAND ${CMAKE_COMMAND} -E make_directory ${INSTALL_DIR}/share/yosys/plugins
    COMMAND ${CMAKE_COMMAND} -E copy ${CHECKRTL_SO} ${INSTALL_DIR}/share/yosys/plugins/checkrtl.so
    DEPENDS ${CHECKRTL_SOURCES} ${CHECKRTL_HEADERS} ${CHECKRTL_MODELS_INC} ${CHECKRTL_BUILT_FOR_INC}
            yosys ${INSTALL_DIR}/bin/yosys
    COMMENT "Building checkrtl Yosys plugin"
)
add_custom_target(checkrtl ALL DEPENDS ${CHECKRTL_SO} ${CHECKRTL_MODELS_STAMP})
add_custom_target(test-checkrtl
    COMMAND ${CHECKRTL_DIR}/tests/run_tests.sh ${INSTALL_DIR}/bin/yosys ${CHECKRTL_SO}
            $<TARGET_FILE:surelog-bin> $<TARGET_FILE:uhdm2rtlil>
    DEPENDS checkrtl uhdm2rtlil surelog-bin
    COMMENT "Running checkrtl tests")

# ---------------------------------------------------------------------------
# vcd-mcp: indexed VCD inspector for the co-sim internal-probe flow.
#
# `test/netlist_cosim.py --probe` dumps a VCD of the DUT subtree from every
# side; this reads them.  It mmaps the file, indexes it once per id into
# time-sorted arrays, and answers windowed queries with binary searches, with a
# --serve mode that keeps a parsed trace in RAM across queries -- a full-
# hierarchy trace of a large module is far too slow to re-parse per question.
#
# Plain C++17 with no Yosys or Surelog headers, so it is a normal
# add_executable and costs a couple of seconds; it lands next to the plugin in
# the build directory and `test/probe_diff.py` / `test/probe_signal.py` find it
# there (falling back to $PATH, then to a slower in-process Python parse).
add_executable(vcd-mcp ${CMAKE_CURRENT_SOURCE_DIR}/tools/vcd_mcp.cpp)
set_target_properties(vcd-mcp PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

# Add test target
add_custom_target(test
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/test/run_all_tests.sh
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/test
    COMMENT "Running all UHDM frontend tests"
    DEPENDS uhdm2rtlil
)
