/* ========================================================================== *
 *  gray_filter.c   -  grayscale stage control (AXI GPIO)
 *
 *  Replaces ctrl_init() / the inline XGpio calls that used to live in
 *  cam_menu.c, so that each filter stage owns its own file:
 *
 *      gray_filter.c   grayscale   -  AXI GPIO bit
 *      bin_filter.c    binarise    -  AXI4-Lite registers
 *
 *  Pure Xilinx driver code - XGpio only.
 * ========================================================================== */

#include "xparameters.h"
#include "xgpio.h"
#include "xil_printf.h"
#include "gray_filter.h"

/*
 * Device ID from xparameters.h. Overridable so the file still builds if the
 * block-design instance is renamed.
 */
#ifndef GRAY_GPIO_DEVICE_ID
#  define GRAY_GPIO_DEVICE_ID   XPAR_AXI_GPIO_0_DEVICE_ID
#endif

/*
 * !! CHANNEL NUMBERS START AT 1, NOT 0 !!
 * XGpio_DiscreteWrite(&g, 0, ...) silently does nothing useful. Channel 2
 * exists only if "Enable Dual Channel" is ticked in the IP.
 */
#define GRAY_GPIO_CH    1U

static XGpio gpio_gray;
static u32   gpio_shadow;
static int   ready;

/* -------------------------------------------------------------------------- *
 *  Init
 * -------------------------------------------------------------------------- */
int gray_init(void)
{
    if (XGpio_Initialize(&gpio_gray, GRAY_GPIO_DEVICE_ID) != XST_SUCCESS) {
        xil_printf("gray_filter: XGpio_Initialize failed\r\n");
        ready = 0;
        return -1;
    }

    /*
     * DIRECTION IS INVERTED : 1 = input, 0 = output. It is a tri-state control,
     * not a "direction" in the intuitive sense, and it is the opposite of
     * STM32's MODER.
     *
     * With C_ALL_OUTPUTS = 1 in the IP (which is how this design is built) the
     * TRI register does not exist and this call has no effect. It is kept so
     * the code still behaves if the IP is ever reconfigured as bidirectional.
     */
    XGpio_SetDataDirection(&gpio_gray, GRAY_GPIO_CH, 0x00000000U);

    gpio_shadow = 0U;                       /* colour passthrough after reset */
    XGpio_DiscreteWrite(&gpio_gray, GRAY_GPIO_CH, gpio_shadow);

    ready = 1;
    xil_printf("gray_filter: ok (AXI GPIO ch%d bit%d)\r\n",
               (int)GRAY_GPIO_CH, (int)GRAY_EN_BIT);
    return 0;
}

/* -------------------------------------------------------------------------- *
 *  Set / get
 *
 *  A SOFTWARE SHADOW IS USED ON PURPOSE.
 *
 *  XGpio_DiscreteRead() returns the INPUT PINS, not the value last written, so
 *  read-modify-write helpers (XGpio_DiscreteSet / XGpio_DiscreteClear) can
 *  corrupt other bits depending on how the IP is configured. Keeping the last
 *  written word in a variable and always writing the whole word is correct in
 *  every configuration, and it is the same approach used for the OV5640 shadow
 *  registers.
 * -------------------------------------------------------------------------- */
void gray_set(int on)
{
    if (!ready) {
        return;                             /* gray_init() was never called */
    }

    if (on) gpio_shadow |=  (1U << GRAY_EN_BIT);
    else    gpio_shadow &= ~(1U << GRAY_EN_BIT);

    XGpio_DiscreteWrite(&gpio_gray, GRAY_GPIO_CH, gpio_shadow);
}

int gray_get(void)
{
    return (int)((gpio_shadow >> GRAY_EN_BIT) & 1U);
}

/* -------------------------------------------------------------------------- *
 *  Diagnostics
 *
 *  Reports the shadow, not a read-back, for the reason above. Do not "improve"
 *  this by printing XGpio_DiscreteRead(): with gpio_io_i tied to 0 in the block
 *  design it always prints 0 and looks like the write failed.
 *
 *  The real confirmation that this bit works is the picture going grey, or the
 *  NON_GRAY flag in bin_filter clearing.
 * -------------------------------------------------------------------------- */
void gray_dump(void)
{
    xil_printf("gray_filter : %s%s\r\n",
               gray_get() ? "ON (grayscale)" : "OFF (colour)",
               ready ? "" : "   <-- gray_init() not called");
}
