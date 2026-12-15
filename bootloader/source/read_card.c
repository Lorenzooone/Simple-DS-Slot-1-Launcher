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

#include "read_card.h"

#include <nds.h>
#include <nds/card.h>
#include <string.h>

#include "tonccpy.h"
#include "encryption.h"
#include "common.h"
#include "ndsicon.h"

#include "bootloader_defs.h"
#include "isne_comms.h"

typedef union
{
	char title[4];
	u32 key;
} GameCode;

//#define DO_CHIP_ID_READ_DATA // Doesn't improve compatibility, from my tests

//#define DO_LOGO_CRC_CHECK // Doesn't work for the flashcarts that I want
//#define DO_SECAREA_CRC_CHECK // Doesn't work for the flashcarts that I want
//#define DO_SECAREA_ZEROED_CHECK // Doesn't work for the flashcarts that I want
// Works to detect unrecoverable state in some flashcarts, even if
// it is somewhat heavy of a check...
#define DO_FULL_ICON_CHECK
#define TWL_BLOWFISH_TABLE_SIZE 0x3000
#define SINGLE_ROM_REGION_SIZE 0x80000

static bool twlBlowfish = false;

static bool normalChip = false;	// As defined by GBAtek, normal chip secure area is accessed in blocks of 0x200, other chip in blocks of 0x1000
static bool dsiCompatibleChip = false; // Not all games with this are DSi, but all DSi cartridges have this to signal they support the new protocol
static u32 portFlags = 0;
static u32 headerData[0x1000/sizeof(u32)] = {0};
static u32 secureArea[CARD_SECURE_AREA_SIZE/sizeof(u32)];
static u32 secureAreaTWL[CARD_SECURE_AREA_SIZE/sizeof(u32)];

static const u8 cardSeedBytes[] = {0xE8, 0x4D, 0x5A, 0xB1, 0x17, 0x8F, 0x99, 0xD5};

//static u8* data_dump = 0x02E7FF80;
//static int data_pos = 0;

static bool ROMsupportsDsiMode(const sNDSHeaderExt* ndsHeader) {
	return (ndsHeader->unitCode > 0);
}

static u32 getRandomNumber(void) {
	return 4;	// chosen by fair dice roll.
				// guaranteed to be random.
}

static void dump_to_data_cmddata(uint8_t* cmddata) {
	/*
	for(int i = 0; i < 8; i++)
		data_dump[data_pos++] = cmddata[i];
	*/
}

static void dump_to_data_u32(uint32_t value) {
	/*
	for(int i = 0; i < 4; i++)
		data_dump[data_pos++] = (value >> (8 * i)) & 0xFF;
	*/
}

static void decryptSecureArea (u32 gameCode, u32* secureArea, card_device_key_t iCardDevice)
{
	init_keycode (gameCode, 2, 8, iCardDevice);
	crypt_64bit_down (secureArea);

	init_keycode (gameCode, 3, 8, iCardDevice);

	for (int i = 0; i < 0x200; i+= 2) {
		crypt_64bit_down (secureArea + i);
	}
}

static struct {
	unsigned int iii;
	unsigned int jjj;
	unsigned int kkkkk;
	unsigned int llll;
	unsigned int mmm;
	unsigned int nnn;
} key1data;


static void initKey1Encryption (u8* cmdData, int iCardDevice) {
	key1data.iii = getRandomNumber() & 0x00000fff;
	key1data.jjj = getRandomNumber() & 0x00000fff;
	key1data.kkkkk = getRandomNumber() & 0x000fffff;
	key1data.llll = getRandomNumber() & 0x0000ffff;
	key1data.mmm = getRandomNumber() & 0x00000fff;
	key1data.nnn = getRandomNumber() & 0x00000fff;

    if (iCardDevice) //DSi
      cmdData[7]=0x3D;	// CARD_CMD_ACTIVATE_BF2
    else
      cmdData[7]=CARD_CMD_ACTIVATE_BF;

	cmdData[6] = (u8) (key1data.iii >> 4);
	cmdData[5] = (u8) ((key1data.iii << 4) | (key1data.jjj >> 8));
	cmdData[4] = (u8) key1data.jjj;
	cmdData[3] = (u8) (key1data.kkkkk >> 16);
	cmdData[2] = (u8) (key1data.kkkkk >> 8);
	cmdData[1] = (u8) key1data.kkkkk;
	cmdData[0] = (u8) getRandomNumber();
}

// Note: cmdData must be aligned on a word boundary
static void createEncryptedCommand (u8 command, u8* cmdData, u32 block)
{
	unsigned long iii, jjj;

	if (command != CARD_CMD_SECURE_READ) {
		block = key1data.llll;
	}

	if (command == CARD_CMD_ACTIVATE_SEC) {
		iii = key1data.mmm;
		jjj = key1data.nnn;
	} else {
		iii = key1data.iii;
		jjj = key1data.jjj;
	}

	cmdData[7] = (u8) (command | (block >> 12));
	cmdData[6] = (u8) (block >> 4);
	cmdData[5] = (u8) ((block << 4) | (iii >> 8));
	cmdData[4] = (u8) iii;
	cmdData[3] = (u8) (jjj >> 4);
	cmdData[2] = (u8) ((jjj << 4) | (key1data.kkkkk >> 16));
	cmdData[1] = (u8) (key1data.kkkkk >> 8);
	cmdData[0] = (u8) key1data.kkkkk;

	crypt_64bit_up ((u32*)cmdData);

	key1data.kkkkk += 1;
}

static void cardDelay (u16 readTimeout) {
	/* Using a while loop to check the timeout,
	   so we have to wait until one before overflow.
	   This also requires an extra 1 for the timer data.
	   See GBATek for the normal formula used for card timeout.
	*/
	TIMER_DATA(0) = 0 - (((readTimeout & 0x3FFF) + 3));
	TIMER_CR(0)   = TIMER_DIV_256 | TIMER_ENABLE;
	while (TIMER_DATA(0) != 0xFFFF);

	// Clear out the timer registers
	TIMER_CR(0)   = 0;
	TIMER_DATA(0) = 0;
}

