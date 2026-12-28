/*
 *  OV5640.c
 *
 *  OV5640 DVP camera driver for Xilinx Zynq-7000 bare-metal (Vitis).
 *  Structured after the OV7670 STM32 driver by J. Bajic.
 *
 *  The init sequence is byte for byte the vendor sequence that is confirmed
 *  working on PZ7020-StarLite. Everything above it is new API.
 */

#include "OV5640.h"
#include "OV5640_REG.h"
#include "xil_printf.h"
#include <stdio.h>

/*===========================================================================
 *  Internal state
 *===========================================================================*/
static u16 img_width   = OV5640_DEF_H_PIXEL;
static u16 img_height  = OV5640_DEF_V_PIXEL;
static u8  img_format  = RGB565;

/* Cached SDE enable bits so the effect and the brightness / contrast /
 * saturation calls do not fight over register 0x5580.                     */
static u8  sde_ctrl0   = SDE_CONTRAST_EN | SDE_SATURATION_EN;   /* 0x06 */

/*===========================================================================
 *  1. LOW LEVEL  -  SCCB
 *
 *  OV5640 register addresses are 16 bit, so a write is
 *      START | ID | addr[15:8] | addr[7:0] | data | STOP
 *  and a read is a write of the address followed by a repeated start.
 *===========================================================================*/
/* defined with the shadow table further down */
static void shadow_note(u16 addr, u8 val);

/*---------------------------------------------------------------------------
 *  Backend A : Zynq PS hardware I2C  (the default)
 *
 *  Three thin wrappers. All the protocol lives in iic_sccb_cfg.c, and the
 *  rest of this file has no idea which backend it is talking to.
 *---------------------------------------------------------------------------*/
#if (OV5640_SCCB_BACKEND == OV5640_SCCB_PSIIC)

int OV5640_Init(void)
{
    int status = iic_sccb_init();
    if (status != IIC_SCCB_OK) {
        xil_printf("OV5640: SCCB (PS I2C) init failed, code %d\r\n", status);
    }
    return status;
}

void OV5640_WriteSCCB(u16 regAddr, u8 val)
{
    shadow_note(regAddr, val);
    (void)iic_sccb_write(regAddr, val);
}

u8 OV5640_ReadSCCB(u16 regAddr)
{
    return iic_sccb_read_byte(regAddr);
}

/*---------------------------------------------------------------------------
 *  Backend B : the original GPIO bit-bang
 *
 *  Kept for comparison and as an escape hatch. Note what is missing here
 *  compared with the block above : there is no return value anywhere,
 *  because sccb_ack() never looks at the line. Every write "succeeds".
 *---------------------------------------------------------------------------*/
#else   /* OV5640_SCCB_EMIO */

int OV5640_Init(void)
{
    emio_init();
    return 0;           /* nothing to fail, and nothing to detect */
}

void OV5640_WriteSCCB(u16 regAddr, u8 val)
{
    shadow_note(regAddr, val);

    sccb_start();

    sccb_send_byte(OV5640_SCCB_ID);
    sccb_ack();

    sccb_send_byte((u8)(regAddr >> 8));
    sccb_ack();

    sccb_send_byte((u8)(regAddr & 0x00FF));
    sccb_ack();

    sccb_send_byte(val);
    sccb_ack();

    sccb_stop();
}

u8 OV5640_ReadSCCB(u16 regAddr)
{
    u8 rxd;

    /* phase 1 : write the address we want to read */
    sccb_start();
    sccb_send_byte(OV5640_SCCB_ID);
    sccb_ack();
    sccb_send_byte((u8)(regAddr >> 8));
    sccb_ack();
    sccb_send_byte((u8)(regAddr & 0x00FF));
    sccb_ack();
    sccb_stop();

    /* phase 2 : read one byte back.
     * The trailing sccb_ack() here is a protocol bug - the master must
     * NACK the last byte of a read. It is left as-is so the backend stays
     * a faithful copy of the vendor code. */
    sccb_start();
    sccb_send_byte(OV5640_SCCB_ID | 0x01);
    sccb_ack();
    rxd = sccb_rece_byte();
    sccb_ack();
    sccb_stop();

    return rxd;
}

#endif  /* OV5640_SCCB_BACKEND */

/*===========================================================================
 *  SHADOW REGISTERS
 *
 *  !! THIS IS THE FIX FOR "the screen freezes when apply_all() runs" !!
 *
 *  Read-modify-write is the textbook way to flip one control bit. On this
 *  board it is also a trap, and it is worth understanding why.
 *
 *  The vendor SCCB layer (emio_sccb_cfg.c) calls sccb_rece_byte() exactly
 *  twice in the whole project : to read the chip ID at power up, before the
 *  sensor streams. Its read path has two protocol defects that do not
 *  matter at that moment.
 *
 *    1. After the data byte the master calls sccb_ack(), which drives SDA
 *       low. For a single byte read the master must send NACK (SDA high).
 *       ACK tells the slave "keep going", and then a STOP arrives instead.
 *    2. sccb_rece_byte() switches SDA to input and back to output while the
 *       previous output value is still latched, so the line can glitch on
 *       the turnaround.
 *
 *  Do that twice at boot and you get away with it. Do it fifteen times in a
 *  row - which is what one apply_all() used to do - while the camera is
 *  streaming, and sooner or later one read comes back wrong or leaves the
 *  bus confused. Because ModifySCCB writes back what it just read, a bad
 *  read does not merely fail: it writes garbage into a live control
 *  register. Corrupt 0x3820 / 0x3821 and the binning and flip bits change,
 *  the sensor readout geometry changes with them, and the frame the FPGA
 *  receives stops matching what VTC and VDMA expect. The monitor then holds
 *  the last good frame. That is exactly the reported symptom.
 *
 *  So the control path no longer reads anything. Every register we need to
 *  modify bit-wise is mirrored in software, seeded with the value the
 *  vendor init sequence leaves behind, and updated on every write. Reads
 *  still exist, but only for diagnostics - see OV5640_SelfTestSCCB().
 *
 *  This is also just better practice on a one-way-ish bus : the software
 *  should know what it asked for.
 *===========================================================================*/
