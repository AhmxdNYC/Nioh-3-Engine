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

add_library(Nioh3EngineFix SHARED src/dllmain.cpp src/assetlog.cpp src/patcher.cpp ../overlay/osd.cpp ../overlay/hitchlog.cpp ../overlay/perfsnap.cpp ../crash_guards/dxgidiag.cpp src/menu.cpp ../perf/gpuopt.cpp ../perf/vrs_ceiling.cpp ../perf/gimerge.cpp ../perf/skipfx.cpp ../perf/skipfx_ini.cpp ../perf/livectl.cpp ../perf/gpuprof.cpp ../perf/fgstamp.cpp ../overlay/memstats.cpp ../perf/upmirror.cpp ../perf/tilestats.cpp ../loading/loadmem.cpp ../loading/loadstats.cpp ../loading/zinflate.cpp ../perf/fhlinger.cpp third_party/libdeflate/lib/deflate_decompress.c third_party/libdeflate/lib/zlib_decompress.c third_party/libdeflate/lib/adler32.c third_party/libdeflate/lib/utils.c third_party/libdeflate/lib/x86/cpu_features.c ../loading/fnprobe.cpp ../perf/ossprobe.cpp ../perf/ossprobe.asm ../input/padlat.cpp ../input/tour.cpp ../input/vpad.cpp ../perf/sp.cpp ../perf/psoswap.cpp ../perf/vrs_capture.cpp ../perf/psojournal.cpp ../perf/psojournal_ser.cpp ../perf/psojournal_file.cpp ../perf/psojournal_pl.cpp ../perf/psojournal_prewarm.cpp ../perf/psojournal_bootlist.cpp ../loading/autocont.cpp ../overlay/bootnotice.cpp ../crash_guards/crashreport.cpp ../crash_guards/crashblame.cpp ../shared/nioh3_version.rc ../perf/shaderfile.cpp ../perf/shaderfile.rc ../crash_guards/crashupload.cpp ../crash_guards/reportsend.cpp src/updatecheck.cpp src/gamerva.cpp ../loading/readprobe.cpp ../loading/readfix.cpp ../loading/readhook.cpp ../loading/bootio.cpp ../loading/ptstart.cpp ../loading/prefetch.cpp ../loading/loadonly.cpp ../input/hidpoll.cpp ../perf/drawprep.cpp ../perf/drawprep.asm ../perf/meshflags.cpp ../perf/jt.cpp ../perf/jt.asm ../perf/pmode.cpp ../perf/pmode.asm ../perf/asyncslots.cpp ../perf/asyncslots.asm ../perf/timerres.cpp ../perf/thrsched.cpp ../perf/thrsched_rtp.cpp ../perf/thrsched_flp.cpp ../perf/thrsched_fpw.cpp ../perf/psomemo.cpp ../overlay/bkstats.cpp ../perf/rnt.cpp ../perf/frameoverlap.cpp ../perf/replayprof.cpp ../perf/replayprof.asm ../perf/cbvupload.cpp ../perf/cbvstage.cpp ../perf/samelook.cpp ../perf/samelook.asm ../perf/extraperf.cpp ../perf/extraperf.asm ../perf/extraperf_install.cpp ../perf/mlprobe.cpp ../perf/mpccheck.cpp ../perf/mpcskip.asm src/wkgate.asm src/caves.asm ../perf/gpuopt_thunks.asm src/patches_gen.h)
set_target_properties(Nioh3EngineFix PROPERTIES
    SUFFIX ".asi"
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    C_STANDARD 11                                 # libdeflate (third_party, #108787)
    MSVC_RUNTIME_LIBRARY "MultiThreaded")          # static CRT (/MT): no VC++ redistributable needed
target_compile_definitions(Nioh3EngineFix PRIVATE UNICODE _UNICODE NDEBUG)
target_compile_options(Nioh3EngineFix PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/O2 /GS /Gy /Gw /EHsc /W4 /permissive->)
target_compile_options(Nioh3EngineFix PRIVATE $<$<COMPILE_LANGUAGE:C>:/O2 /GS /Gy /Gw /W3>)
target_link_options(Nioh3EngineFix PRIVATE /OPT:REF /OPT:ICF /DEBUG:FULL)
target_link_libraries(Nioh3EngineFix PRIVATE kernel32 user32 bcrypt psapi shell32 winhttp version)
