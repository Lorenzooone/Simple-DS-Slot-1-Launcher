#include "utils.h"

void write_le32(uint8_t* data, uint32_t value) {
	uint32_t* data32 = (uint32_t*)data;
	data32[0] = value;
}

uint32_t read_le32(const uint8_t* data) {
	const uint32_t* data32 = (const uint32_t*)data;
	return data32[0];
}
