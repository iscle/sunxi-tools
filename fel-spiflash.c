/*
 * (C) Copyright 2016 Siarhei Siamashka <siarhei.siamashka@gmail.com>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>

#include "fel_lib.h"
#include "progress.h"

#include "fel-remotefunc-spi-data-transfer.h"

/*****************************************************************************/

/* SPI-NAND Commands */
#define SPINAND_CMD_GET_FEATURE		0x0F
#define SPINAND_CMD_SET_FEATURE		0x1F
#define SPINAND_CMD_PAGE_READ		0x13
#define SPINAND_CMD_READ_CACHE		0x03  /* Normal read, no dummy */
#define SPINAND_CMD_READ_CACHE_FAST	0x0B  /* Fast read, 1 dummy byte */
#define SPINAND_CMD_READ_CACHE_X2	0x3B
#define SPINAND_CMD_READ_CACHE_X4	0x6B
#define SPINAND_CMD_READID		0x9F
#define SPINAND_CMD_WRITE_ENABLE	0x06
#define SPINAND_CMD_WRITE_DISABLE	0x04
#define SPINAND_CMD_BLOCK_ERASE		0xD8
#define SPINAND_CMD_PROGRAM_LOAD	0x02  /* Load data to cache */
#define SPINAND_CMD_PROGRAM_EXECUTE	0x10  /* Write cache to NAND array */

/* SPI-NAND Feature Registers */
#define SPINAND_FEATURE_STATUS		0xC0
#define SPINAND_STATUS_BUSY		(1 << 0)
#define SPINAND_STATUS_ECC_MASK		(3 << 4)
#define SPINAND_STATUS_FAIL		(1 << 2)

typedef enum {
	FLASH_TYPE_NOR,
	FLASH_TYPE_NAND
} spi_flash_type_t;

typedef struct {
	uint32_t  id;
	spi_flash_type_t type;
	char     *text_description;
	/* SPI-NOR specific fields */
	uint8_t   write_enable_cmd;
	uint8_t   large_erase_cmd;
	uint32_t  large_erase_size;
	uint8_t   small_erase_cmd;
	uint32_t  small_erase_size;
	uint8_t   program_cmd;
	uint32_t  program_size;
	/* SPI-NAND specific fields */
	uint32_t  page_size;
	uint32_t  oob_size;
	uint32_t  pages_per_block;
	uint32_t  block_count;
} spi_flash_info_t;

spi_flash_info_t spi_flash_info[] = {
	/* SPI-NOR flash chips */
	{ .id = 0xEF40, .type = FLASH_TYPE_NOR, .write_enable_cmd = 0x6,
	  .large_erase_cmd = 0xD8, .large_erase_size = 64 * 1024,
	  .small_erase_cmd = 0x20, .small_erase_size =  4 * 1024,
	  .program_cmd = 0x02, .program_size = 256,
	  .text_description = "Winbond W25Qxx" },
	{ .id = 0xC220, .type = FLASH_TYPE_NOR, .write_enable_cmd = 0x6,
	  .large_erase_cmd = 0xD8, .large_erase_size = 64 * 1024,
	  .small_erase_cmd = 0x20, .small_erase_size =  4 * 1024,
	  .program_cmd = 0x02, .program_size = 256,
	  .text_description = "Macronix MX25Lxxxx" },
	{ .id = 0x1C70, .type = FLASH_TYPE_NOR, .write_enable_cmd = 0x6,
	  .large_erase_cmd = 0xD8, .large_erase_size = 64 * 1024,
	  .small_erase_cmd = 0x20, .small_erase_size =  4 * 1024,
	  .program_cmd = 0x02, .program_size = 256,
	  .text_description = "Eon EN25QHxx" },
	/* SPI-NAND flash chips */
	{ .id = 0xC801, .type = FLASH_TYPE_NAND,
	  .page_size = 2048, .oob_size = 64,
	  .pages_per_block = 64, .block_count = 1024,
	  .text_description = "ESMT F50L1G41LB (128MB)" },
};

spi_flash_info_t default_spi_nor_info = {
	.id = 0x0000, .type = FLASH_TYPE_NOR, .write_enable_cmd = 0x6,
	.large_erase_cmd = 0xD8, .large_erase_size = 64 * 1024,
	.small_erase_cmd = 0x20, .small_erase_size =  4 * 1024,
	.program_cmd = 0x02, .program_size = 256,
	.text_description = "Unknown NOR",
};

spi_flash_info_t default_spi_nand_info = {
	.id = 0x0000, .type = FLASH_TYPE_NAND,
	.page_size = 2048, .oob_size = 64,
	.pages_per_block = 64, .block_count = 1024,
	.text_description = "Unknown NAND",
};

/*****************************************************************************/

uint32_t fel_readl(feldev_handle *dev, uint32_t addr);
void fel_writel(feldev_handle *dev, uint32_t addr, uint32_t val);
#define readl(addr)                 fel_readl(dev, (addr))
#define writel(val, addr)           fel_writel(dev, (addr), (val))

#define PA                          (0)
#define PB                          (1)
#define PC                          (2)

#define CCM_SPI0_CLK_OFF            0xa0
#define CCM_AHB_GATING0_OFF         0x60
#define CCM_AHB_GATE_SPI0           (1 << 20)
#define SUN6I_BUS_SOFT_RST_REG0_OFF 0x2c0
#define SUN6I_SPI0_RST              (1 << 20)
#define SUNIV_PLL6_CTL_OFF          0x28
#define SUNIV_AHB_APB_CFG_OFF       0x54

#define H6_CCM_SPI0_CLK_OFF         0x940
#define H6_CCM_SPI_BGR_OFF          0x96c
#define H6_CCM_SPI0_GATE_RESET      (1 << 0 | 1 << 16)

#define SUN4I_CTL_ENABLE            (1 << 0)
#define SUN4I_CTL_MASTER            (1 << 1)
#define SUN4I_CTL_TF_RST            (1 << 8)
#define SUN4I_CTL_RF_RST            (1 << 9)
#define SUN4I_CTL_XCH               (1 << 10)

#define SUN6I_TCR_XCH               (1U << 31)

