/*
 * bin_filter.c   -  driver for bin_filter_rtl (declarations: bin_filter.h)
 *
 * AXI4-Lite control for the binarise filter. Pure Xilinx code - Xil_In32 /
 * Xil_Out32, no HAL, no XGpio.
 *
 * The chain in the block design is
 *
 *     VDMA MM2S -> gray_filter_comb_rtl -> bin_filter_rtl -> v_axi4s_vid_out
 *                        ^ AXI GPIO bit          ^ this driver
 *
 * so the grayscale stage is still the AXI GPIO bit you already have. Binarise
 * only makes sense with grayscale ON - the caller must turn gray on, and the
 * hardware NON_GRAY flag (binf_contract_broken) reports it if it was not.
 */

#include "xparameters.h"
#include "xil_io.h"
#include "xil_printf.h"
#include "bin_filter.h"

/*
 * Base address from xparameters.h, never a literal.
 *
 * The macro name is derived from the block-design instance name, so check the
 * exact spelling in your own xparameters.h. If the #error fires, the XSA has
 * not been re-exported since the AXI-Lite slave was added - which is the
 * failure you want, because the alternative (a hard-coded address) compiles
 * fine and writes into whatever now lives at that address.
 */
#ifndef BINF_BASE
#  ifdef XPAR_BIN_FILTER_0_BASEADDR
#    define BINF_BASE  XPAR_BIN_FILTER_0_BASEADDR
#  elif defined(XPAR_BIN_FILTER_0_BASEADDR)
#    define BINF_BASE  XPAR_BIN_FILTER_0_BASEADDR
#  else
#    error "Set BINF_BASE - find the real XPAR_..._BASEADDR in xparameters.h"
#  endif
#endif

/* Mirror of CTRL, so setting EN does not clobber INVERT. */
static u32 ctrl_mirror;

/* -------------------------------------------------------------------------- *
 *  Init
 *
 *  The ID check is the reason register 0x00 exists at all. Wrong base address,
 *  stale bitstream in the device, and AXI-Lite not connected all look identical
 *  from software - "the filter does nothing". This separates them in one line,
 *  before any time is spent on the picture.
 * -------------------------------------------------------------------------- */
int binf_init(void)
{
    u32 id = Xil_In32((UINTPTR)(BINF_BASE + BINF_ID));

    if (id != BINF_ID_MAGIC) {
        xil_printf("bin_filter: ID 0x%08X at 0x%08X, expected 0x%08X\r\n",
                   (unsigned)id, (unsigned)BINF_BASE, BINF_ID_MAGIC);
        xil_printf("  0xFFFFFFFF -> nothing answered: no slave here,\r\n");
        xil_printf("               or the bitstream predates it.\r\n");
        xil_printf("  otherwise    -> wrong base address.\r\n");
        return -1;
    }

    ctrl_mirror = 0U;                    /* bypass */
    Xil_Out32((UINTPTR)(BINF_BASE + BINF_CTRL), ctrl_mirror);
    Xil_Out32((UINTPTR)(BINF_BASE + BINF_THRESH), 128U);
    /* clear any sticky flag left over from a previous run */
    Xil_Out32((UINTPTR)(BINF_BASE + BINF_STATUS), BINF_STATUS_NONGRAY);

    xil_printf("bin_filter: ok at 0x%08X\r\n", (unsigned)BINF_BASE);
    return 0;
}

/* -------------------------------------------------------------------------- *
 *  Control
 * -------------------------------------------------------------------------- */
int binf_enable(int on)
{
    if (on) ctrl_mirror |=  BINF_CTRL_EN;
    else    ctrl_mirror &= ~BINF_CTRL_EN;
    Xil_Out32((UINTPTR)(BINF_BASE + BINF_CTRL), ctrl_mirror);
    return 0;
}

int binf_set_invert(int on)
{
    if (on) ctrl_mirror |=  BINF_CTRL_INVERT;
    else    ctrl_mirror &= ~BINF_CTRL_INVERT;
    Xil_Out32((UINTPTR)(BINF_BASE + BINF_CTRL), ctrl_mirror);
    return 0;
}

int binf_set_threshold(u8 t)
{
    Xil_Out32((UINTPTR)(BINF_BASE + BINF_THRESH), (u32)t);
    return 0;
}

u8 binf_get_threshold(void)
{
    return (u8)(Xil_In32((UINTPTR)(BINF_BASE + BINF_THRESH)) & 0xFFU);
}

/*
 * The value CURRENTLY IN EFFECT, which lags the requested one by up to one
 * frame because hardware latches at Start Of Frame. Comparing the two is how
 * you tell "the write has not landed yet" from "the write is not working".
 */
u8 binf_get_active_threshold(void)
{
    return (u8)((Xil_In32((UINTPTR)(BINF_BASE + BINF_ACTIVE)) >> 8) & 0xFFU);
}

u32 binf_frames(void)
{
    return Xil_In32((UINTPTR)(BINF_BASE + BINF_FRAME_CNT));
}

/* -------------------------------------------------------------------------- *
 *  Input-contract check
 *
 *  Reads and clears NON_GRAY. Non-zero means a pixel arrived with R != G or
 *  G != B while binarise was enabled - i.e. the grayscale stage upstream was
 *  bypassed. The picture in that case is a threshold of the BLUE channel: still
 *  a plausible-looking black-and-white image, and wrong.
 *
 *  Call this after any reconfiguration, and once at startup. It is sticky, so a
 *  violation lasting a single frame is not missed.
 * -------------------------------------------------------------------------- */
int binf_contract_broken(void)
{
    u32 st = Xil_In32((UINTPTR)(BINF_BASE + BINF_STATUS));

    if (st & BINF_STATUS_NONGRAY) {
        /* write 1 to clear */
        Xil_Out32((UINTPTR)(BINF_BASE + BINF_STATUS), BINF_STATUS_NONGRAY);
        return 1;
    }
    return 0;
}

/* -------------------------------------------------------------------------- *
 *  Diagnostics
 * -------------------------------------------------------------------------- */
void binf_dump(void)
{
    u32 ctrl = Xil_In32((UINTPTR)(BINF_BASE + BINF_CTRL));
    u32 thr  = Xil_In32((UINTPTR)(BINF_BASE + BINF_THRESH));
    u32 act  = Xil_In32((UINTPTR)(BINF_BASE + BINF_ACTIVE));
    u32 fr   = Xil_In32((UINTPTR)(BINF_BASE + BINF_FRAME_CNT));
    u32 st   = Xil_In32((UINTPTR)(BINF_BASE + BINF_STATUS));

    xil_printf("bin_filter @ 0x%08X\r\n", (unsigned)BINF_BASE);
    xil_printf("  requested : EN=%d INV=%d THRESH=%d\r\n",
               (int)(ctrl & 1U), (int)((ctrl >> 1) & 1U), (int)thr);
    xil_printf("  active    : EN=%d INV=%d THRESH=%d\r\n",
               (int)(act & 1U), (int)((act >> 1) & 1U),
               (int)((act >> 8) & 0xFFU));
    xil_printf("  frames    : %u%s\r\n", (unsigned)fr,
               (fr == 0U) ? "   <-- NO VIDEO REACHING THE FILTER" : "");
    if (st & BINF_STATUS_NONGRAY) {
        xil_printf("  NON_GRAY  : SET - colour input while enabled.\r\n");
        xil_printf("              Turn the grayscale stage ON.\r\n");
    }
}
