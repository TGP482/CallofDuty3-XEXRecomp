// What the shared code asks of the multiplayer image: no single player levels or menu, the console's frame shape.
#include "app/app.h"
#include "common/aspect.h"
#include "common/cheats.h"
#include "common/menu_mouse.h"

bool cod3::CanLoadLevel() { return false; }

void cod3::LoadLevel(int) {}

bool cod3::MenuRowsShown() { return false; }

float cod3::FrameAspect() { return app::Widescreen() ? 16.0f / 9.0f : 4.0f / 3.0f; }
