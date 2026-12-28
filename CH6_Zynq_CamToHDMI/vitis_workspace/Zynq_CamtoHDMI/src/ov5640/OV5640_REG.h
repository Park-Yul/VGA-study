/*
 *  OV5640_REG.h
 *
 *  OV5640 register map and configuration tables.
 *  Structured after the OV7670 driver by J. Bajic.
 *
 *  Target : Xilinx Zynq-7000 (PZ7020-StarLite), Vitis 2022.2, bare-metal
 *  SCCB   : PS EMIO GPIO bit-bang (emio_sccb_cfg)
 *
 *  NOTE : OV5640 uses 16-bit register addresses, unlike the OV7670 which
 *         uses 8-bit ones. Every table entry is therefore {u16 addr, u8 val}.
 *
 *  Value provenance is marked on every table :
 *    [V] verified   - taken byte for byte from the vendor init sequence that
 *                     is confirmed working on this board
 *    [D] datasheet  - derived from the OV5640 datasheet / software app note,
 *                     not yet confirmed on this board
 */

#ifndef OV5640_REG_H
#define OV5640_REG_H

#include "xil_types.h"
#include "OV5640.h"     /* for OV5640_RegVal and OV5640_REG_END */

/* Tables are const and may be unused in a given build; keep gcc quiet. */
#ifndef OV5640_MAYBE_UNUSED
#  define OV5640_MAYBE_UNUSED __attribute__((unused))
#endif

/*===========================================================================
 *  1. SYSTEM AND IO PAD CONTROL      0x3000 ~ 0x3052
 *===========================================================================*/
#define REG_SYS_RESET00         0x3000  /* block software reset             */
#define REG_SYS_RESET01         0x3001
#define REG_SYS_RESET02         0x3002
#define REG_SYS_CLK_EN00        0x3004  /* block clock enable               */
#define REG_SYS_CLK_EN01        0x3005
#define REG_SYS_CLK_EN02        0x3006
#define REG_SYS_CTRL0           0x3008  /* B7 sw reset, B6 sw power down    */
#define REG_CHIP_ID_HIGH        0x300A  /* 0x56                             */
#define REG_CHIP_ID_LOW         0x300B  /* 0x40                             */
#define REG_IO_MIPI_CTRL00      0x300E
#define REG_PAD_OUTPUT_EN01     0x3017  /* FREX/VSYNC/HREF/PCLK/D[9:6]      */
#define REG_PAD_OUTPUT_EN02     0x3018  /* D[5:0]/GPIO1/GPIO0               */
#define REG_PAD_OUTPUT_VAL      0x3019
#define REG_PAD_SEL01           0x301C
#define REG_SYS_ROOT_DIV        0x3108

/* PLL - changing these changes PCLK. See the warning in OV5640.h */
#define REG_SC_PLL_CTRL0        0x3034  /* B[3:0] MIPI bit mode             */
#define REG_SC_PLL_CTRL1        0x3035  /* B[7:4] sysclk div, B[3:0] scale  */
#define REG_SC_PLL_CTRL2        0x3036  /* PLL multiplier, 4..252           */
#define REG_SC_PLL_CTRL3        0x3037  /* B[4] root div, B[3:0] pre-div    */

/*===========================================================================
 *  2. AEC / AGC   (exposure and gain)      0x3500 ~ 0x350D, 0x3A00 ~ 0x3A25
 *===========================================================================*/
#define REG_AEC_PK_EXPOSURE_19_16   0x3500  /* exposure [19:16]             */
#define REG_AEC_PK_EXPOSURE_15_8    0x3501  /* exposure [15:8]              */
#define REG_AEC_PK_EXPOSURE_7_0     0x3502  /* exposure [7:0]               */
#define REG_AEC_PK_MANUAL           0x3503  /* B0 AEC manual, B1 AGC manual */
#define REG_AEC_PK_REAL_GAIN_9_8    0x350A  /* gain [9:8]                   */
#define REG_AEC_PK_REAL_GAIN_7_0    0x350B  /* gain [7:0]                   */