#define SUN4I_SPI0_CCTL             (spi_base(dev) + 0x1C)
#define SUN4I_SPI0_CTL              (spi_base(dev) + 0x08)
#define SUN4I_SPI0_RX               (spi_base(dev) + 0x00)
#define SUN4I_SPI0_TX               (spi_base(dev) + 0x04)
#define SUN4I_SPI0_FIFO_STA         (spi_base(dev) + 0x28)
#define SUN4I_SPI0_BC               (spi_base(dev) + 0x20)
#define SUN4I_SPI0_TC               (spi_base(dev) + 0x24)

#define SUN6I_SPI0_CCTL             (spi_base(dev) + 0x24)
#define SUN6I_SPI0_GCR              (spi_base(dev) + 0x04)
#define SUN6I_SPI0_TCR              (spi_base(dev) + 0x08)
#define SUN6I_SPI0_FIFO_STA         (spi_base(dev) + 0x1C)
#define SUN6I_SPI0_MBC              (spi_base(dev) + 0x30)
#define SUN6I_SPI0_MTC              (spi_base(dev) + 0x34)
#define SUN6I_SPI0_BCC              (spi_base(dev) + 0x38)
#define SUN6I_SPI0_TXD              (spi_base(dev) + 0x200)
#define SUN6I_SPI0_RXD              (spi_base(dev) + 0x300)

#define CCM_SPI0_CLK_DIV_BY_2       (0x1000)
#define CCM_SPI0_CLK_DIV_BY_4       (0x1001)
#define CCM_SPI0_CLK_DIV_BY_6       (0x1002)
#define CCM_SPI0_CLK_DIV_BY_32      (0x100f)

static uint32_t spi_base(feldev_handle *dev)
{
	return dev->soc_info->spi_base;
}

/*
 * Configure pin function on a GPIO port
 */
static void gpio_set_cfgpin(feldev_handle *dev, int port_num, int pin_num,
			    int val)
{
	uint32_t cfg_reg;
	uint32_t pin_idx = pin_num % 8;
	uint32_t reg;

	cfg_reg = dev->soc_info->gpio_base;
	if (dev->soc_info->flags & GPIO_NCAT2)
		cfg_reg += port_num * 0x30;
	else
		cfg_reg += port_num * 0x24;
	cfg_reg += 4 * (pin_num / 8);

	reg = readl(cfg_reg);
	reg &= ~(0xf << (pin_idx * 4));
	reg |= val << (pin_idx * 4);
	writel(reg, cfg_reg);
}

static bool spi_is_sun6i(feldev_handle *dev)
{
	soc_info_t *soc_info = dev->soc_info;
	switch (soc_info->soc_id) {
	case 0x1623: /* A10 */
	case 0x1625: /* A13 */
	case 0x1651: /* A20 */
		return false;
	default:
		return true;
	}
}

/* Extract a pin number from the packed representation (one byte per pin) */
static uint8_t spi_pin(soc_info_t *soc_info, int pin)
{
	int shift = (pin - 1) * 8;

	return (soc_info->spi_pins >> shift) & 0xff;
}

/*
 * Init the SPI0 controller and setup pins muxing.
 */
static bool spi0_init(feldev_handle *dev)
{
	uint32_t reg_val;
	soc_info_t *soc_info = dev->soc_info;
	uint32_t ccu_base;

	if (!soc_info) {
		printf("Unable to fetch device information. "
		       "Possibly unknown device.\n");
		return false;
	}

	if (!soc_info->spi_base) {
		printf("SPI support not implemented yet for %x (%s)!\n",
		       soc_info->soc_id, soc_info->name);
		return false;
	}

	/* Setup SPI0 pins muxing */
	gpio_set_cfgpin(dev, PC, spi_pin(soc_info, 1), soc_info->spi_pinmux);
	gpio_set_cfgpin(dev, PC, spi_pin(soc_info, 2), soc_info->spi_pinmux);
	gpio_set_cfgpin(dev, PC, spi_pin(soc_info, 3), soc_info->spi_pinmux);
	gpio_set_cfgpin(dev, PC, spi_pin(soc_info, 4), soc_info->spi_pinmux);

	ccu_base = dev->soc_info->ccu_base;
	if (dev->soc_info->flags & H6_STYLE_CLOCKS) {
		reg_val = readl(ccu_base + H6_CCM_SPI_BGR_OFF);
		reg_val |= H6_CCM_SPI0_GATE_RESET;
		writel(reg_val, ccu_base + H6_CCM_SPI_BGR_OFF);
	} else {
		if (spi_is_sun6i(dev)) {
			/* Deassert SPI0 reset */
			reg_val = readl(ccu_base + SUN6I_BUS_SOFT_RST_REG0_OFF);
			reg_val |= SUN6I_SPI0_RST;
			writel(reg_val, ccu_base + SUN6I_BUS_SOFT_RST_REG0_OFF);
		}

		reg_val = readl(ccu_base + CCM_AHB_GATING0_OFF);
		reg_val |= CCM_AHB_GATE_SPI0;
		writel(reg_val, ccu_base + CCM_AHB_GATING0_OFF);
	}

	if (soc_info->soc_id == 0x1663) {	/* suniv F1C100s */
		/*
		 * suniv doesn't have a module clock for SPI0 and the clock
		 * source is always the AHB clock. Setup AHB to 200 MHz by
		 * setting PLL6 to 600 MHz with a divider of 3, then program
		 * the internal SPI dividier to 32.
		 */

		/* Set PLL6 to 600MHz */
		writel(0x80041801, ccu_base + SUNIV_PLL6_CTL_OFF);
		/* PLL6:AHB:APB = 6:2:1 */
		writel(0x00003180, ccu_base + SUNIV_AHB_APB_CFG_OFF);
		/* divide by 32 */
		writel(CCM_SPI0_CLK_DIV_BY_32, SUN6I_SPI0_CCTL);
	} else {
		/* divide 24MHz OSC by 4 */
		writel(CCM_SPI0_CLK_DIV_BY_4,
		       spi_is_sun6i(dev) ? SUN6I_SPI0_CCTL : SUN4I_SPI0_CCTL);
		/* Choose 24MHz from OSC24M and enable clock */
		if (dev->soc_info->flags & H6_STYLE_CLOCKS)
			writel(1U << 31, ccu_base + H6_CCM_SPI0_CLK_OFF);
		else
			writel(1U << 31, ccu_base + CCM_SPI0_CLK_OFF);
	}

	if (spi_is_sun6i(dev)) {
		/* Enable SPI in the master mode and do a soft reset */
		reg_val = readl(SUN6I_SPI0_GCR);
		reg_val |= (1U << 31) | 3;
		writel(reg_val, SUN6I_SPI0_GCR);
		/* Wait for completion */
		while (readl(SUN6I_SPI0_GCR) & (1U << 31)) {}
	} else {
		reg_val = readl(SUN4I_SPI0_CTL);
		reg_val |= SUN4I_CTL_MASTER;
		reg_val |= SUN4I_CTL_ENABLE | SUN4I_CTL_TF_RST | SUN4I_CTL_RF_RST;
		writel(reg_val, SUN4I_SPI0_CTL);
	}

	return true;
}

