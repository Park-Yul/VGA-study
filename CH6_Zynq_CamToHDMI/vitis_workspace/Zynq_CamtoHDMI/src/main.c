#include <stdio.h>                              // 표준 입출력 함수
#include <stdlib.h>                             // 표준 라이브러리 함수
#include <string.h>                             // 문자열/메모리 처리 함수
#include "xil_types.h"                          // Xilinx 기본 자료형 (u8, u16, u32 등)
#include "xil_cache.h"                          // CPU 캐시 제어 함수
#include "xparameters.h"                        // 하드웨어(XSA)에서 생성된 장치 ID와 주소
#include "xaxivdma.h"                           // AXI VDMA 드라이버
#include "xaxivdma_i.h"                         // AXI VDMA 드라이버 내부 정의
#include "display_ctrl_hdmi/display_ctrl.h"     // HDMI 출력(VTC, 픽셀 클럭) 제어
#include "vdma_api/vdma_api.h"                  // VDMA 프레임버퍼 설정 함수
#include "emio_sccb_cfg/emio_sccb_cfg.h"        // EMIO GPIO로 SCCB 신호를 만드는 함수

#include "ov5640/ov5640.h"                      // OV5640 카메라 드라이버
#include "gray_filter/gray_filter.h"            // gray 필터 제어 (AXI GPIO)
#include "bin_filter/bin_filter.h"              // binary 필터 제어 (AXI4-Lite)
#include "xuartps_hw.h"                         // UART에서 글자를 읽는 함수


/* ---------- 하드웨어 장치 정보 (xparameters.h) ---------- */
#define DYNCLK_BASEADDR  XPAR_AXI_DYNCLK_0_BASEADDR // 픽셀 클럭 생성기(axi_dynclk)의 레지스터 시작 주소
#define VDMA_ID          XPAR_AXIVDMA_0_DEVICE_ID // VDMA 장치 번호
#define DISP_VTC_ID      XPAR_VTC_0_DEVICE_ID   // VTC(Video Timing Controller) 장치 번호



/* ---------- 전역 변수 ---------- */
unsigned int const frame_buffer_addr = (XPAR_PS7_DDR_0_S_AXI_BASEADDR // 프레임버퍼 시작 주소 = DDR 시작 주소
										+ 0x1000000); // + 16MB(0x1000000). 프로그램 영역과 겹치지 않게 띄움
XAxiVdma     vdma;                              // VDMA 드라이버 인스턴스
DisplayCtrl  dispCtrl;                          // HDMI 출력 제어 구조체
VideoMode    vd_mode;                           // 출력 해상도와 타이밍 정보

/* ---------- UART 메뉴 ---------- */
static void print_menu(void)
{
	xil_printf("\r\n===== VIDEO FILTER =====\r\n");
	xil_printf("  0 : color\r\n");
	xil_printf("  1 : gray\r\n");
	xil_printf("  2 : binary\r\n");
	xil_printf("  + : threshold up\r\n");
	xil_printf("  - : threshold down\r\n");
	xil_printf("  i : binary invert on/off\r\n");
	xil_printf("  ? : bin filter status\r\n");
	xil_printf("  h : help\r\n");
}

static void filter_uart_loop(void)
{
	char key;                                   // 터미널에서 받은 글자
	int  thr = 128;                             // 이진화 임계값 (0~255)
	int  inv = 0;                               // 반전 상태 (0:정상, 1:반전)

	print_menu();
	while (1) {
		key = (char)XUartPs_RecvByte(STDIN_BASEADDRESS); // 글자가 올 때까지 대기 (Enter 불필요)

		switch (key) {
		case '0':                               // 컬러: 두 필터 모두 끄기
			binf_enable(0);
			gray_set(0);
			xil_printf("color\r\n");
			break;
		case '1':                               // 흑백: gray만 켜기
			binf_enable(0);
			gray_set(1);
			xil_printf("gray\r\n");
			break;
		case '2':                               // 이진화: gray 출력이 입력이므로 gray도 켜기
			gray_set(1);
			binf_enable(1);
			xil_printf("binary (thr=%d)\r\n", thr);
			break;
		case '+':                               // 임계값 올리기
			thr = (thr + 8 > 255) ? 255 : thr + 8;
			binf_set_threshold((u8)thr);
			xil_printf("thr=%d\r\n", thr);
			break;
		case '-':                               // 임계값 내리기
			thr = (thr - 8 < 0) ? 0 : thr - 8;
			binf_set_threshold((u8)thr);
			xil_printf("thr=%d\r\n", thr);
			break;
		case 'i':                               // 흑백 반전 켜기/끄기
			inv = !inv;
			binf_set_invert(inv);
			xil_printf("invert %s\r\n", inv ? "ON" : "OFF");
			break;
		case '?':
			binf_dump();                        // 필터 레지스터 상태 출력
			break;
		case 'h':
			print_menu();
			break;
		default:                                // Enter 등 그 밖의 글자는 무시
			break;
		}
	}
}

