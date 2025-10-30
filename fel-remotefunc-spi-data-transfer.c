/*
 * Copyright © 2016 Siarhei Siamashka <siarhei.siamashka@gmail.com>
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation files (the "Software"),
 * to deal in the Software without restriction, including without limitation
 * the rights to use, copy, modify, merge, publish, distribute, sublicense,
 * and/or sell copies of the Software, and to permit persons to whom the
 * Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice (including the next
 * paragraph) shall be included in all copies or substantial portions of the
 * Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL
 * THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
 * DEALINGS IN THE SOFTWARE.
 */

typedef unsigned int  u32;
typedef unsigned char u8;

#define readl(addr)		(*((volatile u32 *)(addr)))
#define writel(v, addr)		(*((volatile u32 *)(addr)) = (u32)(v))
#define readb(addr)		(*((volatile u8 *)(addr)))
#define writeb(v, addr)		(*((volatile u8 *)(addr)) = (u8)(v))

/*
 * SPI data transfer with FIFO management for any size transfer.
 *
 * Handles full-duplex SPI properly:
 * - During TX phase: send real data, discard junk RX
 * - During RX phase: send dummy (hardware auto), store real RX
 * - Manages 64-byte FIFO to prevent overflow
 */
static void inline __attribute((always_inline)) spi_data_transfer(u8 *txbuf,
							   u32 txnum,
							   u8 *rxbuf,
							   u32 rxnum,
							   void *spi_ctl_reg,
							   u32 spi_ctl_xch_bitmask,
							   void *spi_fifo_reg,
							   void *spi_tx_reg,
							   void *spi_rx_reg,
							   void *spi_bc_reg,
							   void *spi_tc_reg,
							   void *spi_bcc_reg)
{
	u32 tx_sent = 0;
	u32 rx_received = 0;
	u32 total_bytes = txnum + rxnum;
	u32 timeout;

	/* Configure SPI transfer size */
	writel(txnum, spi_tc_reg);       /* MTC = TX bytes */
	writel(total_bytes, spi_bc_reg); /* MBC = total clocks */
	if (spi_bcc_reg)
		writel(total_bytes, spi_bcc_reg);

	/* Pre-fill TX FIFO (up to 60 bytes to leave room) */
	while (tx_sent < txnum && tx_sent < 60) {
		writeb(txbuf[tx_sent], spi_tx_reg);
		tx_sent++;
	}

	/* Start the SPI transfer */
	writel(readl(spi_ctl_reg) | spi_ctl_xch_bitmask, spi_ctl_reg);

	/* Main transfer loop - handle TX and RX with FIFO management */
	while (rx_received < total_bytes) {
		u32 fiforeg = readl(spi_fifo_reg);
		u32 rxfifo = fiforeg & 0x7f;         /* RX FIFO count */
		u32 txfifo = (fiforeg >> 16) & 0x7f; /* TX FIFO count */

		/* Drain RX FIFO */
		while (rxfifo > 0) {
			u8 byte = readb(spi_rx_reg);
			
			/* Discard junk during TX phase, store real data during RX phase */
			if (rx_received >= txnum) {
				rxbuf[rx_received - txnum] = byte;
			}
			
			rx_received++;
			rxfifo--;
		}

		/* Refill TX FIFO (keep it under 60 to prevent overflow) */
		while (txfifo < 60 && tx_sent < txnum) {
			writeb(txbuf[tx_sent], spi_tx_reg);
			tx_sent++;
			txfifo++;
		}
	}

	/* Wait for transfer to complete */
	timeout = 0xfffff;
	while ((readl(spi_ctl_reg) & spi_ctl_xch_bitmask) && timeout--)
		;
}

/*
 * Single SPI transfer function - executes one command per call.
 * 
 * Buffer format (simple and efficient):
 *   [2-byte txnum][2-byte rxnum][tx_data...][space for rx_data...]
 * 
 * Where:
 * - txnum (big-endian): Number of bytes to transmit
 * - rxnum (big-endian): Number of bytes to receive
 * - tx_data: txnum bytes of data to send (command + address)
 * - rx_data: rxnum bytes will be stored here after transfer
 * 
 * Examples:
 * 
 * 1. PAGE READ command (no data to receive):
 *    [0x00][0x04][0x00][0x00][0x13][page_h][page_m][page_l]
 *     └─tx=4──┘ └─rx=0──┘ └────── 4 TX bytes ──────┘
 * 
 * 2. GET FEATURE (read 1 status byte):
 *    [0x00][0x02][0x00][0x01][0x0F][0xC0][__]
 *     └─tx=2──┘ └─rx=1──┘ └─2 TX─┘ └RX┘
 *    After: last byte [__] contains status
 * 
 * 3. READ FROM CACHE (read 2048 bytes):
 *    [0x00][0x04][0x08][0x00][0x0B][ca_h][ca_l][dummy][... 2048 bytes ...]
 *     └─tx=4──┘ └rx=2048┘ └──── 4 TX bytes ────┘ └─ 2048 RX bytes ─┘
 *    After: 2048 bytes filled with actual data (no junk)
 * 
 * Benefits:
 * - No end markers needed (one command per call)
 * - No unnecessary padding bytes sent
 * - RX buffer contains only useful data (no junk to skip)
 * - Matches Allwinner spic0_rw(txnum, txbuf, rxnum, rxbuf) exactly
 * - Simpler protocol, easier to debug
 */
void spi_batch_data_transfer(u8   *buf,
			     void *spi_ctl_reg,
			     u32   spi_ctl_xch_bitmask,
			     void *spi_fifo_reg,
			     void *spi_tx_reg,
			     void *spi_rx_reg,
			     void *spi_bc_reg,
			     void *spi_tc_reg,
			     void *spi_bcc_reg)
{
	u32 txnum = (buf[0] << 8) | buf[1];
	u32 rxnum = (buf[2] << 8) | buf[3];
	u8 *txbuf = buf + 4;
	u8 *rxbuf = buf + 4 + txnum;

	/* Perform the SPI transfer */
	spi_data_transfer(txbuf, txnum, rxbuf, rxnum,
			  spi_ctl_reg, spi_ctl_xch_bitmask,
			  spi_fifo_reg, spi_tx_reg, spi_rx_reg,
			  spi_bc_reg, spi_tc_reg, spi_bcc_reg);
}