#define REG_AEC_CTRL00              0x3A00  /* B5 banding filter enable     */
#define REG_AEC_MAX_EXPO_60_HI      0x3A02
#define REG_AEC_MAX_EXPO_60_LO      0x3A03
#define REG_AEC_B50_STEP_HI         0x3A08
#define REG_AEC_B50_STEP_LO         0x3A09
#define REG_AEC_B60_STEP_HI         0x3A0A
#define REG_AEC_B60_STEP_LO         0x3A0B
#define REG_AEC_CTRL0D              0x3A0D  /* max bands in 60Hz            */
#define REG_AEC_CTRL0E              0x3A0E  /* max bands in 50Hz            */
#define REG_AEC_STABLE_IN_HIGH      0x3A0F  /* WPT   - AE target upper      */
#define REG_AEC_STABLE_IN_LOW       0x3A10  /* BPT   - AE target lower      */
#define REG_AEC_FAST_ZONE_HIGH      0x3A11
#define REG_AEC_GAIN_CEILING_HI     0x3A18  /* gain ceiling [9:8]           */
#define REG_AEC_GAIN_CEILING_LO     0x3A19  /* gain ceiling [7:0]           */
#define REG_AEC_STABLE_OUT_HIGH     0x3A1B  /* WPT2                         */
#define REG_AEC_STABLE_OUT_LOW      0x3A1E  /* BPT2                         */
#define REG_AEC_FAST_ZONE_LOW       0x3A1F
#define REG_AEC_MAX_EXPO_50_HI      0x3A14
#define REG_AEC_MAX_EXPO_50_LO      0x3A15

/*===========================================================================
 *  3. AWB manual gain      0x3400 ~ 0x3406
 *===========================================================================*/
#define REG_AWB_R_GAIN_HI       0x3400
#define REG_AWB_R_GAIN_LO       0x3401
#define REG_AWB_G_GAIN_HI       0x3402
#define REG_AWB_G_GAIN_LO       0x3403
#define REG_AWB_B_GAIN_HI       0x3404
#define REG_AWB_B_GAIN_LO       0x3405
#define REG_AWB_MANUAL_CTRL     0x3406  /* 0 = auto, 1 = manual            */

/*===========================================================================
 *  4. GROUP WRITE      0x3212
 *  Lets several registers take effect together at a frame boundary, so a
 *  live setting change cannot tear the picture.
 *      0x03 start group 3 -> writes -> 0x13 end group -> 0xA3 launch
 *===========================================================================*/
#define REG_GROUP_ACCESS        0x3212
#define GROUP_START             0x03
#define GROUP_END               0x13
#define GROUP_LAUNCH            0xA3

/*===========================================================================
 *  5. TIMING CONTROL      0x3800 ~ 0x3821
 *===========================================================================*/
#define REG_TIMING_HS_HI        0x3800  /* X address start [11:8]           */
#define REG_TIMING_HS_LO        0x3801
#define REG_TIMING_VS_HI        0x3802  /* Y address start [11:8]           */
#define REG_TIMING_VS_LO        0x3803
#define REG_TIMING_HW_HI        0x3804  /* X address end                    */
#define REG_TIMING_HW_LO        0x3805
#define REG_TIMING_VH_HI        0x3806  /* Y address end                    */
#define REG_TIMING_VH_LO        0x3807
#define REG_TIMING_DVPHO_HI     0x3808  /* DVP output width  [11:8]         */
#define REG_TIMING_DVPHO_LO     0x3809
#define REG_TIMING_DVPVO_HI     0x380A  /* DVP output height [10:8]         */
#define REG_TIMING_DVPVO_LO     0x380B
#define REG_TIMING_HTS_HI       0x380C  /* total horizontal size [12:8]     */
#define REG_TIMING_HTS_LO       0x380D
#define REG_TIMING_VTS_HI       0x380E  /* total vertical size   [12:8]     */
#define REG_TIMING_VTS_LO       0x380F
#define REG_TIMING_HOFFSET_HI   0x3810
#define REG_TIMING_HOFFSET_LO   0x3811
#define REG_TIMING_VOFFSET_HI   0x3812
#define REG_TIMING_VOFFSET_LO   0x3813
#define REG_TIMING_X_INC        0x3814  /* subsample increment             */
#define REG_TIMING_Y_INC        0x3815
/* 0x3820 bit[2] ISP vflip, bit[1] sensor vflip, bit[0] vertical binning.
 * 0x3821 bit[2] ISP mirror, bit[1] sensor mirror, bit[0] horiz. binning.
 * The two flip bits must always be written together - see OV5640.c. */