static void wait_vblanks(int num_vblanks) {
	for (int i = 0; i < num_vblanks; i++) { while (REG_VCOUNT!=191); while (REG_VCOUNT==191); }
}

static void slot_reset_off_arm9_dsi() {
	while(arm9_stateFlag != ARM9_READY);
	arm9_stateFlag = ARM9_RESET_SLOT_OFF;
	while(arm9_stateFlag != ARM9_READY);
}

static void slot_reset_dsi() {
	// Reset card slot
	disableSlot1();
	wait_vblanks(10);
	enableSlot1();
	while(REG_ROMCTRL & CARD_BUSY);
	wait_vblanks(2);
	REG_ROMCTRL = CARD_nRESET;
	slot_reset_off_arm9_dsi();
	wait_vblanks(2 + 1);
	// Wait for card to stabilize...
}

static void slot_reset_shared() {
	REG_ROMCTRL=0;
	REG_AUXSPICNT=0;
	//ioDelay2(167550);
	wait_vblanks(5 + 1);
	REG_AUXSPICNT=CARD_CR1_ENABLE|CARD_CR1_IRQ;
	REG_ROMCTRL=CARD_nRESET|CARD_SEC_SEED;
	while(REG_ROMCTRL&CARD_BUSY);
	cardReset();
	while(REG_ROMCTRL&CARD_BUSY);
}

void doChipIDRead(u32* chipID, bool* chip_read) {
	if(*chip_read)
		return;
	*chipID=cardReadID(CARD_CLK_SLOW);
	normalChip = ((*chipID) & 0x80000000) != 0; // ROM chip ID MSB
	dsiCompatibleChip = ((*chipID) & 0x40000000) != 0;
	while (REG_ROMCTRL & CARD_BUSY);
	*chip_read = true;
}

#ifdef DO_CHIP_ID_READ_DATA
static void doChipIDReadData() {
	cardParamCommand(CARD_CMD_DATA_CHIPID, 0,
		portFlags | CARD_CLK_SLOW | CARD_ACTIVATE | CARD_nRESET | CARD_BLK_SIZE(7),
		NULL, 4 / sizeof(uint32_t));
}
#endif

