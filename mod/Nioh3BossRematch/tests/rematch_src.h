// rematch_src.h - not a test: the source text of the boss rematch engine (boss_rematch/rematch.cpp, rematch.h and rm_*), one file behind the
// other, for the tests that only ask whether a line is there or gone. A test does not have to know which file holds what.
#pragma once
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
inline std::string RematchSource(const char* folder) {
    std::vector<std::filesystem::path> files;
    for (const auto& f : std::filesystem::directory_iterator(folder)) {
        const std::string n = f.path().filename().string();
        if (n == "rematch.cpp" || n == "rematch.h" || n.rfind("rm_", 0) == 0) files.push_back(f.path());
    }
    std::sort(files.begin(), files.end());
    std::stringstream all;
    for (const auto& p : files) all << std::ifstream(p, std::ios::binary).rdbuf() << '\n';
    return all.str();
}