/*
 * Backup/restore the initial portion of the SRAM, which can be used as
 * a temporary data buffer.
 */
static void *backup_sram(feldev_handle *dev)
{
	soc_info_t *soc_info = dev->soc_info;
	size_t bufsize = soc_info->scratch_addr - soc_info->spl_addr;
	void *buf = malloc(bufsize);
	aw_fel_read(dev, soc_info->spl_addr, buf, bufsize);
	return buf;
}

static void restore_sram(feldev_handle *dev, void *buf)
{
	soc_info_t *soc_info = dev->soc_info;
	size_t bufsize = soc_info->scratch_addr - soc_info->spl_addr;
	aw_fel_write(dev, buf, soc_info->spl_addr, bufsize);
	free(buf);
}

static void prepare_spi_batch_data_transfer(feldev_handle *dev, uint32_t buf)
{
	if (spi_is_sun6i(dev)) {
		aw_fel_remotefunc_prepare_spi_batch_data_transfer(dev,
							    buf,
							    SUN6I_SPI0_TCR,
							    SUN6I_TCR_XCH,
							    SUN6I_SPI0_FIFO_STA,
							    SUN6I_SPI0_TXD,
							    SUN6I_SPI0_RXD,
							    SUN6I_SPI0_MBC,
							    SUN6I_SPI0_MTC,
							    SUN6I_SPI0_BCC);
	} else {
		aw_fel_remotefunc_prepare_spi_batch_data_transfer(dev,
							    buf,
							    SUN4I_SPI0_CTL,
							    SUN4I_CTL_XCH,
							    SUN4I_SPI0_FIFO_STA,
							    SUN4I_SPI0_TX,
							    SUN4I_SPI0_RX,
							    SUN4I_SPI0_BC,
							    SUN4I_SPI0_TC,
							    0);
	}
}

/*
 * Helper function to find flash info by ID
 */
static spi_flash_info_t *get_flash_info(uint32_t id)
{
	unsigned int i;
	uint16_t id_short = (id >> 8) & 0xFFFF;
	
	for (i = 0; i < sizeof(spi_flash_info) / sizeof(spi_flash_info[0]); i++) {
		if ((spi_flash_info[i].id & 0xFFFF) == id_short)
			return &spi_flash_info[i];
	}
	
	/* Detect type based on ID pattern - NAND typically has different ID structure */
	/* For NAND, byte 2 typically indicates capacity/type, while NOR uses different patterns */
	uint8_t mfr_id = (id >> 16) & 0xFF;
	uint8_t dev_id = (id >> 8) & 0xFF;
	
	/* Common NAND manufacturer IDs with NAND-specific device IDs */
	if ((mfr_id == 0xEF && dev_id >= 0xAA) ||  /* Winbond NAND */
	    (mfr_id == 0xC8 && dev_id >= 0x10 && dev_id <= 0x51) ||  /* GigaDevice NAND */
	    (mfr_id == 0x2C && dev_id >= 0x20 && dev_id <= 0x25)) {  /* Micron NAND */
		return &default_spi_nand_info;
	}
	
	return &default_spi_nor_info;
}

/*
 * Read SPI-NAND status register
 * Reference: Allwinner spinand_getsr() -> spic0_rw() with txnum=2, rxnum=1
 */
static uint8_t spinand_read_status(feldev_handle *dev, uint8_t *cmdbuf, 
				    soc_info_t *soc_info)
{
	/* GET FEATURE command to read status register
	 * New protocol: [txnum][rxnum][tx_data...][rx_data...]
	 * txnum=2, rxnum=1
	 */
	memset(cmdbuf, 0, 7);
	cmdbuf[1] = 2;  /* txnum = 2 bytes to send */
	cmdbuf[3] = 1;  /* rxnum = 1 byte to receive */
	cmdbuf[4] = SPINAND_CMD_GET_FEATURE;  /* 0x0F */
	cmdbuf[5] = SPINAND_FEATURE_STATUS;    /* 0xC0 - status register address */
	/* cmdbuf[6] = space for received status byte */
	
	aw_fel_write(dev, cmdbuf, soc_info->spl_addr, 7);
	aw_fel_remotefunc_execute(dev, NULL);
	/* Read status from rx_data position: 4 (header) + 2 (tx_data) = 6 */
	aw_fel_read(dev, soc_info->spl_addr + 6, cmdbuf, 1);
	
	return cmdbuf[0];
}

/*
 * Wait for SPI-NAND operation to complete
 */
static void spinand_wait_ready(feldev_handle *dev, uint8_t *cmdbuf, 
			       soc_info_t *soc_info)
{
	uint8_t status;
	int timeout = 1000;
	
	do {
		status = spinand_read_status(dev, cmdbuf, soc_info);
		if (!(status & SPINAND_STATUS_BUSY))
			break;
		timeout--;
	} while (timeout > 0);
	
	if (timeout == 0) {
		fprintf(stderr, "SPI-NAND: timeout waiting for ready\n");
	}
}

/*
 * Check if a block is bad by reading the OOB area
 * According to ESMT F50L1G41LB datasheet:
 * - Check 1st byte of spare area (byte 2048) in page 0 or page 1 of the block
 * - If ≠ 0xFF, block is bad
 */