#define REG_TIMING_TC_REG20     0x3820  /* vertical   flip, mask 0x06      */
#define REG_TIMING_TC_REG21     0x3821  /* horizontal mirror, mask 0x06    */

/*===========================================================================
 *  6. VFIFO / DVP output      0x4300, 0x4740, 0x4837, 0x3824
 *===========================================================================*/
#define REG_FORMAT_CTRL00       0x4300  /* output format and byte sequence  */
#define REG_JPG_MODE_SELECT     0x4713
#define REG_POLARITY_CTRL00     0x4740  /* VSYNC/HREF/PCLK polarity         */
#define REG_PCLK_PERIOD         0x4837  /* PCLK period, not a divider       */
#define REG_SCALE_CTRL_DVP      0x3824  /* DVP PCLK divider control         */

/*===========================================================================
 *  7. ISP TOP CONTROL      0x5000 ~ 0x5063
 *===========================================================================*/
#define REG_ISP_CONTROL00       0x5000  /* B7 LENC, B5 gamma, B2 BPC, ...   */
/* 0x5001 verified against datasheet table 7-22 :
 *   bit[7] special digital effect (SDE)   bit[5] scale
 *   bit[2] UV average                     bit[1] colour matrix
 *   bit[0] auto white balance
 * The earlier comment here said bit[1] was AWB. It is not - that cost us a
 * broken OV5640_EnableColorMatrix(). */
#define REG_ISP_CONTROL01       0x5001
#define REG_ISP_CONTROL03       0x5003  /* b2 bin, b1 AFC window, b0 solarize */
#define REG_ISP_MISC0           0x501D
#define REG_ISP_FORMAT_MUX      0x501F  /* 0x00 YUV422, 0x01 RGB            */
#define REG_PRE_ISP_TEST        0x503D  /* B7 test enable, B[1:0] pattern   */

/*===========================================================================
 *  8. AWB CONTROL      0x5180 ~ 0x519E
 *===========================================================================*/
#define REG_AWB_CTRL00          0x5180
#define REG_AWB_CTRL_BASE       0x5180

/*===========================================================================
 *  9. CIP  -  sharpness and de-noise      0x5300 ~ 0x530C
 *     This is the on-sensor spatial filter block.
 *===========================================================================*/
#define REG_CIP_SHARPEN_MT_TH1  0x5300
#define REG_CIP_SHARPEN_MT_TH2  0x5301
#define REG_CIP_SHARPEN_MT_OFF1 0x5302  /* sharpness strength, manual mode  */
#define REG_CIP_SHARPEN_MT_OFF2 0x5303
#define REG_CIP_DNS_TH1         0x5304
#define REG_CIP_DNS_TH2         0x5305
#define REG_CIP_DNS_OFFSET1     0x5306  /* de-noise strength, manual mode   */
#define REG_CIP_DNS_OFFSET2     0x5307
#define REG_CIP_CTRL            0x5308  /* B6 manual sharpen, B5 manual dns */
#define REG_CIP_SHARPEN_TH_TH1  0x5309
#define REG_CIP_SHARPEN_TH_TH2  0x530A
#define REG_CIP_SHARPEN_TH_OFF1 0x530B
#define REG_CIP_SHARPEN_TH_OFF2 0x530C

/* 0x5308 CIP CTRL, datasheet table 7-24 :
 *   bit[6] CIP edge MT manual enable   -> manual sharpen, strength in 0x5302
 *   bit[4] CIP DNS manual enable       -> manual de-noise, strength in 0x5306
 * bit[5] is not the de-noise enable. An earlier revision used 0x20 here and
 * manual de-noise silently never engaged. */
#define CIP_MANUAL_SHARPEN      0x40    /* bit 6 */
#define CIP_MANUAL_DENOISE      0x10    /* bit 4 */

/*===========================================================================
 * 10. CMX  -  colour matrix      0x5381 ~ 0x538B
 *===========================================================================*/
