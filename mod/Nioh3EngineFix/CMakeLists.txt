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

add_library(Nioh3EngineFix SHARED src/dllmain.cpp src/osd.cpp src/hitchlog.cpp src/perfsnap.cpp src/dxgidiag.cpp src/menu.cpp src/gpuopt.cpp src/gimerge.cpp src/skipfx.cpp src/skipfx_ini.cpp src/livectl.cpp src/gpuprof.cpp src/fgstamp.cpp src/memstats.cpp src/upmirror.cpp src/tilestats.cpp src/loadmem.cpp src/loadstats.cpp src/zinflate.cpp src/fhlinger.cpp third_party/libdeflate/lib/deflate_decompress.c third_party/libdeflate/lib/zlib_decompress.c third_party/libdeflate/lib/adler32.c third_party/libdeflate/lib/utils.c third_party/libdeflate/lib/x86/cpu_features.c src/fnprobe.cpp src/ossprobe.cpp src/ossprobe.asm src/padlat.cpp src/tour.cpp src/vpad.cpp src/sp.cpp src/psoswap.cpp src/psojournal.cpp src/autocont.cpp src/bootnotice.cpp src/crashreport.cpp src/crashblame.cpp ../shared/nioh3_version.rc src/shaderfile.cpp src/shaderfile.rc src/crashupload.cpp src/reportsend.cpp src/updatecheck.cpp src/gamerva.cpp src/readprobe.cpp src/readfix.cpp src/ptstart.cpp src/prefetch.cpp src/loadonly.cpp src/drawprep.cpp src/drawprep.asm src/meshflags.cpp src/jt.cpp src/jt.asm src/pmode.cpp src/pmode.asm src/asyncslots.cpp src/asyncslots.asm src/timerres.cpp src/thrsched.cpp src/poolopt.cpp src/dxb_pack.cpp src/gpu_uploadheap.cpp src/psomemo.cpp src/bkstats.cpp src/vfxstats.cpp src/rnt.cpp src/frameoverlap.cpp src/replayprof.cpp src/replayprof.asm src/cbvupload.cpp src/cbvstage.cpp src/samelook.cpp src/samelook.asm src/extraperf.cpp src/extraperf.asm src/mlprobe.cpp src/mpccheck.cpp src/mpcskip.asm src/caves.asm src/streamspin_caves.asm src/kids_micro.asm src/wkgate.asm src/gpuopt_thunks.asm src/patches_gen.h)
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