void switchToTwlBlowfish(sNDSHeaderExt* ndsHeader, int* cartridgeType, bool emulate_dsi, bool has_debugger_host_support, u32* chipID) {
	if (twlBlowfish || (!ROMsupportsDsiMode(ndsHeader))) return;

	// Used for dumping the DSi arm9i/7i binaries

	u32 portFlagsKey1, portFlagsSecRead;
	int secureBlockNumber;
	int i;
	u32 oldChipID = *chipID;
	u32 ownChipID = 0;
	bool chip_read = false;
	u8 cmdData[8] __attribute__ ((aligned));
	GameCode* gameCode;
	size_t twl_rom_region_start = 0;

	if(ndsHeader->twl_rom_region_start != 0)
		twl_rom_region_start = (ndsHeader->twl_rom_region_start * SINGLE_ROM_REGION_SIZE) + TWL_BLOWFISH_TABLE_SIZE;

	// Handle NDS dev cartridges with DSi data, read all DSi mode data
	// if possible. If this causes issues, it can be put behind a setting.
	// WRFUxxed DSPico ends up being stopped here.
	// Making booting it faster than the regular hybrid DSPico.
	if((!dsiCompatibleChip) && ((*cartridgeType) == CARTRIDGETYPE_RETAIL)) {
		for(i = 0; i < (0x4000 / 0x200); i++) {
			cardParamCommand (CARD_CMD_DATA_READ, (i * 0x200) + twl_rom_region_start,
				portFlags | CARD_ACTIVATE | CARD_nRESET | CARD_BLK_SIZE(1),
				secureAreaTWL + (i * (0x200 / sizeof(u32))), 0x200/sizeof(u32));
		}
		twlBlowfish = true;
		return;
	}

	if(isDSiMode())
		slot_reset_dsi();
	else if(has_debugger_host_support)
		reset_cartridge_isne_pc_host();
	else
		slot_reset_shared();

	// Dummy command sent after card reset
	//cardParamCommand (CARD_CMD_DUMMY, 0, CARD_ACTIVATE | CARD_nRESET | CARD_CLK_SLOW | CARD_BLK_SIZE(1) | CARD_DELAY1(0x1FFF) | CARD_DELAY2(0x3F), NULL, 0);

	if((*cartridgeType) == CARTRIDGETYPE_EMULATED) {
		cardParamCommand (CARD_CMD_HEADER_READ, 0,
			CARD_ACTIVATE | CARD_nRESET | CARD_CLK_SLOW | CARD_BLK_SIZE(1) | CARD_DELAY1(0x1FFF) | CARD_DELAY2(0x3F),
			NULL, 0x200/sizeof(u32));
	}

	// Detect if the ChipID has changed.
	// Technically the function should error out, but avoid that...
	if(!emulate_dsi) {
		doChipIDRead(&ownChipID, &chip_read);
		if(ownChipID != oldChipID) {
			// Try to salvage the DSPico
			if(isDSiMode())
				slot_reset_dsi();
			if(has_debugger_host_support)
				reset_cartridge_isne_pc_host();

			slot_reset_shared();

			// Read the first part of the header
			cardParamCommand (CARD_CMD_HEADER_READ, 0,
				CARD_ACTIVATE | CARD_nRESET | CARD_CLK_SLOW | CARD_BLK_SIZE(1) | CARD_DELAY1(0x1FFF) | CARD_DELAY2(0x3F),
				NULL, 0x200/sizeof(u32));

			// Read the header like a regular DS, that should lock to DS mode
			chip_read = false;
			doChipIDRead(chipID, &chip_read);
		}
	}

	//int iCardDevice = 1;

	// Initialise blowfish encryption for KEY1 commands and decrypting the secure area
	gameCode = (GameCode*)ndsHeader->gameCode;
	card_device_key_t card_device_key = DSI_CARD_KEY;
	if(ndsHeader->dsi_flags & 0x80)
		card_device_key = DSI_DEV_CARD_KEY;
	init_keycode (gameCode->key, 1, 8, card_device_key);

	// Port 40001A4h setting for normal reads (command B7)
	dump_to_data_u32(CARD_ACTIVATE | CARD_nRESET | CARD_CLK_SLOW | CARD_BLK_SIZE(1) | CARD_DELAY1(0x1FFF) | CARD_DELAY2(0x3F));
	portFlags = ndsHeader->cardControl13 & ~CARD_BLK_SIZE(7);
	if((*cartridgeType) == CARTRIDGETYPE_EMULATED)
		portFlags &= ~(CARD_SEC_CMD | CARD_SEC_EN | CARD_SEC_DAT | CARD_SEC_SEED);

	dump_to_data_u32(portFlags);
	dump_to_data_u32(portFlags | CARD_ACTIVATE | CARD_nRESET | CARD_BLK_SIZE(1));
	// Port 40001A4h setting for KEY1 commands   (usually 001808F8h)
	portFlagsKey1 = CARD_ACTIVATE | CARD_nRESET | (ndsHeader->cardControl13 & (CARD_WR|CARD_CLK_SLOW)) |
		((ndsHeader->cardControlBF & (CARD_CLK_SLOW|CARD_DELAY1(0x1FFF))) + ((ndsHeader->cardControlBF & CARD_DELAY2(0x3F)) >> 16));

	// Adjust card transfer method depending on the most significant bit of the chip ID
	if (!normalChip) {
		portFlagsKey1 |= CARD_SEC_LARGE;
	}

	// 3Diiijjj xkkkkkxx - Activate KEY1 Encryption Mode
	initKey1Encryption (cmdData, 1);
	dump_to_data_cmddata(cmdData);
	cardPolledTransfer((ndsHeader->cardControl13 & (CARD_WR|CARD_nRESET|CARD_CLK_SLOW)) | CARD_ACTIVATE, NULL, 0, cmdData);

	// No encryption for emulated DSi cartridge
	if(((*cartridgeType) == CARTRIDGETYPE_EMULATED) && (twl_rom_region_start != 0)) {
		for (i = 0; i < (0x4000 / 0x200); i++) {
			cardParamCommand (CARD_CMD_HEADER_READ, (i * 0x200) + twl_rom_region_start,
			portFlags | CARD_ACTIVATE | CARD_nRESET | CARD_BLK_SIZE(1),
			secureAreaTWL + (i * (0x200 / sizeof(u32))), 0x200/sizeof(u32));
		}
	}

	if((*cartridgeType) == CARTRIDGETYPE_EMULATED) {
		twlBlowfish = true;
		return;
	}

	// 4llllmmm nnnkkkkk - Activate KEY2 Encryption Mode
	createEncryptedCommand (CARD_CMD_ACTIVATE_SEC, cmdData, 0);
	dump_to_data_cmddata(cmdData);

	if (normalChip) {
		cardPolledTransfer(portFlagsKey1, NULL, 0, cmdData);
		cardDelay(ndsHeader->readTimeout);
	}
	cardPolledTransfer(portFlagsKey1, NULL, 0, cmdData);

	// Set the KEY2 encryption registers
	u32 reg_1b0 = cardSeedBytes[ndsHeader->deviceType & 0x07] | (key1data.nnn << 15) | (key1data.mmm << 27) | 0x6000;
	u32 reg_1b4 = 0x879b9b05;
	u32 reg_1b8 = key1data.mmm >> 5;
	u32 reg_1ba = 0x5c;
	REG_ROMCTRL = 0;
	REG_CARD_1B0 = reg_1b0;
	REG_CARD_1B4 = reg_1b4;
	REG_CARD_1B8 = reg_1b8;
	REG_CARD_1BA = reg_1ba;
	REG_ROMCTRL = CARD_nRESET | CARD_SEC_SEED | CARD_SEC_EN | CARD_SEC_DAT;
	dump_to_data_u32(reg_1b0);
	dump_to_data_u32(reg_1b4);
	dump_to_data_u32(reg_1b8);
	dump_to_data_u32(reg_1ba);

	// Update the DS card flags to suit KEY2 encryption
	dump_to_data_u32(portFlagsKey1);
	portFlagsKey1 |= CARD_SEC_EN | CARD_SEC_DAT;
	dump_to_data_u32(portFlagsKey1);
	dump_to_data_u32(portFlagsKey1 | CARD_BLK_SIZE(7));

	// 1lllliii jjjkkkkk - 2nd Get ROM Chip ID / Get KEY2 Stream
	createEncryptedCommand (CARD_CMD_SECURE_CHIPID, cmdData, 0);
	dump_to_data_cmddata(cmdData);

	if (normalChip) {
		cardPolledTransfer(portFlagsKey1, NULL, 0, cmdData);
		cardDelay(ndsHeader->readTimeout);
	}
	cardPolledTransfer(portFlagsKey1 | CARD_BLK_SIZE(7), NULL, 0, cmdData);

	// 2bbbbiii jjjkkkkk - Get Secure Area Block
	portFlagsSecRead = (ndsHeader->cardControlBF & (CARD_CLK_SLOW|CARD_DELAY1(0x1FFF)|CARD_DELAY2(0x3F)))
		| CARD_ACTIVATE | CARD_nRESET | CARD_SEC_EN | CARD_SEC_DAT;
	dump_to_data_u32(portFlagsSecRead);
	dump_to_data_u32(portFlagsSecRead | CARD_BLK_SIZE(1));
	dump_to_data_u32(portFlagsSecRead | CARD_BLK_SIZE(4) | CARD_SEC_LARGE);

	int secureAreaOffset = 0;
	for (secureBlockNumber = 4; secureBlockNumber < 8; secureBlockNumber++) {
		createEncryptedCommand (CARD_CMD_SECURE_READ, cmdData, secureBlockNumber);
		dump_to_data_cmddata(cmdData);

		if (normalChip) {
			cardPolledTransfer(portFlagsSecRead, NULL, 0, cmdData);
			cardDelay(ndsHeader->readTimeout);
			for (i = 8; i > 0; i--) {
				cardPolledTransfer(portFlagsSecRead | CARD_BLK_SIZE(1), secureAreaTWL + secureAreaOffset, 0x200, cmdData);
				secureAreaOffset += 0x200/sizeof(u32);
			}
		} else {
			cardPolledTransfer(portFlagsSecRead | CARD_BLK_SIZE(4) | CARD_SEC_LARGE, secureAreaTWL + secureAreaOffset, 0x1000, cmdData);
			secureAreaOffset += 0x1000/sizeof(u32);
		}
	}

	// Alllliii jjjkkkkk - Enter Main Data Mode
	createEncryptedCommand (CARD_CMD_DATA_MODE, cmdData, 0);
	dump_to_data_cmddata(cmdData);
	dump_to_data_u32(portFlagsKey1);

	if (normalChip) {
		cardPolledTransfer(portFlagsKey1, NULL, 0, cmdData);
		cardDelay(ndsHeader->readTimeout);
    }
	cardPolledTransfer(portFlagsKey1, NULL, 0, cmdData);

	// The 0x800 bytes are modcrypted, so this function isn't ran
	//decryptSecureArea (gameCode->key, secureArea, card_device_key);

	twlBlowfish = true;
}

