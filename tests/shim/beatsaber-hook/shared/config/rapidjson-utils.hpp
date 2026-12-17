// Remplace beatsaber-hook pour les tests sur PC : même macro, rapidjson système.
#pragma once
#define RAPIDJSON_HAS_STDSTRING 1
#include <rapidjson/document.h>
#include <rapidjson/stringbuffer.h>
#include <rapidjson/writer.h>
