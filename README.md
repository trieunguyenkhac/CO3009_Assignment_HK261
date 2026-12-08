# Hệ Thống Đèn Giao Thông 2 Tuyến Đường trên Mạch XNUCLEO-F103RB

> **Bài tập lớn môn Vi Xử Lý – Vi Điều Khiển (CO3009)** — Trường Đại học Bách Khoa, ĐHQG-HCM
> Giảng viên hướng dẫn: TS. Lê Trọng Nhân

## 1. Giới thiệu dự án

Hệ thống điều khiển đèn giao thông cho ngã tư 2 tuyến đường trên mạch **XNUCLEO-F103RB** (vi điều khiển `STM32F103RBT6`, ARM Cortex-M3, 64 MHz, 128 KB Flash, 20 KB RAM) chạy hoàn toàn trên **Cooperative Scheduler O(1)** (không sử dụng `HAL_Delay()` trong vòng lặp chính):

- **Scheduler O(1)** (`Core/Src/scheduler.c`): Cài đặt bằng mảng sắp xếp theo `Delay` tương đối (Sorted Array Delta-Queue, `SCH_MAX_TASKS = 40`, không cấp phát động `malloc`), hỗ trợ đầy đủ `SCH_Init`, `SCH_Add_Task`, `SCH_Delete_Task`, `SCH_Update` đạt **O(1)**, `SCH_Dispatch_Tasks`, hỗ trợ **one-shot task** (`PERIOD = 0`) và bảo vệ vùng găng ngắt (`PRIMASK`).
- **Chế độ Tự động (`fsm_automatic`)**: Luân phiên 4 pha `Đỏ1–Xanh2 → Đỏ1–Vàng2 → Xanh1–Đỏ2 → Vàng1–Đỏ2`, đếm ngược thời gian từng tuyến và hiển thị môi trường DHT20 trên LCD 16×2.
- **Chế độ Bằng tay (`fsm_manual`)**: Bảo toàn pha đèn khi chuyển từ Tự động (kể cả khi đang đèn Vàng), hỗ trợ chuyển từng bước an toàn (`BTN_2`), đổi pha tự động có đệm Vàng (`BTN_4`), và dừng khẩn cấp Toàn Đỏ (`BTN_3` / `BTN_USER`).
- **Chế độ Chỉnh thời gian (`fsm_tuning`)**: Cả 2 tuyến nháy Vàng 2 Hz bảo trì an toàn; chỉnh riêng `Đỏ / Xanh / Vàng` trên biến tạm với nhấn giữ tăng/giảm nhanh; kiểm tra ràng buộc $T_{\text{Đỏ}} = T_{\text{Xanh}} + T_{\text{Vàng}}$ trước khi lưu và hỗ trợ **tự cân bằng 2 chiều** khi nhấn giữ `BTN_4` 1 s (nếu `Đỏ > Xanh + Vàng` → tự tính `Xanh = Đỏ − Vàng`; nếu `Đỏ < Xanh + Vàng` → tự tính `Đỏ = Xanh + Vàng`).
- **Cảm biến DHT20 & LCD 16×2 I2C**: Phục hồi bus `I2C1` (9 xung SCL + STOP + reset ngoại vi trong `HAL_I2C_MspInit`) chống treo `SR2.BUSY`; đọc DHT20 bất đồng bộ bằng **one-shot task** sau 100 ms + kiểm tra **CRC-8**; driver LCD hỗ trợ song song cả **PCF8574** (`0x21`/`0x27`/`0x3F`, khởi tạo chuẩn 1-nibble HD44780U) lẫn **AiP31068 / Grove LCD native I2C** (`0x3E`, đèn nền RGB `0x62`) và cập nhật **Dirty-Diff** không nhấp nháy.
- **Tách lớp phần cứng/phần mềm tuyệt đối**: Toàn bộ 3 máy trạng thái `fsm_*.c` và `global.c` chứa **0 lệnh `HAL_*`**; lớp `traffic_light.c` tích hợp khóa an toàn phần cứng (Red-first sequencing & từ chối mọi tổ hợp 2 tuyến cùng Xanh).

## 2. Kết nối phần cứng (XNUCLEO-F103RB + Grove Shield)