/*
void switchToRegularBlowfish(sNDSHeaderExt* ndsHeader) {
	if(!twlBlowfish) return;

	// Used for dumping the DSi arm9i/7i binaries

	u32 portFlagsKey1, portFlagsSecRead;
	int secureBlockNumber;
	int i;
	u8 cmdData[8] __attribute__ ((aligned));
	GameCode* gameCode;

	if(isDSiMode()) { 
		// Reset card slot
		disableSlot1();
		wait_vblanks(10);
		enableSlot1();
		wait_vblanks(2);
		REG_ROMCTRL = CARD_nRESET;
		wait_vblanks(3);

		// Dummy command sent after card reset
		cardParamCommand (CARD_CMD_DUMMY, 0,
			CARD_ACTIVATE | CARD_nRESET | CARD_CLK_SLOW | CARD_BLK_SIZE(1) | CARD_DELAY1(0x1FFF) | CARD_DELAY2(0x3F),
			NULL, 0);
	}
	slot_reset_shared();

	//int iCardDevice = 1;

	// Initialise blowfish encryption for KEY1 commands and decrypting the secure area
	gameCode = (GameCode*)ndsHeader->gameCode;
	init_keycode (gameCode->key, 2, 8, NTR_CARD_KEY);

	// Port 40001A4h setting for normal reads (command B7)
	portFlags = ndsHeader->cardControl13 & ~CARD_BLK_SIZE(7);
	// Port 40001A4h setting for KEY1 commands   (usually 001808F8h)
	portFlagsKey1 = CARD_ACTIVATE | CARD_nRESET | (ndsHeader->cardControl13 & (CARD_WR|CARD_CLK_SLOW)) |
		((ndsHeader->cardControlBF & (CARD_CLK_SLOW|CARD_DELAY1(0x1FFF))) + ((ndsHeader->cardControlBF & CARD_DELAY2(0x3F)) >> 16));

	// Adjust card transfer method depending on the most significant bit of the chip ID
	if (!normalChip) {
		portFlagsKey1 |= CARD_SEC_LARGE;
	}

	// 3Ciiijjj xkkkkkxx - Activate KEY1 Encryption Mode
	initKey1Encryption (cmdData, 0);
	cardPolledTransfer((ndsHeader->cardControl13 & (CARD_WR|CARD_nRESET|CARD_CLK_SLOW)) | CARD_ACTIVATE, NULL, 0, cmdData);

	// 4llllmmm nnnkkkkk - Activate KEY2 Encryption Mode
	createEncryptedCommand (CARD_CMD_ACTIVATE_SEC, cmdData, 0);

	if (normalChip) {
		cardPolledTransfer(portFlagsKey1, NULL, 0, cmdData);
		cardDelay(ndsHeader->readTimeout);
	}
	cardPolledTransfer(portFlagsKey1, NULL, 0, cmdData);

	// Set the KEY2 encryption registers
	u32 reg_1b0 = cardSeedBytes[ndsHeader->deviceType & 0x07] | (key1data.nnn << 15) | (key1data.mmm << 27) | 0x6000;
	u32 reg_1b4 = 0x879b9b05;
	u32 reg_1b8 = key1data.mmm >> 5;
	u32 reg_1ba = 0x5c;
	REG_ROMCTRL = 0;
	REG_CARD_1B0 = reg_1b0;
	REG_CARD_1B4 = reg_1b4;
	REG_CARD_1B8 = reg_1b8;
	REG_CARD_1BA = reg_1ba;
	REG_ROMCTRL = CARD_nRESET | CARD_SEC_SEED | CARD_SEC_EN | CARD_SEC_DAT;

	// Update the DS card flags to suit KEY2 encryption
	portFlagsKey1 |= CARD_SEC_EN | CARD_SEC_DAT;

	// 1lllliii jjjkkkkk - 2nd Get ROM Chip ID / Get KEY2 Stream
	createEncryptedCommand (CARD_CMD_SECURE_CHIPID, cmdData, 0);

	if (normalChip) {
		cardPolledTransfer(portFlagsKey1, NULL, 0, cmdData);
		cardDelay(ndsHeader->readTimeout);
	}
	cardPolledTransfer(portFlagsKey1 | CARD_BLK_SIZE(7), NULL, 0, cmdData);

	// Alllliii jjjkkkkk - Enter Main Data Mode
	createEncryptedCommand (CARD_CMD_DATA_MODE, cmdData, 0);

	if (normalChip) {
		cardPolledTransfer(portFlagsKey1, NULL, 0, cmdData);
		cardDelay(ndsHeader->readTimeout);
    }
	cardPolledTransfer(portFlagsKey1, NULL, 0, cmdData);

	twlBlowfish = false;
}
*/

