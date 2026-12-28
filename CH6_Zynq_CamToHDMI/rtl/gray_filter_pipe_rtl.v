`timescale 1ns / 1ps

module gray_filter_pipe_rtl #(
    parameter ROUND = 1'b1               // 1: 반올림, 0: 버림
)(
    input  wire        axis_aclk,
    input  wire        axis_aresetn,     // Low 활성, 동기 리셋

    input  wire        filter_en,        // 1: 흑백, 0: 원본 통과

    // 입력 (AXI4-Stream slave)
    input  wire [23:0] s_axis_tdata,
    input  wire        s_axis_tvalid,
    output wire        s_axis_tready,
    input  wire        s_axis_tuser,     // 프레임 시작 (SOF)
    input  wire        s_axis_tlast,     // 라인 끝 (EOL)

    // 출력 (AXI4-Stream master)
    output wire [23:0] m_axis_tdata,
    output wire        m_axis_tvalid,
    input  wire        m_axis_tready,
    output wire        m_axis_tuser,
    output wire        m_axis_tlast
);
    // 채널 분리
    wire [7:0] r = s_axis_tdata[23:16];
    wire [7:0] g = s_axis_tdata[15:8];
    wire [7:0] b = s_axis_tdata[7:0];

    // Y = (77R + 150G + 29B) / 256
    wire [15:0] acc_raw = (16'd77  * r)
                        + (16'd150 * g)
                        + (16'd29  * b);
    wire [15:0] acc     = ROUND ? (acc_raw + 16'd128) : acc_raw;
    wire [7:0]  y       = acc[15:8];

    wire [23:0] pix_out = filter_en ? {y, y, y} : s_axis_tdata;

    // 출력 레지스터
    reg  [23:0] m_tdata_q;
    reg         m_tvalid_q;
    reg         m_tuser_q;
    reg         m_tlast_q;

    // 뒤에서 받아 가거나, 내가 비어 있으면 새 픽셀을 받는다
    assign s_axis_tready = m_axis_tready || !m_tvalid_q;

    wire accept = s_axis_tvalid && s_axis_tready;

    always @(posedge axis_aclk) begin
        if (!axis_aresetn)      m_tvalid_q <= 1'b0;
        else if (accept)        m_tvalid_q <= 1'b1;   // 새 픽셀이 우선
        else if (m_axis_tready) m_tvalid_q <= 1'b0;   // 내보내고 비움
    end

    // 데이터와 SOF, EOL은 같은 조건에서 함께 이동
    always @(posedge axis_aclk) begin
        if (accept) begin
            m_tdata_q <= pix_out;
            m_tuser_q <= s_axis_tuser;
            m_tlast_q <= s_axis_tlast;
        end
    end

    assign m_axis_tdata  = m_tdata_q;
    assign m_axis_tvalid = m_tvalid_q;
    assign m_axis_tuser  = m_tuser_q;
    assign m_axis_tlast  = m_tlast_q;
endmodule