typedef struct {
    u16 addr;
    u8  val;
    u8  seed;       /* value after the vendor init sequence */
} OV5640_Shadow;

static OV5640_Shadow shadow_tbl[] = {
    /* addr      val   seed   why it is here                                */
    { 0x3406, 0x00, 0x00 },   /* AWB manual enable                          */
    { 0x3503, 0x00, 0x00 },   /* AEC / AGC manual                           */
    { 0x3820, 0x46, 0x46 },   /* vflip + binning  <- freezes video if wrong */
    { 0x3821, 0x01, 0x01 },   /* mirror + binning <- freezes video if wrong */
    { 0x3A00, 0x78, 0x78 },   /* AEC control, banding enable                */
    { 0x3C00, 0x00, 0x00 },   /* 50/60 Hz select                            */
    { 0x3C01, 0x34, 0x34 },   /* band manual enable                         */
    { 0x5000, 0xA7, 0xA7 },   /* ISP top : LENC, gamma, BPC, WPC, CIP       */
    { 0x5001, 0xA3, 0xA3 },   /* ISP top : SDE, scale, CMX, AWB             */
    { 0x5003, 0x08, 0x08 },   /* ISP control 03                             */
    { 0x5308, 0x25, 0x25 },   /* CIP manual sharpen / de-noise              */
    { 0x5580, 0x06, 0x06 },   /* SDE enable bits                            */
    { 0x5588, 0x01, 0x01 },   /* SDE sign and saturation-mode bits          */
};

#define SHADOW_COUNT  (int)(sizeof(shadow_tbl) / sizeof(shadow_tbl[0]))

static OV5640_Shadow *shadow_find(u16 addr)
{
    int i;
    for (i = 0; i < SHADOW_COUNT; i++) {
        if (shadow_tbl[i].addr == addr) return &shadow_tbl[i];
    }
    return 0;
}

static void shadow_note(u16 addr, u8 val)
{
    OV5640_Shadow *sh = shadow_find(addr);
    if (sh) sh->val = val;
}

static void shadow_reset(void)
{
    int i;
    for (i = 0; i < SHADOW_COUNT; i++) {
        shadow_tbl[i].val = shadow_tbl[i].seed;
    }
}

/*
 * Bit-wise update. Only the bits set in mask are touched.
 *
 * The current value comes from the shadow, never from the bus. If an
 * address is not in the shadow table we fall back to a real read and say
 * so, because that is a hole in the table rather than normal operation.
 */
void OV5640_ModifySCCB(u16 regAddr, u8 mask, u8 val)
{
    OV5640_Shadow *sh = shadow_find(regAddr);
    u8 cur;

    if (sh) {
        cur = sh->val;
    } else {
        xil_printf("OV5640: 0x%04X not shadowed, falling back to a read\r\n",
                   regAddr);
        cur = OV5640_ReadSCCB(regAddr);
    }

    OV5640_WriteSCCB(regAddr, (u8)((cur & (u8)~mask) | (val & mask)));
}

/*
 * Diagnostic : compare every shadowed register with what the sensor
 * actually reports. A clean run means SCCB reads are trustworthy on this
 * board. Mismatches mean either the read path is broken or something wrote
 * behind the driver's back - both are worth knowing before you debug an
 * image problem.
 */
void OV5640_SelfTestSCCB(void)
{
    int i, bad = 0;
    u8  got;

    xil_printf("--- SCCB self test : shadow vs sensor ---\r\n");
    for (i = 0; i < SHADOW_COUNT; i++) {
        got = OV5640_ReadSCCB(shadow_tbl[i].addr);
        xil_printf("  0x%04X  shadow 0x%02X  read 0x%02X  %s\r\n",
                   shadow_tbl[i].addr, shadow_tbl[i].val, got,
                   (got == shadow_tbl[i].val) ? "ok" : "MISMATCH");
        if (got != shadow_tbl[i].val) bad++;
    }
    xil_printf("--- %d mismatch(es) ---\r\n", bad);
    if (bad) {
        xil_printf("  If most lines mismatch, SCCB reads are unreliable on\r\n"
                   "  this board. The driver does not depend on them, but do\r\n"
                   "  not trust the register dumps in the menus either.\r\n");
    }
}

void OV5640_Config(const OV5640_RegVal *table)
{
    int i;
    for (i = 0; table[i].addr != OV5640_REG_END; i++) {
        OV5640_WriteSCCB(table[i].addr, table[i].val);
    }
}

/*---------------------------------------------------------------------------
 *  Group write
 *
 *  Registers written between Begin() and Commit() are latched together at
 *  the next frame boundary. Without this a live change to, say, contrast
 *  can land in the middle of a frame and show as a visible band.
 *---------------------------------------------------------------------------*/
void OV5640_GroupBegin(void)
{
    OV5640_WriteSCCB(REG_GROUP_ACCESS, GROUP_START);
}

void OV5640_GroupCommit(void)
{
    OV5640_WriteSCCB(REG_GROUP_ACCESS, GROUP_END);
    OV5640_WriteSCCB(REG_GROUP_ACCESS, GROUP_LAUNCH);
}

/*===========================================================================
 *  2. BRING-UP
 *===========================================================================*/
u16 OV5640_ReadID(void)
{
    u16 id;
    id  = OV5640_ReadSCCB(REG_CHIP_ID_LOW);          /* 0x40 */
    id |= (u16)(OV5640_ReadSCCB(REG_CHIP_ID_HIGH) << 8);  /* 0x56 */
    return id;
}

void OV5640_ResetSW(void)
{
    /* bit 7 : software reset, bit 6 : software power down */
    OV5640_WriteSCCB(REG_SYS_CTRL0, 0x82);
    usleep(10000);      /* the datasheet asks for >= 1 ms, vendor uses 10 ms */
}

/*
 * Full sensor bring-up.
 * Returns 0 on success, 1 if the chip ID does not read back as 0x5640.
 *
 * The write order below is exactly the vendor order. Do not rearrange it.
 */
