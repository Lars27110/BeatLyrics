// Stand-in for beatsaber-hook in PC tests: same macro, system rapidjson.
#pragma once
#define RAPIDJSON_HAS_STDSTRING 1
#include <rapidjson/document.h>
#include <rapidjson/stringbuffer.h>
#include <rapidjson/writer.h>
