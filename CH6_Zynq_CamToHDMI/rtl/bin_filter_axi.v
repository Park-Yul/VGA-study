//=============================================================================
// bin_filter_rtl.v
//
// AXI4-Stream video BINARISE filter with AXI4-Lite control.
// Threshold only - it does NOT compute luma. Chain it after the grayscale
// filter:
//
//   VDMA MM2S -> gray_filter_comb_rtl -> bin_filter_rtl -> v_axi4s_vid_out
//
// One job per module. The grayscale filter turns colour into luminance; this
// one turns luminance into black and white. Keeping them apart means the
// grayscale module stays exactly as already verified, and this module can be
// developed, simulated and even bypassed on its own.
//
//=============================================================================
// INPUT CONTRACT  -  and how a violation is made visible
//
// This module reads the luma from TDATA[7:0] and ignores [23:8]. That is only
// correct if the input is already grayscale, i.e. R == G == B, which is what
// the upstream gray filter produces.
//
// So there is a real dependency: BINARISE ONLY MAKES SENSE WITH THE GRAY FILTER
// ENABLED. If gray is bypassed and this module is enabled, it thresholds the
// BLUE channel and the picture is wrong in a way that still looks like a
// plausible black-and-white image. That is exactly the kind of failure that
// gets shipped.
//
// Rather than recompute luma here - which would duplicate the multipliers and
// silently mask the misconfiguration - the module DETECTS the violation and
// reports it:
//
//   STATUS[0] NON_GRAY   sticky. Set as soon as a pixel arrives with
//                        R != G or G != B while EN is active.
//
// A contract that cannot be checked at run time gets broken. One comparator
// turns "the picture looks a bit odd" into a register bit software can print.
//
//=============================================================================
// REGISTER MAP  (AXI4-Lite, byte offsets)
//
//   0x00  ID         RO    0x42494E01   "BIN" + version 1
//   0x04  CTRL       RW    [0] EN       0 = bypass (input passes through)
//                          [1] INVERT   swap black and white
//   0x08  THRESH     RW    [7:0]        compared with >  (see below)
//   0x0C  FRAME_CNT  RO    frames seen since reset
//   0x10  ACTIVE     RO    [0] EN  [1] INVERT  [15:8] THRESH  (in effect now)
//   0x14  STATUS     RW1C  [0] NON_GRAY sticky. Write 1 to bit 0 to clear.
//
// THRESHOLD BOUNDARIES, because they are the fastest sanity check there is:
//   comparison is STRICTLY greater than, so
//       THRESH = 255 -> whole screen black   (255 > 255 is false)
//       THRESH = 0   -> whole screen white except pixels that are exactly 0
//   If those two do not happen, the threshold write is not reaching the
//   hardware. Read ACTIVE, not THRESH, to see what is really in effect.
//
//=============================================================================
// CONTROL IS LATCHED AT START OF FRAME
//
// CTRL and THRESH take effect at the next SOF, not immediately. Sliding the
// threshold from a UART menu would otherwise split the picture horizontally -
// top half old value, bottom half new. Real video IP does the same thing;
// Xilinx's VTC and VDMA both have this shadow/active register split.
//
// Consequence: CTRL reads back what you REQUESTED, ACTIVE reports what is
// RUNNING. They differ for up to one frame. That is correct, not a bug.
// After reset the active values are zero, i.e. bypass, so an unconfigured
// design shows a normal picture.
//
//=============================================================================
// CLOCKS  -  s_axi_aclk AND axis_aclk MUST BE THE SAME NET
//
// There is no clock-domain crossing inside. The register file is written in the
// AXI-Lite domain and read directly by the data path. Both ports exist only so
// IP integrator can associate a clock with each interface; in this design both
// are FCLK_CLK0 at 100 MHz. Different clocks build cleanly and corrupt
// intermittently.
//
//=============================================================================
// TIMING WHEN CHAINED  -  read this before blaming the tools
//
// Both this module and gray_filter_comb_rtl are ZERO LATENCY, so chaining them
// puts their combinational delays IN SERIES: three multiplies and an adder tree
// in gray, then a comparator here, all inside one 10 ns period. Two stages fit.
// Four will not.
//
// The TREADY path is chained the same way, back from the sink through every
// module to the source, and that path is often the one that fails first.
//
// If timing fails, or when a third filter is added, swap gray for
// gray_filter_pipe_rtl (1 cycle, full throughput). That is what the pipelined
// version is for; it is not an alternative style, it is the fix for this.
//=============================================================================