u8 OV5640_InitSensor(u16 cmos_h_pixel, u16 cmos_v_pixel,
                     u16 total_h_pixel, u16 total_v_pixel)
{
    usleep(20000);      /* let the sensor settle after power up */

    if (OV5640_ReadID() != OV5640_CHIP_ID) {
        return 1;
    }

    OV5640_ResetSW();

    /* Seed the shadows with the post-reset defaults. The init tables below
     * then overwrite the ones they touch, through OV5640_WriteSCCB(). */
    shadow_reset();

    OV5640_Config(OV5640_INIT_PART1);
    OV5640_SetFrameControl(cmos_h_pixel, cmos_v_pixel,
                           total_h_pixel, total_v_pixel);
    OV5640_Config(OV5640_INIT_PART2);

    img_width  = cmos_h_pixel;
    img_height = cmos_v_pixel;
    img_format = RGB565;
    sde_ctrl0  = SDE_CONTRAST_EN | SDE_SATURATION_EN;

    return 0;
}

/*
 * Output window and total line/frame size.
 *
 * total_h_pixel and total_v_pixel set the blanking, and therefore the frame
 * rate AND the DVP pixel clock rate seen by the FPGA. If you change them,
 * the XDC create_clock value must change too.
 */
void OV5640_SetFrameControl(u16 h_pixel, u16 v_pixel,
                            u16 h_total, u16 v_total)
{
    OV5640_WriteSCCB(REG_TIMING_DVPHO_HI, (u8)(h_pixel >> 8));
    OV5640_WriteSCCB(REG_TIMING_DVPHO_LO, (u8)(h_pixel & 0x00FF));
    OV5640_WriteSCCB(REG_TIMING_DVPVO_HI, (u8)(v_pixel >> 8));
    OV5640_WriteSCCB(REG_TIMING_DVPVO_LO, (u8)(v_pixel & 0x00FF));
    OV5640_WriteSCCB(REG_TIMING_HTS_HI,   (u8)(h_total >> 8));
    OV5640_WriteSCCB(REG_TIMING_HTS_LO,   (u8)(h_total & 0x00FF));
    OV5640_WriteSCCB(REG_TIMING_VTS_HI,   (u8)(v_total >> 8));
    OV5640_WriteSCCB(REG_TIMING_VTS_LO,   (u8)(v_total & 0x00FF));

    img_width  = h_pixel;
    img_height = v_pixel;
}

void OV5640_GetImageInfo(u16 *width, u16 *height, u8 *format)
{
    *width  = img_width;
    *height = img_height;
    *format = img_format;
}

/*===========================================================================
 *  3. EXPOSURE AND GAIN
 *===========================================================================*/
void OV5640_AutoExposureMode(Camera_state en)
{
    /* 0x3503 bit0 : 1 = AEC manual, 0 = AEC auto */
    OV5640_ModifySCCB(REG_AEC_PK_MANUAL, 0x01, en ? 0x00 : 0x01);
}

void OV5640_SetExposureTime(u32 exposure)   /* AEC must be off */
{
    exposure &= 0x000FFFFF;     /* 20 bit field */

    OV5640_GroupBegin();
    OV5640_WriteSCCB(REG_AEC_PK_EXPOSURE_19_16, (u8)((exposure >> 16) & 0x0F));
    OV5640_WriteSCCB(REG_AEC_PK_EXPOSURE_15_8,  (u8)((exposure >> 8)  & 0xFF));
    OV5640_WriteSCCB(REG_AEC_PK_EXPOSURE_7_0,   (u8)( exposure        & 0xFF));
    OV5640_GroupCommit();
}

void OV5640_AutoGainMode(Camera_state en)
{
    /* 0x3503 bit1 : 1 = AGC manual, 0 = AGC auto */
    OV5640_ModifySCCB(REG_AEC_PK_MANUAL, 0x02, en ? 0x00 : 0x02);
}

/*
 * Gain is a 10 bit value in 1/16 steps.
 *   0x0010 = 1x, 0x0020 = 2x, 0x0040 = 4x ... 0x03FF is the maximum.
 */
void OV5640_SetGain(u16 gain)               /* AGC must be off */
{
    gain &= 0x03FF;

    OV5640_GroupBegin();
    OV5640_WriteSCCB(REG_AEC_PK_REAL_GAIN_9_8, (u8)((gain >> 8) & 0x03));
    OV5640_WriteSCCB(REG_AEC_PK_REAL_GAIN_7_0, (u8)( gain       & 0xFF));
    OV5640_GroupCommit();
}

/* Upper limit the AGC may reach. Same 1/16 step encoding. 0x03F8 = 63.5x */
void OV5640_SetGainCeiling(u16 ceiling)
{
    ceiling &= 0x03FF;
    OV5640_WriteSCCB(REG_AEC_GAIN_CEILING_HI, (u8)((ceiling >> 8) & 0x03));
    OV5640_WriteSCCB(REG_AEC_GAIN_CEILING_LO, (u8)( ceiling       & 0xFF));
}

/*
 * AE luminance target. Larger value gives a brighter picture.
 * The four registers form a hysteresis window around the target so the
 * exposure loop does not oscillate. 0x30 / 0x28 is the vendor default.
 */
void OV5640_SetAETarget(u8 target)
{
    u8 fast_hi = (u8)((target > 0x20) ? (target + 0x30) : 0x60);
    u8 stable_hi = target;
    u8 stable_lo = (u8)((target > 8) ? (target - 8) : 0);

    OV5640_WriteSCCB(REG_AEC_STABLE_IN_HIGH,  stable_hi);
    OV5640_WriteSCCB(REG_AEC_STABLE_IN_LOW,   stable_lo);
    OV5640_WriteSCCB(REG_AEC_STABLE_OUT_HIGH, stable_hi);
    OV5640_WriteSCCB(REG_AEC_STABLE_OUT_LOW,  (u8)(stable_lo > 2 ?
                                                   stable_lo - 2 : 0));
    OV5640_WriteSCCB(REG_AEC_FAST_ZONE_HIGH,  fast_hi);
    OV5640_WriteSCCB(REG_AEC_FAST_ZONE_LOW,   0x14);
}

/*===========================================================================
 *  4. WHITE BALANCE
 *===========================================================================*/
void OV5640_AutoWhiteBalanceMode(Camera_state en)
{
    /* 0x3406 : 0 = auto, 1 = manual */
    OV5640_WriteSCCB(REG_AWB_MANUAL_CTRL, en ? 0x00 : 0x01);
}