static bool spinand_is_bad_block(feldev_handle *dev, uint32_t block_addr,
				  spi_flash_info_t *flash_info)
{
	soc_info_t *soc_info = dev->soc_info;
	uint32_t pages_per_block = flash_info->pages_per_block;
	uint32_t page_size = flash_info->page_size;
	size_t max_chunk_size = soc_info->scratch_addr - soc_info->spl_addr;
	if (max_chunk_size > 0x1000)
		max_chunk_size = 0x1000;
	if (max_chunk_size > 256)
		max_chunk_size = 256;
	
	uint8_t *cmdbuf = malloc(max_chunk_size);
	bool is_bad = false;
	
	/* Check page 0 and page 1 of the block */
	for (int page_in_block = 0; page_in_block < 2; page_in_block++) {
		uint32_t page_addr = block_addr * pages_per_block + page_in_block;
		
		/* Step 1: PAGE READ (0x13) - txnum=4, rxnum=0 */
		memset(cmdbuf, 0, 8);
		cmdbuf[1] = 4;  /* txnum = 4 bytes */
		cmdbuf[4] = SPINAND_CMD_PAGE_READ;  /* 0x13 */
		cmdbuf[5] = (page_addr >> 16) & 0xFF;
		cmdbuf[6] = (page_addr >> 8) & 0xFF;
		cmdbuf[7] = page_addr & 0xFF;
		
		aw_fel_write(dev, cmdbuf, soc_info->spl_addr, 8);
		aw_fel_remotefunc_execute(dev, NULL);
		
		/* Step 2: Wait for page read to complete */
		spinand_wait_ready(dev, cmdbuf, soc_info);
		
		/* Step 3: Read 1st OOB byte - txnum=4, rxnum=1 */
		memset(cmdbuf, 0, 9);
		cmdbuf[1] = 4;  /* txnum = 4 bytes */
		cmdbuf[3] = 1;  /* rxnum = 1 byte */
		cmdbuf[4] = SPINAND_CMD_READ_CACHE_FAST;  /* 0x0B */
		cmdbuf[5] = (page_size >> 8) & 0xFF;  /* Column address = page_size */
		cmdbuf[6] = page_size & 0xFF;
		cmdbuf[7] = 0;  /* Dummy byte */
		/* cmdbuf[8] = space for bad block marker */
		
		aw_fel_write(dev, cmdbuf, soc_info->spl_addr, 9);
		aw_fel_remotefunc_execute(dev, NULL);
		/* Read bad block marker from rx_data position: 4 + 4 = 8 */
		aw_fel_read(dev, soc_info->spl_addr + 8, cmdbuf, 1);
		
		uint8_t bad_block_marker = cmdbuf[0];
		
		/* If marker is not 0xFF, block is bad */
		if (bad_block_marker != 0xFF) {
			is_bad = true;
			break;  /* No need to check page 1 if page 0 already marked bad */
		}
	}
	
	free(cmdbuf);
	return is_bad;
}

/*
 * Read a page from SPI-NAND flash
 */
static void spinand_read_page(feldev_handle *dev, uint32_t page_addr, 
			      void *buf, size_t len)
{
	soc_info_t *soc_info = dev->soc_info;
	size_t max_chunk_size = soc_info->scratch_addr - soc_info->spl_addr;
	if (max_chunk_size > 0x1000)
		max_chunk_size = 0x1000;
	
	uint8_t *cmdbuf = malloc(max_chunk_size);
	uint8_t *buf8 = (uint8_t *)buf;
	
	/* Step 1: PAGE READ (0x13) - Load page from NAND array to cache
	 * Reference: Allwinner spinand_read() function
	 * New protocol: txnum=4, rxnum=0
	 */
	memset(cmdbuf, 0, 8);
	cmdbuf[1] = 4;  /* txnum = 4 bytes to send */
	cmdbuf[4] = SPINAND_CMD_PAGE_READ;  /* 0x13 */
	cmdbuf[5] = (page_addr >> 16) & 0xFF;  /* Row address [23:16] */
	cmdbuf[6] = (page_addr >> 8) & 0xFF;   /* Row address [15:8] */
	cmdbuf[7] = page_addr & 0xFF;          /* Row address [7:0] */
	
	aw_fel_write(dev, cmdbuf, soc_info->spl_addr, 8);
	aw_fel_remotefunc_execute(dev, NULL);
	
	/* Step 2: Wait for PAGE READ operation to complete
	 * Poll status register until OIP bit = 0
	 */
	spinand_wait_ready(dev, cmdbuf, soc_info);
	
	/* Step 3: READ FROM CACHE (0x0B) - Read data from cache
	 * Reference: Allwinner spinand_read() -> spic0_rw() with txnum=4, rxnum=data_size
	 * New protocol: txnum=4 (cmd+addr+dummy), rxnum=chunk_size
	 * 
	 * Benefits of new protocol:
	 * - No padding bytes sent (only 4 TX bytes instead of 4+chunk_size)
	 * - RX buffer contains only data (no junk bytes to skip)
	 */
	uint32_t offset_in_page = 0;
	while (len > 0) {
		size_t chunk_size = len;
		/* Reserve space for: 4-byte header + 4-byte TX + chunk_size RX */
		if (chunk_size > max_chunk_size - 8)
			chunk_size = max_chunk_size - 8;
		
		size_t total_size = 4 + 4 + chunk_size;
		memset(cmdbuf, 0, total_size);
		cmdbuf[1] = 4;  /* txnum = 4 bytes to send */
		cmdbuf[2] = (chunk_size >> 8) & 0xFF;  /* rxnum high */
		cmdbuf[3] = chunk_size & 0xFF;         /* rxnum low */
		cmdbuf[4] = SPINAND_CMD_READ_CACHE_FAST;  /* 0x0B */
		cmdbuf[5] = (offset_in_page >> 8) & 0xFF; /* Column address [15:8] */
		cmdbuf[6] = offset_in_page & 0xFF;        /* Column address [7:0] */
		cmdbuf[7] = 0;                            /* Dummy byte */
		/* cmdbuf[8...] = space for chunk_size RX bytes (already zeroed) */
		
		/* Transfer buffer to device and execute SPI transfer */
		aw_fel_write(dev, cmdbuf, soc_info->spl_addr, total_size);
		aw_fel_remotefunc_execute(dev, NULL);
		
		/* Read data from rx_data position: 4 (header) + 4 (tx_data) = 8 */
		aw_fel_read(dev, soc_info->spl_addr + 8, buf8, chunk_size);
		
		len -= chunk_size;
		offset_in_page += chunk_size;
		buf8 += chunk_size;
	}
	
	free(cmdbuf);
}

/*
 * Detect flash type (NOR or NAND) by reading JEDEC ID
 * SPI-NAND Read ID: 0x9F 0x00 [5 ID bytes: mfr, device, 3rd, 4th, 5th]
 */
