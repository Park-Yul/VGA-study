/*
 *  OV5640.h
 *
 *  OV5640 DVP camera driver for Xilinx Zynq-7000 bare-metal (Vitis).
 *  API and file layout follow the OV7670 STM32 driver by J. Bajic, so the
 *  two can be read side by side in class.
 *
 *  Board  : Puzhi PZ7020-StarLite (XC7Z020)
 *  SCCB   : Zynq PS hardware I2C routed to EMIO (pins J18 / K19).
 *           The original GPIO bit-bang is still selectable - see
 *           OV5640_SCCB_BACKEND below.
 *  Format : RGB565, 1280x720, PCLK 72 MHz
 *
 *  ---------------------------------------------------------------------
 *  DIFFERENCES FROM THE OV7670 DRIVER  (worth reading once)
 *
 *   1. Register addresses are 16 bit, not 8 bit.
 *   2. There is no HAL. SCCB rides on the PS I2C controller (XIicPs), or
 *      on two bit-banged EMIO GPIO pins if you switch the backend.
 *   3. The OV5640 has a real ISP inside : gamma, colour matrix, lens
 *      correction, sharpen, de-noise and a special-effects block. Most of
 *      the "filter" functions below drive that ISP rather than doing any
 *      arithmetic on the ARM.
 *   4. Live setting changes should be wrapped in a register group so that
 *      they take effect at a frame boundary. See OV5640_GroupBegin().
 *  ---------------------------------------------------------------------
 *
 *  !! WARNINGS FOR THIS PARTICULAR SYSTEM !!
 *
 *   - The FPGA capture module expects RGB565, two bytes per pixel.
 *     Calling OV5640_SetColorFormat() with anything else breaks the video
 *     path until the RTL is changed to match.
 *   - PCLK is fixed at 72 MHz by the PLL registers, and the Vivado
 *     constraint  create_clock -period 13.888  depends on it. Do not touch
 *     OV5640_SetPLL() unless you also change the XDC.
 *   - Resolution is tied to four places : this driver, the FPGA XDC
 *     create_clock, VTC / VDMA settings, and main.c. Change all four.
 */

#ifndef OV5640_H
#define OV5640_H

#include "xil_types.h"
#include "sleep.h"

/*===========================================================================
 *  SCCB BACKEND SELECTION
 *
 *  OV5640_SCCB_PSIIC   Zynq PS hardware I2C (XIicPs) routed to EMIO, on the
 *                      same package pins the bit-bang version used. This is
 *                      the default. It detects NACK, generates the clock in
 *                      hardware, and drives the lines open-drain like real
 *                      I2C does. Needs the block design change described in
 *                      iic_sccb_cfg.h, and pull-up resistors on the bus.
 *
 *  OV5640_SCCB_EMIO    The original GPIO bit-bang. Kept so you can fall
 *                      back with a single edit if the I2C route misbehaves,
 *                      and so the two can be compared side by side in class.
 *
 *  Nothing else in the driver changes between the two - only the three
 *  functions at the top of OV5640.c.
 *===========================================================================*/
#define OV5640_SCCB_EMIO    0
#define OV5640_SCCB_PSIIC   1

#ifndef OV5640_SCCB_BACKEND
#  define OV5640_SCCB_BACKEND   OV5640_SCCB_EMIO
#endif

/* Adjust these includes if your project layout differs. */
#if (OV5640_SCCB_BACKEND == OV5640_SCCB_PSIIC)
#  include "../iic_sccb_cfg/iic_sccb_cfg.h"
#else
#  include "../emio_sccb_cfg/emio_sccb_cfg.h"
#endif

/*===========================================================================
 *  Register table element type
 *  (the tables themselves live in OV5640_REG.h)
 *===========================================================================*/
typedef struct {
    u16 addr;
    u8  val;
} OV5640_RegVal;

#define OV5640_REG_END      0xFFFF      /* table terminator address        */

/*===========================================================================
 *  Device constants
 *===========================================================================*/
#define OV5640_SCCB_ID      0x78        /* 8 bit write address; read = |1  */
#define OV5640_CHIP_ID      0x5640