void OV5640_SetWhiteBalanceMode(Camera_wb mode)
{
    switch (mode) {
        case WB_SUNNY_MODE:  OV5640_Config(WB_SUNNY);  break;
        case WB_OFFICE_MODE: OV5640_Config(WB_OFFICE); break;
        case WB_CLOUDY_MODE: OV5640_Config(WB_CLOUDY); break;
        case WB_HOME_MODE:   OV5640_Config(WB_HOME);   break;
        case WB_AUTO_MODE:
        default:             OV5640_Config(WB_AUTO);   break;
    }
}

/* Manual channel gains, 12 bit each. 0x0400 is unity. AWB must be off. */
void OV5640_SetChannelsGain(u16 r_ch, u16 g_ch, u16 b_ch)
{
    OV5640_WriteSCCB(REG_AWB_MANUAL_CTRL, 0x01);
    OV5640_WriteSCCB(REG_AWB_R_GAIN_HI, (u8)((r_ch >> 8) & 0x0F));
    OV5640_WriteSCCB(REG_AWB_R_GAIN_LO, (u8)( r_ch       & 0xFF));
    OV5640_WriteSCCB(REG_AWB_G_GAIN_HI, (u8)((g_ch >> 8) & 0x0F));
    OV5640_WriteSCCB(REG_AWB_G_GAIN_LO, (u8)( g_ch       & 0xFF));
    OV5640_WriteSCCB(REG_AWB_B_GAIN_HI, (u8)((b_ch >> 8) & 0x0F));
    OV5640_WriteSCCB(REG_AWB_B_GAIN_LO, (u8)( b_ch       & 0xFF));
}

/*===========================================================================
 *  5. ISP  -  THE FILTER / DSP SECTION
 *
 *  Everything here drives blocks inside the sensor's own ISP. The ARM only
 *  writes a few registers; the pixel arithmetic happens on the sensor die.
 *
 *  Signal path inside the OV5640 :
 *
 *    Bayer -> BLC -> LENC -> demosaic -> AWB gain -> CMX -> gamma
 *          -> CIP (sharpen / de-noise) -> SDE (brightness, contrast,
 *             saturation, hue, effects) -> format -> DVP
 *
 *  The order matters. Saturation applied before gamma looks different from
 *  saturation applied after, which is why the sensor fixes the order and
 *  gives you one knob per stage.
 *===========================================================================*/

/*---------------------------------------------------------------------------
 *  Brightness  -  SDE Y offset
 *  level -4 .. +4, each step is 0x10 of Y offset.
 *---------------------------------------------------------------------------*/
void OV5640_SetBrightness(s8 level)
{
    u8 mag, sign;

    if (level >  4) level =  4;
    if (level < -4) level = -4;

    if (level >= 0) {
        mag  = (u8)(level * 0x10);
        sign = 0x00;                                /* positive */
    } else {
        mag  = (u8)((-level) * 0x10);
        sign = SDE_Y_BRIGHT_NEGATIVE;
    }

    sde_ctrl0 |= SDE_CONTRAST_EN;   /* the Y path must be enabled */

    OV5640_WriteSCCB(REG_SDE_CTRL0, sde_ctrl0);
    OV5640_WriteSCCB(REG_SDE_CTRL7, mag);
    /* 0x5588 is shared between brightness, contrast, hue and the
     * saturation mode bit. Touch bit[3] and nothing else. */
    OV5640_ModifySCCB(REG_SDE_CTRL8, SDE_Y_BRIGHT_NEGATIVE, sign);
}

/*---------------------------------------------------------------------------
 *  Contrast  -  SDE Y gain and offset
 *  level -4 .. +4. 0x20 gain is unity.
 *---------------------------------------------------------------------------*/
void OV5640_SetContrast(s8 level)
{
    static const u8 gain_tbl[9] = {   /* level -4 .. +4 */
        0x10, 0x14, 0x18, 0x1C, 0x20, 0x24, 0x28, 0x2C, 0x30
    };
    static const u8 offs_tbl[9] = {
        0x10, 0x14, 0x18, 0x1C, 0x00, 0x10, 0x18, 0x1C, 0x20
    };
    int idx;

    if (level >  4) level =  4;
    if (level < -4) level = -4;
    idx = level + 4;

    sde_ctrl0 |= SDE_CONTRAST_EN;

    OV5640_WriteSCCB(REG_SDE_CTRL0, sde_ctrl0);
    OV5640_WriteSCCB(REG_SDE_CTRL5, offs_tbl[idx]);
    OV5640_WriteSCCB(REG_SDE_CTRL6, gain_tbl[idx]);
    /* negative levels need the contrast offset sign bit */
    OV5640_ModifySCCB(REG_SDE_CTRL8, SDE_CONTRAST_NEGATIVE,
                      (level < 0) ? SDE_CONTRAST_NEGATIVE : 0x00);
}

/*---------------------------------------------------------------------------
 *  Saturation  -  SDE U and V gain
 *  level -4 .. +4. 0x40 is unity.
 *---------------------------------------------------------------------------*/
void OV5640_SetSaturation(s8 level)
{
    static const u8 sat_tbl[9] = {    /* level -4 .. +4 */
        0x00, 0x10, 0x20, 0x30, 0x40, 0x50, 0x60, 0x70, 0x80
    };
    int idx;

    if (level >  4) level =  4;
    if (level < -4) level = -4;
    idx = level + 4;

    sde_ctrl0 |= SDE_SATURATION_EN;

    /* 0x5583 / 0x5584 only mean "saturation U / V" while 0x5588[6] = 1.
     * With that bit clear - the reset default - they are the UV-adjust
     * max/min pair instead and writing them changes nothing visible. */
    OV5640_ModifySCCB(REG_SDE_CTRL8, SDE_SAT_MODE, SDE_SAT_MODE);
    OV5640_WriteSCCB(REG_SDE_CTRL0, sde_ctrl0);
    OV5640_WriteSCCB(REG_SDE_CTRL3, sat_tbl[idx]);
    OV5640_WriteSCCB(REG_SDE_CTRL4, sat_tbl[idx]);
}

