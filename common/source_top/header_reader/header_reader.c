#include "header_reader.h"
#include "tonccpy.h"

static bool ROMsupportsDsiMode(tDSiHeader* ndsHeader) {
	return (ndsHeader->ndshdr.unitCode > 0);
}

static void wait_vblanks(int num_vblanks) {
	for(int i = 0; i < num_vblanks; i++)
		swiWaitForVBlank();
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

static void doChipIDRead(uint32_t* chipID, bool* chip_read, bool* normalChip) {
	if(*chip_read)
		return;
	*chipID=cardReadID(CARD_CLK_SLOW);
	*normalChip = ((*chipID) & 0x80000000) != 0;		// ROM chip ID MSB
	while (REG_ROMCTRL & CARD_BUSY);
	*chip_read = true;
}

// While this works properly for DSPico, it only works once before
// needing a slot reset for the Action Replay DSi...
void customHeaderRead(tDSiHeader* ndsHeader, bool emulate_dsi) {
	int i;
	uint32_t chipID = 0;
	bool chip_read = false;
	bool normalChip = false;
	bool skip_first_header_read = false;

	slot_reset_shared();

	if(emulate_dsi) {
		// Read Chip ID to understand how to read the header.
		// DSis do this before anything else...
		doChipIDRead(&chipID, &chip_read, &normalChip);
		skip_first_header_read = !normalChip;
	}

	if(!skip_first_header_read) {
		// Read the first part of the header
		cardParamCommand (CARD_CMD_HEADER_READ, 0,
			CARD_ACTIVATE | CARD_nRESET | CARD_CLK_SLOW | CARD_BLK_SIZE(1) | CARD_DELAY1(0x1FFF) | CARD_DELAY2(0x3F),
			(void*)ndsHeader, 0x200/sizeof(u32));
	}

	if(emulate_dsi && (ROMsupportsDsiMode(ndsHeader) || (ndsHeader->appflags != 0) || skip_first_header_read)) {
		// Extended header found
		if(normalChip) {
			// If 1T-ROM, read in blocks of 0x200 bytes, like the official FW.
			// Also covers NAND.
			for (i = 1; i < 8; i++) {
				cardParamCommand (CARD_CMD_HEADER_READ, i * 0x200,
				CARD_ACTIVATE | CARD_nRESET | CARD_CLK_SLOW | CARD_BLK_SIZE(1) | CARD_DELAY1(0x1FFF) | CARD_DELAY2(0x3F),
				(void*)ndsHeader + (i * 0x200), 0x200/sizeof(u32));
			}
		}
		else {
			// If MROM, read 0x1000 bytes, like the official FW.
			cardParamCommand (CARD_CMD_HEADER_READ, 0,
				CARD_ACTIVATE | CARD_nRESET | CARD_CLK_SLOW | CARD_BLK_SIZE(4) | CARD_DELAY1(0x1FFF) | CARD_DELAY2(0x3F),
				(void*)ndsHeader, 0x1000/sizeof(u32));
		}
		if (ndsHeader->digest_sector_size==0xFFFFFFFF && ndsHeader->digest_block_sectorcount==0xFFFFFFFF
		 && ndsHeader->banner_size==0xFFFFFFFF && ndsHeader->offset_0x20C==0xFFFFFFFF) {
			toncset((u8*)ndsHeader+0x200, 0, 0xE00);	// Clear out FFs
		}
	}
}
