// SPDX-License-Identifier: GPL-3.0-or-later
// vendor/shell (from n-zik-ps5) writes through logf(); here that goes to the app's log.
#pragma once
#include "yt/log.hpp"
#define logf(...) ::yt::log::line(__VA_ARGS__)