/*---------------------------------------------------------------------------
 *  Hue  -  SDE rotates the UV plane
 *  level -6 .. +6, one step is 30 degrees. cos and sin are 0x80 = 1.0.
 *---------------------------------------------------------------------------*/
void OV5640_SetHue(s8 level)
{
    /* cos and sin of 0, 30, 60, 90, 120, 150, 180 degrees, scaled by 0x80 */
    static const u8 cos_tbl[7] = { 0x80, 0x6F, 0x40, 0x00, 0x40, 0x6F, 0x80 };
    static const u8 sin_tbl[7] = { 0x00, 0x40, 0x6F, 0x80, 0x6F, 0x40, 0x00 };
    /* sign bits for the four quadrants, see SDE CTRL8 in the datasheet */
    /* 0x5588 : bit[5] hue V cos sign, bit[4] hue U cos sign,
     *          bit[1] hue V sin sign, bit[0] hue U sin sign.
     * Past 90 degrees the cosine goes negative, hence bits[5:4]. */
    static const u8 sign_tbl[7] = { 0x01, 0x01, 0x01, 0x01, 0x31, 0x31, 0x31 };

    int idx;
    u8  sign;

    if (level >  6) level =  6;
    if (level < -6) level = -6;

    idx  = (level < 0) ? -level : level;
    sign = sign_tbl[idx];
    if (level < 0) sign ^= 0x02;    /* mirror the sin sign for negative hue */

    sde_ctrl0 |= SDE_HUE_EN;

    OV5640_WriteSCCB(REG_SDE_CTRL0, sde_ctrl0);
    OV5640_WriteSCCB(REG_SDE_CTRL1, cos_tbl[idx]);
    OV5640_WriteSCCB(REG_SDE_CTRL2, sin_tbl[idx]);
    /* Only the four hue sign bits. bit[3] belongs to brightness, bit[2] to
     * contrast and bit[6] selects the saturation mode - leave them alone. */
    OV5640_ModifySCCB(REG_SDE_CTRL8,
                      SDE_HUE_V_COS_NEG | SDE_HUE_U_COS_NEG |
                      SDE_HUE_V_SIN_NEG | SDE_HUE_U_SIN_NEG,
                      sign & 0x33);
}

/*---------------------------------------------------------------------------
 *  Special effects  -  SDE block
 *
 *  How the SDE makes each effect :
 *    grayscale  = force U and V to 0x80, i.e. neutral chroma
 *    tint       = force U and V to some other fixed pair
 *    negative   = invert Y, U and V
 *
 *  Three registers do all of it :
 *    0x5580 SDE CTRL0   enable bits  (see the bit map in OV5640_REG.h)
 *    0x5583 SDE CTRL3   fixed U  (or the U saturation gain when bit[1] is set)
 *    0x5584 SDE CTRL4   fixed V  (or the V saturation gain)
 *
 *  !! THREE THINGS THAT MAKE THIS LOOK BROKEN, ALL LEARNED THE HARD WAY !!
 *
 *  1. bits[2:1] of 0x5580 must stay set. The tint values are 0x1E, not 0x18.
 *     The datasheet describes bit[4]/bit[3] as "fixed V / fixed U enable",
 *     which reads as if they were sufficient on their own. They are not -
 *     the contrast and saturation stages are what actually carry the pixel
 *     through the SDE. With them clear the block is bypassed and nothing
 *     changes on screen. Same reason NEGATIVE is 0x46 and not 0x40.
 *
 *  2. 0x5003 must be 0x08. This is the ISP buffer control and every known
 *     good driver writes it as part of the effect. It is the reset default,
 *     but do not rely on that - some init tables move it.
 *
 *  3. Do NOT wrap these in OV5640_GroupBegin()/GroupCommit(). The 0x3212
 *     group-hold mechanism latches the sensor mirror registers (exposure,
 *     gain, timing at 0x35xx / 0x38xx). The ISP registers at 0x5xxx are not
 *     part of that set, and wrapping them stopped the writes from taking.
 *     Group write is now used only in SetExposureTime() and SetGain().
 *---------------------------------------------------------------------------*/
void OV5640_SpecialEffect(Camera_effect effect)
{
    /* Common to every tint : fixed U + fixed V + contrast + saturation. */
    const u8 TINT = SDE_FIXED_V_EN | SDE_FIXED_U_EN |
                    SDE_CONTRAST_EN | SDE_SATURATION_EN;    /* 0x1E */

    u8 ctrl0, u_val, v_val;

    switch (effect) {
        case EFFECT_BW:                                     /* grayscale    */
            ctrl0 = TINT;                    u_val = 0x80; v_val = 0x80; break;
        case EFFECT_SEPIA:                                  /* antique      */
            ctrl0 = TINT;                    u_val = 0x40; v_val = 0xA0; break;
        case EFFECT_BLUISH:
            ctrl0 = TINT;                    u_val = 0xA0; v_val = 0x40; break;
        case EFFECT_GREENISH:
            ctrl0 = TINT;                    u_val = 0x60; v_val = 0x60; break;
        case EFFECT_REDDISH:
            ctrl0 = TINT;                    u_val = 0x80; v_val = 0xC0; break;

        case EFFECT_NEGATIVE:                               /* colour inv.  */
            ctrl0 = SDE_NEGATIVE_EN | SDE_CONTRAST_EN | SDE_SATURATION_EN;
            u_val = 0x40; v_val = 0x28;                                  break;

        case EFFECT_BW_NEGATIVE:        /* invert, then force chroma neutral */
            ctrl0 = SDE_NEGATIVE_EN | TINT;  u_val = 0x80; v_val = 0x80; break;

        case EFFECT_NORMAL:
        default:
            /* Vendor init values : 0x5580 = 0x06, 0x5583 = 0x40,
             * 0x5584 = 0x10. Here 0x5583/0x5584 are saturation gains, not
             * fixed chroma, because bit[1] is set and bits[4:3] are clear. */
            ctrl0 = SDE_CONTRAST_EN | SDE_SATURATION_EN;    /* 0x06 */
            u_val = 0x40; v_val = 0x10;                                  break;
    }

    sde_ctrl0 = ctrl0;

    /* When bits[4:3] are set, 0x5583/0x5584 are the fixed U and V values and
     * 0x5588[6] must be clear. For EFFECT_NORMAL they are saturation gains
     * instead, so the bit goes back on. Saturation and the fixed-colour
     * effects share these two registers - only one can be active. */
    OV5640_ModifySCCB(REG_SDE_CTRL8, SDE_SAT_MODE,
                      (effect == EFFECT_NORMAL) ? SDE_SAT_MODE : 0x00);

    OV5640_WriteSCCB(REG_SDE_CTRL0,      ctrl0);
    OV5640_WriteSCCB(REG_SDE_CTRL3,      u_val);
    OV5640_WriteSCCB(REG_SDE_CTRL4,      v_val);
    OV5640_WriteSCCB(REG_ISP_CONTROL03,  0x08);     /* see note 2 above */
}

