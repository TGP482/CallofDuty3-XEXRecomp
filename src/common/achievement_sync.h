// the save's own record of the achievements the game awarded
#pragma once

namespace cod3 {

void ForgetAwardedAchievements();  // guest thread: after a reset, so the game does not award them again

}  // namespace cod3