static bool isCartridgeEmulated(sNDSHeaderExt* ndsHeader) {
	u32 commsArea[0x200/sizeof(u32)];

	cardParamCommand (CARD_CMD_HEADER_READ, 0x3E00,
	CARD_DELAY1(0x1FFF) | CARD_DELAY2(0x3F) | CARD_ACTIVATE | CARD_nRESET | CARD_BLK_SIZE(1),
	commsArea, 0x200/sizeof(u32)); // Normally this would just have CARD_DELAY1 as 0x5FE. But that can cause instability when reading regular cartridges...

	volatile uint32_t signature = commsArea[0x160/sizeof(u32)];
	volatile bool emulation_validity = (commsArea[0x164/sizeof(u32)] & 1) == 1;
	if(isDSiMode()) {
		// Expected by BIOS after reboot...
		if((signature == 0x444C5754) && emulation_validity) // TWLD with bit right after set to 1.
			return true;
		// Sadly the PC software only sets it once before the reset... Meaning not when you "just" load the data in.
	}
	else {
		// THIS IS NOT REALLY EXPECTED BY REGULAR SOFTWARE! IT'S JUST AN EXTRA THING WE IMPLEMENT!!!
		// THE REGULAR CASES MUST BE HANDLED AS WELL!
		if((signature == 0x4452544E) && emulation_validity) // NTRD with bit right after set to 1.
			return true;
	}

	bool possibly_emulated = false;
	if(memcmp(ndsHeader, commsArea, 0x200) != 0) // Most cartridges report the first bytes of the header when reading here
		possibly_emulated = true;
	if(possibly_emulated && (memcmp(((uint8_t*)ndsHeader) + 0xE00, commsArea, 0x200) == 0)) // Some DSi cartridges report the bytes at 0xE00 of the header when reading here
		possibly_emulated = false;

	return possibly_emulated;
}

static void memcpy_from_buffer_iter_unaligned(uint8_t* dst, uint8_t* src, size_t size, size_t i, size_t single_iter_size, size_t src_offset) {
	size_t src_start = i * single_iter_size;
	size_t src_end = (i + 1) * single_iter_size;

	size_t copy_start = src_offset;
	size_t copy_end = src_offset + size;

	size_t src_copy_start = 0;
	if(src_start < copy_start)
		src_copy_start = copy_start;

	size_t dst_copy_start = 0;
	if(i > 0)
		dst_copy_start = (i * single_iter_size) - copy_start;

	size_t raw_copy_size = src_end - copy_start;
	if(raw_copy_size > single_iter_size)
		raw_copy_size = single_iter_size;
	if(src_end > copy_end)
		raw_copy_size = copy_end - src_start;

	memcpy(dst + dst_copy_start, src + src_copy_start, raw_copy_size);
}

bool is_icon_crc_fine(StructNDSIcon* icon, size_t icon_read_size, uint16_t min_version, size_t icon_min_size, uint16_t crc_to_check) {
	if((icon->version >= min_version) && (icon_read_size >= icon_min_size)) {
		size_t crc16 = swiCRC16(0xFFFF, ((uint8_t*)icon) + ICON_CRC_START, icon_min_size - ICON_CRC_START);
		if(crc_to_check != crc16)
			return false;
	}
	return true;
}

int doBannerRead(sNDSHeaderExt* ndsHeader, bool emulate_dsi, bool strict_error_checking) {
	uint32_t dummy[0x200 / sizeof(uint32_t)];
	#ifdef DO_FULL_ICON_CHECK
	StructNDSIcon icon;
	#endif

	// Read the end of ROM... DS does it before reading the icon...
	if(!emulate_dsi)
		cardParamCommand (CARD_CMD_DATA_READ, ndsHeader->romSize & (~0x1FF),
			portFlags | CARD_ACTIVATE | CARD_nRESET | CARD_BLK_SIZE(1),
			dummy, 0x200 / sizeof(uint32_t));

	size_t icon_size = MIN_ICON_SIZE;
	// DSi BIOS seems to always read 0x2400 bytes,
	// even when 0x840 is specified...?
	// Probably due to the version field...
	// For now, respect the wishes of the header...
	// Should this be under emulate_dsi...?
	if(ROMsupportsDsiMode(ndsHeader))
		icon_size = ((ndsHeader->icon_size + 0x1FF) >> 9) << 9;

	if(icon_size > sizeof(StructNDSIcon))
		icon_size = sizeof(StructNDSIcon);

	if(icon_size < MIN_ICON_SIZE)
		icon_size = MIN_ICON_SIZE;

	if(ndsHeader->bannerOffset == 0)
		icon_size = 0;

	size_t num_iters = icon_size / 0x200;
	if((ndsHeader->bannerOffset & 0x1FF) != 0)
		num_iters += 1;

	for(int i = 0; i < num_iters; i++) {
		cardParamCommand(CARD_CMD_DATA_READ, (ndsHeader->bannerOffset & (~0x1FF)) + (i * 0x200),
			portFlags | CARD_ACTIVATE | CARD_nRESET | CARD_BLK_SIZE(1),
			dummy, 0x200 / sizeof(uint32_t));

		#ifdef DO_FULL_ICON_CHECK
		memcpy_from_buffer_iter_unaligned((uint8_t*)&icon, (uint8_t*)dummy, icon_size, i, 0x200, ndsHeader->bannerOffset & 0x1FF);
		// Maybe icon_size and num_iters should be updated here...
		#endif
	}

	#ifdef DO_FULL_ICON_CHECK
	if(icon_size > 0) {
		if(strict_error_checking && (!is_icon_crc_fine(&icon, icon_size, ICON_MIN_SIZE_CRC1, ICON_MIN_SIZE_CRC1, icon.crc1)))
			return ERR_ICON_CRC;
		if(strict_error_checking && (!is_icon_crc_fine(&icon, icon_size, ICON_MIN_SIZE_CRC2, ICON_MIN_SIZE_CRC2, icon.crc2)))
			return ERR_ICON_CRC;
		if(strict_error_checking && (!is_icon_crc_fine(&icon, icon_size, ICON_MIN_SIZE_CRC3, ICON_MIN_SIZE_CRC3, icon.crc3)))
			return ERR_ICON_CRC;
		if(strict_error_checking && (!is_icon_crc_fine(&icon, icon_size, ICON_MIN_SIZE_CRC4, ICON_MIN_SIZE_CRC4, icon.crc4)))
			return ERR_ICON_CRC;
	}
	#endif

	// Read the end of ROM... DSi does it after reading the icon...
	if(emulate_dsi)
		cardParamCommand (CARD_CMD_DATA_READ, ndsHeader->romSize & (~0x1FF),
			portFlags | CARD_ACTIVATE | CARD_nRESET | CARD_BLK_SIZE(1),
			dummy, 0x200 / sizeof(uint32_t));

	return ERR_NONE;
}