`timescale 1ns / 1ps

module bin_filter (
    // ---- AXI4-Lite control ----
    input  wire        s_axi_aclk,
    input  wire        s_axi_aresetn,

    input  wire [4:0]  s_axi_awaddr,
    input  wire [2:0]  s_axi_awprot,
    input  wire        s_axi_awvalid,
    output wire        s_axi_awready,

    input  wire [31:0] s_axi_wdata,
    input  wire [3:0]  s_axi_wstrb,
    input  wire        s_axi_wvalid,
    output wire        s_axi_wready,

    output wire [1:0]  s_axi_bresp,
    output wire        s_axi_bvalid,
    input  wire        s_axi_bready,

    input  wire [4:0]  s_axi_araddr,
    input  wire [2:0]  s_axi_arprot,
    input  wire        s_axi_arvalid,
    output wire        s_axi_arready,

    output wire [31:0] s_axi_rdata,
    output wire [1:0]  s_axi_rresp,
    output wire        s_axi_rvalid,
    input  wire        s_axi_rready,

    // ---- AXI4-Stream video ----
    input  wire        axis_aclk,
    input  wire        axis_aresetn,

    input  wire [23:0] s_axis_tdata,     // expected grayscale : {Y,Y,Y}
    input  wire        s_axis_tvalid,
    output wire        s_axis_tready,
    input  wire        s_axis_tuser,      // Start Of Frame
    input  wire        s_axis_tlast,      // End Of Line

    output wire [23:0] m_axis_tdata,
    output wire        m_axis_tvalid,
    input  wire        m_axis_tready,
    output wire        m_axis_tuser,
    output wire        m_axis_tlast
);

    localparam [31:0] ID_MAGIC = 32'h4249_4E01;      // "BIN" 01

    localparam [2:0] A_ID     = 3'd0;   // 0x00
    localparam [2:0] A_CTRL   = 3'd1;   // 0x04
    localparam [2:0] A_THRESH = 3'd2;   // 0x08
    localparam [2:0] A_FRAME  = 3'd3;   // 0x0C
    localparam [2:0] A_ACTIVE = 3'd4;   // 0x10
    localparam [2:0] A_STATUS = 3'd5;   // 0x14

    //=========================================================================
    //  AXI4-Lite slave
    //
    //  AWREADY and WREADY are asserted only when both AWVALID and WVALID are
    //  present. A slave may wait for VALID before asserting READY, and the AXI
    //  dependency rules forbid a master from waiting for AWREADY before
    //  asserting WVALID, so this cannot deadlock - and it removes the need to
    //  buffer an address that arrived without its data.
    //=========================================================================
    reg        bvalid_q;
    reg        rvalid_q;
    reg [31:0] rdata_q;

    wire wr_fire = s_axi_awvalid && s_axi_wvalid && !bvalid_q;
    wire rd_fire = s_axi_arvalid && !rvalid_q;

    assign s_axi_awready = wr_fire;
    assign s_axi_wready  = wr_fire;
    assign s_axi_bvalid  = bvalid_q;
    assign s_axi_bresp   = 2'b00;
    assign s_axi_arready = rd_fire;
    assign s_axi_rvalid  = rvalid_q;
    assign s_axi_rresp   = 2'b00;
    assign s_axi_rdata   = rdata_q;

    always @(posedge s_axi_aclk) begin
        if (!s_axi_aresetn)    bvalid_q <= 1'b0;
        else if (wr_fire)      bvalid_q <= 1'b1;
        else if (s_axi_bready) bvalid_q <= 1'b0;
    end

    //=========================================================================
    //  Register file (requested values)
    //=========================================================================
    reg [1:0] ctrl_q;                   // [0] EN, [1] INVERT
    reg [7:0] thresh_q;

    // Honouring WSTRB is not optional. Xil_Out32 always writes four bytes, so a
    // slave that ignores it looks perfect until something does a narrow access
    // and clobbers a neighbouring field.
    wire wsel_b0 = s_axi_wstrb[0];

    always @(posedge s_axi_aclk) begin
        if (!s_axi_aresetn) begin
            ctrl_q   <= 2'b00;          // bypass after reset
            thresh_q <= 8'd128;
        end
        else if (wr_fire) begin
            case (s_axi_awaddr[4:2])
                A_CTRL:   if (wsel_b0) ctrl_q   <= s_axi_wdata[1:0];
                A_THRESH: if (wsel_b0) thresh_q <= s_axi_wdata[7:0];
                default:  ;             // ID / FRAME / ACTIVE are read-only
            endcase
        end
    end

    //=========================================================================
    //  Active values, latched at Start Of Frame
    //=========================================================================
    wire beat = s_axis_tvalid && s_axis_tready;
    wire sof  = beat && s_axis_tuser;

    reg [1:0] ctrl_act;
    reg [7:0] thresh_act;

    always @(posedge axis_aclk) begin
        if (!axis_aresetn) begin
            ctrl_act   <= 2'b00;
            thresh_act <= 8'd128;
        end
        else if (sof) begin
            ctrl_act   <= ctrl_q;
            thresh_act <= thresh_q;
        end
    end

    // The data path uses ctrl_use, NOT ctrl_act.
    //
    // ctrl_act only takes the new value at the END of the SOF beat, so feeding
    // it straight to a combinational data path processes the SOF PIXEL ITSELF
    // with the previous frame's setting. One wrong pixel in 921600 - invisible
    // on a screen for ever, caught immediately by a per-beat scoreboard.
    wire [1:0] ctrl_use   = sof ? ctrl_q   : ctrl_act;
    wire [7:0] thresh_use = sof ? thresh_q : thresh_act;

    wire act_en  = ctrl_use[0];
    wire act_inv = ctrl_use[1];

    //=========================================================================
    //  Diagnostics
    //=========================================================================
    reg [31:0] frame_cnt_q;

    always @(posedge axis_aclk) begin
        if (!axis_aresetn) frame_cnt_q <= 32'd0;
        else if (sof)      frame_cnt_q <= frame_cnt_q + 32'd1;
    end

    // Input-contract check. Only meaningful while enabled: with EN = 0 the
    // module is a wire and colour input is perfectly legal.
    wire not_grey = (s_axis_tdata[23:16] != s_axis_tdata[15:8]) ||
                    (s_axis_tdata[15:8]  != s_axis_tdata[7:0]);

    reg  non_gray_q;

    // Sticky, write-1-to-clear. Sticky because the violation may last a single
    // frame during a reconfiguration and software polls at human speed - a
    // live-only bit would be missed every time.
    wire status_clr = wr_fire && (s_axi_awaddr[4:2] == A_STATUS) &&
                      wsel_b0 && s_axi_wdata[0];

    always @(posedge axis_aclk) begin
        if (!axis_aresetn)                        non_gray_q <= 1'b0;
        else if (status_clr)                      non_gray_q <= 1'b0;
        else if (beat && act_en && not_grey)      non_gray_q <= 1'b1;
    end

    //=========================================================================
    //  Read mux
    //=========================================================================
    always @(posedge s_axi_aclk) begin
        if (!s_axi_aresetn) begin
            rvalid_q <= 1'b0;
            rdata_q  <= 32'd0;
        end
        else if (rd_fire) begin
            rvalid_q <= 1'b1;
            case (s_axi_araddr[4:2])
                A_ID:     rdata_q <= ID_MAGIC;
                A_CTRL:   rdata_q <= {30'd0, ctrl_q};
                A_THRESH: rdata_q <= {24'd0, thresh_q};
                A_FRAME:  rdata_q <= frame_cnt_q;
                A_ACTIVE: rdata_q <= {16'd0, thresh_act, 6'd0, ctrl_act};
                A_STATUS: rdata_q <= {31'd0, non_gray_q};
                default:  rdata_q <= 32'd0;
            endcase
        end
        else if (s_axi_rready) begin
            rvalid_q <= 1'b0;
        end
    end

    //=========================================================================
    //  Data path - combinational, zero latency
    //
    //  Luma comes from TDATA[7:0]. Upstream guarantees R == G == B; NON_GRAY
    //  reports it if that is ever untrue.
    //=========================================================================
    wire [7:0] y = s_axis_tdata[7:0];

    wire       above = (y > thresh_use);
    wire [7:0] bw    = (above ^ act_inv) ? 8'hFF : 8'h00;

    assign m_axis_tdata  = act_en ? {bw, bw, bw} : s_axis_tdata;

    // Sidebands and handshake straight through. Zero latency means there is no
    // state that can drift out of step with its pixel.
    assign m_axis_tvalid = s_axis_tvalid;
    assign m_axis_tuser  = s_axis_tuser;
    assign m_axis_tlast  = s_axis_tlast;
    assign s_axis_tready = m_axis_tready;

    // Declared-but-unused ports, kept because IP integrator expects them on an
    // AXI4-Lite interface.
    wire _unused = &{1'b0, s_axi_awprot, s_axi_arprot,
                     s_axi_wstrb[3:1], s_axi_wdata[31:8]};

endmodule