#define REG_CMX1                0x5381
#define REG_CMX2                0x5382
#define REG_CMX3                0x5383
#define REG_CMX4                0x5384
#define REG_CMX5                0x5385
#define REG_CMX6                0x5386
#define REG_CMX7                0x5387
#define REG_CMX8                0x5388
#define REG_CMX9                0x5389
#define REG_CMX_SIGN_HI         0x538A
#define REG_CMX_SIGN_LO         0x538B

/*===========================================================================
 * 11. GAMMA      0x5480 ~ 0x5490
 *===========================================================================*/
#define REG_GAMMA_BASE          0x5480  /* 0x5480 .. 0x5490, 17 entries     */
#define GAMMA_TABLE_LEN         17

/*===========================================================================
 * 12. SDE  -  Special Digital Effects      0x5580 ~ 0x558B
 *     The main "filter / DSP" block of the sensor.
 *===========================================================================*/
#define REG_SDE_CTRL0           0x5580  /* enable bits, see below           */
#define REG_SDE_CTRL1           0x5581  /* hue cos                          */
#define REG_SDE_CTRL2           0x5582  /* hue sin                          */
#define REG_SDE_CTRL3           0x5583  /* fixed U  / saturation U          */
#define REG_SDE_CTRL4           0x5584  /* fixed V  / saturation V          */
#define REG_SDE_CTRL5           0x5585  /* contrast offset                  */
#define REG_SDE_CTRL6           0x5586  /* contrast gain                    */
#define REG_SDE_CTRL7           0x5587  /* Y bright  (brightness magnitude) */
#define REG_SDE_CTRL8           0x5588  /* sign bits, see below             */
#define REG_SDE_CTRL9           0x5589
#define REG_SDE_CTRL10          0x558A
#define REG_SDE_CTRL11          0x558B

/* REG_SDE_CTRL0 bit map */
#define SDE_FIXED_Y_EN          0x80    /* bit 7 */
#define SDE_NEGATIVE_EN         0x40    /* bit 6 */
#define SDE_GRAY_EN             0x20    /* bit 5 */
#define SDE_FIXED_V_EN          0x10    /* bit 4 */
#define SDE_FIXED_U_EN          0x08    /* bit 3 */
/* bits[2:1] are not optional. They gate the Y and UV paths through the SDE,
 * so every effect value must keep them set : tints are 0x1E, negative 0x46.
 * Clearing them bypasses the block and the effect silently does nothing. */
#define SDE_CONTRAST_EN         0x04    /* bit 2 - also gates brightness    */
#define SDE_SATURATION_EN       0x02    /* bit 1 */
#define SDE_HUE_EN              0x01    /* bit 0 */

/* REG_SDE_CTRL8 (0x5588) - datasheet table 7-27 sheet 2.
 *
 *   bit[6] selects what 0x5583 / 0x5584 MEAN :
 *            1 = saturation U / saturation V
 *            0 = UV-adjust max / min          <-- reset default
 *   bit[5] hue V cos sign      bit[4] hue U cos sign
 *   bit[3] Y bright sign for contrast
 *   bit[2] Y offset sign for contrast
 *   bit[1] hue V sin sign      bit[0] hue U sin sign
 *
 * Two things were wrong here before. The contrast sign was set on bit[6],
 * which actually flipped 0x5583/0x5584 into saturation mode as a side
 * effect, and saturation never set bit[6] at all, so its writes landed in
 * UV-adjust registers and did nothing. */
#define SDE_SAT_MODE            0x40    /* bit 6 : 0x5583/84 = saturation   */
#define SDE_HUE_V_COS_NEG       0x20    /* bit 5 */
#define SDE_HUE_U_COS_NEG       0x10    /* bit 4 */
#define SDE_Y_BRIGHT_NEGATIVE   0x08    /* bit 3 : brightness sign          */
#define SDE_CONTRAST_NEGATIVE   0x04    /* bit 2 : contrast offset sign     */
#define SDE_HUE_V_SIN_NEG       0x02    /* bit 1 */
#define SDE_HUE_U_SIN_NEG       0x01    /* bit 0 */

/*===========================================================================
 * 13. LENC  -  lens correction      0x5800 ~ 0x583D
 *===========================================================================*/
#define REG_LENC_BASE           0x5800
#define LENC_TABLE_LEN          62

