#include <nds.h>
#include "twl_wifi_init.h"

// Most of this code is extracted from parts of the BlocksDS version of DSWiFi.

// DSWifi is licenced under the MIT open source license.
// Copyright (C) 2015-2016, Daz Jones
// Copyright (c) 2021 Max Thomas (ShinyQuagsire)
// Copyright (c) 2023-2025 Antonio Niño Díaz

#define WRITE_FOUT_1  0x72
#define READ_FOUT_1   0x73
#define WRITE_FOUT_2  0x74
#define READ_FOUT_2   0x75

// Base address of SDIO registers
#define REG_SDIO_BASE                  ((uintptr_t)TMIO2_REGS_BASE)

// TMIO register offsets.
#define WIFI_SDIO_OFFS_PORT_SEL        (0x002)

#define WIFI_SDIO_OFFS_STOP            (0x008)

#define WIFI_SDIO_OFFS_IRQ_MASK        (0x020)

#define WIFI_SDIO_OFFS_CLK_CNT         (0x024)
#define WIFI_SDIO_OFFS_DATA16_BLK_LEN  (0x026)
#define WIFI_SDIO_OFFS_CARD_OPT        (0x028)

#define WIFI_SDIO_OFFS_DATA16_CNT      (0x0D8)
#define WIFI_SDIO_OFFS_RESET           (0x0E0)

#define WIFI_SDIO_OFFS_IRQ32           (0x100)
#define WIFI_SDIO_OFFS_DATA32_BLK_LEN  (0x104)
#define WIFI_SDIO_OFFS_DATA32_BLK_CNT  (0x108)

// NDMA channel, from blocksds SDK...
// Is it actually needed?
#define WIFI_NDMA_CHAN 3

#ifndef REG_NDMA_CR
#define REG_NDMA_CR(n) (*(vuint32 *)(0x0400411C + ((n) * 0x1C)))
#endif

#ifndef REG_NDMA_GCR
#define REG_NDMA_GCR (*(vuint32 *)0x04004100)
#endif

static inline u16 wifi_sdio_read16(u32 reg)
{
    return *(vu16*)(REG_SDIO_BASE + reg);
}

static inline u32 wifi_sdio_read32(u32 reg)
{
    return *(vu32*)(REG_SDIO_BASE + reg);
}

static inline void wifi_sdio_write16(u32 reg, u16 val)
{
    *(vu16*)(REG_SDIO_BASE + reg) = val;
}

static inline void wifi_sdio_write32(u32 reg, u32 val)
{
    *(vu32*)(REG_SDIO_BASE + reg) = val;
}

static inline void wifi_sdio_mask16(u32 reg, u16 clear, u16 set)
{
    u16 val = wifi_sdio_read16(reg);
    val &= ~clear;
    val |= set;
    wifi_sdio_write16(reg, val);
}

static inline void wifi_sdio_mask32(u32 reg, u32 clear, u32 set)
{
    u32 val = wifi_sdio_read32(reg);
    val &= ~clear;
    val |= set;
    wifi_sdio_write32(reg, val);
}

static void twl_wifi_sdio_controller_init(void)
{
    wifi_sdio_mask16(WIFI_SDIO_OFFS_IRQ32, 0x0800, 0x0000);
    wifi_sdio_mask16(WIFI_SDIO_OFFS_IRQ32, 0x1000, 0x0000);
    wifi_sdio_mask16(WIFI_SDIO_OFFS_IRQ32, 0x0000, 0x0402);

    wifi_sdio_mask16(WIFI_SDIO_OFFS_DATA16_CNT, 0x0022, 0x0002);

    wifi_sdio_mask16(WIFI_SDIO_OFFS_DATA16_CNT, 0x0020, 0x0000);
    wifi_sdio_write16(WIFI_SDIO_OFFS_DATA32_BLK_LEN, 128);

    wifi_sdio_write16(WIFI_SDIO_OFFS_DATA32_BLK_CNT, 0x0001);

    wifi_sdio_mask16(WIFI_SDIO_OFFS_RESET, 0x0003, 0x0000);
    wifi_sdio_mask16(WIFI_SDIO_OFFS_RESET, 0x0000, 0x0003);

    // Disable all interrupts.
    wifi_sdio_write32(WIFI_SDIO_OFFS_IRQ_MASK, 0xFFFFFFFF);

    wifi_sdio_mask16(0x0FC, 0x0000, 0x00DB);
    wifi_sdio_mask16(0x0FE, 0x0000, 0x00DB);

    wifi_sdio_mask16(WIFI_SDIO_OFFS_PORT_SEL, 0b11, 0);

    wifi_sdio_write16(WIFI_SDIO_OFFS_CLK_CNT, 0x0020);
    wifi_sdio_write16(WIFI_SDIO_OFFS_CARD_OPT, 0x40EE);

    wifi_sdio_mask16(WIFI_SDIO_OFFS_IRQ32, 0x8000, 0x0000);
    wifi_sdio_mask16(WIFI_SDIO_OFFS_IRQ32, 0x0000, 0x0100);
    wifi_sdio_mask16(WIFI_SDIO_OFFS_IRQ32, 0x0100, 0x0000);

    wifi_sdio_mask16(WIFI_SDIO_OFFS_PORT_SEL, 0b11, 0);

    wifi_sdio_write16(WIFI_SDIO_OFFS_DATA16_BLK_LEN, 128);
    wifi_sdio_write16(WIFI_SDIO_OFFS_STOP, 0x0100);
}

