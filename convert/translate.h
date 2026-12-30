// DOS program -> C, in memory
#pragma once
#include <cstdint>
#include <map>
#include <stdexcept>
#include <string>
#include "games.h"
struct Bad : std::runtime_error { using runtime_error::runtime_error; };
/// file name -> contents: code00.c ... code23.c, funcs.h, table.c, image.bin. Throws Bad when the program can't be read.
std::map<std::string, std::string> translate(const std::string &exe, const Game &game);