/*===========================================================================
 *  OUTPUT FORMAT VALUES for REG_FORMAT_CTRL00 (0x4300)
 *
 *  WARNING for this project : the FPGA capture module assumes RGB565,
 *  two bytes per pixel. Changing the format breaks the whole video path
 *  unless the RTL is changed to match.
 *===========================================================================*/
/* 0x4300 : high nibble = format, low nibble = output sequence.
 * 0x6 = RGB565. Sequence 0x1 is {r[4:0],g[5:3]},{g[2:0],b[4:0]} = RGB.
 * The vendor value 0x61 is therefore RGB order, not BGR as labelled here
 * before. 0x60 is the BGR variant. */
#define FMT_RGB565_RGB          0x61    /* [V] vendor verified              */
#define FMT_RGB565_BGR          0x60    /* [D] red and blue swapped         */
#define FMT_RGB565_BYTESWAP     0x6F    /* [D] byte order swapped           */
#define FMT_YUV422_YUYV         0x30    /* [D]                              */
#define FMT_YUV422_YVYU         0x31    /* [D]                              */
#define FMT_YUV422_UYVY         0x32    /* [D]                              */
#define FMT_YUV422_VYUY         0x33    /* [D]                              */
#define FMT_Y8_ONLY             0x10    /* [D] 8 bit luminance only         */
#define FMT_RAW_BGGR            0xF8    /* [D] raw Bayer, ISP bypassed      */

/*===========================================================================
 *  TEST PATTERN VALUES for REG_PRE_ISP_TEST (0x503D)
 *===========================================================================*/
#define TESTPAT_OFF             0x00    /* [V] normal capture               */
#define TESTPAT_COLOR_BAR       0x80    /* [V] eight colour bars            */
#define TESTPAT_RANDOM          0x81    /* [D]                              */
#define TESTPAT_SQUARE          0x82    /* [D]                              */
#define TESTPAT_BLACK           0x83    /* [D]                              */


/*###########################################################################
 *
 *  CONFIGURATION TABLES
 *
 *###########################################################################*/

/*---------------------------------------------------------------------------
 *  [V] OV5640_INIT_PART1
 *
 *  Byte for byte identical to the vendor init sequence that is confirmed
 *  working on PZ7020-StarLite, up to and including register 0x3807.
 *  The eight resolution registers 0x3808..0x380F are written by code right
 *  after this table, then OV5640_INIT_PART2 continues.
 *
 *  DO NOT REORDER. The sensor is sensitive to the order of these writes.
 *---------------------------------------------------------------------------*/