/*
static void wifi_sdio_setclk(u32 data)
{
    wifi_sdio_mask16(WIFI_SDIO_OFFS_CLK_CNT, 0x100, 0);
    wifi_sdio_mask16(WIFI_SDIO_OFFS_CLK_CNT, 0x2FF, data & 0x2FF);
    wifi_sdio_mask16(WIFI_SDIO_OFFS_CLK_CNT, 0x0, 0x100);
}

static void wifi_sdio_switch_device(uint32_t port, uint32_t bus_width, uint32_t clock_counter)
{
    // Reconfigure the bus to talk to the new device.
    wifi_sdio_mask16(WIFI_SDIO_OFFS_PORT_SEL, 0b11, port);
    wifi_sdio_setclk(clock_counter);

    // WIFI_SDIO_CARD_OPT bit 15: bus width (0 = 4-bit, 1 = 1-bit).
    if (bus_width == 4)
        wifi_sdio_mask16(WIFI_SDIO_OFFS_CARD_OPT, BIT(15), 0);
    else
        wifi_sdio_mask16(WIFI_SDIO_OFFS_CARD_OPT, 0, BIT(15));
}
*/

static int twl_wifi_card_wlan_init_bmi(void)
{
    // Select TWL WiFi mode
    gpioSetWifiMode(GPIO_WIFI_MODE_TWL);
    //swiDelay(5 * 134056); // 5 milliseconds. TODO: Is this delay required?

    u8 command[2];
    command[0] = WRITE_FOUT_1;
    command[1] = 0x80;
    rtcTransaction(command, 2, 0, 0);
    command[0] = WRITE_FOUT_2;
    command[1] = 0x00;
    rtcTransaction(command, 2, 0, 0);
    i2cWriteRegister(I2C_PM, 0x30, 0x13); // Enable wireless led and SDIO

    REG_SCFG_WL = SCFG_WL_OFFB; // SCFG_WL on?

	// Technically there should be more according to blocksds...
	// However I am too lazy and this seems to actually work, so...

	/*
    ioDelay(0xF000);

    // TODO is this needed?
    u32 scratch0 = wifi_card_bmi_read_register(0x0180C0);
    wifi_card_bmi_write_register(0x0180C0, scratch0 | 0x8);

    // TODO is this needed?
    u32 wlan_system_sleep = wifi_card_bmi_read_register(0x0040C4); // WLAN_SYSTEM_SLEEP
    wifi_card_bmi_write_register(0x0040C4, wlan_system_sleep | 1);

    wifi_card_bmi_write_register(0x004028, 0x5); // WLAN_CLOCK_CONTROL
    wifi_card_bmi_write_register(0x004020, 0x0);
    */

    return 0;
}

static int twl_wifi_card_wlan_init_bmifinish(void)
{
	// Technically there should be more according to blocksds...
	// However I am too lazy and this seems to actually work, so...
    return 0;
}

static int twl_wifi_card_wlan_init(void)
{
    int r = twl_wifi_card_wlan_init_bmi();
    if (r != 0)
        return r;

    return twl_wifi_card_wlan_init_bmifinish();
}

static void twl_wifi_ndma_init() {
	REG_NDMA_CR(WIFI_NDMA_CHAN) = 0;
    REG_NDMA_GCR = NDMA_GCR_FIXED_METHOD;
}


void initTWLWiFi() {
	twl_wifi_ndma_init();
	twl_wifi_sdio_controller_init();
	twl_wifi_card_wlan_init();
}