static spi_flash_info_t *detect_flash_type(feldev_handle *dev)
{
	soc_info_t *soc_info = dev->soc_info;
	/* New protocol: [txnum_h][txnum_l][rxnum_h][rxnum_l][tx_data...][rx_space...] */
	/* txnum = 2 (0x9F, 0x00), rxnum = 5 (manufacturer, device, 3 continuation bytes) */
	unsigned char buf[12] = { 0, 2, 0, 5, 0x9F, 0x00, 0, 0, 0, 0, 0, 0 };
	
	aw_fel_write(dev, buf, soc_info->spl_addr, sizeof(buf));
	prepare_spi_batch_data_transfer(dev, soc_info->spl_addr);
	aw_fel_remotefunc_execute(dev, NULL);
	aw_fel_read(dev, soc_info->spl_addr, buf, sizeof(buf));
	
	/* RX data starts at offset 4 + txnum = 4 + 2 = 6 */
	/* buf[6]=manufacturer, buf[7]=device, buf[8]=3rd ID */
	uint32_t id = (buf[6] << 16) | (buf[7] << 8) | buf[8];
	
	return get_flash_info(id);
}

/*
 * Read data from SPI-NOR flash
 */
static void spi_nor_read(feldev_handle *dev, uint32_t offset, void *buf, 
			 size_t len, progress_cb_t progress, FILE *out_file)
{
	soc_info_t *soc_info = dev->soc_info;
	uint8_t *buf8 = (uint8_t *)buf;
	size_t max_chunk_size = soc_info->scratch_addr - soc_info->spl_addr;
	if (max_chunk_size > 0x1000)
		max_chunk_size = 0x1000;
	uint8_t *cmdbuf = malloc(max_chunk_size);
	memset(cmdbuf, 0, max_chunk_size);
	aw_fel_write(dev, cmdbuf, soc_info->spl_addr, max_chunk_size);

	prepare_spi_batch_data_transfer(dev, soc_info->spl_addr);

	progress_start(progress, len);
	while (len > 0) {
		size_t chunk_size = len;
		if (chunk_size > max_chunk_size - 8)
			chunk_size = max_chunk_size - 8;

		memset(cmdbuf, 0, max_chunk_size);
		cmdbuf[0] = (chunk_size + 4) >> 8;
		cmdbuf[1] = (chunk_size + 4);
		cmdbuf[2] = 3;  /* READ command for NOR */
		cmdbuf[3] = offset >> 16;
		cmdbuf[4] = offset >> 8;
		cmdbuf[5] = offset;

		if (chunk_size == max_chunk_size - 8)
			aw_fel_write(dev, cmdbuf, soc_info->spl_addr, 6);
		else
			aw_fel_write(dev, cmdbuf, soc_info->spl_addr, chunk_size + 8);
		aw_fel_remotefunc_execute(dev, NULL);
		
		if (out_file) {
			/* Read directly and write to file incrementally */
			aw_fel_read(dev, soc_info->spl_addr + 6, cmdbuf, chunk_size);
			if (fwrite(cmdbuf, 1, chunk_size, out_file) != chunk_size) {
				fprintf(stderr, "Error writing to file\n");
				free(cmdbuf);
				return;
			}
		} else {
			/* Read into buffer */
			aw_fel_read(dev, soc_info->spl_addr + 6, buf8, chunk_size);
			buf8 += chunk_size;
		}

		len -= chunk_size;
		offset += chunk_size;
		progress_update(chunk_size);
	}

	free(cmdbuf);
}

/*
 * Read data from SPI-NAND flash with bad block checking
 */
static void spi_nand_read(feldev_handle *dev, uint32_t offset, void *buf, 
			  size_t len, spi_flash_info_t *flash_info, 
			  progress_cb_t progress, FILE *out_file)
{
	uint8_t *buf8 = (uint8_t *)buf;
	uint32_t page_size = flash_info->page_size;
	uint32_t pages_per_block = flash_info->pages_per_block;
	uint32_t page_addr = offset / page_size;
	uint32_t page_offset = offset % page_size;
	uint32_t last_checked_block = 0xFFFFFFFF;
	int bad_block_count = 0;
	
	prepare_spi_batch_data_transfer(dev, dev->soc_info->spl_addr);
	progress_start(progress, len);
	
	/* Read first partial page if offset is not page-aligned */
	if (page_offset != 0) {
		size_t read_size = page_size - page_offset;
		if (read_size > len)
			read_size = len;
		
		/* Check for bad block when entering a new block */
		uint32_t block_addr = page_addr / pages_per_block;
		if (block_addr != last_checked_block) {
			if (spinand_is_bad_block(dev, block_addr, flash_info)) {
				fprintf(stderr, "Warning: Bad block %u detected (page %u). Reading anyway (raw dump).\n",
					block_addr, page_addr);
				bad_block_count++;
			}
			last_checked_block = block_addr;
		}
		
		uint8_t *page_buf = malloc(page_size);
		spinand_read_page(dev, page_addr, page_buf, page_size);
		
		if (out_file) {
			if (fwrite(page_buf + page_offset, 1, read_size, out_file) != read_size) {
				fprintf(stderr, "Error writing to file\n");
				free(page_buf);
				return;
			}
		} else {
			memcpy(buf8, page_buf + page_offset, read_size);
			buf8 += read_size;
		}
		
		free(page_buf);
		len -= read_size;
		page_addr++;
		progress_update(read_size);
	}
	
	/* Read full pages */
	uint8_t *page_buf = out_file ? malloc(page_size) : NULL;
	while (len >= page_size) {
		/* Check for bad block when entering a new block */
		uint32_t block_addr = page_addr / pages_per_block;
		if (block_addr != last_checked_block) {
			if (spinand_is_bad_block(dev, block_addr, flash_info)) {
				fprintf(stderr, "Warning: Bad block %u detected (page %u). Reading anyway (raw dump).\n",
					block_addr, page_addr);
				bad_block_count++;
			}
			last_checked_block = block_addr;
		}
		
		if (out_file) {
			spinand_read_page(dev, page_addr, page_buf, page_size);
			if (fwrite(page_buf, 1, page_size, out_file) != page_size) {
				fprintf(stderr, "Error writing to file\n");
				free(page_buf);
				return;
			}
		} else {
			spinand_read_page(dev, page_addr, buf8, page_size);
			buf8 += page_size;
		}
		
		len -= page_size;
		page_addr++;
		progress_update(page_size);
	}
	if (page_buf)
		free(page_buf);
	
	/* Read final partial page */
	if (len > 0) {
		/* Check for bad block when entering a new block */
		uint32_t block_addr = page_addr / pages_per_block;
		if (block_addr != last_checked_block) {
			if (spinand_is_bad_block(dev, block_addr, flash_info)) {
				fprintf(stderr, "Warning: Bad block %u detected (page %u). Reading anyway (raw dump).\n",
					block_addr, page_addr);
				bad_block_count++;
			}
			last_checked_block = block_addr;
		}
		
		uint8_t *final_page_buf = malloc(page_size);
		spinand_read_page(dev, page_addr, final_page_buf, page_size);
		
		if (out_file) {
			if (fwrite(final_page_buf, 1, len, out_file) != len) {
				fprintf(stderr, "Error writing to file\n");
				free(final_page_buf);
				return;
			}
		} else {
			memcpy(buf8, final_page_buf, len);
		}
		
		free(final_page_buf);
		progress_update(len);
	}
	
	if (bad_block_count > 0) {
		fprintf(stderr, "\nTotal bad blocks encountered: %d\n", bad_block_count);
	}
}