void fullHeaderRead(sNDSHeaderExt* ndsHeader, u32* chipID, bool* chip_read, bool emulate_dsi) {
	int i;
	bool skip_first_header_read = false;

	toncset((u8*)ndsHeader, 0, 0x1000);	// Clear out memory

	if(emulate_dsi) {
		// Read Chip ID to understand how to read the header.
		// DSis do this before anything else...
		doChipIDRead(chipID, chip_read);
		skip_first_header_read = !normalChip;
	}

	if(!skip_first_header_read) {
		// Read the first part of the header
		cardParamCommand (CARD_CMD_HEADER_READ, 0,
			CARD_ACTIVATE | CARD_nRESET | CARD_CLK_SLOW | CARD_BLK_SIZE(1) | CARD_DELAY1(0x1FFF) | CARD_DELAY2(0x3F),
			(void*)headerData, 0x200/sizeof(u32));

		tonccpy(ndsHeader, headerData, 0x200);
	}

	if(ROMsupportsDsiMode(ndsHeader) || (ndsHeader->dsi_flags != 0) || skip_first_header_read) {
		// Extended header found
		// Read Chip ID to understand how to read the header. 
		doChipIDRead(chipID, chip_read);
		if(normalChip) {
			// If 1T-ROM, read in blocks of 0x200 bytes, like the official FW.
			// Also covers NAND.
			for (i = 1; i < 8; i++) {
				cardParamCommand (CARD_CMD_HEADER_READ, i * 0x200,
				CARD_ACTIVATE | CARD_nRESET | CARD_CLK_SLOW | CARD_BLK_SIZE(1) | CARD_DELAY1(0x1FFF) | CARD_DELAY2(0x3F),
				(void*)headerData + (i * 0x200), 0x200/sizeof(u32));
			}
		}
		else {
			// If MROM, read 0x1000 bytes, like the official FW.
			cardParamCommand (CARD_CMD_HEADER_READ, 0,
				CARD_ACTIVATE | CARD_nRESET | CARD_CLK_SLOW | CARD_BLK_SIZE(4) | CARD_DELAY1(0x1FFF) | CARD_DELAY2(0x3F),
				(void*)headerData, 0x1000/sizeof(u32));
		}
		// Try to detect bad DSi ROMs
		if (ndsHeader->dsi1[0]==0xFFFFFFFF && ndsHeader->dsi1[1]==0xFFFFFFFF
		 && ndsHeader->icon_size==0xFFFFFFFF && ndsHeader->dsi1_1[0]==0xFFFFFFFF) {
			toncset((u8*)headerData+0x200, 0, 0xE00);	// Clear out FFs
		}
		
		bool has_different_data = false;
		for(size_t i = 0; i < (0x200 / sizeof(u32)); i++) {
			if(headerData[i] != headerData[(0x200 / sizeof(u32)) + i]) {
				has_different_data = true;
				break;
			}
		}
		// Try to detect bad DSi ROMs
		if(!has_different_data) {
			toncset((u8*)headerData+0x200, 0, 0xE00);	// Clear out all
		}
		
		tonccpy(ndsHeader, headerData, 0x1000);
	}
}

static int finalCardSetup(sNDSHeaderExt* ndsHeader, GameCode* gameCode, bool emulate_dsi, bool strict_error_checking, bool do_banner_read, bool do_twl_switch_in_init, bool has_debugger_host_support, int* cartridgeType, u32* chipID) {
	// Firmware doesn't really check this...
	// Could help detect problem flashcarts that need to be reset...?
	// Seems to not block the problem flashcarts actually, so...
	#ifdef DO_SECAREA_CRC_CHECK
	if(strict_error_checking && (ndsHeader->arm9romOffset < (CARD_SECURE_AREA_OFFSET + CARD_SECURE_AREA_SIZE))) {
		
		if(ndsHeader->secureCRC16 != swiCRC16(0xFFFF, ((uint8_t*)secureArea) + (ndsHeader->arm9romOffset - CARD_SECURE_AREA_OFFSET), CARD_SECURE_AREA_SIZE - (ndsHeader->arm9romOffset - CARD_SECURE_AREA_OFFSET))) {
			return ERR_SEC_CRC;
		}
	}
	#endif

    //CycloDS doesn't like the dsi secure area being decrypted
    if ((ndsHeader->arm9romOffset != CARD_SECURE_AREA_OFFSET) || secureArea[0] || secureArea[1]) {
		decryptSecureArea (gameCode->key, secureArea, NTR_CARD_KEY);
	}

	if (secureArea[0] == 0x72636e65 /*'encr'*/ && secureArea[1] == 0x6a624f79 /*'yObj'*/) {
		// Secure area exists, so just clear the tag
		secureArea[0] = 0xe7ffdeff;
		secureArea[1] = 0xe7ffdeff;
	} 
	else {
		// Secure area tag is not there, so destroy the entire secure area
		for (int i = 0; i < 0x200; i ++) {
			secureArea[i] = 0xe7ffdeff;
		}

		#ifdef DO_SECAREA_ZEROED_CHECK
		// Disabled error checks on secure area in normal case.
		// This was able to boot a DS-Xtreme. May increase flashcart compatiblity drastically.
		if(strict_error_checking)
			return normalChip ? ERR_SEC_NORM : ERR_SEC_OTHR;
		#endif
	}

	// This is where regular firmware switches to DSi mode...
	// For now, stop if not on DSi...
	// Dumpers can call cardReadDirect, which will switch if needed...
	if(isDSiMode()) {
		if(do_twl_switch_in_init)
			switchToTwlBlowfish(ndsHeader, cartridgeType, emulate_dsi, has_debugger_host_support, chipID);
		if((*cartridgeType) == CARTRIDGETYPE_EMULATED)
			cardParamCommand (CARD_CMD_DATA_MODE, 0, CARD_ACTIVATE, NULL, 0);
	}

	// Increases compatibility with certain flashcarts...
	if(do_banner_read) {
		#ifdef DO_CHIP_ID_READ_DATA
		doChipIDReadData();
		#endif
		int ret = doBannerRead(ndsHeader, emulate_dsi, strict_error_checking);
		if(ret != ERR_NONE)
			return ret;
	}

	#ifdef DO_CHIP_ID_READ_DATA
	doChipIDReadData();
	#endif

	return ERR_NONE;
}

