// What the converter must know about each game: hooks, patches and extra entry points, keyed by link address (the twin of tools/games/*.py; tests/convert_test.sh compares the results)
#pragma once
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>
using Patch = std::function<std::string(std::string)>;
struct Game {
    std::string name;
    std::map<uint32_t, std::string> hooks;      // function entry -> C run when it is entered
    std::map<uint32_t, Patch> patches;          // instruction -> function(C) -> C
    std::vector<uint32_t> entries;              // entry points the search does not find
    std::vector<std::pair<uint32_t, uint32_t>> ds_dyn;   // address ranges where DS is not the flat selector
    std::vector<uint32_t> hot;                  // pixel loops on registers of their own (runtime/hot.h)
};
bool game_info(const std::string &id, Game &g);
