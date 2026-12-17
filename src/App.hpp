#pragma once
#include "Controller.hpp"

#include <memory>

namespace Lyrics::App {
// Créé dans late_load ; jamais nul ensuite.
std::shared_ptr<Controller> const& GetController();
void SetController(std::shared_ptr<Controller> controller);
}  // namespace Lyrics::App
