#ifndef ISNE_COMMS_H__
#define ISNE_COMMS_H__

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

volatile uint32_t* get_isne_buffer();
bool determine_isne_pc_host_support();
void reset_cartridge_isne_pc_host();
void end_isne_pc_host();

#ifdef __cplusplus
}
#endif

#endif
