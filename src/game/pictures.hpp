#pragma once
// Pictures for the README, saved to a file from the command line.
#include <string>

#include "scene.hpp"

void savePicture(const std::string& file);  // whatever is on screen now
void saveCharacters(Scene& scene, const std::string& file);
void saveWeapons(Scene& scene, const std::string& file);
void saveOverview(Scene& scene, const std::string& file);  // the whole map from above
// Two monkeys on the Packhouse's north vine, one from each side, each with a hand on it.
void saveVines(Scene& scene, const std::string& file);
