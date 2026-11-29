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

#include <nds.h>
#include <nds/arm7/input.h>
#include <nds/system.h>

#include "header_reader.h"
#include "reset_to_loader.h"

void VcountHandler() {
	inputGetAndSend();
}

void VblankHandler(void) {
}

// Determine if 3DS or DSi
static bool is_device_3ds() {
	bool is_3ds = false;

	uint8_t read_val = i2cReadRegister(0x4A, 0x80);
	uint8_t to_write_val = 0x10;
	if(read_val == to_write_val)
		to_write_val = 0x11;

	// Check if writing this register works
	i2cWriteRegister(0x4A, 0x80, to_write_val);
	if(i2cReadRegister(0x4A, 0x80) != to_write_val)
		is_3ds = true;

	// Restore initial register state
	i2cWriteRegister(0x4A, 0x80, read_val);
	return is_3ds;
}

void command_handler(uint32_t command) {
	uintptr_t ptr = 0;
	switch(command) {
		case 0:
			while(!fifoCheckValue32(FIFO_USER_03));
			while(fifoCheckValue32(FIFO_USER_03))
				ptr = fifoGetValue32(FIFO_USER_03);

			customHeaderRead((tDSiHeader*)ptr, false);
			fifoSendValue32(FIFO_USER_02, 0);
			break;
		case 1:
			REG_ROMCTRL = CARD_nRESET;
			fifoSendValue32(FIFO_USER_02, 1);
			break;
		case 2:
			while(!fifoCheckValue32(FIFO_USER_03));
			while(fifoCheckValue32(FIFO_USER_03))
				ptr = fifoGetValue32(FIFO_USER_03);

			customHeaderRead((tDSiHeader*)ptr, true);
			fifoSendValue32(FIFO_USER_02, 2);
			break;
		case 3:
			while(!fifoCheckValue32(FIFO_USER_03));
			while(fifoCheckValue32(FIFO_USER_03))
				ptr = fifoGetValue32(FIFO_USER_03);

			REG_MASTER_VOLUME = 0;
			int oldIME = enterCriticalSection();
			setRebootParamsToLauncher((unlaunch_path_data_s*)ptr);
			i2cWriteRegister(0x4a,0x12, i2cReadRegister(0x4a, 0x12) | 1); // 3DS - is_twl - Do not trust gbatek for this register - Thanks TuxSH!
			i2cWriteRegister(0x4a,0x70,0x01);
			i2cWriteRegister(0x4a,0x11,0x01);	// Reboot game
			leaveCriticalSection(oldIME);
			// From blocksds code, 20 ms
			swiDelay(20 * 0x20BA);
			// Technically never executed...
			fifoSendValue32(FIFO_USER_02, 3);
			break;
		default:
			break;
	}
}

int main(void) {

	// read User Settings from firmware
	readUserSettings();
	irqInit();

	// Start the RTC tracking IRQ
	//initClockIRQ();
	fifoInit();

	SetYtrigger(80);

	installSystemFIFO();
	
	irqSet(IRQ_VCOUNT, VcountHandler);
	irqSet(IRQ_VBLANK, VblankHandler);

	irqEnable( IRQ_VBLANK | IRQ_VCOUNT);

	uint16_t devunit_value = 0;
	uint8_t is_3ds = 0;
	if (isDSiMode()) {
		i2cWriteRegister(0x4A, 0x12, 0x00);		// Press power-button for auto-reset
		i2cWriteRegister(0x4A, 0x70, 0x01);		// Bootflag = Warmboot/SkipHealthSafety
		devunit_value = *((volatile uint16_t*)0x04004024);
		is_3ds = is_device_3ds() ? 1 : 0;
	}
	fifoSendValue32(FIFO_USER_01, devunit_value | (is_3ds << (sizeof(devunit_value) * 8)));
	
	while (1) {
		while(fifoCheckValue32(FIFO_USER_02))
			command_handler(fifoGetValue32(FIFO_USER_02));
		swiWaitForVBlank();
	}
}

