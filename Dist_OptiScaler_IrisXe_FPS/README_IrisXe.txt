====================================================================
  OptiScaler IrisXe FPS (Build cá nhân hóa từ OptiScaler v0.9.5)
====================================================================

Tối ưu riêng cho máy:
- CPU: Intel Core i5-12500H (12 nhân / 16 luồng)
- GPU: Intel Iris Xe Graphics (80 EU, hỗ trợ DP4a, không XMX/RTX)
- RAM: 16 GB | Màn hình: 1920x1200 @ 60Hz | Windows 11 LTSC

1. NHỮNG GÌ ĐÃ ĐƯỢC TÙY BIẾN TRONG BẢN BUILD NÀY
--------------------------------------------------------------------
- Đổi tên/metadata DLL thành "OptiScaler IrisXe FPS" (ProductName & Menu).
- Mặc định cứng cho Iris Xe ngay cả khi không có hoặc để `auto` trong INI:
  + Upscaler cho DX11, DX12 và Vulkan: FSR 3.1 (`fsr31`)
  + Tắt đường dẫn DLSS gốc (`DLSSEnabled=false`, vẫn giữ nguyên giả lập
    DLSS input & DXGI/Streamline spoofing để chọn DLSS trong menu game
    rồi chạy bằng FSR 3.1).
  + Giới hạn FPS mặc định: 59 FPS với bộ FrameLimit tối ưu riêng cho
    laptop (giảm ngưỡng busy-wait xuống 0.5ms + `_mm_pause()` để tiết
    kiệm điện TDP CPU và nhường watt cho Iris Xe).
  + Tắt tự kiểm tra update GitHub (`CheckForUpdate=false`).
  + Bật sẵn FPS Overlay gọn nhẹ (`ShowFps=true`, `FpsOverlayType=1`).
  + Bật sẵn Precompiled Shaders (`UsePrecompiledShaders=true`) giảm khựng.
  + Biên dịch tập lệnh AVX2 + Intrinsics tối ưu cho Core i5-12500H.
  + Giảm `LogLevel=4` (chỉ log lỗi) và tự bỏ qua GPU timestamp query
    (`UpscalerTime`) khi đang ẩn menu & dùng FPS Overlay gọn để đỡ
    đồng bộ CPU-GPU.
  + Gắn EcoQoS cho các luồng nền (async logger, version check, late
    plugin loader) để Windows đẩy sang E-Core, giữ P-Core cho game.
  + Giao diện màu xanh Intel Iris Xe.
- Thêm thanh nút **Iris Xe FPS Presets (i5-12500H / 60Hz)** (5 hàng) ngay đầu menu:
  + [Max FPS (FSR 3.1 + 59)]  : FSR 3.1 toàn bộ, tắt RCAS & pass Bias
                                (tiết kiệm băng thông RAM), Cap 59 FPS.
  + [Ultra FPS (2.2x)]         : FSR 3.1 + tỷ lệ điểm ngọt 1920x1200
                                (Q 1.65 / B 1.85 / P 2.20 / UP 2.60),
                                tắt RCAS & pass Bias, Cap 59 FPS.
  + [Balanced (FSR 3.1 + RCAS)]: FSR 3.1 + RCAS 0.50, Cap 59 FPS.
  + [Sharp (XeSS DP4a)]       : XeSS DP4a trên DX12/VK (DX11 giữ FSR 3.1),
                                RCAS 0.35, Cap 59 FPS.
  + [Smooth 30]               : Khóa 30 FPS (chia chẵn 60Hz = 33.3ms)
                                mượt và mát máy cho game quá nặng.
  + [Uncapped FPS]            : Mở khóa FPS (=0) để test benchmark.
  + [Free Sharp (Mip -0.6)]   : Làm nét texture bằng Mipmap Bias -0.6 +
                                Anisotropic 8x (~0 tốn FPS thay cho RCAS).
  + [Save Preset]             : Lưu ngay cấu hình đang chọn vào OptiScaler.ini.
  + [VRAM: Auto / 4GB / 6GB]  : Giới hạn VRAM báo cáo cho game (cần bấm
                                `Save Preset` và khởi động lại game) để
                                tránh tràn RAM 16 GB gây stutter.
  + [Auto-DRS + Target FPS]   : Tự động co giãn Upscale Ratio (1.50x-2.30x)
                                theo frametime thực tế (hỗ trợ game cho
                                phép đổi render resolution động).
  + [Low Latency: Off / On / Ultra] + [Auto XeLL] + [Headroom]:
                                Bộ giảm độ trễ tích hợp sẵn cho DX11, DX12,
                                Vulkan và Frame Generation (tự động nhường
                                nếu game có Reflex/fakenvapi).
  + [Lossless Sync: Off / Auto / Force 2x / Force 3x] + [LSFG 2x Setup]:
                                Đồng bộ tự động với ứng dụng Lossless Scaling
                                (khóa FPS chia chẵn Hz, tắt VSync game, ép
                                Borderless, ẩn FPS Overlay, chừa GPU Headroom).

