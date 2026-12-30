// What the player has -> a folder the game can run from
#pragma once
#include <functional>
#include <string>
struct Found { std::string folder, program; };      // the game's folder, and its program
/// SOURCE: a folder (an installed game, a Mac app, a copied CD), a CD image (.cue, .bin, .iso) or a zip of any of these.
/// A folder that is complete is used where it is; everything else is unpacked to `to`. Throws Bad with a reason for the player.
Found import(const std::string &game, const std::string &source, const std::string &to, const std::function<void(double)> &step);