/*
 * Send WRITE ENABLE command to SPI-NAND
 * New protocol: txnum=1, rxnum=0
 */
static void spinand_write_enable(feldev_handle *dev)
{
	soc_info_t *soc_info = dev->soc_info;
	uint8_t cmdbuf[12];
	
	memset(cmdbuf, 0, sizeof(cmdbuf));
	cmdbuf[1] = 1;  /* txnum = 1 byte */
	cmdbuf[4] = SPINAND_CMD_WRITE_ENABLE;  /* 0x06 */
	
	aw_fel_write(dev, cmdbuf, soc_info->spl_addr, 5);
	aw_fel_remotefunc_execute(dev, NULL);
}

/*
 * Erase a block in SPI-NAND
 */
static bool spinand_erase_block(feldev_handle *dev, uint32_t block_addr)
{
	soc_info_t *soc_info = dev->soc_info;
	uint8_t cmdbuf[16];
	uint32_t page_addr = block_addr * 64;  /* First page of block */
	
	/* Step 1: WRITE ENABLE */
	spinand_write_enable(dev);
	
	/* Step 2: BLOCK ERASE (0xD8) - txnum=4, rxnum=0 */
	memset(cmdbuf, 0, sizeof(cmdbuf));
	cmdbuf[1] = 4;  /* txnum = 4 bytes */
	cmdbuf[4] = SPINAND_CMD_BLOCK_ERASE;  /* 0xD8 */
	cmdbuf[5] = (page_addr >> 16) & 0xFF;
	cmdbuf[6] = (page_addr >> 8) & 0xFF;
	cmdbuf[7] = page_addr & 0xFF;
	
	aw_fel_write(dev, cmdbuf, soc_info->spl_addr, 8);
	aw_fel_remotefunc_execute(dev, NULL);
	
	/* Step 3: Wait for erase to complete */
	spinand_wait_ready(dev, cmdbuf, soc_info);
	
	/* Step 4: Check status for erase failure */
	uint8_t status = spinand_read_status(dev, cmdbuf, soc_info);
	if (status & SPINAND_STATUS_FAIL) {
		fprintf(stderr, "Error: Block erase failed at block %u\n", block_addr);
		return false;
	}
	
	return true;
}

/*
 * Program (write) a page in SPI-NAND
 */
static bool spinand_program_page(feldev_handle *dev, uint32_t page_addr,
				 void *buf, size_t len)
{
	soc_info_t *soc_info = dev->soc_info;
	size_t max_chunk_size = soc_info->scratch_addr - soc_info->spl_addr;
	if (max_chunk_size > 0x1000)
		max_chunk_size = 0x1000;
	if (max_chunk_size > 256)
		max_chunk_size = 256;
	
	uint8_t *cmdbuf = malloc(max_chunk_size);
	uint8_t *buf8 = (uint8_t *)buf;
	
	/* Step 1: WRITE ENABLE */
	spinand_write_enable(dev);
	
	/* Step 2: PROGRAM LOAD (0x02) - write data to cache in chunks
	 * New protocol: txnum=3+chunk_size, rxnum=0
	 */
	uint32_t offset_in_page = 0;
	while (len > 0) {
		size_t chunk_size = len;
		/* Reserve space for: 4-byte header + (3+chunk_size) TX */
		if (chunk_size > max_chunk_size - 7)
			chunk_size = max_chunk_size - 7;
		
		size_t txnum = 3 + chunk_size;  /* cmd + 2 addr + data */
		size_t total_size = 4 + txnum;  /* header + tx */
		memset(cmdbuf, 0, total_size);
		cmdbuf[0] = (txnum >> 8) & 0xFF;  /* txnum high */
		cmdbuf[1] = txnum & 0xFF;         /* txnum low */
		cmdbuf[4] = SPINAND_CMD_PROGRAM_LOAD;  /* 0x02 */
		cmdbuf[5] = (offset_in_page >> 8) & 0xFF;  /* Column address high */
		cmdbuf[6] = offset_in_page & 0xFF;         /* Column address low */
		
		/* Copy data to buffer */
		memcpy(cmdbuf + 7, buf8, chunk_size);
		
		aw_fel_write(dev, cmdbuf, soc_info->spl_addr, total_size);
		aw_fel_remotefunc_execute(dev, NULL);
		
		len -= chunk_size;
		offset_in_page += chunk_size;
		buf8 += chunk_size;
	}
	
	/* Step 3: PROGRAM EXECUTE (0x10) - write cache to NAND array
	 * New protocol: txnum=4, rxnum=0
	 */
	memset(cmdbuf, 0, 16);
	cmdbuf[1] = 4;  /* txnum = 4 bytes */
	cmdbuf[4] = SPINAND_CMD_PROGRAM_EXECUTE;  /* 0x10 */
	cmdbuf[5] = (page_addr >> 16) & 0xFF;
	cmdbuf[6] = (page_addr >> 8) & 0xFF;
	cmdbuf[7] = page_addr & 0xFF;
	
	aw_fel_write(dev, cmdbuf, soc_info->spl_addr, 8);
	aw_fel_remotefunc_execute(dev, NULL);
	
	/* Step 4: Wait for program to complete */
	spinand_wait_ready(dev, cmdbuf, soc_info);
	
	/* Step 5: Check status for program failure */
	uint8_t status = spinand_read_status(dev, cmdbuf, soc_info);
	
	free(cmdbuf);
	
	if (status & SPINAND_STATUS_FAIL) {
		fprintf(stderr, "Error: Page program failed at page %u\n", page_addr);
		return false;
	}
	
	return true;
}

