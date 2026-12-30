
/* ========================================================================== *
 *  bin_filter.h
 * ========================================================================== */
#ifndef BIN_FILTER_H
#define BIN_FILTER_H

#include "xil_types.h"

#define BINF_ID         0x00U   /* RO   0x42494E01                            */
#define BINF_CTRL       0x04U   /* RW   [0] EN  [1] INVERT                    */
#define BINF_THRESH     0x08U   /* RW   [7:0]                                 */
#define BINF_FRAME_CNT  0x0CU   /* RO   frames since reset                    */
#define BINF_ACTIVE     0x10U   /* RO   [0]EN [1]INV [15:8]THRESH, live   */
#define BINF_STATUS     0x14U   /* RW1C [0] NON_GRAY sticky                   */

#define BINF_CTRL_EN        0x1U
#define BINF_CTRL_INVERT    0x2U
#define BINF_STATUS_NONGRAY 0x1U

#define BINF_ID_MAGIC       0x42494E01U

int  binf_init(void);
int  binf_enable(int on);
int  binf_set_invert(int on);
int  binf_set_threshold(u8 t);
u8   binf_get_threshold(void);
u8   binf_get_active_threshold(void);
u32  binf_frames(void);
int  binf_contract_broken(void);      /* 1 = NON_GRAY seen, and clears it */
void binf_dump(void);

#endif /* BIN_FILTER_H */