static const OV5640_MAYBE_UNUSED OV5640_RegVal OV5640_INIT_PART1[] = {
    {0x3008, 0x02},   /* leave software power down, normal mode            */
    {0x3103, 0x02},   /* system input clock from PLL                       */
    {0x3017, 0xFF},   /* pad output enable : FREX/VSYNC/HREF/PCLK/D[9:6]   */
    {0x3018, 0xFF},   /* pad output enable : D[5:0]/GPIO1/GPIO0            */
    {0x3037, 0x13},   /* PLL : root divider /2, pre-divider 3              */
    {0x3108, 0x01},   /* system root divider                               */

    /* analog and sensor core - vendor magic, do not change */
    {0x3630, 0x36}, {0x3631, 0x0E}, {0x3632, 0xE2}, {0x3633, 0x12},
    {0x3621, 0xE0}, {0x3704, 0xA0}, {0x3703, 0x5A}, {0x3715, 0x78},
    {0x3717, 0x01}, {0x370B, 0x60}, {0x3705, 0x1A}, {0x3905, 0x02},
    {0x3906, 0x10}, {0x3901, 0x0A}, {0x3731, 0x12},

    {0x3600, 0x08},   /* VCM control, auto focus related                   */
    {0x3601, 0x33},
    {0x302D, 0x60},   /* system control                                    */
    {0x3620, 0x52}, {0x371B, 0x20}, {0x471C, 0x50},

    {0x3A13, 0x43},   /* AEC pre-gain                                      */
    {0x3A18, 0x00},   /* gain ceiling [9:8]                                */
    {0x3A19, 0xF8},   /* gain ceiling [7:0]  = 248/16 -> 15.5x             */

    {0x3635, 0x13}, {0x3636, 0x03}, {0x3634, 0x40}, {0x3622, 0x01},

    /* 50/60 Hz light meter */
    {0x3C01, 0x34}, {0x3C04, 0x28}, {0x3C05, 0x98},
    {0x3C06, 0x00}, {0x3C07, 0x08},
    {0x3C08, 0x00}, {0x3C09, 0x1C},
    {0x3C0A, 0x9C}, {0x3C0B, 0x40},

    {0x3810, 0x00}, {0x3811, 0x10},   /* timing H offset                   */
    {0x3812, 0x00},                   /* timing V offset high              */
    {0x3708, 0x64},

    {0x4001, 0x02},   /* BLC start line                                    */
    {0x4005, 0x1A},   /* BLC always update                                 */
    {0x3000, 0x00},   /* release all blocks from reset                     */
    {0x3004, 0xFF},   /* enable all block clocks                           */

    {0x4300, 0x61},   /* output format RGB565                              */
    {0x501F, 0x01},   /* ISP format mux : RGB                              */
    {0x440E, 0x00},
    {0x5000, 0xA7},   /* ISP control : LENC, BPC, WPC, CIP on              */

    /* AEC target window */
    {0x3A0F, 0x30}, {0x3A10, 0x28},
    {0x3A1B, 0x30}, {0x3A1E, 0x26},
    {0x3A11, 0x60}, {0x3A1F, 0x14},

    /* LENC - lens shading correction, 0x5800 .. 0x583D */
    {0x5800, 0x23}, {0x5801, 0x14}, {0x5802, 0x0F}, {0x5803, 0x0F},
    {0x5804, 0x12}, {0x5805, 0x26}, {0x5806, 0x0C}, {0x5807, 0x08},
    {0x5808, 0x05}, {0x5809, 0x05}, {0x580A, 0x08}, {0x580B, 0x0D},
    {0x580C, 0x08}, {0x580D, 0x03}, {0x580E, 0x00}, {0x580F, 0x00},
    {0x5810, 0x03}, {0x5811, 0x09}, {0x5812, 0x07}, {0x5813, 0x03},
    {0x5814, 0x00}, {0x5815, 0x01}, {0x5816, 0x03}, {0x5817, 0x08},
    {0x5818, 0x0D}, {0x5819, 0x08}, {0x581A, 0x05}, {0x581B, 0x06},
    {0x581C, 0x08}, {0x581D, 0x0E}, {0x581E, 0x29}, {0x581F, 0x17},
    {0x5820, 0x11}, {0x5821, 0x11}, {0x5822, 0x15}, {0x5823, 0x28},
    {0x5824, 0x46}, {0x5825, 0x26}, {0x5826, 0x08}, {0x5827, 0x26},
    {0x5828, 0x64}, {0x5829, 0x26}, {0x582A, 0x24}, {0x582B, 0x22},
    {0x582C, 0x24}, {0x582D, 0x24}, {0x582E, 0x06}, {0x582F, 0x22},
    {0x5830, 0x40}, {0x5831, 0x42}, {0x5832, 0x24}, {0x5833, 0x26},
    {0x5834, 0x24}, {0x5835, 0x22}, {0x5836, 0x22}, {0x5837, 0x26},
    {0x5838, 0x44}, {0x5839, 0x24}, {0x583A, 0x26}, {0x583B, 0x28},
    {0x583C, 0x42}, {0x583D, 0xCE},

    /* AWB - automatic white balance, 0x5180 .. 0x519E */
    {0x5180, 0xFF}, {0x5181, 0xF2}, {0x5182, 0x00}, {0x5183, 0x14},
    {0x5184, 0x25}, {0x5185, 0x24}, {0x5186, 0x09}, {0x5187, 0x09},
    {0x5188, 0x09}, {0x5189, 0x75}, {0x518A, 0x54}, {0x518B, 0xE0},
    {0x518C, 0xB2}, {0x518D, 0x42}, {0x518E, 0x3D}, {0x518F, 0x56},
    {0x5190, 0x46}, {0x5191, 0xF8}, {0x5192, 0x04}, {0x5193, 0x70},
    {0x5194, 0xF0}, {0x5195, 0xF0}, {0x5196, 0x03}, {0x5197, 0x01},
    {0x5198, 0x04}, {0x5199, 0x12}, {0x519A, 0x04}, {0x519B, 0x00},
    {0x519C, 0x06}, {0x519D, 0x82}, {0x519E, 0x38},

    /* Gamma curve, 0x5480 .. 0x5490 */
    {0x5480, 0x01}, {0x5481, 0x08}, {0x5482, 0x14}, {0x5483, 0x28},
    {0x5484, 0x51}, {0x5485, 0x65}, {0x5486, 0x71}, {0x5487, 0x7D},
    {0x5488, 0x87}, {0x5489, 0x91}, {0x548A, 0x9A}, {0x548B, 0xAA},
    {0x548C, 0xB8}, {0x548D, 0xCD}, {0x548E, 0xDD}, {0x548F, 0xEA},
    {0x5490, 0x1D},

    /* CMX - colour matrix, 0x5381 .. 0x538B */
    {0x5381, 0x1E}, {0x5382, 0x5B}, {0x5383, 0x08}, {0x5384, 0x0A},
    {0x5385, 0x7E}, {0x5386, 0x88}, {0x5387, 0x7C}, {0x5388, 0x6C},
    {0x5389, 0x10}, {0x538A, 0x01}, {0x538B, 0x98},

    /* SDE - special digital effects. 0x06 = contrast + saturation enabled */
    {0x5580, 0x06}, {0x5583, 0x40}, {0x5584, 0x10},
    {0x5589, 0x10}, {0x558A, 0x00}, {0x558B, 0xF8},
    {0x501D, 0x40},

    /* CIP - sharpness and de-noise, 0x5300 .. 0x530C
     * NOTE 0x5308 is deliberately NOT written, so both stay in AUTO mode. */
    {0x5300, 0x08}, {0x5301, 0x30}, {0x5302, 0x10}, {0x5303, 0x00},
    {0x5304, 0x08}, {0x5305, 0x30}, {0x5306, 0x08}, {0x5307, 0x16},
    {0x5309, 0x08}, {0x530A, 0x30}, {0x530B, 0x04}, {0x530C, 0x06},
    {0x5025, 0x00},

    /* PLL : XVCLK 24MHz -> PCLK 72MHz.
     * The XDC constraint create_clock -period 13.888 depends on this. */
    {0x3035, 0x11},
    {0x3036, 0x5A},
    {0x3C07, 0x08},

    /* timing */
    {0x3820, 0x46},   /* vertical   : binning + flip bits                  */
    {0x3821, 0x01},   /* horizontal : binning bit                          */
    {0x3814, 0x31},   /* X increment, 2x subsample                         */
    {0x3815, 0x31},   /* Y increment, 2x subsample                         */
    {0x3800, 0x00}, {0x3801, 0x00},   /* X start   0                       */
    {0x3802, 0x00}, {0x3803, 0x04},   /* Y start   4                       */
    {0x3804, 0x0A}, {0x3805, 0x3F},   /* X end  2623                       */
    {0x3806, 0x07}, {0x3807, 0x9B},   /* Y end  1947                       */

    {OV5640_REG_END, 0x00}
};

