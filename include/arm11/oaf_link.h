#pragma once

/*
 *   This file is part of open_agb_firm
 *   Copyright (C) 2026 open_agb_firm contributors
 *
 *   This program is free software: you can redistribute it and/or modify
 *   it under the terms of the GNU General Public License as published by
 *   the Free Software Foundation, either version 3 of the License, or
 *   (at your option) any later version.
 *
 *   This program is distributed in the hope that it will be useful,
 *   but WITHOUT ANY WARRANTY; without even the implied warranty of
 *   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *   GNU General Public License for more details.
 *
 *   You should have received a copy of the GNU General Public License
 *   along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include "types.h"


#ifdef __cplusplus
extern "C"
{
#endif

// Runs the GBA <-> ARM11 channel (see link_proto.h) on core 1.
// Core 1 is also used for color profiles so only one of them can be active.

/**
 * @brief      Starts the channel. From here on only core 1 touches the GBA key overrides.
 *
 * @param[in]  inputSelect  The keys to override outside of link frames.
 */
void OAF_linkInit(const u16 inputSelect);

/**
 * @brief      Sets the pressed keys. Replaces LGY11_setInputState() while the channel runs.
 *
 * @param[in]  pressed  The pressed keys.
 */
void OAF_linkSetInputState(const u16 pressed);

void OAF_linkExit(void);

#ifdef __cplusplus
} // extern "C"
#endif
