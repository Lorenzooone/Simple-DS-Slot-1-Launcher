#ifndef NDS_ICON_H__
#define NDS_ICON_H__

/*!
	\brief The NDS icon struct.
	Based on https://problemkaputt.de/gbatek-ds-cartridge-icon-title.htm .
*/
#define MIN_ICON_SIZE 0xA00
#define ICON_MIN_SIZE_CRC1 0x840
#define ICON_MIN_SIZE_CRC2 0x940
#define ICON_MIN_SIZE_CRC3 0xA40
#define ICON_MIN_SIZE_CRC4 0x2340

#define ICON_MIN_VERSION_CRC1 0x0001
#define ICON_MIN_VERSION_CRC2 0x0002
#define ICON_MIN_VERSION_CRC3 0x0003
#define ICON_MIN_VERSION_CRC4 0x0103

#define ICON_CRC_START 0x20

typedef struct {
	uint16_t version;
	uint16_t crc1;
	uint16_t crc2;
	uint16_t crc3;
	uint16_t crc4;
	uint16_t reserved[0x16 / sizeof(uint16_t)];

	// Now the CRC-d data

	uint32_t icon_bitmap[0x200 / sizeof(uint32_t)];
	uint16_t icon_palette[0x20 / sizeof(uint16_t)];

	uint16_t title_jpn[0x100 / sizeof(uint16_t)];
	uint16_t title_eng[0x100 / sizeof(uint16_t)];
	uint16_t title_fre[0x100 / sizeof(uint16_t)];
	uint16_t title_ger[0x100 / sizeof(uint16_t)];
	uint16_t title_ita[0x100 / sizeof(uint16_t)];
	uint16_t title_spa[0x100 / sizeof(uint16_t)];
	// Version 0002+
	uint16_t title_chn[0x100 / sizeof(uint16_t)];
	// Version 0003+
	uint16_t title_kor[0x100 / sizeof(uint16_t)];
	uint16_t titles_reserved[8][0x100 / sizeof(uint16_t)];

	// Version 0103+...? Unclear where the boundary is for 0003 and 0103...
	uint32_t icon_anim_bitmap[8][0x200 / sizeof(uint32_t)];
	uint16_t icon_anim_palette[8][0x20 / sizeof(uint16_t)];
	uint16_t icon_anim_tokens[0x80 / sizeof(uint16_t)];

	uint16_t unused[0x40 / sizeof(uint16_t)];
} StructNDSIcon;

#endif
