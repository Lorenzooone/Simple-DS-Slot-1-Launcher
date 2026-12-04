#include <nds.h>
#include "isne_comms.h"

#define BASE_WAITCNT_VAL 0x0014
#define WAITCNT_GBA_MASK 0xFF00
#ifdef ARM9
#define REG_WAITCNT REG_EXMEMCNT // Wait state Control
#else
#define REG_WAITCNT REG_EXMEMSTAT // Wait state Control
#endif

#define ISNE_HOST_WORD_KNOWN 0xDEADB00F
#define ISNE_TARGET_WORD_KNOWN 0xDEADBEEF

#define ISNE_HOST_COMMAND_RESET_SLOT1 0xAA032201
#define ISNE_HOST_COMMAND_END 0xAB052302

#define ISNE_HOST_TIMEOUT_FRAMES 180

volatile uint32_t* get_isne_buffer() {
	const size_t pos_buffer = 0x7E;
	const size_t adsram_size = 0x40000;
	return (uint32_t*)(((u8*)GBAROM) + (pos_buffer * adsram_size));
}

static void wait_vblanks(int num_vblanks) {
	for (int i = 0; i < num_vblanks; i++) { while (REG_VCOUNT!=191); while (REG_VCOUNT==191); }
}

// Determine if we are connected to a host application that can help us
// reset the slot at will, like on a DSi
bool determine_isne_pc_host_support() {
	REG_WAITCNT = (REG_WAITCNT & WAITCNT_GBA_MASK) | BASE_WAITCNT_VAL;
	vu32* data = get_isne_buffer();

	if((data[0] != ISNE_HOST_WORD_KNOWN) || (data[1] != ISNE_HOST_WORD_KNOWN))
		return false;

	data[0] = 0;
	data[1] = 0;

	if((data[0] != 0) || (data[1] != 0))
		return false;

	data[0] = ISNE_TARGET_WORD_KNOWN;
	const uint32_t expected_back = ~ISNE_TARGET_WORD_KNOWN;

	int timeout = ISNE_HOST_TIMEOUT_FRAMES;
	while(timeout >= 0) {
		wait_vblanks(1);
		timeout--;
		if(data[1] == expected_back)
			break;
	}

	if(data[1] != expected_back)
		return false;

	return true;
}

void reset_cartridge_isne_pc_host() {
	REG_WAITCNT = (REG_WAITCNT & WAITCNT_GBA_MASK) | BASE_WAITCNT_VAL;
	vu32* data = get_isne_buffer();

	data[0] = 0;
	data[1] = 0;

	if((data[0] != 0) || (data[1] != 0))
		return;

	data[0] = ISNE_HOST_COMMAND_RESET_SLOT1;

	int timeout = ISNE_HOST_TIMEOUT_FRAMES;
	while(timeout >= 0) {
		wait_vblanks(1);
		timeout--;
		if(data[1] == (~ISNE_HOST_COMMAND_RESET_SLOT1))
			break;
	}

	if(data[1] != (~ISNE_HOST_COMMAND_RESET_SLOT1))
		return;

	return;
}

void end_isne_pc_host() {
	REG_WAITCNT = (REG_WAITCNT & WAITCNT_GBA_MASK) | BASE_WAITCNT_VAL;
	vu32* data = get_isne_buffer();

	data[0] = 0;
	data[1] = 0;

	if((data[0] != 0) || (data[1] != 0))
		return;

	data[0] = ISNE_HOST_COMMAND_END;

	int timeout = ISNE_HOST_TIMEOUT_FRAMES;
	while(timeout >= 0) {
		wait_vblanks(1);
		timeout--;
		if(data[1] == (~ISNE_HOST_COMMAND_END))
			break;
	}

	if(data[1] != (~ISNE_HOST_COMMAND_END))
		return;

	return;
}
