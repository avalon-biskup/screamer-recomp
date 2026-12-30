#pragma once
#include <functional>
#include <map>
#include <string>
/// Compiles the C files and links them into a library that the game's program loads. Throws Bad. `step` gets 0...1.
void compile(const std::string &game, const std::map<std::string, std::string> &files, const std::string &work_dir, const std::string &out, const std::function<void(double)> &step);