int cardInit(sNDSHeaderExt* ndsHeader, u32* chipID, bool do_reset, bool emulate_dsi, bool strict_error_checking, bool do_twl_switch_in_init, bool has_debugger_host_support, int* cartridgeType) {
	u32 portFlagsKey1, portFlagsSecRead;
	bool chip_read = false;
	bool do_banner_read = true;
	twlBlowfish = false;
	normalChip = false;	// As defined by GBAtek, normal chip secure area is accessed in blocks of 0x200, other chip in blocks of 0x1000
	int secureBlockNumber;
	int i;
	u8 cmdData[8] __attribute__ ((aligned));
	GameCode* gameCode;

	if(do_reset || (isDSiMode() && (((*cartridgeType) == CARTRIDGETYPE_EMULATED) || ((*cartridgeType) == CARTRIDGETYPE_AUTODETECT)))) {
		if(isDSiMode())
			slot_reset_dsi();
		if(has_debugger_host_support)
			reset_cartridge_isne_pc_host();
	}

	slot_reset_shared();

	// Read the header
	fullHeaderRead(ndsHeader, chipID, &chip_read, emulate_dsi);

	// Check header CRC
	if(ndsHeader->headerCRC16 != swiCRC16(0xFFFF, (void*)ndsHeader, 0x15E)) {
		return ERR_HEAD_CRC;
	}

	// Maybe to be moved... Maybe not...
	doChipIDRead(chipID, &chip_read);

	#ifdef DO_LOGO_CRC_CHECK
	// Check logo CRC
	if(strict_error_checking && (ndsHeader->logoCRC16 != 0xCF56)) {
		return ERR_LOGO_CRC;
	}
	#endif

	if((*cartridgeType) == CARTRIDGETYPE_AUTODETECT) {
		if(isCartridgeEmulated(ndsHeader))
			*cartridgeType = CARTRIDGETYPE_EMULATED;
		else
			*cartridgeType = CARTRIDGETYPE_RETAIL;
	}

	// Port 40001A4h setting for normal reads (command B7)
	portFlags = ndsHeader->cardControl13 & ~CARD_BLK_SIZE(7);
	if((*cartridgeType) == CARTRIDGETYPE_EMULATED)
		portFlags &= ~(CARD_SEC_CMD | CARD_SEC_EN | CARD_SEC_DAT | CARD_SEC_SEED);

	// Port 40001A4h setting for KEY1 commands   (usually 001808F8h)
	portFlagsKey1 = CARD_ACTIVATE | CARD_nRESET | (ndsHeader->cardControl13 & (CARD_WR|CARD_CLK_SLOW)) |
		((ndsHeader->cardControlBF & (CARD_CLK_SLOW|CARD_DELAY1(0x1FFF))) + ((ndsHeader->cardControlBF & CARD_DELAY2(0x3F)) >> 16));

	// Adjust card transfer method depending on the most significant bit of the chip ID
	if (!normalChip)
		portFlagsKey1 |= CARD_SEC_LARGE;

	if((*cartridgeType) == CARTRIDGETYPE_EMULATED) {
		for (i = 0; i < (CARD_SECURE_AREA_SIZE / 0x200); i++) {
			cardParamCommand (CARD_CMD_HEADER_READ, (i * 0x200) + CARD_SECURE_AREA_OFFSET,
			portFlags | CARD_ACTIVATE | CARD_nRESET | CARD_BLK_SIZE(1),
			secureArea + (i * (0x200 / sizeof(u32))), 0x200/sizeof(u32));
		}
	}

	// Initialise blowfish encryption for KEY1 commands and decrypting the secure area
	gameCode = (GameCode*)ndsHeader->gameCode;
	init_keycode (gameCode->key, 2, 8, NTR_CARD_KEY);

	// 3Ciiijjj xkkkkkxx - Activate KEY1 Encryption Mode
	initKey1Encryption (cmdData, 0);
	cardPolledTransfer((ndsHeader->cardControl13 & (CARD_WR|CARD_nRESET|CARD_CLK_SLOW)) | CARD_ACTIVATE, NULL, 0, cmdData);

	if((*cartridgeType) == CARTRIDGETYPE_EMULATED)
		return finalCardSetup(ndsHeader, gameCode, emulate_dsi, strict_error_checking, do_banner_read, do_twl_switch_in_init, has_debugger_host_support, cartridgeType, chipID);

	// 4llllmmm nnnkkkkk - Activate KEY2 Encryption Mode
	createEncryptedCommand (CARD_CMD_ACTIVATE_SEC, cmdData, 0);

	if (normalChip) {
		cardPolledTransfer(portFlagsKey1, NULL, 0, cmdData);
		cardDelay(ndsHeader->readTimeout);
	}
	cardPolledTransfer(portFlagsKey1, NULL, 0, cmdData);

	// Set the KEY2 encryption registers
	REG_ROMCTRL = 0;
	REG_CARD_1B0 = cardSeedBytes[ndsHeader->deviceType & 0x07] | (key1data.nnn << 15) | (key1data.mmm << 27) | 0x6000;
	REG_CARD_1B4 = 0x879b9b05;
	REG_CARD_1B8 = key1data.mmm >> 5;
	REG_CARD_1BA = 0x5c;
	REG_ROMCTRL = CARD_nRESET | CARD_SEC_SEED | CARD_SEC_EN | CARD_SEC_DAT;

	// Update the DS card flags to suit KEY2 encryption
	portFlagsKey1 |= CARD_SEC_EN | CARD_SEC_DAT;

	// 1lllliii jjjkkkkk - 2nd Get ROM Chip ID / Get KEY2 Stream
	createEncryptedCommand (CARD_CMD_SECURE_CHIPID, cmdData, 0);
	if (normalChip) {
		cardPolledTransfer(portFlagsKey1, NULL, 0, cmdData);
		cardDelay(ndsHeader->readTimeout);
	}
	cardPolledTransfer(portFlagsKey1 | CARD_BLK_SIZE(7), NULL, 0, cmdData);

	// 2bbbbiii jjjkkkkk - Get Secure Area Block
	portFlagsSecRead = (ndsHeader->cardControlBF & (CARD_CLK_SLOW|CARD_DELAY1(0x1FFF)|CARD_DELAY2(0x3F)))
		| CARD_ACTIVATE | CARD_nRESET | CARD_SEC_EN | CARD_SEC_DAT;

	int secureAreaOffset = 0;
	for (secureBlockNumber = 4; secureBlockNumber < 8; secureBlockNumber++) {
		createEncryptedCommand (CARD_CMD_SECURE_READ, cmdData, secureBlockNumber);

		if (normalChip) {
			cardPolledTransfer(portFlagsSecRead, NULL, 0, cmdData);
			cardDelay(ndsHeader->readTimeout);
			for (i = 8; i > 0; i--) {
				cardPolledTransfer(portFlagsSecRead | CARD_BLK_SIZE(1), secureArea + secureAreaOffset, 0x200, cmdData);
				secureAreaOffset += 0x200/sizeof(u32);
			}
		} else {
			cardPolledTransfer(portFlagsSecRead | CARD_BLK_SIZE(4) | CARD_SEC_LARGE, secureArea + secureAreaOffset, 0x1000, cmdData);
			secureAreaOffset += 0x1000/sizeof(u32);
		}
	}

	// Alllliii jjjkkkkk - Enter Main Data Mode
	createEncryptedCommand (CARD_CMD_DATA_MODE, cmdData, 0);

	if (normalChip) {
		cardPolledTransfer(portFlagsKey1, NULL, 0, cmdData);
		cardDelay(ndsHeader->readTimeout);
    }
	cardPolledTransfer(portFlagsKey1, NULL, 0, cmdData);

	return finalCardSetup(ndsHeader, gameCode, emulate_dsi, strict_error_checking, do_banner_read, do_twl_switch_in_init, has_debugger_host_support, cartridgeType, chipID);
}

