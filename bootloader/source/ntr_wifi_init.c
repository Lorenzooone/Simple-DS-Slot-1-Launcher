#include <nds.h>
#include "ntr_wifi_init.h"

void initNTRWiFi() {
	if(isDSiMode()) {
	    gpioSetWifiMode(GPIO_WIFI_MODE_NTR); // Old NDS-Wifi mode
	    // Enable SDIO even in NTR mode, or WiFi fails... For some reason?
    	i2cWriteRegister(I2C_PM, 0x30, 0x13); // Enable wireless led and SDIO
    	REG_SCFG_WL = SCFG_WL_OFFB; // SCFG_WL on?
    }
}
