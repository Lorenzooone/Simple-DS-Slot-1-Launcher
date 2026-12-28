/*
	Simple DS Slot-1 Launcher
	Copyright (C) 2024  Lorenzooone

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

#include <nds.h>
#include <nds/fifocommon.h>
#include <fat.h>
#include <sys/stat.h>
#include <dirent.h>

#include <stdio.h>
#include <string>

#include "launch_engine.h"
#include "old_launch_engine_structs.h"
#include "cardengine_defs.h"
#include "bootloader_defs.h"
#include "utils.h"

#include "header_reader.h"
#include "reset_to_loader.h"
#include "isne_comms.h"

#define VERSION_STR "1.5.2.0"

#define SAVED_VERSION 0x01040000

#define NUM_MAX_OPTIONS_DISPLAYED 16
//#define NUM_MAX_OPTIONS_DISPLAYED 12 // For testing

#define DEFAULT_SCFGUNLOCK_DSI 1
#define DEFAULT_SDACCESS_DSI DEFAULT_VALUE_GENERIC
#define DEFAULT_TWLMODE_DSI 1
#define DEFAULT_TWLCLK_DSI 1
#define DEFAULT_TWLVRAM_DSI 1
#define DEFAULT_TWLTOUCH_DSI DEFAULT_VALUE_GENERIC
#define DEFAULT_SOUNDFREQ_DSI 0

#define DEFAULT_SCFGUNLOCK_DS 0
#define DEFAULT_SDACCESS_DS 0
#define DEFAULT_TWLMODE_DS 0
#define DEFAULT_TWLCLK_DS 0
#define DEFAULT_TWLVRAM_DS 0
#define DEFAULT_TWLTOUCH_DS 0
#define DEFAULT_SOUNDFREQ_DS 0

#define DEFAULT_SLEEPMODE 1
#define DEFAULT_CARDENGINE 0
#define DEFAULT_REDIRECTPOWERBUTTON 0
#define DEFAULT_REMOVEDEBUGGERMONITOR 0
#define DEFAULT_EMULATE_DSI_CART_READ 0

#define DEFAULT_AUTOBOOT 1
#define DEFAULT_BOOT_TO_LAUNCHER_NO_CART 0

#define DEFAULT_VALUE_GENERIC -1

#define UNLAUNCH_CHECK_POS ((uint8_t*)0x01004894)

#define FILENAME_APP_DATA "sd:/_nds/s1l1_data.bin"
#define FILENAME_NAND_APP_DATA_APPEND "data/private_hb.sav"
#define UNLAUNCH_CUSTOM_FILENAME_REBOOT_PATH "sd:/_nds/s1l1_unlaunch_custom_reboot_path.txt"

enum reboot_launcher_kind {
	REBOOT_LAUNCHER_KIND_DO_NOTHING = 0,
	REBOOT_LAUNCHER_KIND_LAUNCHER = 1,
	REBOOT_LAUNCHER_KIND_UNLAUNCH_MENU = 2,
	REBOOT_LAUNCHER_KIND_UNLAUNCH_HIYA = 3,
	REBOOT_LAUNCHER_KIND_UNLAUNCH_CUSTOM = 4,
	REBOOT_LAUNCHER_KIND_NUM_OPTIONS
};

uint8_t unlaunch_first_bytes_check[] = {0x99, 0xD5, 0x20, 0x5F, 0x57, 0x44, 0xF5, 0xB9};

struct all_saved_data_t {
	uint32_t version;
	struct launch_engine_data_t launch_engine_data;
	int autoboot;
	int boot_to_launcher_no_cart;
} PACKED ALIGNED(4);

struct all_saved_data_t_1_0 {
	uint32_t version;
	struct launch_engine_data_t_1_0 launch_engine_data;
	int autoboot;
} PACKED ALIGNED(4);

struct all_saved_data_t_1_1 {
	uint32_t version;
	struct launch_engine_data_t_1_1 launch_engine_data;
	int autoboot;
} PACKED ALIGNED(4);

struct all_saved_data_t_1_2 {
	uint32_t version;
	struct launch_engine_data_t_1_2 launch_engine_data;
	int autoboot;
} PACKED ALIGNED(4);

struct all_saved_data_t_1_3 {
	uint32_t version;
	struct launch_engine_data_t_1_3 launch_engine_data;
	int autoboot;
} PACKED ALIGNED(4);

struct all_options_data_t {
	struct all_saved_data_t all_saved_data;
	int reset_to_defaults;
	int save_to_filepath;
	int manual_boot_to_launcher;

	int cursor_index;
	size_t cursor_start_pos;
};

alignas(32) tDSiHeader ndsHeader;
unlaunch_path_data_s unlaunch_path_data_transmittable;

struct all_options_data_t all_options_data;

struct option_menu_data_t {
	int* setting_ptr = NULL;
	bool ds_usable;
	bool dsi_usable;
	bool _3ds_usable;
	bool debugger_specific;
};

const option_menu_data_t twlmode_option_menu_data = {
	.setting_ptr = &all_options_data.all_saved_data.launch_engine_data.twlmode,
	.ds_usable = false, .dsi_usable = true, ._3ds_usable = true,
	.debugger_specific = false
};

const option_menu_data_t twlclk_option_menu_data = {
	.setting_ptr = &all_options_data.all_saved_data.launch_engine_data.twlclk,
	.ds_usable = false, .dsi_usable = true, ._3ds_usable = true,
	.debugger_specific = false
};

const option_menu_data_t twlvram_option_menu_data = {
	.setting_ptr = &all_options_data.all_saved_data.launch_engine_data.twlvram,
	.ds_usable = false, .dsi_usable = true, ._3ds_usable = true,
	.debugger_specific = false
};

const option_menu_data_t twltouch_option_menu_data = {
	.setting_ptr = &all_options_data.all_saved_data.launch_engine_data.twltouch,
	.ds_usable = false, .dsi_usable = true, ._3ds_usable = true,
	.debugger_specific = false
};

const option_menu_data_t language_option_menu_data = {
	.setting_ptr = &all_options_data.all_saved_data.launch_engine_data.language,
	.ds_usable = true, .dsi_usable = true, ._3ds_usable = true,
	.debugger_specific = false
};

const option_menu_data_t soundFreq_option_menu_data = {
	.setting_ptr = &all_options_data.all_saved_data.launch_engine_data.soundFreq,
	.ds_usable = false, .dsi_usable = true, ._3ds_usable = true,
	.debugger_specific = false
};

const option_menu_data_t sdaccess_option_menu_data = {
	.setting_ptr = &all_options_data.all_saved_data.launch_engine_data.sdaccess,
	.ds_usable = false, .dsi_usable = true, ._3ds_usable = true,
	.debugger_specific = false
};

const option_menu_data_t scfgUnlock_option_menu_data = {
	.setting_ptr = &all_options_data.all_saved_data.launch_engine_data.scfgUnlock,
	.ds_usable = false, .dsi_usable = true, ._3ds_usable = true,
	.debugger_specific = false
};

const option_menu_data_t runCardEngine_option_menu_data = {
	.setting_ptr = &all_options_data.all_saved_data.launch_engine_data.runCardEngine,
	.ds_usable = false, .dsi_usable = true, ._3ds_usable = true,
	.debugger_specific = false
};

const option_menu_data_t runCardEngineISNE_option_menu_data = {
	.setting_ptr = &all_options_data.all_saved_data.launch_engine_data.runCardEngine,
	.ds_usable = true, .dsi_usable = false, ._3ds_usable = false,
	.debugger_specific = true
};

const option_menu_data_t sleepMode_option_menu_data = {
	.setting_ptr = &all_options_data.all_saved_data.launch_engine_data.sleepMode,
	.ds_usable = true, .dsi_usable = true, ._3ds_usable = true,
	.debugger_specific = false
};

const option_menu_data_t autoboot_option_menu_data = {
	.setting_ptr = &all_options_data.all_saved_data.autoboot,
	.ds_usable = false, .dsi_usable = true, ._3ds_usable = true,
	.debugger_specific = false
};

const option_menu_data_t redirectPowerButton_option_menu_data = {
	.setting_ptr = &all_options_data.all_saved_data.launch_engine_data.redirectPowerButton,
	.ds_usable = false, .dsi_usable = true, ._3ds_usable = false,
	.debugger_specific = false
};

const option_menu_data_t save_to_filepath_option_menu_data = {
	.setting_ptr = &all_options_data.save_to_filepath,
	.ds_usable = false, .dsi_usable = true, ._3ds_usable = true,
	.debugger_specific = false
};

const option_menu_data_t reset_to_defaults_option_menu_data = {
	.setting_ptr = &all_options_data.reset_to_defaults,
	.ds_usable = true, .dsi_usable = true, ._3ds_usable = true,
	.debugger_specific = false
};

const option_menu_data_t cartridge_read_type_option_menu_data = {
	.setting_ptr = &all_options_data.all_saved_data.launch_engine_data.cartridge_read_type,
	.ds_usable = true, .dsi_usable = true, ._3ds_usable = false,
	.debugger_specific = true
};

// Technically usable on DS, but it can create issues as some cartridges
// may expect to be on a DSi (e.g. WRFUxxed DSPico using WRFU,
// which crashes on DS)...
const option_menu_data_t cartridge_read_emulation_option_menu_data = {
	.setting_ptr = &all_options_data.all_saved_data.launch_engine_data.emulate_dsi_cart_read,
	.ds_usable = false, .dsi_usable = true, ._3ds_usable = true,
	.debugger_specific = false
};

// Technically usable on 3DS, but super slow and... Why would you?
const option_menu_data_t no_cart_auto_reboot_option_menu_data = {
	.setting_ptr = &all_options_data.all_saved_data.boot_to_launcher_no_cart,
	.ds_usable = false, .dsi_usable = true, ._3ds_usable = false,
	.debugger_specific = false
};

const option_menu_data_t manual_reboot_option_menu_data = {
	.setting_ptr = &all_options_data.manual_boot_to_launcher,
	.ds_usable = false, .dsi_usable = true, ._3ds_usable = true,
	.debugger_specific = false
};

const option_menu_data_t* settings_list[] = {
	&twlmode_option_menu_data,
	&twlclk_option_menu_data,
	&twlvram_option_menu_data,
	&twltouch_option_menu_data,
	&language_option_menu_data,
	&soundFreq_option_menu_data,
	&sdaccess_option_menu_data,
	&scfgUnlock_option_menu_data,
	&runCardEngine_option_menu_data,
	&sleepMode_option_menu_data,
	&autoboot_option_menu_data,
	&cartridge_read_emulation_option_menu_data,
	&redirectPowerButton_option_menu_data,
	&runCardEngineISNE_option_menu_data,
	&cartridge_read_type_option_menu_data,
	&no_cart_auto_reboot_option_menu_data,
	&save_to_filepath_option_menu_data,
	&manual_reboot_option_menu_data,
	&reset_to_defaults_option_menu_data
};

#define NUM_TOTAL_POSSIBLE_SETTINGS (sizeof(settings_list) / sizeof(settings_list[0]))

int* available_settings[NUM_TOTAL_POSSIBLE_SETTINGS];
size_t num_available_settings;

#define SETTING_OPTIONS_VALUE_X_POSITION 19
#define PRINT_FUNCTION printf
#define NUM_LANGUAGES_DS 7
#define NUM_LANGUAGES_STRINGS (NUM_LANGUAGES_DS + 1)
const char* languages_strings[NUM_LANGUAGES_STRINGS] = {"Default", "Japanese", "English", "French", "German", "Italian", "Spanish", "Chinese"};

const char* reboot_options_strings[REBOOT_LAUNCHER_KIND_NUM_OPTIONS] = {"Do Nothing", "To Launcher", "To Unlaunch", "To HiyaCFW", "To Custom"};

static void reboot_to_launcher(bool is_3ds, int boot_to_launcher_no_cart_kind);

void reset_launch_engine_data_to_dsx(struct launch_engine_data_t* launch_engine_data, bool to_ds) {
	launch_engine_data->twlmode = to_ds ? DEFAULT_TWLMODE_DS : DEFAULT_TWLMODE_DSI;
	launch_engine_data->twlclk = to_ds ? DEFAULT_TWLCLK_DS : DEFAULT_TWLCLK_DSI;
	launch_engine_data->twlvram = to_ds ? DEFAULT_TWLVRAM_DS : DEFAULT_TWLVRAM_DSI;
	launch_engine_data->twltouch = to_ds ? DEFAULT_TWLTOUCH_DS : DEFAULT_TWLTOUCH_DSI;
	launch_engine_data->soundFreq = to_ds ? DEFAULT_SOUNDFREQ_DS : DEFAULT_SOUNDFREQ_DSI;
	launch_engine_data->sdaccess = to_ds ? DEFAULT_SDACCESS_DS : DEFAULT_SDACCESS_DSI;
	launch_engine_data->scfgUnlock = to_ds ? DEFAULT_SCFGUNLOCK_DS : DEFAULT_SCFGUNLOCK_DSI;
	launch_engine_data->sleepMode = DEFAULT_SLEEPMODE;
	launch_engine_data->runCardEngine = DEFAULT_CARDENGINE;
	launch_engine_data->redirectPowerButton = DEFAULT_REDIRECTPOWERBUTTON;
	launch_engine_data->cartridge_read_type = DEFAULT_VALUE_GENERIC;
	launch_engine_data->remove_debugger_monitor = DEFAULT_REMOVEDEBUGGERMONITOR;
	launch_engine_data->emulate_dsi_cart_read = DEFAULT_EMULATE_DSI_CART_READ;
}

void reset_all_saved_data(struct all_saved_data_t* all_saved_data) {
	all_saved_data->version = SAVED_VERSION;
	all_saved_data->launch_engine_data.twlmode = DEFAULT_VALUE_GENERIC;
	all_saved_data->launch_engine_data.twlclk = DEFAULT_VALUE_GENERIC;
	all_saved_data->launch_engine_data.twlvram = DEFAULT_VALUE_GENERIC;
	all_saved_data->launch_engine_data.twltouch = DEFAULT_VALUE_GENERIC;
	all_saved_data->launch_engine_data.language = DEFAULT_VALUE_GENERIC;
	all_saved_data->launch_engine_data.soundFreq = DEFAULT_VALUE_GENERIC;
	all_saved_data->launch_engine_data.sdaccess = DEFAULT_VALUE_GENERIC;
	all_saved_data->launch_engine_data.scfgUnlock = DEFAULT_VALUE_GENERIC;
	all_saved_data->launch_engine_data.sleepMode = DEFAULT_SLEEPMODE;
	all_saved_data->launch_engine_data.runCardEngine = DEFAULT_CARDENGINE;
	all_saved_data->launch_engine_data.redirectPowerButton = DEFAULT_REDIRECTPOWERBUTTON;
	all_saved_data->launch_engine_data.cartridge_read_type = DEFAULT_VALUE_GENERIC;
	all_saved_data->launch_engine_data.remove_debugger_monitor = DEFAULT_REMOVEDEBUGGERMONITOR;
	all_saved_data->launch_engine_data.emulate_dsi_cart_read = DEFAULT_EMULATE_DSI_CART_READ;
	all_saved_data->autoboot = DEFAULT_AUTOBOOT;
	all_saved_data->boot_to_launcher_no_cart = DEFAULT_BOOT_TO_LAUNCHER_NO_CART;
}

void reset_all_options_data(struct all_options_data_t* all_options_data) {
	reset_all_saved_data(&all_options_data->all_saved_data);
	all_options_data->save_to_filepath = 0;
	all_options_data->reset_to_defaults = DEFAULT_VALUE_GENERIC;
	all_options_data->manual_boot_to_launcher = REBOOT_LAUNCHER_KIND_LAUNCHER;
	all_options_data->cursor_index = 0;
	all_options_data->cursor_start_pos = 0;
}

static void convert_saved_data_t0_t1_to_t1_1(struct all_saved_data_t_1_1* all_saved_data) {
	all_saved_data_t_1_0 old_saved_data = *((all_saved_data_t_1_0*)all_saved_data);
	all_saved_data_t_1_1* target_saved_data = (all_saved_data_t_1_1*)all_saved_data;
	target_saved_data->launch_engine_data.scfgUnlock = old_saved_data.launch_engine_data.scfgUnlock;
	target_saved_data->launch_engine_data.sdaccess = old_saved_data.launch_engine_data.sdaccess;
	target_saved_data->launch_engine_data.twlmode = old_saved_data.launch_engine_data.twlmode;
	target_saved_data->launch_engine_data.twlclk = old_saved_data.launch_engine_data.twlclk;
	target_saved_data->launch_engine_data.twlvram = old_saved_data.launch_engine_data.twlvram;
	target_saved_data->launch_engine_data.twltouch = old_saved_data.launch_engine_data.twltouch;
	target_saved_data->launch_engine_data.soundFreq = old_saved_data.launch_engine_data.soundFreq;
	target_saved_data->launch_engine_data.runCardEngine = old_saved_data.launch_engine_data.runCardEngine;
	target_saved_data->launch_engine_data.language = old_saved_data.launch_engine_data.language;
	target_saved_data->launch_engine_data.sleepMode = DEFAULT_SLEEPMODE;
	target_saved_data->autoboot = old_saved_data.autoboot;
	target_saved_data->version = SAVED_VERSION;
}

static void convert_saved_data_t1_1_to_t1_2(struct all_saved_data_t* all_saved_data) {
	all_saved_data_t_1_1 old_saved_data = *((all_saved_data_t_1_1*)all_saved_data);
	all_saved_data_t_1_2* target_saved_data = (all_saved_data_t_1_2*)all_saved_data;
	target_saved_data->launch_engine_data.scfgUnlock = old_saved_data.launch_engine_data.scfgUnlock;
	target_saved_data->launch_engine_data.sdaccess = old_saved_data.launch_engine_data.sdaccess;
	target_saved_data->launch_engine_data.twlmode = old_saved_data.launch_engine_data.twlmode;
	target_saved_data->launch_engine_data.twlclk = old_saved_data.launch_engine_data.twlclk;
	target_saved_data->launch_engine_data.twlvram = old_saved_data.launch_engine_data.twlvram;
	target_saved_data->launch_engine_data.twltouch = old_saved_data.launch_engine_data.twltouch;
	target_saved_data->launch_engine_data.soundFreq = old_saved_data.launch_engine_data.soundFreq;
	target_saved_data->launch_engine_data.runCardEngine = DEFAULT_CARDENGINE;
	target_saved_data->launch_engine_data.language = old_saved_data.launch_engine_data.language;
	target_saved_data->launch_engine_data.sleepMode = old_saved_data.launch_engine_data.sleepMode;
	target_saved_data->launch_engine_data.redirectPowerButton = DEFAULT_REDIRECTPOWERBUTTON;
	target_saved_data->autoboot = old_saved_data.autoboot;
	target_saved_data->version = SAVED_VERSION;
}

static void convert_saved_data_t1_2_to_t1_3(struct all_saved_data_t* all_saved_data) {
	all_saved_data_t_1_2 old_saved_data = *((all_saved_data_t_1_2*)all_saved_data);
	all_saved_data_t_1_3* target_saved_data = (all_saved_data_t_1_3*)all_saved_data;
	target_saved_data->launch_engine_data.scfgUnlock = old_saved_data.launch_engine_data.scfgUnlock;
	target_saved_data->launch_engine_data.sdaccess = old_saved_data.launch_engine_data.sdaccess;
	target_saved_data->launch_engine_data.twlmode = old_saved_data.launch_engine_data.twlmode;
	target_saved_data->launch_engine_data.twlclk = old_saved_data.launch_engine_data.twlclk;
	target_saved_data->launch_engine_data.twlvram = old_saved_data.launch_engine_data.twlvram;
	target_saved_data->launch_engine_data.twltouch = old_saved_data.launch_engine_data.twltouch;
	target_saved_data->launch_engine_data.soundFreq = old_saved_data.launch_engine_data.soundFreq;
	target_saved_data->launch_engine_data.runCardEngine = old_saved_data.launch_engine_data.runCardEngine;
	target_saved_data->launch_engine_data.language = old_saved_data.launch_engine_data.language;
	target_saved_data->launch_engine_data.sleepMode = old_saved_data.launch_engine_data.sleepMode;
	target_saved_data->launch_engine_data.redirectPowerButton = old_saved_data.launch_engine_data.redirectPowerButton;
	target_saved_data->autoboot = old_saved_data.autoboot;
	target_saved_data->launch_engine_data.cartridge_read_type = DEFAULT_VALUE_GENERIC;
	target_saved_data->launch_engine_data.remove_debugger_monitor = DEFAULT_REMOVEDEBUGGERMONITOR;
	target_saved_data->version = SAVED_VERSION;
}

static void convert_saved_data_t1_3_to_t1_4(struct all_saved_data_t* all_saved_data) {
	all_saved_data_t_1_3 old_saved_data = *((all_saved_data_t_1_3*)all_saved_data);
	all_saved_data_t* target_saved_data = (all_saved_data_t*)all_saved_data;
	target_saved_data->launch_engine_data.scfgUnlock = old_saved_data.launch_engine_data.scfgUnlock;
	target_saved_data->launch_engine_data.sdaccess = old_saved_data.launch_engine_data.sdaccess;
	target_saved_data->launch_engine_data.twlmode = old_saved_data.launch_engine_data.twlmode;
	target_saved_data->launch_engine_data.twlclk = old_saved_data.launch_engine_data.twlclk;
	target_saved_data->launch_engine_data.twlvram = old_saved_data.launch_engine_data.twlvram;
	target_saved_data->launch_engine_data.twltouch = old_saved_data.launch_engine_data.twltouch;
	target_saved_data->launch_engine_data.soundFreq = old_saved_data.launch_engine_data.soundFreq;
	target_saved_data->launch_engine_data.runCardEngine = old_saved_data.launch_engine_data.runCardEngine;
	target_saved_data->launch_engine_data.language = old_saved_data.launch_engine_data.language;
	target_saved_data->launch_engine_data.sleepMode = old_saved_data.launch_engine_data.sleepMode;
	target_saved_data->launch_engine_data.redirectPowerButton = old_saved_data.launch_engine_data.redirectPowerButton;
	target_saved_data->autoboot = old_saved_data.autoboot;
	target_saved_data->launch_engine_data.cartridge_read_type = old_saved_data.launch_engine_data.cartridge_read_type;
	target_saved_data->launch_engine_data.remove_debugger_monitor = old_saved_data.launch_engine_data.remove_debugger_monitor;
	target_saved_data->launch_engine_data.emulate_dsi_cart_read = DEFAULT_EMULATE_DSI_CART_READ;
	target_saved_data->boot_to_launcher_no_cart = DEFAULT_BOOT_TO_LAUNCHER_NO_CART;
	target_saved_data->version = SAVED_VERSION;
}

static enum reboot_launcher_kind get_max_reboot_launcher_kind(bool is_3ds) {
	if(is_3ds)
		return REBOOT_LAUNCHER_KIND_LAUNCHER;
	return (enum reboot_launcher_kind)(REBOOT_LAUNCHER_KIND_NUM_OPTIONS - 1);
}

void rek_mkdir(char *path) {
    char *sep = strrchr(path, '/');
    if(sep != NULL) {
        *sep = 0;
        rek_mkdir(path);
        *sep = '/';
    }
    mkdir(path, 0755);
}

FILE *fopen_mkdir(const char *path, const char *mode) {
    char *sep = strrchr(path, '/');
    if(sep) { 
        char *path0 = strdup(path);
        path0[ sep - path ] = 0;
        rek_mkdir(path0);
        free(path0);
    }
    return fopen(path,mode);
}

static void wait_vblanks(int num_waits) {
	for(int i = 0; i < num_waits; i++)
		swiWaitForVBlank();
}

static void _cart_reset_stop_arm7(int num_waits) {
	// Ensure nothing is queued...
	while(fifoCheckValue32(FIFO_USER_02))
		fifoGetValue32(FIFO_USER_02);

	bool owner = sysGetCardOwner();
	if(owner != BUS_OWNER_ARM7)
		sysSetCardOwner(BUS_OWNER_ARM7);

	// Enqueue a slot reset off
	fifoSendValue32(FIFO_USER_02, 1);

	// Eat a bit of the waits...
	wait_vblanks(num_waits);

	// Check for an answer
	while(!fifoCheckValue32(FIFO_USER_02));
	while(fifoCheckValue32(FIFO_USER_02))
		fifoGetValue32(FIFO_USER_02);

	if(owner != sysGetCardOwner())
		sysSetCardOwner(owner);
}

static void _cart_reset(bool has_debugger_host_support, int frames) {
	if(isDSiMode()) {
		disableSlot1();
		wait_vblanks(frames);
		enableSlot1();
		while(REG_ROMCTRL & CARD_BUSY);
		wait_vblanks(2);
		REG_ROMCTRL = CARD_nRESET;
		int num_waits_arm7_reset = 2;
		_cart_reset_stop_arm7(num_waits_arm7_reset);
		wait_vblanks(2 + 1 - num_waits_arm7_reset);
		return;
	}
	if(!has_debugger_host_support)
		return;
	reset_cartridge_isne_pc_host();
	wait_vblanks(2);
}

void cart_reset(bool has_debugger_host_support) {
	_cart_reset(has_debugger_host_support, 10);
}

static bool is_dsi_cartridge() {
	return ndsHeader.ndshdr.unitCode > 0;
}

static void set_default_val(int* value, uint32_t default_ds, uint32_t default_dsi) {
	if((*value) == DEFAULT_VALUE_GENERIC)
		*value = is_dsi_cartridge() ? default_dsi : default_ds;
}

static void setup_defaults(struct launch_engine_data_t* launch_engine_data, bool is_3ds, bool is_on_debugger) {
	// Impossible to do this on 3DS...
	if(is_3ds)
		launch_engine_data->redirectPowerButton = 0;

	if(!is_on_debugger) {
		launch_engine_data->cartridge_read_type = CARTRIDGETYPE_RETAIL;
		launch_engine_data->remove_debugger_monitor = 1;
	}
	if(launch_engine_data->cartridge_read_type == DEFAULT_VALUE_GENERIC)
		launch_engine_data->cartridge_read_type = CARTRIDGETYPE_AUTODETECT;

	if(!isDSiMode()) {
		launch_engine_data->scfgUnlock = 0;
		launch_engine_data->sdaccess = 0;
		launch_engine_data->twlmode = 0;
		launch_engine_data->twlclk = 0;
		launch_engine_data->twlvram = 0;
		launch_engine_data->twltouch = 0;
		launch_engine_data->soundFreq = 0;
		launch_engine_data->emulate_dsi_cart_read = 0;
		return;
	}

	set_default_val(&launch_engine_data->scfgUnlock, DEFAULT_SCFGUNLOCK_DS, DEFAULT_SCFGUNLOCK_DSI);
	set_default_val(&launch_engine_data->sdaccess, DEFAULT_SDACCESS_DS, DEFAULT_SDACCESS_DSI);
	set_default_val(&launch_engine_data->twlmode, DEFAULT_TWLMODE_DS, DEFAULT_TWLMODE_DSI);
	set_default_val(&launch_engine_data->twlclk, DEFAULT_TWLCLK_DS, DEFAULT_TWLCLK_DSI);
	set_default_val(&launch_engine_data->twlvram, DEFAULT_TWLVRAM_DS, DEFAULT_TWLVRAM_DSI);
	set_default_val(&launch_engine_data->twltouch, DEFAULT_TWLTOUCH_DS, DEFAULT_TWLTOUCH_DSI);
	set_default_val(&launch_engine_data->soundFreq, DEFAULT_SOUNDFREQ_DS, DEFAULT_SOUNDFREQ_DSI);
}

static void do_card_read_header(uintptr_t nds_header_ptr, size_t size_of_buffer, bool do_on_arm7, bool emulate_dsi) {
	if(!do_on_arm7) {
		// Set the owner to ARM9 for reading
		if(sysGetCardOwner() != BUS_OWNER_ARM9)
			sysSetCardOwner(BUS_OWNER_ARM9);
		customHeaderRead((tDSiHeader*)nds_header_ptr, emulate_dsi);
		return;
	}

	// Set the owner to ARM7 for reading
	if(sysGetCardOwner() != BUS_OWNER_ARM7)
		sysSetCardOwner(BUS_OWNER_ARM7);

	// Ensure nothing is queued...
	while(fifoCheckValue32(FIFO_USER_02))
		fifoGetValue32(FIFO_USER_02);

	// Send the address
	fifoSendValue32(FIFO_USER_03, nds_header_ptr);
	// Send the header read command
	fifoSendValue32(FIFO_USER_02, emulate_dsi ? 2 : 0);

	// Check for an answer
	while(!fifoCheckValue32(FIFO_USER_02));
	while(fifoCheckValue32(FIFO_USER_02))
		fifoGetValue32(FIFO_USER_02);

	// Ensure the data is properly accessible
	DC_InvalidateRange((uint8_t*)nds_header_ptr, size_of_buffer);
}

static bool is_read_header_right() {
	return ndsHeader.ndshdr.headerCRC16 == swiCRC16(0xFFFF, (void*)&ndsHeader.ndshdr, 0x15E);
}

static void cartridge_read_header_data_total(bool emulateDSi, bool has_debugger_host_support) {
	do_card_read_header((uintptr_t)&ndsHeader, sizeof(ndsHeader), false, emulateDSi);
	if(is_read_header_right())
		return;
	cart_reset(has_debugger_host_support);
	do_card_read_header((uintptr_t)&ndsHeader, sizeof(ndsHeader), false, emulateDSi);
}

bool is_card_ready(bool do_read, bool emulateDSi, bool has_debugger_host_support) {
	if(do_read)
		cartridge_read_header_data_total(emulateDSi, has_debugger_host_support);
	bool is_ready = is_read_header_right();
	if(!is_ready)
		return is_ready;
	// Wait for card to stablize before continuing
	wait_vblanks(10);
	return is_ready;
}

static void populate_settings_options(bool is_3ds, bool is_on_debugger) {
	num_available_settings = 0;
	bool is_ds = !isDSiMode();
	bool is_dsi = isDSiMode() && (!is_3ds);

	for(size_t i = 0; i < NUM_TOTAL_POSSIBLE_SETTINGS; i++) {
		if(is_ds && (!settings_list[i]->ds_usable))
			continue;
		if(is_dsi && (!settings_list[i]->dsi_usable))
			continue;
		if(is_3ds && (!settings_list[i]->_3ds_usable))
			continue;
		if((!is_on_debugger) && settings_list[i]->debugger_specific)
			continue;
		available_settings[num_available_settings++] = settings_list[i]->setting_ptr;
	}
}

static int** get_settings_options(size_t* size_to_set) {
	*size_to_set = num_available_settings;
	return available_settings;
}

static bool are_top_arrows_displayed(size_t size_settings, size_t cursor_start_pos) {
	if(size_settings <= NUM_MAX_OPTIONS_DISPLAYED)
		return false;

	return cursor_start_pos != 0;
}

static bool are_bottom_arrows_displayed(size_t size_settings, size_t cursor_start_pos) {
	if(size_settings <= NUM_MAX_OPTIONS_DISPLAYED)
		return false;

	size_t max_displayable_options = NUM_MAX_OPTIONS_DISPLAYED;

	// Technically a bit repetitive, but allows me to reuse the code...
	if(are_top_arrows_displayed(size_settings, cursor_start_pos))
		max_displayable_options -= 1;

	return (cursor_start_pos + max_displayable_options) < size_settings;
}

static size_t get_actually_displayable_options(size_t size_settings, size_t cursor_start_pos) {
	if(size_settings <= NUM_MAX_OPTIONS_DISPLAYED)
		return size_settings;

	size_t max_displayable_options = NUM_MAX_OPTIONS_DISPLAYED;

	// Technically a bit repetitive, but allows me to reuse the code...
	if(are_top_arrows_displayed(size_settings, cursor_start_pos))
		max_displayable_options -= 1;

	// Technically a bit repetitive, but allows me to reuse the code...
	if(are_bottom_arrows_displayed(size_settings, cursor_start_pos))
		max_displayable_options -= 1;

	return max_displayable_options;
}

static void update_console_x_pos() {
	int x = 0;
	int y = 0;
	consoleGetCursor(NULL, &x, &y);
	consoleSetCursor(NULL, SETTING_OPTIONS_VALUE_X_POSITION, y);
}

void print_setting_option_three(int value, const char* option_name, const char* off_value, const char* on_value, const char* force_value, const char* default_value) {
	PRINT_FUNCTION(option_name);
	PRINT_FUNCTION(":");
	update_console_x_pos();
	if(value == DEFAULT_VALUE_GENERIC)
		PRINT_FUNCTION(default_value);
	else if(value == 0)
		PRINT_FUNCTION(off_value);
	else if(value == 1)
		PRINT_FUNCTION(on_value);
	else
		PRINT_FUNCTION(force_value);
}

void print_setting_option_three_default(int value, const char* option_name, const char* off_value, const char* on_value, const char* force_value) {
	print_setting_option_three(value, option_name, off_value, on_value, force_value, "Default");
}

void print_setting_option(int value, const char* option_name, const char* off_value, const char* on_value, const char* default_value) {
	PRINT_FUNCTION(option_name);
	PRINT_FUNCTION(":");
	update_console_x_pos();
	if(value == DEFAULT_VALUE_GENERIC)
		PRINT_FUNCTION(default_value);
	else if(value == 0)
		PRINT_FUNCTION(off_value);
	else
		PRINT_FUNCTION(on_value);
}

void print_setting_option_default(int value, const char* option_name, const char* off_value, const char* on_value) {
	print_setting_option(value, option_name, off_value, on_value, "Default");
}

static void print_language_to_console(int* language_selected) {
	if(((*language_selected) < DEFAULT_VALUE_GENERIC) || ((*language_selected) >= NUM_LANGUAGES_DS))
		*language_selected = DEFAULT_VALUE_GENERIC;
	PRINT_FUNCTION("Language:");
	update_console_x_pos();
	PRINT_FUNCTION(languages_strings[(*language_selected) + 1]);
}

static void print_reboot_option_to_console(int* option_selected, bool is_manual) {
	if(((*option_selected) < 0) || ((*option_selected) >= REBOOT_LAUNCHER_KIND_NUM_OPTIONS))
		*option_selected = REBOOT_LAUNCHER_KIND_DO_NOTHING;
	if(!is_manual) {
		if((*option_selected) == REBOOT_LAUNCHER_KIND_DO_NOTHING)
			PRINT_FUNCTION("No Cart Boot:");
		else
			PRINT_FUNCTION("No Cart Boot: Go");
	}
	else
		PRINT_FUNCTION("Press A:  Reboot");
	update_console_x_pos();
	PRINT_FUNCTION(reboot_options_strings[*option_selected]);
}

void print_data(uint16_t devunit_type, struct all_options_data_t* all_options_data, bool can_save, bool is_3ds, bool has_debugger_host_support) {
	swiWaitForVBlank();
	consoleClear();
	int ram_size = 4;
	if(isDSiMode()) {
		if(is_3ds)
			PRINT_FUNCTION ("3DS - ");
		else
			PRINT_FUNCTION ("DSi - ");
		ram_size = 16;
	}
	else
		PRINT_FUNCTION ("DS - ");
	if(isRAMDoubled())
		ram_size *= 2;

	PRINT_FUNCTION ("%dMB RAM", ram_size);
	if(devunit_type)
		PRINT_FUNCTION (" - Dev\n");
	else
		PRINT_FUNCTION (" - Retail\n");
	if(has_debugger_host_support)
		PRINT_FUNCTION ("(Connected to PC host)\n");
	PRINT_FUNCTION ("Please insert a DS cartridge.\n");
	PRINT_FUNCTION ("X/Y/L/R: Update Information.\n");
	PRINT_FUNCTION ("START: Try to launch the game.\n");

	PRINT_FUNCTION ("                      v " VERSION_STR "\n");
	bool success = true;
	if(*(u32*)&ndsHeader == 0xffffffff)
		success = false;
	if(!is_read_header_right())
		success = false;
	char name[256];
	sprintf(&name[0], "----");
	if(success) {
		memcpy(&name[0], &ndsHeader.ndshdr.gameCode[0], 4);
		name[4] = 0x00;
	}
	PRINT_FUNCTION("ID: %s", name);
	if(success) {
		if(is_dsi_cartridge())
			PRINT_FUNCTION(" - DSi Cart");
		else
			PRINT_FUNCTION(" - DS Cart");
	}
	sprintf(&name[0], "------------");
	if(success) {
		memcpy(&name[0], &ndsHeader.ndshdr.gameTitle[0], 12);
		name[12] = 0x00;
	}
	PRINT_FUNCTION("\nName: %s\n", name);

	PRINT_FUNCTION("Settings:");

	size_t size_settings = 0;
	int **settings_options = get_settings_options(&size_settings);
	size_t displayable_settings = get_actually_displayable_options(size_settings, all_options_data->cursor_start_pos);

	if(are_top_arrows_displayed(size_settings, all_options_data->cursor_start_pos))
		PRINT_FUNCTION("\n            ^^^^^");

	for(size_t i = 0; i < displayable_settings; i++) {
		PRINT_FUNCTION("\n ");
		size_t option_pos = all_options_data->cursor_start_pos + i;
		if(((size_t)all_options_data->cursor_index) == option_pos)
			PRINT_FUNCTION("<");
		else
			PRINT_FUNCTION(" ");
		if(settings_options[option_pos] == (&all_options_data->all_saved_data.launch_engine_data.twlmode))
			print_setting_option_three_default(*settings_options[option_pos], "DS/DSi Mode", "DS", "DSi", "Force DSi");
		else if(settings_options[option_pos] == (&all_options_data->all_saved_data.launch_engine_data.twlclk))
			print_setting_option_default(*settings_options[option_pos], "CPU Speed", "67MHz", "133MHz");
		else if(settings_options[option_pos] == (&all_options_data->all_saved_data.launch_engine_data.twlvram))
			print_setting_option_default(*settings_options[option_pos], "VRAM Boost", "Off", "On");
		else if(settings_options[option_pos] == (&all_options_data->all_saved_data.launch_engine_data.twltouch))
			print_setting_option_default(*settings_options[option_pos], "Touchscreen", "DS", "DSi");
		else if(settings_options[option_pos] == (&all_options_data->all_saved_data.launch_engine_data.sdaccess))
			print_setting_option_default(*settings_options[option_pos], "SD Access", "Off", "On");
		else if(settings_options[option_pos] == (&all_options_data->all_saved_data.launch_engine_data.soundFreq))
			print_setting_option_default(*settings_options[option_pos], "Sound Freq.", "32KHz", "48KHz");
		else if(settings_options[option_pos] == (&all_options_data->all_saved_data.launch_engine_data.scfgUnlock))
			print_setting_option_default(*settings_options[option_pos], "SCFG", "Locked", "Unlocked");
		else if(settings_options[option_pos] == (&all_options_data->all_saved_data.launch_engine_data.sleepMode))
			print_setting_option_default(*settings_options[option_pos], "Sleep", "Off", "On");
		else if(settings_options[option_pos] == (&all_options_data->all_saved_data.launch_engine_data.runCardEngine))
			print_setting_option_default(*settings_options[option_pos], "CardEngine", "Disabled", "Allowed");
		else if(settings_options[option_pos] == (&all_options_data->all_saved_data.launch_engine_data.redirectPowerButton))
			print_setting_option_default(*settings_options[option_pos], "Power Button", "Main menu", "Reset game");
		else if(settings_options[option_pos] == (&all_options_data->all_saved_data.launch_engine_data.language))
			print_language_to_console(settings_options[option_pos]);
		else if(settings_options[option_pos] == (&all_options_data->all_saved_data.autoboot))
			print_setting_option_default(*settings_options[option_pos], "Autoboot", "Off", "On");
		else if(settings_options[option_pos] == (&all_options_data->save_to_filepath)) {
			if(can_save)
				print_setting_option_default(*settings_options[option_pos], "Save default to", "SD", "NAND");
			else
				PRINT_FUNCTION("Impossible to save default");
		}
		else if(settings_options[option_pos] == (&all_options_data->all_saved_data.launch_engine_data.cartridge_read_type))
			print_setting_option(*settings_options[option_pos], "Cartridge Type", "Regular", "Emulated", "Auto-detect");
		else if(settings_options[option_pos] == (&all_options_data->reset_to_defaults))
			print_setting_option(*settings_options[option_pos], "Reset Settings", "to DS mode", "to DSi mode", "to Default");
		else if(settings_options[option_pos] == (&all_options_data->all_saved_data.launch_engine_data.emulate_dsi_cart_read))
			print_setting_option_default(*settings_options[option_pos], "Cartridge Read", "Emulate DS", "Emulate DSi");
		else if(settings_options[option_pos] == (&all_options_data->all_saved_data.boot_to_launcher_no_cart))
			print_reboot_option_to_console(settings_options[option_pos], false);
		else if(settings_options[option_pos] == (&all_options_data->manual_boot_to_launcher))
			print_reboot_option_to_console(settings_options[option_pos], true);
		if(((size_t)all_options_data->cursor_index) == option_pos)
			PRINT_FUNCTION(">");
	}

	if(are_bottom_arrows_displayed(size_settings, all_options_data->cursor_start_pos))
		PRINT_FUNCTION("\n            vvvvv");
}

static bool write_data_to_path(const char* filepath, struct all_options_data_t* all_options_data) {
	FILE* file_write = fopen_mkdir(filepath, "wb");

	if(!file_write)
		return false;

	all_options_data->all_saved_data.version = SAVED_VERSION;
	fwrite(&all_options_data->all_saved_data, 1, sizeof(struct all_saved_data_t), file_write);
	fclose(file_write);
	return true;
}

static bool read_data_from_path(const char* filepath, struct all_options_data_t* all_options_data) {
	FILE* file_read = fopen(filepath, "rb");

	if(!file_read)
		return false;

	size_t read_data = fread(&all_options_data->all_saved_data, 1, sizeof(struct all_saved_data_t), file_read);

	fclose(file_read);

	if(read_data != sizeof(struct all_saved_data_t)) {
		// Try reading v1 data regardless...
		if((read_data != sizeof(struct all_saved_data_t_1_0)) && (read_data != sizeof(struct all_saved_data_t_1_1)) && (read_data != sizeof(struct all_saved_data_t_1_2))  && (read_data != sizeof(struct all_saved_data_t_1_3))) {
			reset_all_options_data(all_options_data);
			return false;
		}
	}

	uint16_t main_and_sub_version = all_options_data->all_saved_data.version >> 16;

	if(main_and_sub_version != (SAVED_VERSION >> 16)) {
		// For now, accept v0 and v1... The data is properly formatted at the start
		// of the file...
		bool converted_to_latest = false;
		if((main_and_sub_version == OLD_LAUNCH_ENGINE_DATA_V0) || (main_and_sub_version == OLD_LAUNCH_ENGINE_DATA_V1))
			convert_saved_data_t0_t1_to_t1_1((struct all_saved_data_t_1_1*)&all_options_data->all_saved_data);
		if(main_and_sub_version <= OLD_LAUNCH_ENGINE_DATA_V1_1)
			convert_saved_data_t1_1_to_t1_2(&all_options_data->all_saved_data);
		if(main_and_sub_version <= OLD_LAUNCH_ENGINE_DATA_V1_2)
			convert_saved_data_t1_2_to_t1_3(&all_options_data->all_saved_data);
		if(main_and_sub_version <= OLD_LAUNCH_ENGINE_DATA_V1_3) {
			convert_saved_data_t1_3_to_t1_4(&all_options_data->all_saved_data);
			converted_to_latest = true;
		}

		if(!converted_to_latest) {
			reset_all_options_data(all_options_data);
			return false;
		}
	}

	return true;
}

static void fix_data_x_val_default(int* value, int num_values) {
	if((*value) < DEFAULT_VALUE_GENERIC)
		*value = num_values - 1;
	if((*value) >= num_values)
		*value = DEFAULT_VALUE_GENERIC;
}

static void fix_data_two_val_default(int* value) {
	fix_data_x_val_default(value, 2);
}

static void fix_data_bool_val(int* value) {
	if((*value) < 0)
		*value = 1;
	if((*value) > 1)
		*value = 0;
}

static void fix_data_reboot_val(int* value, bool is_3ds, bool allow_zero) {
	int min = 0;
	if(!allow_zero)
		min = 1;
	if((*value) < min)
		*value = get_max_reboot_launcher_kind(is_3ds);
	if((*value) > get_max_reboot_launcher_kind(is_3ds))
		*value = min;
}

static void input_processing(u32 curr_keys, struct all_options_data_t* all_options_data, bool has_sd_access, bool has_nand_access, bool is_3ds, bool has_debugger_host_support, std::string &base_title_nand_path) {
	if((curr_keys & KEY_X) || (curr_keys & KEY_Y) || (curr_keys & KEY_L) || (curr_keys & KEY_R))
		cartridge_read_header_data_total(all_options_data->all_saved_data.launch_engine_data.emulate_dsi_cart_read, has_debugger_host_support);

	int old_emulate_dsi_cart_read = all_options_data->all_saved_data.launch_engine_data.emulate_dsi_cart_read;

	size_t size_settings = 0;
	int **settings_options = get_settings_options(&size_settings);
	size_t displayable_settings = get_actually_displayable_options(size_settings, all_options_data->cursor_start_pos);

	if(curr_keys & KEY_UP)
		all_options_data->cursor_index -= 1;
	if(curr_keys & KEY_DOWN)
		all_options_data->cursor_index += 1;
	if(all_options_data->cursor_index < 0)
		all_options_data->cursor_index = size_settings - 1;
	if(((size_t)all_options_data->cursor_index) >= size_settings)
		all_options_data->cursor_index = 0;

	// Handle scrolling menu here...
	if(((size_t)all_options_data->cursor_index) <= all_options_data->cursor_start_pos) {
		all_options_data->cursor_start_pos = all_options_data->cursor_index;
		// Handle case of going up and reaching the top.
		if(all_options_data->cursor_start_pos == 1)
			all_options_data->cursor_start_pos = 0;
	}
	if(((size_t)all_options_data->cursor_index) >= (all_options_data->cursor_start_pos + displayable_settings))
		all_options_data->cursor_start_pos = all_options_data->cursor_index - (displayable_settings - 1);
	// Since this can change how many options can be displayed, do it twice...
	displayable_settings = get_actually_displayable_options(size_settings, all_options_data->cursor_start_pos);
	if(((size_t)all_options_data->cursor_index) >= (all_options_data->cursor_start_pos + displayable_settings))
		all_options_data->cursor_start_pos = all_options_data->cursor_index - (displayable_settings - 1);

	if(curr_keys & KEY_LEFT)
		*settings_options[all_options_data->cursor_index] -= 1;
	if(curr_keys & KEY_RIGHT)
		*settings_options[all_options_data->cursor_index] += 1;
	if(curr_keys & KEY_A)
		*settings_options[all_options_data->cursor_index] += 1;
	if((curr_keys & KEY_LEFT) || (curr_keys & KEY_RIGHT) || (curr_keys & KEY_A)) {
		int i = all_options_data->cursor_index;
		if(settings_options[i] == (&all_options_data->all_saved_data.launch_engine_data.twlmode))
			fix_data_x_val_default(settings_options[i], 3);
		else if(settings_options[i] == (&all_options_data->all_saved_data.launch_engine_data.twlclk))
			fix_data_two_val_default(settings_options[i]);
		else if(settings_options[i] == (&all_options_data->all_saved_data.launch_engine_data.twlvram))
			fix_data_two_val_default(settings_options[i]);
		else if(settings_options[i] == (&all_options_data->all_saved_data.launch_engine_data.twltouch))
			fix_data_two_val_default(settings_options[i]);
		else if(settings_options[i] == (&all_options_data->all_saved_data.launch_engine_data.sleepMode))
			fix_data_bool_val(settings_options[i]);
		else if(settings_options[i] == (&all_options_data->all_saved_data.launch_engine_data.sdaccess))
			fix_data_two_val_default(settings_options[i]);
		else if(settings_options[i] == (&all_options_data->all_saved_data.launch_engine_data.soundFreq))
			fix_data_two_val_default(settings_options[i]);
		else if(settings_options[i] == (&all_options_data->all_saved_data.launch_engine_data.scfgUnlock))
			fix_data_two_val_default(settings_options[i]);
		else if(settings_options[i] == (&all_options_data->all_saved_data.launch_engine_data.cartridge_read_type))
			fix_data_two_val_default(settings_options[i]);
		else if(settings_options[i] == (&all_options_data->all_saved_data.launch_engine_data.language))
			fix_data_x_val_default(settings_options[i], NUM_LANGUAGES_DS);
		else if(settings_options[i] == (&all_options_data->all_saved_data.launch_engine_data.runCardEngine))
			fix_data_bool_val(settings_options[i]);
		else if(settings_options[i] == (&all_options_data->all_saved_data.launch_engine_data.redirectPowerButton))
			fix_data_bool_val(settings_options[i]);
		else if(settings_options[i] == (&all_options_data->all_saved_data.autoboot))
			fix_data_bool_val(settings_options[i]);
		else if(settings_options[i] == (&all_options_data->all_saved_data.launch_engine_data.emulate_dsi_cart_read))
			fix_data_bool_val(settings_options[i]);
		else if(settings_options[i] == (&all_options_data->all_saved_data.boot_to_launcher_no_cart))
			fix_data_reboot_val(settings_options[i], is_3ds, true);
		else if(settings_options[i] == (&all_options_data->manual_boot_to_launcher))
			fix_data_reboot_val(settings_options[i], is_3ds, false);
	}
	if((curr_keys & KEY_LEFT) || (curr_keys & KEY_RIGHT)) {
		int i = all_options_data->cursor_index;
		if(settings_options[i] == (&all_options_data->save_to_filepath)) {
			if(!has_nand_access)
				*settings_options[i] = 0;
			else if(!has_sd_access)
				*settings_options[i] = 1;
			else
				fix_data_bool_val(settings_options[i]);
		}
		if(settings_options[i] == (&all_options_data->reset_to_defaults)) {
			if(!isDSiMode())
				*settings_options[i] = DEFAULT_VALUE_GENERIC;
			else
				fix_data_two_val_default(settings_options[i]);
		}
	}
	if(curr_keys & KEY_A) {
		int i = all_options_data->cursor_index;
		if(settings_options[i] == (&all_options_data->save_to_filepath)) {
			// Undo generic "to the right" from general code above
			*settings_options[i] -= 1;
			if(has_sd_access && ((*settings_options[i]) == 0)) {
				swiWaitForVBlank();
				PRINT_FUNCTION("Saving to SD...");
				write_data_to_path(FILENAME_APP_DATA, all_options_data);
			}
			if(has_nand_access && ((*settings_options[i]) == 1) && (base_title_nand_path != "")) {
				swiWaitForVBlank();
				PRINT_FUNCTION("Saving to NAND...");
				nand_WriteProtect(false);
				write_data_to_path((base_title_nand_path + FILENAME_NAND_APP_DATA_APPEND).c_str(), all_options_data);
				nand_WriteProtect(true);
			}
		}
		if(settings_options[i] == (&all_options_data->reset_to_defaults)) {
			// Undo generic "to the right" from general code above
			*settings_options[i] -= 1;
			if(*settings_options[i] == 0)
				reset_launch_engine_data_to_dsx(&all_options_data->all_saved_data.launch_engine_data, true);
			else if(*settings_options[i] == 1)
				reset_launch_engine_data_to_dsx(&all_options_data->all_saved_data.launch_engine_data, false);
			else
				reset_all_saved_data(&all_options_data->all_saved_data);
			all_options_data->manual_boot_to_launcher = REBOOT_LAUNCHER_KIND_LAUNCHER;
		}
		if(settings_options[i] == (&all_options_data->manual_boot_to_launcher)) {
			// Undo generic "to the right" from general code above
			all_options_data->manual_boot_to_launcher -= 1;
			if(all_options_data->manual_boot_to_launcher == 0)
				all_options_data->manual_boot_to_launcher = get_max_reboot_launcher_kind(is_3ds);
			reboot_to_launcher(is_3ds, all_options_data->manual_boot_to_launcher);
		}
	}

	if(old_emulate_dsi_cart_read != all_options_data->all_saved_data.launch_engine_data.emulate_dsi_cart_read) {
		// Needed, as it changes completely how it's read...
		cart_reset(has_debugger_host_support);
		cartridge_read_header_data_total(all_options_data->all_saved_data.launch_engine_data.emulate_dsi_cart_read, has_debugger_host_support);
	}
}

static bool are_same_strings_with_trailing_0s(const char* base, const char* cmp, size_t max_size) {
	size_t base_len = strnlen(base, max_size);
	if(base_len != strnlen(cmp, max_size))
		return false;
	if(memcmp(base, cmp, base_len) != 0)
		return false;
	for(size_t i = base_len; i < max_size; i++)
		if(base[i] != '\0')
			return false;
	return true;
}

static bool has_been_booted_from_sd(const char* app_filepath) {
	size_t app_filepath_len = strlen(app_filepath);
	const char sd_base_path[] = "sd:/";
	const char sdmc_base_path[] = "sdmc:/";
	size_t sd_base_path_len = strlen(sd_base_path);
	size_t sdmc_base_path_len = strlen(sdmc_base_path);
	if(app_filepath_len < sd_base_path_len)
		return false;
	if(memcmp(app_filepath, sd_base_path, sd_base_path_len) == 0)
		return true;
	if(app_filepath_len < sdmc_base_path_len)
		return false;
	if(memcmp(app_filepath, sdmc_base_path, sdmc_base_path_len) == 0)
		return true;
	return false;
}

static bool has_been_booted_from_nand(const char* app_filepath) {
	size_t app_filepath_len = strlen(app_filepath);
	const char nand_base_path[] = "nand:/title/";
	size_t nand_base_path_len = strlen(nand_base_path);
	if(app_filepath_len < nand_base_path_len)
		return false;
	if(memcmp(app_filepath, nand_base_path, nand_base_path_len) != 0)
		return false;
	const char app_extension[] = ".app";
	size_t app_extension_len = strlen(app_extension);
	return memcmp(app_filepath + (app_filepath_len - app_extension_len), app_extension, app_extension_len) == 0;
}

static bool has_been_booted_from_unlaunch(bool is_3ds) {
	if((!isDSiMode()) || is_3ds)
		return false;

	for(size_t i = 0; i < sizeof(unlaunch_first_bytes_check); i++)
		if(UNLAUNCH_CHECK_POS[i] != unlaunch_first_bytes_check[i])
			return false;
	return true;
}

static std::string get_base_title_nand_path(const char* app_filepath) {
	size_t app_filepath_len = strlen(app_filepath);
	const char content_base_path[] = "/content/";
	size_t content_path_len = strlen(content_base_path);

	int second_last_pos_sep = -2;
	int last_pos_sep = -1;
	for(size_t i = 0; i < app_filepath_len; i++) {
		if(app_filepath[i] == '/') {
			second_last_pos_sep = last_pos_sep;
			last_pos_sep = (size_t)i;
		}
	}

	if(second_last_pos_sep <= 0)
		return "";

	if(memcmp(app_filepath + second_last_pos_sep, content_base_path, content_path_len) != 0)
		return "";

	return std::string(app_filepath, second_last_pos_sep + 1);
}

static void clean_cheat_data(uintptr_t cheat_data_address) {
	memset((void*)cheat_data_address, 0, 0x8000);
	*((u32*)cheat_data_address) = 0xCF000000;
}

static void read_hwinfo_launcher_data(char* string_to_check_for) {
	const char filepath[] = "nand:/sys/HWINFO_S.dat";

	if(access(filepath, F_OK) != 0)
		return;

	FILE* file_read = fopen(filepath, "rb");

	if(!file_read)
		return;

	const int hwinfo_important_data_size = 0xA4;
	uint8_t data_hwinfo[hwinfo_important_data_size];
	size_t read_data = fread(data_hwinfo, 1, hwinfo_important_data_size, file_read);

	fclose(file_read);

	if(read_data < hwinfo_important_data_size)
		return;

	for(int i = 0; i < 4; i++)
		string_to_check_for[i] = data_hwinfo[0xA4 - (i + 1)];
}


static void populate_path_launcher_initial(unlaunch_path_data_s* unlaunch_path_data, const char* string_to_check_for) {
	memset(unlaunch_path_data->path, 0, MAX_UNLAUNCH_PATH_SIZE + 1);
	unlaunch_path_data->path_size = 0;

	const char base_path[] = "nand:/title/00030017/";
	memcpy(unlaunch_path_data->path, base_path, strlen(base_path));
	unlaunch_path_data->path_size = strlen(base_path);

	for(int i = 0; i < 4; i++) {
		for(int j = 0; j < 2; j++) {
			uint8_t nybble = (string_to_check_for[i] >> (4 * (1 - j))) & 0xF;
			char to_add = '0';
			if(nybble < 0xA)
				to_add += nybble;
			else
				to_add = 'a' + (nybble - 0xA);
			unlaunch_path_data->path[unlaunch_path_data->path_size++] = to_add;
		}
	}

	const char added_path[] = "/content/";
	memcpy(unlaunch_path_data->path + unlaunch_path_data->path_size, added_path, strlen(added_path));
	unlaunch_path_data->path_size += strlen(added_path);
}

static bool find_launcher_path(unlaunch_path_data_s* unlaunch_path_data, const char* string_to_check_for) {
	populate_path_launcher_initial(unlaunch_path_data, string_to_check_for);
	if(access((const char*)unlaunch_path_data->path, F_OK) != 0)
		return false;

	DIR* dir;
	struct dirent* ent;
	dir = opendir((const char*)unlaunch_path_data->path);
	if(dir == NULL)
		return false;

	ent = readdir(dir);
	while(ent != NULL) {
		const char target[] = "********.app";
		bool matches = strlen(target) == strnlen(ent->d_name, strlen(target) + 1);
		if(matches) {
			for(size_t i = 0; i < strlen(target); i++) {
				if(target[i] != '*') {
					if(target[i] != ent->d_name[i]) {
						matches = false;
						break;
					}
				}
			}
		}
		if(matches) {
			memcpy(unlaunch_path_data->path + unlaunch_path_data->path_size, ent->d_name, strlen(ent->d_name));
			unlaunch_path_data->path_size += strlen(ent->d_name);
			// Check everything is okay one final time...
			if(access((const char*)unlaunch_path_data->path, F_OK) == 0) {
				closedir(dir);
				return true;
			}
		}

		ent = readdir(dir);
	}
	closedir(dir);

	return false;
}

static void populate_unlaunch_path_data_launcher(unlaunch_path_data_s* unlaunch_path_data) {
	if(!unlaunch_path_data->should_do_unlaunch)
		return;

	// This is fine because BlocksDS protects the second access, if it is
	// a second access at all...
	if((!nandInit(true)) || (access("nand:/", F_OK) != 0)) {
		unlaunch_path_data->should_do_unlaunch = false; // Error out if no NAND access...
		return;
	}

	char string_to_check_for[] = "HNAA";

	read_hwinfo_launcher_data(string_to_check_for);

	// Normally this is where is should end...
	if(find_launcher_path(unlaunch_path_data, string_to_check_for))
		return;

	if(find_launcher_path(unlaunch_path_data, "HNAJ"))
		return;

	if(find_launcher_path(unlaunch_path_data, "HNAP"))
		return;

	if(find_launcher_path(unlaunch_path_data, "HNAE"))
		return;

	if(find_launcher_path(unlaunch_path_data, "HNAU"))
		return;

	if(find_launcher_path(unlaunch_path_data, "HNAK"))
		return;

	if(find_launcher_path(unlaunch_path_data, "HNAC"))
		return;

	if(find_launcher_path(unlaunch_path_data, "HNAA"))
		return;

	// No valid launcher was found...
	unlaunch_path_data->should_do_unlaunch = false;
}

static void populate_unlaunch_check_option(unlaunch_path_data_s* unlaunch_path_data, const char* in_path) {
	if(!unlaunch_path_data->should_do_unlaunch)
		return;

	size_t str_size = strnlen(in_path, MAX_UNLAUNCH_PATH_SIZE + 1);

	if((str_size == 0) || (str_size == (MAX_UNLAUNCH_PATH_SIZE + 1))) {
		unlaunch_path_data->should_do_unlaunch = false; // Error out if path issue...
		return;
	}

	memset(unlaunch_path_data->path, 0, MAX_UNLAUNCH_PATH_SIZE + 1);
	memcpy(unlaunch_path_data->path, in_path, str_size);

	for(size_t i = 0; i < str_size; i++)
		if((unlaunch_path_data->path[i] == '\n') || (unlaunch_path_data->path[i] == '\r'))
			unlaunch_path_data->path[i] = '\0';

	unlaunch_path_data->path_size = strlen((const char*)unlaunch_path_data->path);

	if(unlaunch_path_data->path_size == 0) {
		unlaunch_path_data->should_do_unlaunch = false; // Error out if path issue...
		return;
	}

	if(strcmp((const char*)unlaunch_path_data->path, "cart:") == 0) // Allowed
		return;
	if(strcmp((const char*)unlaunch_path_data->path, "menu:") == 0) // Allowed
		return;
	if(strcmp((const char*)unlaunch_path_data->path, "sett:") == 0) // Allowed
		return;
	if(strcmp((const char*)unlaunch_path_data->path, "wifi:") == 0) // Allowed
		return;

	if(strncmp((const char*)unlaunch_path_data->path, "nand:/", strlen("nand:/")) == 0) {
		if((!nandInit(true)) || (access("nand:/", F_OK) != 0)) {
			unlaunch_path_data->should_do_unlaunch = false; // Error out if issue accessing NAND...
			return;
		}
	}

	if(strncmp((const char*)unlaunch_path_data->path, "sd:/", strlen("sd:/")) == 0) {
		if((!fatInitDefault()) || (access("sd:/", F_OK) != 0)) {
			unlaunch_path_data->should_do_unlaunch = false; // Error out if issue accessing NAND...
			return;
		}
	}

	if(access((const char*)unlaunch_path_data->path, F_OK) != 0) {
		unlaunch_path_data->should_do_unlaunch = false; // Error out if file issue...
		return;
	}
}

static void populate_unlaunch_path_data_filemenu(unlaunch_path_data_s* unlaunch_path_data) {
	populate_unlaunch_check_option(unlaunch_path_data, "menu:");
}

static void populate_unlaunch_path_data_hiya(unlaunch_path_data_s* unlaunch_path_data) {
	populate_unlaunch_check_option(unlaunch_path_data, "sd:/hiya.dsi");
}

static void populate_unlaunch_path_data_custom(unlaunch_path_data_s* unlaunch_path_data) {
	if(!unlaunch_path_data->should_do_unlaunch)
		return;

	if((!fatInitDefault()) || (access("sd:/", F_OK) != 0) || (access(UNLAUNCH_CUSTOM_FILENAME_REBOOT_PATH, F_OK) != 0)) {
		unlaunch_path_data->should_do_unlaunch = false; // Error out if no file access...
		return;
	}

	FILE* file_read = fopen(UNLAUNCH_CUSTOM_FILENAME_REBOOT_PATH, "rb");

	if(!file_read) {
		unlaunch_path_data->should_do_unlaunch = false; // Error out if file issue...
		return;
	}

	uint8_t tmp_path[MAX_UNLAUNCH_PATH_SIZE + 2];
	memset(tmp_path, 0, MAX_UNLAUNCH_PATH_SIZE + 2);
	size_t read_size = fread(tmp_path, 1, MAX_UNLAUNCH_PATH_SIZE + 2, file_read);

	if(ferror(file_read)) {
		fclose(file_read);
		unlaunch_path_data->should_do_unlaunch = false; // Error out if file reading issue...
		return;
	}

	fclose(file_read);

	if((read_size == 0) || (read_size > MAX_UNLAUNCH_PATH_SIZE)) {
		unlaunch_path_data->should_do_unlaunch = false; // Error out if path issue...
		return;
	}

	populate_unlaunch_check_option(unlaunch_path_data, (const char*)tmp_path);
}

static void reboot_to_launcher(bool is_3ds, int boot_to_launcher_no_cart_kind) {
	unlaunch_path_data_transmittable.should_do_unlaunch = false;
	if(isDSiMode() && (!is_3ds))
		unlaunch_path_data_transmittable.should_do_unlaunch = true;
	switch(boot_to_launcher_no_cart_kind) {
		case REBOOT_LAUNCHER_KIND_LAUNCHER:
			populate_unlaunch_path_data_launcher(&unlaunch_path_data_transmittable);
			break;
		case REBOOT_LAUNCHER_KIND_UNLAUNCH_MENU:
			populate_unlaunch_path_data_filemenu(&unlaunch_path_data_transmittable);
			break;
		case REBOOT_LAUNCHER_KIND_UNLAUNCH_HIYA:
			populate_unlaunch_path_data_hiya(&unlaunch_path_data_transmittable);
			break;
		case REBOOT_LAUNCHER_KIND_UNLAUNCH_CUSTOM:
			populate_unlaunch_path_data_custom(&unlaunch_path_data_transmittable);
			break;
		default:
			break;
	}

	//if(unlaunch_path_data_transmittable.should_do_unlaunch)
	//	wait_vblanks(10);

	// Ensure nothing is queued
	while(fifoCheckValue32(FIFO_USER_02))
		fifoGetValue32(FIFO_USER_02);

	// Ensure the data is properly accessible
	DC_FlushAll();
	// Enqueue the data to the ARM7.
	fifoSendValue32(FIFO_USER_03, (uintptr_t)&unlaunch_path_data_transmittable);
	// Enqueue a reboot to launcher...
	fifoSendValue32(FIFO_USER_02, 3);

	// Wait for an answer, should never come...
	while(!fifoCheckValue32(FIFO_USER_02));
	while(fifoCheckValue32(FIFO_USER_02))
		fifoGetValue32(FIFO_USER_02);
}

static bool find_argument(int argc, char **argv, const char* wanted_arg) {
	if(argc <= 1)
		return false;

	for(int i = 1; i < argc; i++)
		if(strcmp((const char*)argv[i], wanted_arg) == 0)
			return true;

	return false;
}

int main(int argc, char **argv) {
	fifoSendValue32(FIFO_PM, PM_REQ_SLEEP_DISABLE);

	reset_all_options_data(&all_options_data);
	uint16_t devunit_type = 0;

	// Reset cheat data, since we won't be using it regardless...
	clean_cheat_data(0x023F0000);
	u32 curr_keys = 0;
	bool is_first_run = true;
	do {
		if(!is_first_run)
			swiWaitForVBlank();
		scanKeys();
		curr_keys = keysHeld();
		is_first_run = false;
	} while((curr_keys & (KEY_DEBUG | KEY_SELECT)) && (!(curr_keys & KEY_B)));

	bool done = false;
	bool booted_from_nand = false;
	bool is_3ds = false;
	bool is_on_debugger = false;
	bool has_debugger_host_support = false;
	uint32_t boot_type = CARDENGINE_BOOT_TYPE_NOT_SUPPORTED;
	std::string base_title_nand_path = "";
	if((argc > 0) && isDSiMode()) {
		booted_from_nand = has_been_booted_from_nand(argv[0]);
		if(booted_from_nand)
			base_title_nand_path = get_base_title_nand_path(argv[0]);
		if(base_title_nand_path == "")
			booted_from_nand = false;
		if(booted_from_nand)
			boot_type = CARDENGINE_BOOT_TYPE_DSIWARE;
		else if(has_been_booted_from_sd(argv[0]))
			boot_type = CARDENGINE_BOOT_TYPE_SD;
	}

	volatile bool has_sd_access = false;
	volatile bool has_nand_access = false;
	if(isDSiMode()) {
		has_sd_access = fatInitDefault() && (access("sd:/", F_OK) == 0);
		has_nand_access = booted_from_nand && nandInit(true) && (access("nand:/", F_OK) == 0);
	}

	bool successful_read = false;
	bool read_from_nand = false;

	// Prioritize SD, so it's easier for users...
	if((!successful_read) && has_sd_access)
		successful_read = read_data_from_path(FILENAME_APP_DATA, &all_options_data);

	if((!successful_read) && has_nand_access) {
		successful_read = read_data_from_path((base_title_nand_path + FILENAME_NAND_APP_DATA_APPEND).c_str(), &all_options_data);
		read_from_nand = successful_read;
	}

	if(read_from_nand || (has_nand_access && (!has_sd_access)))
		all_options_data.save_to_filepath = 1;

	if(all_options_data.all_saved_data.autoboot == DEFAULT_VALUE_GENERIC)
		all_options_data.all_saved_data.autoboot = DEFAULT_AUTOBOOT;

	while(!fifoCheckValue32(FIFO_USER_01));
	uint32_t fifo_arm7 = fifoGetValue32(FIFO_USER_01);
	devunit_type = fifo_arm7 & 0xFFFF;
	is_3ds = fifo_arm7 & 0x10000;

	if(isDSiMode())
		is_on_debugger = (!is_3ds) && isRAMDoubled(); // The DSi BIOS only checks for this... And not for the devunit register
	else {
		devunit_type = isRAMDoubled() ? 1 : 0;
		is_on_debugger = isRAMDoubled(); // The BIOS also checks with a SIO handshake... I was unable to trigger it after the first one post-reset
		has_debugger_host_support = determine_isne_pc_host_support();
	}

	sysSetCardOwner(BUS_OWNER_ARM9);

	// Just disable auto reboot to launcher on 3DS as well for now...
	// May want to remove the 3DS from the check in the future.
	if((!isDSiMode()) || is_3ds)
		all_options_data.all_saved_data.boot_to_launcher_no_cart = 0;

	//if(has_been_booted_from_unlaunch(is_3ds))
	// The reality is that there is no control over how the cartridge
	// was previously read, so just reset...
	if(isDSiMode())
		cart_reset(has_debugger_host_support);

	cartridge_read_header_data_total(all_options_data.all_saved_data.launch_engine_data.emulate_dsi_cart_read, has_debugger_host_support);

	bool do_autoboot = all_options_data.all_saved_data.autoboot;
	bool do_reboot = all_options_data.all_saved_data.boot_to_launcher_no_cart;

	// For loaders that do not want to auto reboot instantly...
	if(find_argument(argc, argv, "--no_autoboot"))
		do_autoboot = false;
	if(find_argument(argc, argv, "--no_auto_reboot"))
		do_reboot = false;

	if((!(curr_keys & KEY_B)) && (do_autoboot || do_reboot)) {
		done = is_card_ready(false, all_options_data.all_saved_data.launch_engine_data.emulate_dsi_cart_read, has_debugger_host_support);
		if((!done) && do_reboot)
			reboot_to_launcher(is_3ds, all_options_data.all_saved_data.boot_to_launcher_no_cart);
		if(!do_autoboot)
			done = false;
	}

	if(done) {
		const auto& gameCode = ndsHeader.ndshdr.gameCode;
		const auto& gameTitle = ndsHeader.ndshdr.gameTitle;
		const auto& makerCode = ndsHeader.ndshdr.makercode;
		if(are_same_strings_with_trailing_0s(gameCode, __NDSHeader->gameCode, 4) && are_same_strings_with_trailing_0s(makerCode, __NDSHeader->makercode, 2) && are_same_strings_with_trailing_0s(gameTitle, __NDSHeader->gameTitle, 12))
			done = false;
	} 

	if(!done) {
		videoSetMode(MODE_0_2D);
		consoleDemoInit();
		populate_settings_options(is_3ds, is_on_debugger);
		print_data(devunit_type, &all_options_data, has_sd_access || has_nand_access, is_3ds, has_debugger_host_support);
	}
	while(!done) {
		const int repeatable_input_check = 12; // Wait for roughly 200 ms...
		int waits = repeatable_input_check;
		do {
			swiWaitForVBlank();
			scanKeys();
			curr_keys = keysDown();
			waits -= 1;
			if(waits <= 0) {
				curr_keys |= keysHeld() & (KEY_LEFT | KEY_RIGHT | KEY_UP | KEY_DOWN);
				waits = repeatable_input_check;
			}
		} while(!(curr_keys & ( KEY_X | KEY_Y | KEY_R | KEY_L | KEY_LEFT | KEY_RIGHT | KEY_UP | KEY_DOWN | KEY_A | KEY_START)));

		input_processing(curr_keys, &all_options_data, has_sd_access, has_nand_access, is_3ds, has_debugger_host_support, base_title_nand_path);
		print_data(devunit_type, &all_options_data, has_sd_access || has_nand_access, is_3ds, has_debugger_host_support);

		if(curr_keys & KEY_START) {
			done = is_card_ready(true, all_options_data.all_saved_data.launch_engine_data.emulate_dsi_cart_read, has_debugger_host_support);
		}
	}

	setup_defaults(&all_options_data.all_saved_data.launch_engine_data, is_3ds, is_on_debugger);
	runLaunchEngine(&all_options_data.all_saved_data.launch_engine_data, boot_type, ((argc > 0) && isDSiMode()) ? argv[0] : NULL, is_dsi_cartridge(), is_3ds, is_on_debugger, has_debugger_host_support);

	return 0;
}