| Thiết bị | Chân Arduino | Chân STM32 | Chế độ GPIO | User Label (`.ioc`) |
|---|---|---|---|---|
| Đèn giao thông 1 (A, B) | D3, D4 | `PB3`, `PB5` | Output Push-Pull | `TL1_A`, `TL1_B` |
| Đèn giao thông 2 (A, B) | D5, D6 | `PB4`, `PB10` | Output Push-Pull | `TL2_A`, `TL2_B` |
| Nút nhấn 1, 2 | D7, D8 | `PA8`, `PA9` | Input Pull-Up | `BTN_1`, `BTN_2` |
| Nút nhấn 3, 4 | D9, D10 | `PC7`, `PB6` | Input Pull-Up | `BTN_3`, `BTN_4` |
| LED tích hợp | – | `PA5`, `PC9` | Output Push-Pull | `LED_USER1`, `LED_USER2` |
| Nút USER tích hợp | – | `PC13` | Input Pull-Up | `BTN_USER` |
| DHT20 & LCD 16×2 | Khe I2C Đỏ (D15/D14) | `PB8 (SCL)`, `PB9 (SDA)` | AF Open-Drain (Remap `I2C1`) | `I2C1_SCL`, `I2C1_SDA` |
| Debug SWD (Bắt buộc) | SWD | `PA13`, `PA14` | Serial Wire (`SWJ_NOJTAG`) | `TMS`, `TCK` |

> **Lưu ý phần cứng quan trọng:**
> 1. `SYS → Debug = Serial Wire` (`__HAL_AFIO_REMAP_SWJ_NOJTAG()`) vừa bảo vệ khả năng nạp lại ST-Link, vừa giải phóng `PB3` (`D3`) và `PB4` (`D5`) khỏi chức năng JTAG mặc định.
> 2. `I2C1` được remap sang `PB8/PB9` (`__HAL_AFIO_REMAP_I2C1_ENABLE()`) khớp khe I2C đỏ GROVE và tránh xung đột với `PB6` (`D10 / BTN_4`).
> 3. Bảng tổ hợp 2-bit module đèn đã được kiểm chứng thực tế trên mạch XNUCLEO-F103RB: `(0,0) = Tắt`, `(0,1) = Vàng`, `(1,0) = Xanh`, `(1,1) = Đỏ` (cấu hình trong `Core/Inc/traffic_light.h` — `TL_CODE_*`). Nếu kit khác có thứ tự dây hoặc mức nút khác, chỉnh `TL_CODE_*` / `BTN_ACTIVE_LOW` hoặc bật `HW_TEST_MODE` (`1..4`) trong `Core/Inc/main.h`.

## 3. Cấu trúc thư mục

```text
CO3009_TrafficLight/
├── Core/
│   ├── Inc/
│   │   ├── main.h              # Định nghĩa chân GPIO, HW_TEST_MODE, ngoại vi
│   │   ├── scheduler.h         # Scheduler O(1) Sorted Array + one-shot task
│   │   ├── software_timer.h    # 6 kênh software timer (tick 10 ms)
│   │   ├── button.h            # Driver 5 nút nhấn chống dội + nhấn giữ
│   │   ├── traffic_light.h     # Driver đèn 2-bit + khóa an toàn chống 2 Xanh
│   │   ├── dht20.h             # Driver DHT20 I2C (0x38) CRC-8 + one-shot
│   │   ├── lcd.h               # Driver LCD1602 Dual (PCF8574 + AiP31068 0x3E) + Dirty-Diff
│   │   ├── hw_test.h           # Chế độ kiểm thử phần cứng Bước 3
│   │   ├── global.h            # Trạng thái chung, kiểm tra ràng buộc, Toast
│   │   ├── fsm_automatic.h     # Máy trạng thái chế độ Tự động
│   │   ├── fsm_manual.h        # Máy trạng thái chế độ Bằng tay
│   │   └── fsm_tuning.h        # Máy trạng thái chế độ Chỉnh thời gian
│   ├── Src/                    # Các file .c tương ứng + main.c, MSP (I2C1 recovery), IRQ
│   └── Startup/                # startup_stm32f103rbtx.s
├── Drivers/                    # STM32F1xx HAL Driver & CMSIS (V1.8.7)
├── Tests/
│   ├── mock_hal.h / .c         # Mô phỏng STM32 GPIO & I2C1 trên máy tính
│   └── test_suite.c            # 11 bộ kiểm thử đơn vị, tích hợp & stress 10 phút
├── docs/diagrams/              # 6 sơ đồ kiến trúc và máy trạng thái (PNG HiDPI)
├── CO3009_TrafficLight.ioc     # File cấu hình STM32CubeMX (NUCLEO-F103RB)
├── STM32F103RBTX_FLASH.ld      # Linker script (128 KB Flash / 20 KB RAM)
├── Makefile                    # Biên dịch dòng lệnh ARM GCC & chạy unit test
├── .project / .cproject        # Metadata mở trực tiếp trong STM32CubeIDE
├── .gitignore
└── README.md
```

## 4. Hướng dẫn Build, Nạp chương trình & Kiểm thử

