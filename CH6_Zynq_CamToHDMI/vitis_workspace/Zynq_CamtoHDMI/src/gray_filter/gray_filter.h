/* ========================================================================== *
 *  gray_filter.h   -  grayscale stage control (AXI GPIO)
 *
 *  The grayscale filter has no AXI-Lite interface: it is a single enable bit
 *  driven from bit 0 of AXI GPIO channel 1.
 *
 *      axi_gpio_0/gpio_io_o[0]  ->  gray_filter_pipe_rtl/filter_en
 *
 *  Call gray_init() ONCE, from cam_menu_init() or main() before the loop.
 *  Calling it inside the main loop rewrites the register to 0 on every pass,
 *  and the filter then only appears to work while a debugger has the CPU
 *  halted.
 * ========================================================================== */
#ifndef GRAY_FILTER_H
#define GRAY_FILTER_H

#include "xil_types.h"

#define GRAY_EN_BIT     0U          /* gpio_io_o bit driving filter_en */

int  gray_init(void);
void gray_set(int on);              /* 1 = grayscale, 0 = colour passthrough */
int  gray_get(void);                /* last value written                    */
void gray_dump(void);

#endif /* GRAY_FILTER_H */