void cardReadBlock(u32 src, u8* dest, bool emulate_dsi, bool has_debugger_host_support, u32* chipID)
{
	uint32_t tmp_dest[0x200 / sizeof(uint32_t)];
	sNDSHeaderExt* ndsHeader = (sNDSHeaderExt*)headerData;

	if (src >= ndsHeader->romSize) {
		int useless = 0;
		switchToTwlBlowfish(ndsHeader, &useless, emulate_dsi, has_debugger_host_support, chipID);
	}

	if (src >= 0 && src < 0x1000) {
		// Read header
		tonccpy (dest, (u8*)headerData + src, 0x200);
		return;
	} else if (src < CARD_SECURE_AREA_OFFSET) {
		toncset (dest, 0, 0x200);
		return;
	} else if (src < CARD_DATA_OFFSET) {
		// Read data from secure area
		tonccpy (dest, (u8*)secureArea + src - CARD_SECURE_AREA_OFFSET, 0x200);
		return;
	} else if (ROMsupportsDsiMode(ndsHeader)) {
		size_t twl_rom_region_start = 0;
		if(ndsHeader->twl_rom_region_start != 0)
			twl_rom_region_start = (ndsHeader->twl_rom_region_start * SINGLE_ROM_REGION_SIZE) + TWL_BLOWFISH_TABLE_SIZE;
		if((twl_rom_region_start != 0) && (src >= twl_rom_region_start) && (src < twl_rom_region_start + CARD_SECURE_AREA_SIZE)) {
			// Read data from secure area
			tonccpy (dest, (u8*)secureAreaTWL + src - twl_rom_region_start, 0x200);
			return;
		}
	}

	cardParamCommand (CARD_CMD_DATA_READ, src,
		portFlags | CARD_ACTIVATE | CARD_nRESET | CARD_BLK_SIZE(1),
		tmp_dest, 0x200 / sizeof(uint32_t));
	tonccpy(dest, tmp_dest, 0x200);
}

void cardReadDirect (u32 src, u8* dest, size_t size, bool emulate_dsi, bool has_debugger_host_support, u32* chipID) {
	if(size == 0)
		return;

	#ifdef DO_CHIP_ID_READ_DATA
	doChipIDReadData();
	#endif

	// Make it sure it's properly aligned
	cardReadBlock(src, dest, emulate_dsi, has_debugger_host_support, chipID);
	size_t offset_read_size = ((src + 0x200) & (~0x1FF)) - src;
	if(size <= offset_read_size)
		return;
	size -= offset_read_size;
	src += offset_read_size;
	dest += offset_read_size;

	for(int i = 0; i < ((size + 0x200 - 1) / 0x200); i++)
		cardReadBlock(src + (i * 0x200), dest + (i * 0x200), emulate_dsi, has_debugger_host_support, chipID);

	#ifdef DO_CHIP_ID_READ_DATA
	doChipIDReadData();
	#endif
}