/*---------------------------------------------------------------------------
 *  [V] OV5640_INIT_PART2
 *  Continues right after the resolution registers 0x3808..0x380F.
 *---------------------------------------------------------------------------*/
static const OV5640_MAYBE_UNUSED OV5640_RegVal OV5640_INIT_PART2[] = {
    {0x3813, 0x06},   /* timing V offset low                               */
    {0x3618, 0x00}, {0x3612, 0x29}, {0x3709, 0x52}, {0x370C, 0x03},

    {0x3A02, 0x17}, {0x3A03, 0x10},   /* 60 Hz max exposure                */
    {0x3A14, 0x17}, {0x3A15, 0x10},   /* 50 Hz max exposure                */

    {0x4004, 0x02},   /* BLC 2 lines                                       */
    {0x4713, 0x03},   /* JPEG mode 3                                       */
    {0x4407, 0x04},   /* quantisation scale                                */
    {0x460C, 0x22},
    {0x4837, 0x22},   /* DVP CLK divider                                   */
    {0x3824, 0x02},   /* DVP CLK divider                                   */
    {0x5001, 0xA3},   /* ISP control : SDE, scale, UV average, AWB on      */
    {0x3B07, 0x0A},   /* frame exposure mode                               */
    {0x503D, 0x00},   /* test pattern off                                  */

    /* light metering / strobe pads */
    {0x3016, 0x02}, {0x301C, 0x02},
    {0x3019, 0x02},   /* strobe on                                         */
    {0x3019, 0x00},   /* strobe off                                        */

    {OV5640_REG_END, 0x00}
};

