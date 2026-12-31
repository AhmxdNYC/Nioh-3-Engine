cmake_minimum_required(VERSION 3.21)
project(Nioh3EngineFix LANGUAGES C CXX RC ASM_MASM)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Nioh3EngineFix is x64 only")
endif()

# patches_gen.h is generated from patches.json (single source of truth); regenerate when Python is available
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
    add_custom_command(
        OUTPUT ${CMAKE_CURRENT_SOURCE_DIR}/src/patches_gen.h
        COMMAND Python3::Interpreter -I ${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_header.py
        DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/patches.json ${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_header.py
        COMMENT "Generating patches_gen.h from patches.json")
endif()

add_library(Nioh3EngineFix SHARED src/dllmain.cpp ../perf/kicklimit.cpp ../perf/gridfast.cpp src/bootwait.cpp src/ef_start.cpp src/ef_rowvalues.cpp src/ef_game.cpp src/ef_early.cpp src/ef_guards.cpp src/ef_notices.cpp src/ef_fewcores.cpp src/ef_install.cpp src/ef_patch.cpp src/ef_config.cpp src/ef_context.cpp src/ef_stats.cpp src/ef_live.cpp ../perf/wcmem.cpp ../perf/dxbinstall.cpp ../perf/sprtiming.cpp ../perf/samelookinstall.cpp ../crash_guards/resetlog.cpp src/ef_features.cpp ../perf/vrr.cpp ../perf/framewaits.cpp ../perf/fgopts.cpp ../perf/jobwakes.cpp ../perf/kidswaits.cpp ../perf/presentwaits.cpp ../perf/loaderwaits.cpp ../perf/cpucaves.cpp ../perf/padslots.cpp ../perf/objopt.cpp ../perf/stagewait.cpp ../perf/clothsolve.cpp ../perf/replaycuts.cpp ../perf/replaycuts.asm ../perf/latency.cpp ../perf/haptics.cpp ../perf/pso_client.cpp ../perf/pso_ptcl.cpp ../perf/mpcfile.cpp ../perf/mirrorhooks.cpp src/diag_feed.cpp src/ef_present.cpp src/patcher.cpp src/ef_runtime.cpp src/ef_rows_cpu.cpp src/ef_rows_fg.cpp src/ef_rows_stats.cpp src/ef_rows_exp.cpp src/ef_rows_gpu.cpp src/ef_rows_vrs.cpp src/ef_rows.cpp src/ef_rows_game.cpp ../perf/gpuopt.cpp ../perf/gpuclass.cpp ../perf/vrs_ceiling.cpp ../perf/gimerge.cpp ../perf/skipfx.cpp ../perf/skipfx_ini.cpp ../perf/fgstamp.cpp ../perf/upmirror.cpp ../perf/tilestats.cpp ../perf/vrs_capture.cpp ../perf/psojournal.cpp ../perf/psojournal_ser.cpp ../perf/psojournal_file.cpp ../perf/psojournal_pl.cpp ../perf/psojournal_prewarm.cpp ../perf/psojournal_bootlist.cpp ../shared/nioh3_version.rc ../common/reports_client.cpp src/gamerva.cpp ../loading/ptstart.cpp ../loading/loadonly.cpp ../input/hidpoll.cpp ../perf/drawprep.cpp ../perf/drawprep.asm ../perf/meshflags.cpp ../perf/pmode.asm ../perf/asyncslots.cpp ../perf/asyncslots.asm ../perf/psomemo.cpp ../perf/cbvupload.cpp ../perf/cbvstage.cpp ../perf/samelook.cpp ../perf/samelook.asm ../perf/extraperf.cpp ../perf/extraperf.asm ../perf/extraperf_install.cpp ../input/unfocused.cpp src/max_latency.cpp src/ef_status.cpp ../loading/bootnotice.cpp src/ef_fgstate.cpp src/ef_gameopt.cpp src/ef_rows_catalog.cpp ../perf/gpuopt_barriers.cpp ../perf/gpuopt_trace.cpp ../perf/gpuopt_status.cpp ../perf/mpcskip.asm src/wkgate.asm src/caves.asm ../perf/gpuopt_thunks.asm src/patches_gen.h)
set_target_properties(Nioh3EngineFix PROPERTIES
    SUFFIX ".asi"
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    C_STANDARD 11
    MSVC_RUNTIME_LIBRARY "MultiThreaded")          # static CRT (/MT): no VC++ redistributable needed
target_compile_definitions(Nioh3EngineFix PRIVATE UNICODE _UNICODE NDEBUG)
target_compile_options(Nioh3EngineFix PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/O2 /GS /Gy /Gw /EHsc /W4 /permissive->)
target_compile_options(Nioh3EngineFix PRIVATE $<$<COMPILE_LANGUAGE:C>:/O2 /GS /Gy /Gw /W3>)
target_link_options(Nioh3EngineFix PRIVATE /OPT:REF /OPT:ICF /DEBUG:FULL)
target_link_libraries(Nioh3EngineFix PRIVATE kernel32 user32 bcrypt psapi shell32 winhttp version)