/*---------------------------------------------------------------------------
 *  Sharpness  -  CIP block, an edge enhancement filter on the sensor
 *---------------------------------------------------------------------------*/
void OV5640_AutoSharpness(Camera_state en)
{
    /* 0x5308 bit6 : 1 = manual sharpen, 0 = auto */
    OV5640_ModifySCCB(REG_CIP_CTRL, CIP_MANUAL_SHARPEN,
                      en ? 0x00 : CIP_MANUAL_SHARPEN);

    if (en) {
        /* restore the vendor auto-mode thresholds */
        OV5640_WriteSCCB(REG_CIP_SHARPEN_MT_TH1,  0x08);
        OV5640_WriteSCCB(REG_CIP_SHARPEN_MT_TH2,  0x30);
        OV5640_WriteSCCB(REG_CIP_SHARPEN_MT_OFF1, 0x10);
        OV5640_WriteSCCB(REG_CIP_SHARPEN_MT_OFF2, 0x00);
    }
}

/* strength 0 .. 33, 0 = no sharpening. AutoSharpness must be OFF. */
void OV5640_SetSharpness(u8 sharpness)
{
    if (sharpness > 33) sharpness = 33;

    OV5640_ModifySCCB(REG_CIP_CTRL, CIP_MANUAL_SHARPEN, CIP_MANUAL_SHARPEN);
    OV5640_WriteSCCB(REG_CIP_SHARPEN_MT_OFF1, sharpness);
    OV5640_WriteSCCB(REG_CIP_SHARPEN_MT_OFF2, sharpness);
}

/*---------------------------------------------------------------------------
 *  De-noise  -  CIP block again, a spatial low pass on the sensor
 *---------------------------------------------------------------------------*/
void OV5640_AutoDeNoise(Camera_state en)
{
    /* 0x5308 bit5 : 1 = manual de-noise, 0 = auto */
    OV5640_ModifySCCB(REG_CIP_CTRL, CIP_MANUAL_DENOISE,
                      en ? 0x00 : CIP_MANUAL_DENOISE);

    if (en) {
        OV5640_WriteSCCB(REG_CIP_DNS_TH1,     0x08);
        OV5640_WriteSCCB(REG_CIP_DNS_TH2,     0x30);
        OV5640_WriteSCCB(REG_CIP_DNS_OFFSET1, 0x08);
        OV5640_WriteSCCB(REG_CIP_DNS_OFFSET2, 0x16);
    }
}

/* strength 0 .. 255. AutoDeNoise must be OFF. */
void OV5640_SetDeNoiseStrength(u8 strength)
{
    OV5640_ModifySCCB(REG_CIP_CTRL, CIP_MANUAL_DENOISE, CIP_MANUAL_DENOISE);
    OV5640_WriteSCCB(REG_CIP_DNS_OFFSET1, strength);
    OV5640_WriteSCCB(REG_CIP_DNS_OFFSET2, strength);
}

/*---------------------------------------------------------------------------
 *  Gamma  -  17 point piecewise curve, 0x5480 .. 0x5490
 *---------------------------------------------------------------------------*/
void OV5640_SetGammaTable(const u8 *table17)
{
    int i;
    for (i = 0; i < GAMMA_TABLE_LEN; i++) {
        OV5640_WriteSCCB((u16)(REG_GAMMA_BASE + i), table17[i]);
    }
}

void OV5640_SetGamma(Camera_gamma curve)
{
    switch (curve) {
        case GAMMA_LINEAR_MODE:
            OV5640_SetGammaTable(GAMMA_LINEAR);          break;
        case GAMMA_HIGH_CONTRAST_MODE:
            OV5640_SetGammaTable(GAMMA_HIGH_CONTRAST);   break;
        case GAMMA_DEFAULT_MODE:
        default:
            OV5640_SetGammaTable(GAMMA_DEFAULT);         break;
    }
}

/*---------------------------------------------------------------------------
 *  Colour matrix  -  3x3 matrix that maps sensor RGB to standard RGB
 *  11 bytes : 9 coefficients plus 2 sign bytes, 0x5381 .. 0x538B
 *---------------------------------------------------------------------------*/
void OV5640_SetColorMatrix(const u8 *table11)
{
    int i;
    for (i = 0; i < 11; i++) {
        OV5640_WriteSCCB((u16)(REG_CMX1 + i), table11[i]);
    }
}

/*---------------------------------------------------------------------------
 *  Coarse ISP block switches.
 *
 *  Turning one stage off and looking at the picture is the fastest way to
 *  understand what that stage actually does. Try EnableGammaBlock(OFF).
 *---------------------------------------------------------------------------*/
void OV5640_EnableLensCorrection(Camera_state en)   /* 0x5000 bit7 */
{
    OV5640_ModifySCCB(REG_ISP_CONTROL00, 0x80, en ? 0x80 : 0x00);
}

void OV5640_EnableGammaBlock(Camera_state en)       /* 0x5000 bit5 */
{
    OV5640_ModifySCCB(REG_ISP_CONTROL00, 0x20, en ? 0x20 : 0x00);
}

void OV5640_EnableColorMatrix(Camera_state en)      /* 0x5001 bit1 */
{
    /* bit[1] is the colour matrix. bit[2] is UV average - an earlier
     * revision used bit[2] here and this switch did nothing visible. */
    OV5640_ModifySCCB(REG_ISP_CONTROL01, 0x02, en ? 0x02 : 0x00);
}