/*---------------------------------------------------------------------------
 *  [D] White balance presets   (0x3400..0x3406)
 *  Widely used values from the OV5640 software application note.
 *  Verify on the board before relying on them.
 *---------------------------------------------------------------------------*/
static const OV5640_MAYBE_UNUSED OV5640_RegVal WB_AUTO[] = {
    {0x3406, 0x00},
    {OV5640_REG_END, 0x00}
};
static const OV5640_MAYBE_UNUSED OV5640_RegVal WB_SUNNY[] = {
    {0x3406, 0x01},
    {0x3400, 0x06}, {0x3401, 0x1C},
    {0x3402, 0x04}, {0x3403, 0x00},
    {0x3404, 0x04}, {0x3405, 0xF3},
    {OV5640_REG_END, 0x00}
};
static const OV5640_MAYBE_UNUSED OV5640_RegVal WB_OFFICE[] = {
    {0x3406, 0x01},
    {0x3400, 0x05}, {0x3401, 0x48},
    {0x3402, 0x04}, {0x3403, 0x00},
    {0x3404, 0x07}, {0x3405, 0xCF},
    {OV5640_REG_END, 0x00}
};
static const OV5640_MAYBE_UNUSED OV5640_RegVal WB_CLOUDY[] = {
    {0x3406, 0x01},
    {0x3400, 0x06}, {0x3401, 0x48},
    {0x3402, 0x04}, {0x3403, 0x00},
    {0x3404, 0x04}, {0x3405, 0xD3},
    {OV5640_REG_END, 0x00}
};
static const OV5640_MAYBE_UNUSED OV5640_RegVal WB_HOME[] = {
    {0x3406, 0x01},
    {0x3400, 0x04}, {0x3401, 0x10},
    {0x3402, 0x04}, {0x3403, 0x00},
    {0x3404, 0x08}, {0x3405, 0x40},
    {OV5640_REG_END, 0x00}
};

/*---------------------------------------------------------------------------
 *  [D] Gamma curve presets. Each is 17 bytes for 0x5480..0x5490.
 *  GAMMA_DEFAULT is the vendor value, so it is [V].
 *---------------------------------------------------------------------------*/
static const OV5640_MAYBE_UNUSED u8 GAMMA_DEFAULT[GAMMA_TABLE_LEN] = {   /* [V] */
    0x01, 0x08, 0x14, 0x28, 0x51, 0x65, 0x71, 0x7D,
    0x87, 0x91, 0x9A, 0xAA, 0xB8, 0xCD, 0xDD, 0xEA, 0x1D
};
static const OV5640_MAYBE_UNUSED u8 GAMMA_LINEAR[GAMMA_TABLE_LEN] = {    /* [D] no gamma, harsh */
    0x10, 0x20, 0x30, 0x40, 0x50, 0x60, 0x70, 0x80,
    0x90, 0xA0, 0xB0, 0xC0, 0xD0, 0xE0, 0xF0, 0xF8, 0x10
};
static const OV5640_MAYBE_UNUSED u8 GAMMA_HIGH_CONTRAST[GAMMA_TABLE_LEN] = { /* [D] darker mids */
    0x01, 0x06, 0x0F, 0x20, 0x42, 0x58, 0x66, 0x74,
    0x80, 0x8C, 0x97, 0xA9, 0xB9, 0xD0, 0xE2, 0xEE, 0x1D
};

/*---------------------------------------------------------------------------
 *  [V] Colour matrix presets. 11 bytes for 0x5381..0x538B.
 *  CMX_DEFAULT is the vendor value.
 *---------------------------------------------------------------------------*/
static const OV5640_MAYBE_UNUSED u8 CMX_DEFAULT[11] = {                  /* [V] */
    0x1E, 0x5B, 0x08, 0x0A, 0x7E, 0x88, 0x7C, 0x6C, 0x10, 0x01, 0x98
};

#endif /* OV5640_REG_H */