### Cách 1: Dùng STM32CubeIDE & STM32CubeProgrammer (Khuyến nghị khi nạp mạch thực tế)
1. Clone mã nguồn:
   ```bash
   git clone https://github.com/trieunguyenkhac/CO3009_Assignment_HK261.git
   ```
2. Mở **STM32CubeIDE** → `File` → `Import...` → `General` → `Existing Projects into Workspace` → nhấn **Browse...** chọn thư mục dự án (`CO3009_TrafficLight` / thư mục chứa tệp `.project`) → nhấn **Finish**.
3. Kiểm tra cấu hình trong `CO3009_TrafficLight.ioc`: Board `NUCLEO-F103RB`, `SYS → Debug = Serial Wire`.
4. Biên dịch dự án (**Build** — `Ctrl + B`) để tạo tệp thực thi (`.elf` / `.hex` / `.bin`).
5. **Kết nối board qua STM32CubeProgrammer trước khi nạp**: Cắm mạch **XNUCLEO-F103RB** vào máy tính qua cổng ST-Link, mở **STM32CubeProgrammer**, chọn giao diện **ST-LINK** (SWD) và nhấn **Connect** để kết nối với board (nếu mạch không nhận, đổi Mode sang `Under Reset` rồi bấm **Connect**).
6. **Nạp chương trình xuống board**:
   - Nạp trực tiếp trên **STM32CubeProgrammer**: mở tệp vừa biên dịch (`Debug/CO3009_TrafficLight.elf` hoặc `build/CO3009_TrafficLight.hex`) → nhấn **Download / Start Programming**, sau đó nhấn nút **RESET** trên mạch để chạy.
   - Hoặc nếu nạp bằng nút **Run / Debug** trong **STM32CubeIDE**: nhấn **Disconnect** trên STM32CubeProgrammer trước (để giải phóng cổng ST-Link), rồi nhấn **Run** trên STM32CubeIDE.

### Cách 2: Biên dịch bằng Makefile (GNU Arm Embedded Toolchain)
```bash
make clean
make -j4 all
# Sản phẩm tạo ra: build/CO3009_TrafficLight.elf, .hex, .bin
```
Mức chiếm dụng bộ nhớ thực tế (biên dịch bằng `arm-none-eabi-gcc 9.3.1 -Os`):
- **Flash (`text + data`)**: `17,792 bytes` (**13.57%** của 128 KB)
- **RAM (`data + bss`)**: `2,904 bytes` (**14.18%** của 20 KB)

### Chạy bộ kiểm thử tự động trên máy Host
```bash
make test
# Chạy 11 bộ test: Scheduler O(1), Software Timer, Button Debounce,
# Traffic Interlock, DHT20 CRC-8 & One-shot, LCD Dual PCF8574/AiP31068 Dirty-Diff,
# 3 FSMs, cân bằng 2 chiều Tuning, và mô phỏng ổn định liên tục 10 phút (60.000 ticks).
```

## 5. Hướng dẫn vận hành hệ thống

| Nút nhấn | Chế độ Tự động (`AUTO`) | Chế độ Bằng tay (`MANUAL`) | Chế độ Chỉnh thời gian (`TUNING`) |
|---|---|---|---|
| **Nút 1 (`D7`)** | Chuyển sang `MANUAL` (bảo toàn pha) | Chuyển sang `TUNING` (nháy Vàng 2 Hz) | Chuyển mục `RED → GREEN → AMBER → Hủy về AUTO` |
| **Nút 2 (`D8`)** | Đổi trang LCD (Đếm ngược / Cấu hình) | Chuyển bước kế (`R1-G2→R1-A2→G1-R2→A1-R2`) | Tăng thời gian `+1 s` (nhấn giữ tăng nhanh) |
| **Nút 3 (`D9`)** | Yêu cầu đọc DHT20 ngay | Vào Toàn Đỏ (từ pha Xanh) hoặc lùi bước | Giảm thời gian `-1 s` (nhấn giữ giảm nhanh) |
| **Nút 4 (`D10`)** | Khởi động lại chu kỳ Tự động từ đầu | Đổi pha có đệm Vàng an toàn (`T_AMBER`) | **Xác nhận & Lưu** nếu `R = G + A` (giữ 1s: tự cân bằng 2 chiều `R>G+A → G=R−A`; `R<G+A → R=G+A`) |
| **Nút USER (`PC13`)** | Dừng khẩn cấp Toàn Đỏ (`MAN_ALL_RED`) | Bật / Tắt Toàn Đỏ khẩn cấp | Khôi phục thời gian mặc định `5 s / 3 s / 2 s` |
