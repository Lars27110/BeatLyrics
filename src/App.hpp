#pragma once
#include "Controller.hpp"

#include <memory>

namespace Lyrics::App {
// Created in late_load; never null afterwards.
std::shared_ptr<Controller> const& GetController();
void SetController(std::shared_ptr<Controller> controller);
}  // namespace Lyrics::App
