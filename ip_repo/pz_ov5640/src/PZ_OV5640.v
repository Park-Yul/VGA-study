`timescale 1ns / 1ps
//////////////////////////////////////////////////////////////////////////////////
// Company: 
// Engineer: 
// 
// Create Date: 2020/04/27 11:45:05
// Design Name: 
// Module Name: PZ_OV5640
// Project Name: 
// Target Devices: 
// Tool Versions: 
// Description: 
// 
// Dependencies: 
// 
// Revision:
// Revision 0.01 - File Created
// Additional Comments:
// 
//////////////////////////////////////////////////////////////////////////////////
module PZ_OV5640(
	input cmos_clk_i,//cmos senseor clock.
	input rst_n_i,//system reset.active low.
	input cmos_pclk_i,//input pixel clock.
	input cmos_href_i,//input pixel hs signal.
	input cmos_vsync_i,//input pixel vs signal.
	input [7:0]cmos_data_i,//data.
    output [23:0] ov_rgb_o,
    output ov_clk_ce,
    output ov_de_o,
    output ov_vs_o,
    output ov_hs_o
    );
    
parameter[3:0]CMOS_FRAME_WAITCNT = 6'd20;    
reg[4:0] rst_n_reg = 5'd0;    
reg cmos_href_r;
reg cmos_vsync_r;
reg [7:0]cmos_data_r;
    
always@(posedge cmos_pclk_i)
begin
       cmos_data_r <= cmos_data_i;
       cmos_href_r <= cmos_href_i;
       cmos_vsync_r<= ~cmos_vsync_i;
end    
    

always@(posedge cmos_clk_i)
begin
	rst_n_reg <= {rst_n_reg[3:0],rst_n_i};
end

reg[1:0]vsync_d;
reg[1:0]href_d;
wire vsync_start;
wire vsync_end;

always@(posedge cmos_pclk_i)
begin
	vsync_d <= {vsync_d[0],cmos_vsync_r};
	href_d  <= {href_d[0],cmos_href_r};
end

assign vsync_end  =  vsync_d[1]&(!vsync_d[0]);
assign vsync_start  = (!vsync_d[1])&vsync_d[0];

reg[6:0]cmos_fps;

always@(posedge cmos_pclk_i)
begin
	if(!rst_n_reg[4])
		begin
		cmos_fps <= 7'd0;
		end
	else if(vsync_start)
		begin
		cmos_fps <= cmos_fps + 7'd1;
		end
	else if(cmos_fps >= CMOS_FRAME_WAITCNT)
		begin
		cmos_fps <= CMOS_FRAME_WAITCNT;
		end
end

reg ov_out_en;
always@(posedge cmos_pclk_i)
begin
	if(!rst_n_reg[4])
		begin
		ov_out_en <= 1'b0;
		end
	else if(cmos_fps >= CMOS_FRAME_WAITCNT)
		begin
		ov_out_en <= 1'b1;
		end
	else
		begin
		ov_out_en <= ov_out_en;
		end
end


reg href_cnt   = 1'b0;
reg data_en  = 1'b0;
reg [15:0]rgb2 = 32'd0;
reg de_r       = 1'b0;
always@(posedge cmos_pclk_i)
begin
	if(!rst_n_reg[4])begin
	   href_cnt  <= 1'd0;
	   data_en <= 1'b0;
	   rgb2      <= 16'd0;
	   de_r      <= 1'b0;
	end	
	else begin
	   href_cnt  <= cmos_href_r ?  href_cnt + 1'b1 : 1'b0 ;
       data_en   <= (href_cnt==1'd1); 
       if(cmos_href_r) begin
            rgb2 <= {rgb2[7:0],cmos_data_r};
       end    
	end	
end

assign  ov_rgb_o  = {{rgb2[15:11],3'd0 ,rgb2[10:5],2'd0,rgb2[4:0],3'd0}};

assign	ov_clk_ce = ov_out_en ? (data_en&ov_hs_o)||(!ov_hs_o) : 1'b0;
assign	ov_de_o   = ov_out_en ?  data_en      : 1'b0;
assign	ov_vs_o   = ov_out_en ?  cmos_vsync_r : 1'b0;
assign	ov_hs_o   = ov_out_en ?  href_d[0]    : 1'b0;

endmodule

