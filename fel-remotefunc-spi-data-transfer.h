/* Automatically generated, do not edit! */

static void
aw_fel_remotefunc_prepare_spi_batch_data_transfer(feldev_handle *dev,
                                                  uint32_t              buf,
                                                  uint32_t              spi_ctl_reg,
                                                  uint32_t              spi_ctl_xch_bitmask,
                                                  uint32_t              spi_fifo_reg,
                                                  uint32_t              spi_tx_reg,
                                                  uint32_t              spi_rx_reg,
                                                  uint32_t              spi_bc_reg,
                                                  uint32_t              spi_tc_reg,
                                                  uint32_t              spi_bcc_reg)
{
	static uint8_t arm_code[] = {
		0xf0, 0x47, 0x2d, 0xe9, /*    0:    push     {r4, r5, r6, r7, r8, r9, sl, lr}   */
		0x00, 0xe0, 0xd0, 0xe5, /*    4:    ldrb     lr, [r0]                           */
		0x01, 0x40, 0xd0, 0xe5, /*    8:    ldrb     r4, [r0, #1]                       */
		0x03, 0x50, 0xd0, 0xe5, /*    c:    ldrb     r5, [r0, #3]                       */
		0x0e, 0x44, 0x84, 0xe0, /*   10:    add      r4, r4, lr, lsl #8                 */
		0x02, 0xe0, 0xd0, 0xe5, /*   14:    ldrb     lr, [r0, #2]                       */
		0x04, 0x48, 0xa0, 0xe1, /*   18:    lsl      r4, r4, #16                        */
		0x0e, 0x54, 0x85, 0xe0, /*   1c:    add      r5, r5, lr, lsl #8                 */
		0x2c, 0xe0, 0x9d, 0xe5, /*   20:    ldr      lr, [sp, #44]	@ 0x2c               */
		0x30, 0xc0, 0x9d, 0xe5, /*   24:    ldr      ip, [sp, #48]	@ 0x30               */
		0x24, 0x48, 0xa0, 0xe1, /*   28:    lsr      r4, r4, #16                        */
		0x00, 0x40, 0x8e, 0xe5, /*   2c:    str      r4, [lr]                           */
		0x05, 0x58, 0xa0, 0xe1, /*   30:    lsl      r5, r5, #16                        */
		0x28, 0xe0, 0x9d, 0xe5, /*   34:    ldr      lr, [sp, #40]	@ 0x28               */
		0x25, 0x58, 0x84, 0xe0, /*   38:    add      r5, r4, r5, lsr #16                */
		0x00, 0x00, 0x5c, 0xe3, /*   3c:    cmp      ip, #0                             */
		0x20, 0x70, 0x9d, 0xe5, /*   40:    ldr      r7, [sp, #32]                      */
		0x24, 0x80, 0x9d, 0xe5, /*   44:    ldr      r8, [sp, #36]	@ 0x24               */
		0x00, 0x50, 0x8e, 0xe5, /*   48:    str      r5, [lr]                           */
		0x04, 0x60, 0x80, 0xe2, /*   4c:    add      r6, r0, #4                         */
		0x00, 0x50, 0x8c, 0x15, /*   50:    strne    r5, [ip]                           */
		0x03, 0xe0, 0x80, 0xe2, /*   54:    add      lr, r0, #3                         */
		0x00, 0xc0, 0xa0, 0xe3, /*   58:    mov      ip, #0                             */
		0x3c, 0x00, 0x5c, 0xe3, /*   5c:    cmp      ip, #60	@ 0x3c                     */
		0x0c, 0x00, 0x54, 0x11, /*   60:    cmpne    r4, ip                             */
		0x01, 0x00, 0xa0, 0x83, /*   64:    movhi    r0, #1                             */
		0x00, 0x00, 0xa0, 0x93, /*   68:    movls    r0, #0                             */
		0x0b, 0x00, 0x00, 0x8a, /*   6c:    bhi      a0 <spi_batch_data_transfer+0xa0>  */
		0x00, 0xe0, 0x91, 0xe5, /*   70:    ldr      lr, [r1]                           */
		0x0e, 0xe0, 0x82, 0xe1, /*   74:    orr      lr, r2, lr                         */
		0x00, 0xe0, 0x81, 0xe5, /*   78:    str      lr, [r1]                           */
		0x00, 0x00, 0x55, 0xe1, /*   7c:    cmp      r5, r0                             */
		0x0a, 0x00, 0x00, 0x8a, /*   80:    bhi      b0 <spi_batch_data_transfer+0xb0>  */
		0x01, 0x36, 0xa0, 0xe3, /*   84:    mov      r3, #1048576	@ 0x100000            */
		0x00, 0x00, 0x91, 0xe5, /*   88:    ldr      r0, [r1]                           */
		0x00, 0x00, 0x12, 0xe1, /*   8c:    tst      r2, r0                             */
		0xf0, 0x87, 0xbd, 0x08, /*   90:    popeq    {r4, r5, r6, r7, r8, r9, sl, pc}   */
		0x01, 0x30, 0x53, 0xe2, /*   94:    subs     r3, r3, #1                         */
		0xfa, 0xff, 0xff, 0x1a, /*   98:    bne      88 <spi_batch_data_transfer+0x88>  */
		0xf0, 0x87, 0xbd, 0xe8, /*   9c:    pop      {r4, r5, r6, r7, r8, r9, sl, pc}   */
		0x01, 0x00, 0xfe, 0xe5, /*   a0:    ldrb     r0, [lr, #1]!                      */
		0x01, 0xc0, 0x8c, 0xe2, /*   a4:    add      ip, ip, #1                         */
		0x00, 0x00, 0xc7, 0xe5, /*   a8:    strb     r0, [r7]                           */
		0xea, 0xff, 0xff, 0xea, /*   ac:    b        5c <spi_batch_data_transfer+0x5c>  */
		0x00, 0xe0, 0x93, 0xe5, /*   b0:    ldr      lr, [r3]                           */
		0x2e, 0x98, 0xa0, 0xe1, /*   b4:    lsr      r9, lr, #16                        */
		0x7f, 0xe0, 0x0e, 0xe2, /*   b8:    and      lr, lr, #127	@ 0x7f                */
		0x7f, 0x90, 0x09, 0xe2, /*   bc:    and      r9, r9, #127	@ 0x7f                */
		0x00, 0xe0, 0x8e, 0xe0, /*   c0:    add      lr, lr, r0                         */
		0x0e, 0x00, 0x50, 0xe1, /*   c4:    cmp      r0, lr                             */
		0x0a, 0x00, 0x00, 0x1a, /*   c8:    bne      f8 <spi_batch_data_transfer+0xf8>  */
		0x0c, 0x90, 0x49, 0xe0, /*   cc:    sub      r9, r9, ip                         */
		0x09, 0x00, 0x8c, 0xe0, /*   d0:    add      r0, ip, r9                         */
		0x3b, 0x00, 0x50, 0xe3, /*   d4:    cmp      r0, #59	@ 0x3b                     */
		0x01, 0x00, 0xa0, 0x93, /*   d8:    movls    r0, #1                             */
		0x00, 0x00, 0xa0, 0x83, /*   dc:    movhi    r0, #0                             */
		0x0c, 0x00, 0x54, 0xe1, /*   e0:    cmp      r4, ip                             */
		0x00, 0x00, 0xa0, 0x93, /*   e4:    movls    r0, #0                             */
		0x00, 0x00, 0x50, 0xe3, /*   e8:    cmp      r0, #0                             */
		0x07, 0x00, 0x00, 0x1a, /*   ec:    bne      110 <spi_batch_data_transfer+0x110> */
		0x0e, 0x00, 0xa0, 0xe1, /*   f0:    mov      r0, lr                             */
		0xe0, 0xff, 0xff, 0xea, /*   f4:    b        7c <spi_batch_data_transfer+0x7c>  */
		0x00, 0xa0, 0xd8, 0xe5, /*   f8:    ldrb     sl, [r8]                           */
		0x00, 0x00, 0x54, 0xe1, /*   fc:    cmp      r4, r0                             */
		0xff, 0xa0, 0x0a, 0xe2, /*  100:    and      sl, sl, #255	@ 0xff                */
		0x00, 0xa0, 0xc6, 0x97, /*  104:    strbls   sl, [r6, r0]                       */
		0x01, 0x00, 0x80, 0xe2, /*  108:    add      r0, r0, #1                         */
		0xec, 0xff, 0xff, 0xea, /*  10c:    b        c4 <spi_batch_data_transfer+0xc4>  */
		0x0c, 0x00, 0xd6, 0xe7, /*  110:    ldrb     r0, [r6, ip]                       */
		0x00, 0x00, 0xc7, 0xe5, /*  114:    strb     r0, [r7]                           */
		0x01, 0xc0, 0x8c, 0xe2, /*  118:    add      ip, ip, #1                         */
		0xeb, 0xff, 0xff, 0xea, /*  11c:    b        d0 <spi_batch_data_transfer+0xd0>  */
	};
	uint32_t args[] = {
		buf,
		spi_ctl_reg,
		spi_ctl_xch_bitmask,
		spi_fifo_reg,
		spi_tx_reg,
		spi_rx_reg,
		spi_bc_reg,
		spi_tc_reg,
		spi_bcc_reg
	};
	aw_fel_remotefunc_prepare(dev, 32, arm_code, sizeof(arm_code), 9, args);
}
