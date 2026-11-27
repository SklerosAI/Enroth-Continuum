#pragma once

#include <string>
#include <vector>

#include "Engine/GameTitle.h"

#include "Utility/System/Path.h"

class Environment;

constexpr char mm6PathOverrideKey[] = "OPENENROTH_MM6_PATH";
constexpr char mm7PathOverrideKey[] = "OPENENROTH_MM7_PATH";
constexpr char mm7PreferredPathOverrideKey[] = "ENROTH_CONTINUUM_MM7_PATH";
constexpr char mm8PathOverrideKey[] = "OPENENROTH_MM8_PATH";

std::vector<Path> resolveMm6Paths(Environment *environment);
std::vector<Path> resolveMm7Paths(Environment *environment);
std::vector<Path> resolveMm8Paths(Environment *environment);

bool validateMm7Path(PathView dataPath, std::string *missingFile);
bool validateMm6Path(PathView dataPath, std::string *missingFile);
bool validateMm8Path(PathView dataPath, std::string *missingFile);

Path resolveMm7UserPath(Environment *environment);
Path resolveMm6UserPath(Environment *environment);
Path resolveMm8UserPath(Environment *environment);

std::vector<Path> resolveGameDataPaths(GameTitle title, Environment *environment);
Path resolveGameUserPath(GameTitle title, Environment *environment);
bool validateGameDataPath(GameTitle title, PathView dataPath, std::string *missingFile);