/* Default frame geometry, matching the working FPGA design */
#define OV5640_DEF_H_PIXEL      1280
#define OV5640_DEF_V_PIXEL      720
#define OV5640_DEF_H_TOTAL      2570
#define OV5640_DEF_V_TOTAL      980

/*===========================================================================
 *  Enumerations, mirroring the OV7670 driver style
 *===========================================================================*/
typedef enum { OFF = 0, ON } Camera_state;

typedef enum {
    RGB565 = 0,     /* the only format the FPGA path accepts */
    YUV422,
    Y8,             /* 8 bit luminance only, needs RTL change */
    RAW_BAYER       /* ISP bypassed,        needs RTL change */
} Camera_format;

typedef enum { F_50Hz = 0, F_60Hz, F_AUTO } Camera_filter;

typedef enum {
    WB_AUTO_MODE = 0, WB_SUNNY_MODE, WB_OFFICE_MODE,
    WB_CLOUDY_MODE,   WB_HOME_MODE
} Camera_wb;

typedef enum {
    EFFECT_NORMAL = 0,
    EFFECT_BW,          /* black and white                  */
    EFFECT_SEPIA,       /* antique                          */
    EFFECT_NEGATIVE,    /* colour inverted                  */
    EFFECT_BW_NEGATIVE, /* inverted grayscale               */
    EFFECT_BLUISH,
    EFFECT_GREENISH,
    EFFECT_REDDISH
} Camera_effect;

typedef enum {
    GAMMA_DEFAULT_MODE = 0,
    GAMMA_LINEAR_MODE,
    GAMMA_HIGH_CONTRAST_MODE
} Camera_gamma;

typedef enum {
    PATTERN_OFF = 0, PATTERN_COLOR_BAR, PATTERN_RANDOM,
    PATTERN_SQUARE,  PATTERN_BLACK
} Camera_pattern;

/*===========================================================================
 *  Aggregate settings, same idea as Camera_settings in the OV7670 driver
 *===========================================================================*/
typedef struct {
    Camera_format   format;         /* keep RGB565 for this board          */
    Camera_effect   effect;
    Camera_wb       wb_mode;
    Camera_gamma    gamma;

    Camera_state    AEC;            /* auto exposure                       */
    Camera_state    AGC;            /* auto gain                           */
    Camera_state    AWB;            /* auto white balance                  */
    Camera_state    ASC;            /* auto sharpness                      */
    Camera_state    ADN;            /* auto de-noise                       */
    Camera_state    BDF;            /* banding filter                      */
    Camera_state    v_flip;
    Camera_state    h_mirror;

    Camera_filter   bd_filter_value;
    Camera_pattern  pattern;

    u32     exposure;               /* AEC off, 0 .. 0xFFFFF               */
    u16     gain;                   /* AGC off, 0 .. 0x3FF (1/16 steps)    */
    u16     gain_ceiling;           /* AEC/AGC on, 0 .. 0x3FF              */

    s8      brightness;             /* -4 .. +4                            */
    s8      contrast;               /* -4 .. +4                            */
    s8      saturation;             /* -4 .. +4                            */
    s8      hue;                    /* -6 .. +6, in 30 degree steps        */
    u8      sharpness;              /* ASC off, 0 .. 33                    */
    u8      denoise;                /* ADN off, 0 .. 255                   */

    u16     rch_gain;               /* AWB off, 0 .. 0xFFF                 */
    u16     gch_gain;
    u16     bch_gain;
} Camera_settings;

/*===========================================================================
 *  Low level - SCCB access
 *===========================================================================*/
/* Brings up whichever SCCB backend is selected above.
 * Returns 0 on success. The bit-bang backend can only ever return 0,
 * because it has no way of knowing whether anything is out there. */
int  OV5640_Init(void);
void OV5640_WriteSCCB(u16 regAddr, u8 val);
u8   OV5640_ReadSCCB(u16 regAddr);
void OV5640_ModifySCCB(u16 regAddr, u8 mask, u8 val);   /* read-modify-write */
void OV5640_Config(const OV5640_RegVal *table);