/*
 * Write data to SPI-NAND flash
 */
static void spi_nand_write(feldev_handle *dev, uint32_t offset, void *buf,
			   size_t len, spi_flash_info_t *flash_info,
			   progress_cb_t progress)
{
	uint8_t *buf8 = (uint8_t *)buf;
	uint32_t page_size = flash_info->page_size;
	uint32_t pages_per_block = flash_info->pages_per_block;
	uint32_t page_addr = offset / page_size;
	uint32_t page_offset = offset % page_size;
	
	if (page_offset != 0) {
		fprintf(stderr, "Error: SPI-NAND write must be page-aligned (offset must be multiple of %u)\n",
			page_size);
		return;
	}
	
	prepare_spi_batch_data_transfer(dev, dev->soc_info->spl_addr);
	progress_start(progress, len);
	
	uint32_t current_block = 0xFFFFFFFF;
	
	while (len > 0) {
		uint32_t block_addr = page_addr / pages_per_block;
		
		/* Check if we need to erase a new block */
		if (block_addr != current_block) {
			/* Check for bad block */
			if (spinand_is_bad_block(dev, block_addr, flash_info)) {
				fprintf(stderr, "Error: Cannot write to bad block %u\n", block_addr);
				return;
			}
			
			printf("Erasing block %u...\n", block_addr);
			if (!spinand_erase_block(dev, block_addr)) {
				fprintf(stderr, "Error: Failed to erase block %u\n", block_addr);
				return;
			}
			current_block = block_addr;
		}
		
		/* Write one page */
		size_t write_size = page_size;
		if (write_size > len)
			write_size = len;
		
		if (!spinand_program_page(dev, page_addr, buf8, write_size)) {
			fprintf(stderr, "Error: Failed to program page %u\n", page_addr);
			return;
		}
		
		buf8 += write_size;
		len -= write_size;
		page_addr++;
		progress_update(write_size);
	}
}

/*
 * Read data from the SPI flash. Use the first 4KiB of SRAM as the data buffer.
 * Automatically detects and supports both SPI-NOR and SPI-NAND.
 * If out_file is provided, data will be written incrementally to the file.
 * Otherwise, data will be written to the provided buffer.
 */
void aw_fel_spiflash_read(feldev_handle *dev,
			  uint32_t offset, void *buf, size_t len,
			  progress_cb_t progress, FILE *out_file)
{
	void *backup = backup_sram(dev);

	if (!spi0_init(dev)) {
		restore_sram(dev, backup);
		return;
	}

	/* Detect flash type */
	spi_flash_info_t *flash_info = detect_flash_type(dev);
	
	printf("Detected %s flash: %s\n", 
	       flash_info->type == FLASH_TYPE_NAND ? "NAND" : "NOR",
	       flash_info->text_description);
	
	if (flash_info->type == FLASH_TYPE_NAND) {
		spi_nand_read(dev, offset, buf, len, flash_info, progress, out_file);
	} else {
		spi_nor_read(dev, offset, buf, len, progress, out_file);
	}

	restore_sram(dev, backup);
}

/*
 * Write data to the SPI flash. Use the first 4KiB of SRAM as the data buffer.
 */

#define CMD_WRITE_ENABLE 0x06

void aw_fel_spiflash_write_helper(feldev_handle *dev,
				  uint32_t offset, void *buf, size_t len,
				  size_t erase_size, uint8_t erase_cmd,
				  size_t program_size, uint8_t program_cmd)
{
	soc_info_t *soc_info = dev->soc_info;
	uint8_t *buf8 = (uint8_t *)buf;
	size_t max_chunk_size = soc_info->scratch_addr - soc_info->spl_addr;
	size_t cmd_idx;

	if (max_chunk_size > 0x1000)
		max_chunk_size = 0x1000;
	uint8_t *cmdbuf = malloc(max_chunk_size);
	cmd_idx = 0;

	prepare_spi_batch_data_transfer(dev, soc_info->spl_addr);

	while (len > 0) {
		while (len > 0 && max_chunk_size - cmd_idx > program_size + 64) {
			if (offset % erase_size == 0) {
				/* Emit write enable command */
				cmdbuf[cmd_idx++] = 0;
				cmdbuf[cmd_idx++] = 1;
				cmdbuf[cmd_idx++] = CMD_WRITE_ENABLE;
				/* Emit erase command */
				cmdbuf[cmd_idx++] = 0;
				cmdbuf[cmd_idx++] = 4;
				cmdbuf[cmd_idx++] = erase_cmd;
				cmdbuf[cmd_idx++] = offset >> 16;
				cmdbuf[cmd_idx++] = offset >> 8;
				cmdbuf[cmd_idx++] = offset;
				/* Emit wait for completion */
				cmdbuf[cmd_idx++] = 0xFF;
				cmdbuf[cmd_idx++] = 0xFF;
			}
			/* Emit write enable command */
			cmdbuf[cmd_idx++] = 0;
			cmdbuf[cmd_idx++] = 1;
			cmdbuf[cmd_idx++] = CMD_WRITE_ENABLE;
			/* Emit page program command */
			size_t write_count = program_size;
			if (write_count > len)
				write_count = len;
			cmdbuf[cmd_idx++] = (4 + write_count) >> 8;
			cmdbuf[cmd_idx++] = 4 + write_count;
			cmdbuf[cmd_idx++] = program_cmd;
			cmdbuf[cmd_idx++] = offset >> 16;
			cmdbuf[cmd_idx++] = offset >> 8;
			cmdbuf[cmd_idx++] = offset;
			memcpy(cmdbuf + cmd_idx, buf8, write_count);
			cmd_idx += write_count;
			buf8    += write_count;
			len     -= write_count;
			offset  += write_count;
			/* Emit wait for completion */
			cmdbuf[cmd_idx++] = 0xFF;
			cmdbuf[cmd_idx++] = 0xFF;
		}
		/* Emit the end marker */
		cmdbuf[cmd_idx++] = 0;
		cmdbuf[cmd_idx++] = 0;

		/* Flush */
		aw_fel_write(dev, cmdbuf, soc_info->spl_addr, cmd_idx);
		aw_fel_remotefunc_execute(dev, NULL);
		cmd_idx = 0;
	}

	free(cmdbuf);
}

