// game_build_note.h - what the menu's corner note says when the game exe is not the build the fixes target (#330). Pure text.
// It is about Engine Fix's own fixes, so it is made here; the menu side only shows it (updatecheck::SetGameNote).
// stamp = the exe's TimeDateStamp; known = the newest build the fixes target.
#pragma once
#include <cstdio>
#include <cstring>
#include <string>
#include "../../common/n3logtag.h"
#include "../../shared/pattern_skip.h"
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
// What still can't run, in a player's words: skipped = the text of <asi>.skipped.txt. Its patch codes and game addresses mean nothing to a
// player, so each line counts for the kind of fix its code belongs to (the log's own area table). "" = nothing is missing,
// "all" = something is, but none of it has a kind a player knows.
inline std::string MissingKinds(const std::string& skipped) {
    static const struct { const char* area; const char* word; } kKinds[]={{"[fps]","frame rate"},{"[load]","loading"},{"[stream]","streaming"},{"[crash]","crash"},{"[menu]","menu"}};
    const std::string pre=PSKIP_PREFIX "EngineFix",addr=PSKIP_ADDR_TAG;
    bool has[5]={},other=false;
    for(size_t at=skipped.find(pre);at!=std::string::npos;at=skipped.find(pre,at+1)) {
        const size_t s=at+pre.size();
        if(skipped.compare(s,addr.size(),addr)==0) { other=true; continue; }
        const std::string code=skipped.substr(s,skipped.find_first_of("\r\n",s)-s);
        const char* msg=code.c_str();
        char tag[64];
        n3lt_prefix(tag,(int)sizeof tag,"enginefix",10,N3L_INFO,&msg,n3lt_enginefix_words());
        bool known=false;
        for(int i=0;i<5;++i) if(std::strstr(tag,kKinds[i].area)) has[i]=known=true;
        other|=!known;
    }
    int left=(int)other;
    for(bool h:has) left+=h;
    if(left==(int)other) return other?"all":"";
    std::string out;
    for(int i=0;i<5;++i) if(has[i]) { --left; out+=out.empty()?"":left?", ":" and "; out+=kKinds[i].word; }
    if(other) out+=" and other";
    return out;
}
// #330: once the features started on an other build, only what still can't run is said; missing = MissingKinds ("" = all of them run)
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
    if(older) std::snprintf(out,sizeof out,"Nioh 3 is out of date%s: update it in Steam to turn on all %s",ver,!std::strcmp(missing,"all")?"fixes":(std::string(missing)+" fixes").c_str());
    else std::snprintf(out,sizeof out,"Nioh 3 is newer than this mod: some %s wait for a mod update",!std::strcmp(missing,"all")?"fixes":(std::string(missing)+" fixes").c_str());
    return out;
}
}