int main(void)
{
	u16 cmos_h_pixel;                           // 카메라 출력 가로 픽셀 수
	u16 cmos_v_pixel;                           // 카메라 출력 세로 라인 수
	u16 total_h_pixel;                          // 한 라인의 전체 클럭 길이 (유효 영역 + 블랭킹)
	u16 total_v_pixel;                          // 한 프레임의 전체 라인 수 (유효 영역 + 블랭킹)

	/* 1. 카메라 영상 크기 설정 */
	cmos_h_pixel = 1280;                        // 가로 1280 픽셀 (720p)
	cmos_v_pixel = 720;                         // 세로 720 라인
	total_h_pixel = 2570;                       // 센서 레지스터 HTS에 쓸 값
	total_v_pixel = 980;                        // 센서 레지스터 VTS에 쓸 값

	/* 2. 카메라 초기화 */
	OV5640_Init();                              // SCCB 통신 준비 (EMIO GPIO 초기화, SCL/SDA를 High로)
	if (OV5640_InitSensor(cmos_h_pixel, cmos_v_pixel, // 칩 ID(0x5640) 확인 후 센서 레지스터 설정
	                      total_h_pixel, total_v_pixel) != 0) { // 0이 아니면 실패 (칩 ID가 읽히지 않음)
	    xil_printf("OV5640 detected failed!\r\n"); // UART로 실패 메시지 출력
	    return 1;                               // 영상 경로를 시작하지 않고 종료
	}                                           // 카메라 초기화 확인 끝

	OV5640_ShowTestPattern(PATTERN_OFF);

	/* 3. 영상 저장/읽기 시작: 카메라 -> DDR(S2MM), DDR -> HDMI(MM2S)
	 *    전송은 VDMA 하드웨어가 하므로 CPU는 픽셀을 옮기지 않는다 */
	vd_mode = VMODE_1280x720;                   // HDMI 출력 해상도를 1280x720으로 선택


	run_vdma_frame_buffer(&vdma, VDMA_ID, vd_mode.width, vd_mode.height, // VDMA 시작: 장치, 가로, 세로 크기 전달
							frame_buffer_addr,0,0,BOTH); // 버퍼 주소, 프레임 카운트 0, 카운트 인터럽트 끔, 읽기/쓰기 모두 실행

	/* 4. HDMI 출력 시작 */
	DisplayInitialize(&dispCtrl, DISP_VTC_ID, DYNCLK_BASEADDR); // VTC와 픽셀 클럭 생성기 드라이버 초기화

	DisplaySetMode(&dispCtrl, &vd_mode);        // 선택한 해상도를 출력 장치에 등록
	DisplayStart(&dispCtrl);                    // 픽셀 클럭과 VTC를 켜서 HDMI 출력 시작

	/* 5. 필터 초기화 (시작 상태는 컬러) */
	if (gray_init() != 0) {                     // AXI GPIO 초기화, gray OFF
		return 1;
	}
	if (binf_init() != 0) {                     // ID 확인 후 binary OFF, 임계값 128
		return 1;
	}

	/* 6. UART 입력으로 필터 선택 */
	filter_uart_loop();                         // 여기서 계속 돌며 키를 처리

	return 0;                                   // 실제로는 도달하지 않음
}
