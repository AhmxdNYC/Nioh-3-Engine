// game_build_note.h - what the menu's corner note says when the game exe is not the build the fixes target (#330). Pure text.
// It is about Engine Fix's own fixes, so it is made here; the menu side only shows it (updatecheck::SetGameNote).
// stamp = the exe's TimeDateStamp; known = the newest build the fixes target.
#pragma once
#include <cstdio>
#include <string>
namespace gamebuild {
inline const char* GameBuildNotice(unsigned long stamp,unsigned long known,bool isKnownBuild) {
    if(isKnownBuild||!stamp||!known||stamp==known) return "";
    // #anybuild: on a DLC2-layout exe (3.00.01 and later) every fix whose code is found by pattern runs; the note then names
    // only what still can't (GameBuildNoticeMissing). Older exes: most fixes stay off.
    if(stamp<known) return stamp==0x6B1FC343ul
        ? "Nioh 3 is out of date (3.00.01): fixes run where this version supports them"
        : stamp>0x6B1FC343ul ? "Nioh 3 is out of date: fixes run where this version supports them"
        : "Nioh 3 is out of date: update it in Steam to turn on all fixes";
    return "Nioh 3 is newer than this mod: fixes run where this version supports them";
}
// #330: once the features started on an other build, only what still can't run is named ("" = all of them run)
inline std::string GameBuildNoticeMissing(unsigned long stamp,unsigned long known,bool isKnownBuild,const char* missing) {
    const std::string base=GameBuildNotice(stamp,known,isKnownBuild);
    if(base.empty()||!missing) return base;
    const bool older=stamp<known;
    const char* ver=stamp==0x6B1FC343ul?" (3.00.01)":"";
    char out[160];
    if(!*missing) {
        if(older) std::snprintf(out,sizeof out,"Nioh 3 is out of date%s: all fixes run, but update it in Steam when you can",ver);
        else return "";
        return out;
    }
    std::string list(missing);
    if(list.size()>70) { const size_t cut=list.rfind(',',67); list=list.substr(0,cut==std::string::npos?67:cut)+", ..."; }
    if(older) std::snprintf(out,sizeof out,"Nioh 3 is out of date%s: update it in Steam to turn on %s",ver,list.c_str());
    else std::snprintf(out,sizeof out,"Nioh 3 is newer than this mod: %s wait for a mod update",list.c_str());
    return out;
}
}
