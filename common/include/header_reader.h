#ifndef HEADER_READER_H__
#define HEADER_READER_H__

#include <nds.h>

#ifdef __cplusplus
extern "C" {
#endif

// While this works properly for DSPico, it doesn't seem to work
// for the Action Replay DSi... Wonder what they look for...
void customHeaderRead(tDSiHeader* ndsHeader, bool emulate_dsi);

#ifdef __cplusplus
}
#endif

#endif