void OV5640_EnableSDE(Camera_state en)              /* 0x5001 bit7 */
{
    OV5640_ModifySCCB(REG_ISP_CONTROL01, 0x80, en ? 0x80 : 0x00);
}

void OV5640_EnableAWBBlock(Camera_state en)         /* 0x5001 bit0 */
{
    OV5640_ModifySCCB(REG_ISP_CONTROL01, 0x01, en ? 0x01 : 0x00);
}

/*===========================================================================
 *  6. MISC
 *===========================================================================*/

/*
 * Banding filter. Fluorescent lighting flickers at twice the mains
 * frequency; if the exposure time is not a whole number of flicker periods
 * the picture shows moving horizontal bands. The filter forces the exposure
 * to a multiple of the band step.
 */
void OV5640_BandingFilter(Camera_state en, Camera_filter filter)
{
    if (!en) {
        OV5640_ModifySCCB(REG_AEC_CTRL00, 0x20, 0x00);
        return;
    }

    OV5640_ModifySCCB(REG_AEC_CTRL00, 0x20, 0x20);      /* enable */

    switch (filter) {
        case F_50Hz:
            OV5640_ModifySCCB(0x3C01, 0x80, 0x80);      /* manual detect */
            OV5640_ModifySCCB(0x3C00, 0x04, 0x04);      /* select 50 Hz  */
            break;
        case F_60Hz:
            OV5640_ModifySCCB(0x3C01, 0x80, 0x80);
            OV5640_ModifySCCB(0x3C00, 0x04, 0x00);      /* select 60 Hz  */
            break;
        case F_AUTO:
        default:
            OV5640_ModifySCCB(0x3C01, 0x80, 0x00);      /* auto detect   */
            break;
    }
}

/*
 * Vertical flip and horizontal mirror.
 *
 * !! READ THIS BEFORE CHANGING THE MASK !!
 *
 * The OV5640 has TWO flip bits per axis and they must always move
 * together :
 *
 *   0x3820  TIMING TC REG20    bit[2] ISP vertical flip
 *                              bit[1] sensor array vertical flip
 *                              bit[0] vertical binning     (do not touch)
 *
 *   0x3821  TIMING TC REG21    bit[2] ISP horizontal mirror
 *                              bit[1] sensor array horizontal mirror
 *                              bit[0] horizontal binning   (do not touch)
 *
 * The sensor bit flips the read-out order of the pixel array. That also
 * flips the Bayer phase, so the row that used to start with R now starts
 * with G. The ISP bit tells the demosaic block about it. Setting only one
 * of the two gives a picture with the colours wrong, or - because the two
 * flips can cancel - no visible change at all. Earlier revisions of this
 * driver only touched bit[2], which is exactly why the menu appeared dead.
 *
 * bit[0] carries the binning setting for the current resolution mode and
 * bit[6] of 0x3820 is set by the vendor init table but is undocumented.
 * Both are preserved because this is a read-modify-write.
 *
 * NOTE ON THIS BOARD : the vendor init table writes 0x3820 = 0x46, so
 * bits[2:1] are already set and the sensor comes up vertically flipped.
 * OV5640_GetDefaultSettings() therefore reports v_flip = ON. If the state
 * you track in software does not match the sensor, the first key press
 * writes a value that is already there and nothing happens on screen.
 */
void OV5640_FlipVertical(Camera_state en)
{
    OV5640_ModifySCCB(REG_TIMING_TC_REG20, 0x06, en ? 0x06 : 0x00);
}

void OV5640_MirrorHorizontal(Camera_state en)
{
    OV5640_ModifySCCB(REG_TIMING_TC_REG21, 0x06, en ? 0x06 : 0x00);
}

/*
 * Built-in test pattern.
 *
 * Very useful for splitting a debug problem in two : if the colour bar is
 * clean on the monitor then the whole DVP -> FPGA -> HDMI path is fine and
 * the fault is in the optics or the sensor exposure settings.
 */
void OV5640_ShowTestPattern(Camera_pattern pattern)
{
    u8 val;
    switch (pattern) {
        case PATTERN_COLOR_BAR: val = TESTPAT_COLOR_BAR; break;
        case PATTERN_RANDOM:    val = TESTPAT_RANDOM;    break;
        case PATTERN_SQUARE:    val = TESTPAT_SQUARE;    break;
        case PATTERN_BLACK:     val = TESTPAT_BLACK;     break;
        case PATTERN_OFF:
        default:                val = TESTPAT_OFF;       break;
    }
    OV5640_WriteSCCB(REG_PRE_ISP_TEST, val);
}

/*
 * !! Changing this breaks the FPGA capture module, which assumes RGB565.
 *    Only Y8 and RAW are listed so the class can see what else the sensor
 *    can emit; using them needs a matching change in the RTL.
 */
void OV5640_SetColorFormat(Camera_format format)
{
    switch (format) {
        case YUV422:
            OV5640_WriteSCCB(REG_FORMAT_CTRL00, FMT_YUV422_YUYV);
            OV5640_WriteSCCB(REG_ISP_FORMAT_MUX, 0x00);
            break;
        case Y8:
            OV5640_WriteSCCB(REG_FORMAT_CTRL00, FMT_Y8_ONLY);
            OV5640_WriteSCCB(REG_ISP_FORMAT_MUX, 0x00);
            break;
        case RAW_BAYER:
            OV5640_WriteSCCB(REG_FORMAT_CTRL00, FMT_RAW_BGGR);
            OV5640_WriteSCCB(REG_ISP_FORMAT_MUX, 0x00);
            break;
        case RGB565:
        default:
            OV5640_WriteSCCB(REG_FORMAT_CTRL00, FMT_RGB565_RGB);
            OV5640_WriteSCCB(REG_ISP_FORMAT_MUX, 0x01);
            format = RGB565;
            break;
    }
    img_format = (u8)format;
}

/*
 * !! PCLK changes with this. The Vivado constraint
 *      create_clock -period 13.888 [get_ports cam_pclk]
 *    assumes multiplier 0x5A (90) which gives 72 MHz. Change both or the
 *    design will fail timing, or worse, pass and glitch.
 */
