#include "App.hpp"

namespace Lyrics::App {
namespace {
std::shared_ptr<Controller> controller;
}
std::shared_ptr<Controller> const& GetController() { return controller; }
void SetController(std::shared_ptr<Controller> c) { controller = std::move(c); }
}  // namespace Lyrics::App