void aw_fel_spiflash_write(feldev_handle *dev,
			   uint32_t offset, void *buf, size_t len,
			   progress_cb_t progress)
{
	void *backup = backup_sram(dev);
	uint8_t *buf8 = (uint8_t *)buf;

	if (!spi0_init(dev)) {
		restore_sram(dev, backup);
		return;
	}

	/* Detect flash type */
	spi_flash_info_t *flash_info = detect_flash_type(dev);
	
	printf("Writing to %s flash: %s\n", 
	       flash_info->type == FLASH_TYPE_NAND ? "NAND" : "NOR",
	       flash_info->text_description);
	
	if (flash_info->type == FLASH_TYPE_NAND) {
		/* SPI-NAND write path */
		spi_nand_write(dev, offset, buf, len, flash_info, progress);
	} else {
		/* SPI-NOR write path (existing code) */
		if ((offset % flash_info->small_erase_size) != 0) {
			fprintf(stderr, "aw_fel_spiflash_write: 'addr' must be %d bytes aligned\n",
				flash_info->small_erase_size);
			restore_sram(dev, backup);
			return;
		}

		progress_start(progress, len);
		while (len > 0) {
			size_t write_count;
			if ((offset % flash_info->large_erase_size) != 0 ||
								len < flash_info->large_erase_size) {

				write_count = flash_info->small_erase_size;
				if (write_count > len)
					write_count = len;
				aw_fel_spiflash_write_helper(dev, offset, buf8,
					write_count,
					flash_info->small_erase_size, flash_info->small_erase_cmd,
					flash_info->program_size, flash_info->program_cmd);
			} else {
				write_count = flash_info->large_erase_size;
				if (write_count > len)
					write_count = len;
				aw_fel_spiflash_write_helper(dev, offset, buf8,
					write_count,
					flash_info->large_erase_size, flash_info->large_erase_cmd,
					flash_info->program_size, flash_info->program_cmd);
			}

			len    -= write_count;
			offset += write_count;
			buf8   += write_count;
			progress_update(write_count);
		}
	}

	restore_sram(dev, backup);
}

/*
 * Use the read JEDEC ID (9Fh) command.
 * SPI-NAND Read ID: 0x9F 0x00 [5 ID bytes: mfr, device, 3rd, 4th, 5th]
 */
void aw_fel_spiflash_info(feldev_handle *dev)
{
	soc_info_t *soc_info = dev->soc_info;
	const char *manufacturer;
	/* New protocol: [txnum_h][txnum_l][rxnum_h][rxnum_l][tx_data...][rx_space...] */
	/* txnum = 2 (0x9F, 0x00), rxnum = 5 (manufacturer, device, 3 continuation bytes) */
	unsigned char buf[12] = { 0, 2, 0, 5, 0x9F, 0x00, 0, 0, 0, 0, 0, 0 };
	void *backup = backup_sram(dev);

	if (!spi0_init(dev))
		return;

	aw_fel_write(dev, buf, soc_info->spl_addr, sizeof(buf));
	prepare_spi_batch_data_transfer(dev, soc_info->spl_addr);
	aw_fel_remotefunc_execute(dev, NULL);
	aw_fel_read(dev, soc_info->spl_addr, buf, sizeof(buf));

	restore_sram(dev, backup);

	/* RX data starts at offset 4 + txnum = 4 + 2 = 6 */
	/* buf[6]=manufacturer, buf[7]=device, buf[8]=3rd ID, buf[9]=4th ID, buf[10]=5th ID */
	/* Assume that the MISO pin is either pulled up or down */
	if (buf[6] == 0x00 || buf[6] == 0xFF) {
		printf("No SPI flash detected.\n");
		return;
	}

	uint32_t id = (buf[6] << 16) | (buf[7] << 8) | buf[8];
	spi_flash_info_t *flash_info = get_flash_info(id);

	switch (buf[6]) {
	case 0xEF:
		manufacturer = "Winbond";
		break;
	case 0xC2:
		manufacturer = "Macronix";
		break;
	case 0xC8:
		/* C8 is used by both GigaDevice and ESMT */
		if (buf[7] == 0x01)
			manufacturer = "ESMT";
		else
			manufacturer = "GigaDevice";
		break;
	case 0x1C:
		manufacturer = "Eon";
		break;
	case 0x2C:
		manufacturer = "Micron";
		break;
	default:
		manufacturer = "Unknown";
		break;
	}

	printf("Manufacturer: %s (%02Xh)\n", manufacturer, buf[6]);
	printf("Device ID: %02Xh %02Xh %02Xh %02Xh (5 bytes total)\n", 
	       buf[7], buf[8], buf[9], buf[10]);
	printf("Flash Type: %s\n", 
	       flash_info->type == FLASH_TYPE_NAND ? "SPI-NAND" : "SPI-NOR");
	printf("Description: %s\n", flash_info->text_description);
	
	if (flash_info->type == FLASH_TYPE_NAND) {
		uint64_t total_size = (uint64_t)flash_info->page_size * 
		                       flash_info->pages_per_block * 
		                       flash_info->block_count;
		printf("NAND Configuration:\n");
		printf("  Page size: %u bytes\n", flash_info->page_size);
		printf("  OOB size: %u bytes\n", flash_info->oob_size);
		printf("  Pages per block: %u\n", flash_info->pages_per_block);
		printf("  Block count: %u\n", flash_info->block_count);
		printf("  Total size: %llu bytes (%llu MB)\n", 
		       (unsigned long long)total_size,
		       (unsigned long long)(total_size / (1024 * 1024)));
	} else {
		/* For NOR, try to determine size from device ID (third byte) */
		if (buf[6] >= 0x10 && buf[6] <= 0x22) {
			uint32_t size = 1U << buf[6];
			printf("Size: %u bytes (%u KB)\n", size, size / 1024);
		}
	}
}

/*
 * Show a help message about the available "spiflash-*" commands.
 */
void aw_fel_spiflash_help(void)
{
	printf("	spiflash-info			Retrieves basic information\n"
	       "	spiflash-read addr length file	Write SPI flash contents into file\n"
	       "	spiflash-write addr file	Store file contents into SPI flash\n");
}