/* Group write : several registers take effect together at a frame boundary */
void OV5640_GroupBegin(void);
void OV5640_GroupCommit(void);

/*===========================================================================
 *  Bring-up
 *===========================================================================*/
u16  OV5640_ReadID(void);
void OV5640_ResetSW(void);
u8   OV5640_InitSensor(u16 cmos_h_pixel, u16 cmos_v_pixel,
                       u16 total_h_pixel, u16 total_v_pixel);
void OV5640_SetFrameControl(u16 h_pixel, u16 v_pixel,
                            u16 h_total, u16 v_total);
void OV5640_GetImageInfo(u16 *width, u16 *height, u8 *format);

/*===========================================================================
 *  Exposure and gain
 *===========================================================================*/
void OV5640_AutoExposureMode(Camera_state en);
void OV5640_SetExposureTime(u32 exposure);      /* AEC must be off         */
void OV5640_AutoGainMode(Camera_state en);
void OV5640_SetGain(u16 gain);                  /* AGC must be off         */
void OV5640_SetGainCeiling(u16 ceiling);
void OV5640_SetAETarget(u8 target);             /* AE luminance target     */

/*===========================================================================
 *  White balance
 *===========================================================================*/
void OV5640_AutoWhiteBalanceMode(Camera_state en);
void OV5640_SetWhiteBalanceMode(Camera_wb mode);
void OV5640_SetChannelsGain(u16 r_ch, u16 g_ch, u16 b_ch);  /* AWB off     */

/*===========================================================================
 *  ISP  -  the "filter / DSP" section
 *===========================================================================*/
void OV5640_SetBrightness(s8 level);            /* -4 .. +4                */
void OV5640_SetContrast(s8 level);              /* -4 .. +4                */
void OV5640_SetSaturation(s8 level);            /* -4 .. +4                */
void OV5640_SetHue(s8 level);                   /* -6 .. +6, 30 deg steps  */
void OV5640_SpecialEffect(Camera_effect effect);

void OV5640_AutoSharpness(Camera_state en);
void OV5640_SetSharpness(u8 sharpness);         /* ASC off, 0 .. 33        */
void OV5640_AutoDeNoise(Camera_state en);
void OV5640_SetDeNoiseStrength(u8 strength);    /* ADN off, 0 .. 255       */

void OV5640_SetGamma(Camera_gamma curve);
void OV5640_SetGammaTable(const u8 *table17);   /* custom 17 byte curve    */
void OV5640_SetColorMatrix(const u8 *table11);  /* custom CMX 0x5381..8B   */

/* Coarse ISP block switches, useful to see what each stage contributes */
void OV5640_EnableLensCorrection(Camera_state en);
void OV5640_EnableGammaBlock(Camera_state en);
void OV5640_EnableColorMatrix(Camera_state en);
void OV5640_EnableSDE(Camera_state en);
void OV5640_EnableAWBBlock(Camera_state en);

/*===========================================================================
 *  Misc
 *===========================================================================*/
void OV5640_BandingFilter(Camera_state en, Camera_filter filter);
void OV5640_FlipVertical(Camera_state en);
void OV5640_MirrorHorizontal(Camera_state en);
void OV5640_ShowTestPattern(Camera_pattern pattern);
void OV5640_SetColorFormat(Camera_format format);
void OV5640_SetPLL(u8 multiplier);              /* !! changes PCLK !!      */

void OV5640_UpdateSettings(Camera_settings cfg);
void OV5640_GetDefaultSettings(Camera_settings *cfg);

/*===========================================================================
 *  Debug helpers
 *
 *  OV5640_SelfTestSCCB() compares the driver's shadow copies against what
 *  the sensor reports. Run it once on a new board : if it prints
 *  mismatches, SCCB reads are not reliable here and the register dumps in
 *  the menus cannot be trusted. The control path does not depend on reads,
 *  so the driver still works either way. See the long note in OV5640.c.
 *===========================================================================*/
void OV5640_DumpISPRegs(void);
void OV5640_SelfTestSCCB(void);

#endif /* OV5640_H */
