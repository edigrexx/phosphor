#pragma once

// The Claude page in the current theme's look: the plan's 5-hour and weekly limits as segment bars, how much of each
// window has passed (a tick on the bar: left of the fill = ahead of pace), when they reset, and how fresh the numbers
// are. ClaudeUsage.h has the data.

#include <Arduino.h>
#include "ClaudeUsage.h"

void ClaudeFace_Draw(const ClaudeUsage &u, const String &host);
