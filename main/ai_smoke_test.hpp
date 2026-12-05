#pragma once

// Temporary test for AI plan step 4, part 2: once after boot, connect to the
// Deepgram Voice Agent, send the text "Hallo Nova! Stell dich bitte in zwei
// Sätzen vor." and play her spoken answer. Logs timing and memory.
// Enabled by kRunAiSmokeTest in main.cpp; needs main/ai_secrets.h.

#include "audio.hpp"

namespace ai_smoke_test {

void start(Audio& audio);

}  // namespace ai_smoke_test
