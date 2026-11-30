#ifndef __RESET_TO_LOADER_H
#define __RESET_TO_LOADER_H

#include <stdint.h>
#include "cardengine_defs.h"

#define MAX_UNLAUNCH_PATH_SIZE 0x103

typedef struct {
	bool should_do_unlaunch;
	size_t path_size;
	uint8_t path[MAX_UNLAUNCH_PATH_SIZE + 1];
} unlaunch_path_data_s;

uint8_t* getSDResetData();
void setRebootParams(struct cardengine_main_data_t* cardengine_main_data, uint8_t* boot_path, uint8_t* reset_data);
void setRebootParamsToLauncher(unlaunch_path_data_s* unlaunch_path_data);

#endif
