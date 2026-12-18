#pragma once

#include "scotland2/shared/modloader.h"

#include "beatsaber-hook/shared/config/config-utils.hpp"
#include "beatsaber-hook/shared/utils/hooking.hpp"
#include "beatsaber-hook/shared/utils/il2cpp-functions.hpp"
#include "beatsaber-hook/shared/utils/logging.hpp"

#include "paper2_scotland2/shared/logger.hpp"

#include "_config.hpp"

// Mod configuration (settings + lyrics choice per song).
Configuration& getConfig();

namespace Lyrics {
inline constexpr auto Logger = Paper::ConstLoggerContext("beatlyrics");
}