2. CÁCH CÀI ĐẶT NHANH VÀO GAME (1-CLICK)
--------------------------------------------------------------------
1) Chạy file `Install_IrisXe_OptiScaler.bat`.
2) Chọn `[1] Cài đặt`, kéo-thả thư mục chứa file `.exe` chính của game
   (lưu ý với game Unreal Engine thường nằm ở `<Game>\Binaries\Win64\`)
   hoặc nhấn Enter để mở hộp thoại chọn thư mục.
3) Chọn Proxy DLL (mặc định `dxgi.dll`; nếu game không nhận thì gỡ ra
   và cài lại bằng `winmm.dll` hoặc `version.dll`).
4) Chọn Preset mong muốn (`MaxFPS`, `UltraFPS`, `Balanced`, hoặc `Sharp`).
5) Vào game -> Vào Settings đồ họa của game -> Bật **DLSS / FSR / XeSS**
   (chế độ Performance hoặc Balanced cho 1920x1200 trên Iris Xe) ->
   Vào gameplay rồi nhấn phím **Insert** để mở menu OptiScaler.

Gỡ cài đặt sạch sẽ:
- Chạy lại `Install_IrisXe_OptiScaler.bat` -> chọn `[2] Gỡ cài đặt` ->
  trỏ vào thư mục game. Script sẽ xóa toàn bộ file đã chép và khôi phục
  file gốc (nếu có) dựa trên `.optiscaler_irisxe_manifest.json`.

3. PHÍM TẮT TRONG GAME
--------------------------------------------------------------------
- Insert   : Mở / Đóng menu OptiScaler IrisXe FPS
- PageUp   : Bật / Tắt bộ đếm FPS
- PageDown : Đổi kiểu hiển thị bộ đếm FPS (Chỉ FPS / Chi tiết / Đồ thị)
- End      : Bật / Tắt Frame Generation (nếu bật FG trong game hỗ trợ)

4. GIẢM ĐỘ TRỄ (BUILT-IN IRIS XE LOW LATENCY + XELL / FAKENVAPI)
--------------------------------------------------------------------
- Bản build đã tích hợp sẵn bộ giảm độ trễ **Iris Xe Low Latency**
  hoạt động trực tiếp trên DX11, DX12, Vulkan và cả Frame Generation
  (không cần cài thêm file ngoài):
  + `Low Latency: On (Queue 1)` (mặc định):
    - DX11: Ép `MaximumFrameLatency = 1` (kể cả Waitable Swapchain).
    - DX12: Tự động dùng `libxell.dll` (Intel XeLL) nếu thiết bị/driver
      hỗ trợ (khi bật `Auto XeLL`), hoặc dùng DX12 Fence khóa hàng đợi
      GPU tối đa 1 frame.
  + `Low Latency: Ultra (JIT)`:
    - Kết hợp Queue 1 với bộ định thời **Adaptive JIT Anti-Lag** (ngủ
      thông minh trước khi game đọc chuột/phím để xả sạch hàng đợi GPU
      khi Iris Xe chạy 100% tải hoặc đang bật Frame Generation).
    - Có thanh trượt `Headroom` (mặc định `1.2 ms`) để cân bằng giữa
      độ trễ thấp nhất và giữ FPS ổn định.
- Nếu game có NVIDIA Reflex và bạn muốn chuyển lệnh Reflex sang XeLL
  hoặc LatencyFlex qua `fakenvapi`:
  1) Tải `fakenvapi` (`nvapi64.dll` hoặc `fakenvapi.dll`, tùy chọn
     `fakenvapi.ini`) và chép vào thư mục `Dist_OptiScaler_IrisXe_FPS\`.
  2) Chạy lại `Install_IrisXe_OptiScaler.bat` để cài lại (`OverrideNvapiDll=auto`
     đã tự bật cho Intel GPU; bộ giảm độ trễ tích hợp sẽ tự động nhường
     khi Reflex/fakenvapi đang kiểm soát).
  3) Vào game bấm **Insert** -> mục **Framerate / fakenvapi** để kiểm
     tra trạng thái (`Current method`).

5. ĐỒNG BỘ VỚI LOSSLESS SCALING (LSFG / LS1 / FSR)
--------------------------------------------------------------------
- Khi dùng **Lossless Scaling** bên ngoài (nhấn `Ctrl+Alt+S`), chế độ
  `Lossless Sync: Auto` (bật mặc định) sẽ tự phát hiện cửa sổ Lossless
  Scaling và tự động:
  + Khóa FPS gốc của game về ước chẵn tần số quét (`30 FPS` cho 2x @ 60Hz,
    `20 FPS` cho 3x @ 60Hz) rồi tự trả về `59 FPS` ngay khi bạn tắt LS.
  + Tắt VSync trong game (tránh double-VSync gây khựng & tăng độ trễ).
  + Chặn Exclusive Fullscreen / ép Borderless Windowed để WGC capture mượt.
  + Tự ẩn bộ đếm FPS của OptiScaler trong lúc LS chạy để LSFG không nội
    suy làm nhòe chữ overlay.
  + Tự dành riêng phần GPU Headroom (`LS Headroom`, mặc định `2.5 ms`)
    trong Low Latency Ultra JIT & Auto-DRS để `LosslessScaling.exe`
    không bị thiếu GPU trên Iris Xe.
- Có nút **[LSFG 2x Setup]** bấm 1 lần trong menu để cấu hình tối ưu ngay
  (Auto LS 2x, Ultra JIT, tắt FG nội bộ tránh double-FG, bật Auto-DRS,
  tắt RCAS & Bias để tiết kiệm băng thông RAM cho LS).
- Thiết lập khuyến nghị trong app **Lossless Scaling** cho Iris Xe 60Hz:
  + Frame Generation: **LSFG 2.x/3.x**, Multiplier **2x**, **Performance Mode: ON**.
  + Capture API: **WGC** (Windows Graphics Capture).
  + Sync Mode: **Off (Allow Tearing)** hoặc **Default**, **Max Frame Latency: 1**.
  + Scale: nếu đã bật FSR 3.1/XeSS trong OptiScaler thì để Scaling Mode = **Off**
    (chỉ dùng LSFG) để đạt FPS cao và hình nét nhất.

6. MẸO TỐI ƯU THÊM CHO INTEL IRIS XE (16GB RAM SHARED VRAM)
--------------------------------------------------------------------
- Trong Settings game, ưu tiên Texture ở mức Medium/Low nếu game báo
  thiếu VRAM vì Iris Xe dùng chung RAM hệ thống 16GB.
- Nếu game có tùy chọn Upscaler = Quality nhưng FPS dưới 40, chuyển
  trong game sang **Balanced** hoặc **Performance** để đạt 50-60 FPS ổn định.
- Với game dùng Vulkan hoặc DX11 có hiện tượng tối/lỗi với FSR 3.1,
  bấm mở menu (Insert) -> chọn thử preset `Balanced` hoặc đổi backend
  sang `fsr22` / `xess` ngay trong menu rồi bấm `Save Preset`.
- Lưu ý: Không dùng mod inject DLL này cho game có Anti-Cheat online
  nghiêm ngặt (Valorant, Fortnite, Apex, v.v.).

7. GIẤY PHÉP & NGUỒN GỐC (GPL-3.0)
--------------------------------------------------------------------
- Đây là bản fork đã chỉnh sửa (unofficial) từ dự án gốc OptiScaler
  (https://github.com/optiscaler/OptiScaler) của cdozdil & contributors.
- Phát hành theo giấy phép GNU General Public License v3.0 (xem toàn văn
  trong file `LICENSE`), không kèm bảo hành (WITHOUT ANY WARRANTY).
- Mã nguồn đầy đủ được công khai tại:
  https://github.com/Quang170107/OptiScaler-IrisXe
- Các thư viện SDK đi kèm (`Intel XeSS/XeLL`, `AMD FidelityFX SDK v2`,
  `Microsoft DirectX Agility SDK`) tuân theo giấy phép riêng trong thư mục
  `Licenses\`.
