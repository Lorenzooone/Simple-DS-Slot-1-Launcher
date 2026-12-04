/*
    NitroHax -- Cheat tool for the Nintendo DS
    Copyright (C) 2008  Michael "Chishm" Chisholm

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#ifndef LAUNCH_ENGINE_H
#define LAUNCH_ENGINE_H

#include <nds/ndstypes.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifndef PACKED
#define PACKED __attribute__((packed))
#endif
#ifndef ALIGNED
#define ALIGNED(x) __attribute__((aligned(x)))
#endif

struct launch_engine_data_t {
	int scfgUnlock;
	int sdaccess;
	int twlmode;
	int twlclk;
	int twlvram;
	int twltouch;
	int soundFreq;
	int runCardEngine;
	int language;
	int sleepMode;
	int redirectPowerButton;
	int cartridge_read_type;
	int remove_debugger_monitor;
	int emulate_dsi_cart_read;
} PACKED ALIGNED(4);

__attribute__((noreturn)) void runLaunchEngine(struct launch_engine_data_t* launch_engine_data, uint32_t boot_type, char* boot_path, bool is_dsi_cart, bool is_3ds, bool is_on_debugger, bool has_debugger_host_support);

#ifdef __cplusplus
}
#endif

#endif // LAUNCH_ENGINE_H