void OV5640_SetPLL(u8 multiplier)
{
    OV5640_WriteSCCB(REG_SC_PLL_CTRL2, multiplier);
}

/*===========================================================================
 *  7. AGGREGATE APPLY  -  same idea as OV7670_UpdateSettings
 *===========================================================================*/
void OV5640_GetDefaultSettings(Camera_settings *cfg)
{
    cfg->format          = RGB565;
    cfg->effect          = EFFECT_NORMAL;
    cfg->wb_mode         = WB_AUTO_MODE;
    cfg->gamma           = GAMMA_DEFAULT_MODE;

    cfg->AEC             = ON;
    cfg->AGC             = ON;
    cfg->AWB             = ON;
    cfg->ASC             = ON;
    cfg->ADN             = ON;
    cfg->BDF             = ON;
    /* The vendor init table writes 0x3820 = 0x46, i.e. bits[2:1] set, so
     * the sensor powers up vertically flipped. Report what is actually in
     * the register, otherwise the first toggle in the UI does nothing. */
    cfg->v_flip          = ON;
    cfg->h_mirror        = OFF;

    cfg->bd_filter_value = F_AUTO;
    cfg->pattern         = PATTERN_OFF;

    cfg->exposure        = 0x2000;
    cfg->gain            = 0x0010;      /* 1x    */
    cfg->gain_ceiling    = 0x00F8;      /* 15.5x, the vendor value */

    cfg->brightness      = 0;
    cfg->contrast        = 0;
    cfg->saturation      = 0;
    cfg->hue             = 0;
    cfg->sharpness       = 8;
    cfg->denoise         = 8;

    cfg->rch_gain        = 0x0400;
    cfg->gch_gain        = 0x0400;
    cfg->bch_gain        = 0x0400;
}

void OV5640_UpdateSettings(Camera_settings cfg)
{
    OV5640_SetColorFormat(cfg.format);

    OV5640_AutoExposureMode(cfg.AEC);
    if (!cfg.AEC) OV5640_SetExposureTime(cfg.exposure);

    OV5640_AutoGainMode(cfg.AGC);
    if (!cfg.AGC) OV5640_SetGain(cfg.gain);
    else          OV5640_SetGainCeiling(cfg.gain_ceiling);

    /* A "preset" is a set of MANUAL channel gains, so it turns AWB off by
     * writing 0x3406 = 1. Asking for AWB on and a preset at the same time is
     * a contradiction; auto wins. */
    if (cfg.AWB) {
        OV5640_AutoWhiteBalanceMode(ON);
    } else if (cfg.wb_mode != WB_AUTO_MODE) {
        OV5640_SetWhiteBalanceMode(cfg.wb_mode);
    } else {
        OV5640_SetChannelsGain(cfg.rch_gain, cfg.gch_gain, cfg.bch_gain);
    }

    OV5640_SetGamma(cfg.gamma);

    /* effect first : it rewrites SDE CTRL0, CTRL3 and CTRL4 */
    OV5640_SpecialEffect(cfg.effect);
    OV5640_SetBrightness(cfg.brightness);
    OV5640_SetContrast(cfg.contrast);
    if (cfg.effect == EFFECT_NORMAL) {
        OV5640_SetSaturation(cfg.saturation);
        OV5640_SetHue(cfg.hue);
    }

    OV5640_AutoSharpness(cfg.ASC);
    if (!cfg.ASC) OV5640_SetSharpness(cfg.sharpness);

    OV5640_AutoDeNoise(cfg.ADN);
    if (!cfg.ADN) OV5640_SetDeNoiseStrength(cfg.denoise);

    OV5640_BandingFilter(cfg.BDF, cfg.bd_filter_value);

    OV5640_FlipVertical(cfg.v_flip);
    OV5640_MirrorHorizontal(cfg.h_mirror);

    OV5640_ShowTestPattern(cfg.pattern);
}

/*===========================================================================
 *  8. DEBUG
 *===========================================================================*/
void OV5640_DumpISPRegs(void)
{
    xil_printf("--- OV5640 ISP registers ---\r\n");
    xil_printf(" 0x3503 AEC/AGC manual : 0x%02X\r\n",
               OV5640_ReadSCCB(REG_AEC_PK_MANUAL));
    xil_printf(" 0x3406 AWB manual     : 0x%02X\r\n",
               OV5640_ReadSCCB(REG_AWB_MANUAL_CTRL));
    xil_printf(" 0x4300 format         : 0x%02X\r\n",
               OV5640_ReadSCCB(REG_FORMAT_CTRL00));
    xil_printf(" 0x5000 ISP ctrl00     : 0x%02X\r\n",
               OV5640_ReadSCCB(REG_ISP_CONTROL00));
    xil_printf(" 0x5001 ISP ctrl01     : 0x%02X\r\n",
               OV5640_ReadSCCB(REG_ISP_CONTROL01));
    xil_printf(" 0x5308 CIP ctrl       : 0x%02X\r\n",
               OV5640_ReadSCCB(REG_CIP_CTRL));
    xil_printf(" 0x5580 SDE ctrl0      : 0x%02X\r\n",
               OV5640_ReadSCCB(REG_SDE_CTRL0));
    xil_printf(" 0x5583 SDE U          : 0x%02X\r\n",
               OV5640_ReadSCCB(REG_SDE_CTRL3));
    xil_printf(" 0x5584 SDE V          : 0x%02X\r\n",
               OV5640_ReadSCCB(REG_SDE_CTRL4));
    xil_printf(" 0x5585 contrast offs  : 0x%02X\r\n",
               OV5640_ReadSCCB(REG_SDE_CTRL5));
    xil_printf(" 0x5586 contrast gain  : 0x%02X\r\n",
               OV5640_ReadSCCB(REG_SDE_CTRL6));
    xil_printf(" 0x5587 Y bright       : 0x%02X\r\n",
               OV5640_ReadSCCB(REG_SDE_CTRL7));
    xil_printf(" 0x5588 sign bits      : 0x%02X\r\n",
               OV5640_ReadSCCB(REG_SDE_CTRL8));
    xil_printf(" 0x503D test pattern   : 0x%02X\r\n",
               OV5640_ReadSCCB(REG_PRE_ISP_TEST));
    xil_printf("----------------------------\r\n");
}
