#ifndef HEADER_UTILS_H__
#define HEADER_UTILS_H__

#include <stdint.h>

// Use better and more portable name...
#define isRAMDoubled isHwDebugger 

#ifdef __cplusplus
extern "C" {
#endif

void write_le32(uint8_t* data, uint32_t value);
uint32_t read_le32(const uint8_t* data);

#ifdef __cplusplus
}
#endif

#endif
