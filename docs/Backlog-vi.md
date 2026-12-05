# Backlog TqkLibrary.WindowCapture

Mục `[Cao]` xếp đầu. Xử lý xong mục nào thì xoá mục đó trong cùng commit với bản sửa.

### [Vừa] `DesktopDuplicationCapture` không thử lại sau khi `DXGI_ERROR_ACCESS_LOST` tạo lại thất bại

- **Vấn đề**: `AcquireFrame` gọi `InitDuplication()` khi mất quyền (đổi chế độ màn hình, UAC/secure desktop). Nếu lần tạo lại đó thất bại (thường gặp ngay lúc secure desktop đang hiện), `_duplication` thành null; `Render`/`CaptureImage` trả `FALSE` ngay vì `!_duplication` và không bao giờ thử lại, capture chết hẳn đến khi người dùng gọi lại `InitMonitor`. Ngoài ra `_width`/`_height`/`m_hmonitor` được ghi/đọc ngoài `_mtx` (`InitMonitorCapture`, `GetSize`).
- **Vị trí**: `TqkLibrary.WindowCapture.Native/DesktopDuplicationCapture.cpp:120-126`, `:206`, `:237`, `:43-45`, `:192-200`.
- **Vì sao**: capture màn hình dừng im lặng sau khi khoá máy/UAC. Cần quyết cách thử lại (mỗi lần gọi hay có giãn cách) nên chưa sửa.
- **Ngày ghi**: 2026-12-06.

### [Vừa] `WinrtGraphicCapture::OnFrameArrived` có khe use-after-free giữa callback đang bay và `Close`/destructor

- **Vấn đề**: `_activeCallbacks++` chạy sau khi WinRT đã dispatch callback và nằm ngoài `_mtx_lockInstance`; `revoke()` không chờ handler đang bay. Callback vào trước `++` mà `Close` thấy đếm 0 rồi destructor giải phóng object thì handler chạy trên object đã free.
- **Vị trí**: `WinrtGraphicCapture.cpp` `OnFrameArrived` (~184), `Close` (~407-418).
- **Vì sao**: khe rất hẹp nhưng có từ trước; gây UAF/crash ngẫu nhiên khi Dispose.
- **Hướng sửa**: handler giữ `weak_ref`/`shared_ptr` (`get_weak`/`get_strong`) sống lâu hơn object thay vì dùng biến đếm trong object.
- **Ngày ghi**: 2026-12-06 (nguồn: review đợt 4).

### [Vừa] `OnCaptureItemClosed` không được tính vào biến đếm callback, `Dispose` đồng thời lúc cửa sổ đóng gây UAF

- **Vấn đề**: handler `Closed` không nằm trong `_activeCallbacks`; `Dispose` chạy đồng thời lúc cửa sổ đóng thì handler khoá mutex đã bị huỷ.
- **Vị trí**: `WinrtGraphicCapture.cpp` `OnCaptureItemClosed` (~387-396); commit `ecf3d19` làm khe rộng hơn.
- **Vì sao**: UAF khi đóng cửa sổ đang capture trùng lúc Dispose.
- **Hướng sửa**: dùng cùng cơ chế `weak_ref` như mục trên, hoặc tính handler `Closed` vào biến đếm.
- **Ngày ghi**: 2026-12-06 (nguồn: review đợt 4).

### [Thấp] Hàm `IsValidWindow` cũ có logic ngược và kiểm sai loại style

- **Vấn đề**: `!((style & WS_DISABLED) != WS_DISABLED)` trả `FALSE` cho cửa sổ KHÔNG bị disable; `WS_EX_TOOLWINDOW`/`WS_EX_APPWINDOW` được kiểm trên `GWL_STYLE` thay vì `GWL_EXSTYLE`. Hiện hàm này không được dùng (`BaseCapture::IsValidWindow` gọi `IsValidWindowGemini`).
- **Vị trí**: `TqkLibrary.WindowCapture.Native/BaseCapture.cpp:5-45`.
- **Vì sao**: code chết nhưng sai; ai đó đổi về dùng lại là lọc nhầm hết cửa sổ. Nên xoá đi.
- **Ngày ghi**: 2026-11-30.

### [Thấp] `IsShowCursor`/`IsShowBorder` chặn thread bằng `Task.Factory.StartNew(...).Wait()`

- **Vấn đề**: mỗi lần get/set đều tạo một thread `LongRunning` rồi chờ đồng bộ, và giá trị trả về `bool` của native bị bỏ qua (set thất bại không có báo lỗi).
- **Vị trí**: `TqkLibrary.WindowCapture/Captures/WinrtGraphicCapture.cs:120-153`.
- **Vì sao**: tốn một thread cho mỗi lần gọi, và lỗi bị nuốt. Nếu mục đích là chạy trên thread MTA thì nên ghi rõ lý do và kiểm kết quả trả về.
- **Ngày ghi**: 2026-11-30.

### [Thấp] `Close()` có thể treo vĩnh viễn nếu `Closed` được raise đồng bộ trên thread `FrameArrived`

- **Vấn đề**: nếu `Closed` raise đồng bộ trên thread `FrameArrived` khi đang giữ `_mtx_lockInstance`, `Close()` chờ `_activeCallbacks==0` chính nó, treo vĩnh viễn (giờ không còn timeout 100ms).
- **Vị trí**: `WinrtGraphicCapture.cpp` `Close` (~407-418).
- **Vì sao**: tài liệu nói trường hợp này không xảy ra; chỉ là phòng thủ.
- **Hướng sửa**: thêm kiểm thread id hoặc assert.
- **Ngày ghi**: 2026-12-06 (nguồn: review đợt 4).

### [Thấp] Chưa có test tự động

- **Vấn đề**: chỉ có `WpfTest` để thử bằng tay.
- **Vị trí**: `WpfTest/`.
- **Vì sao**: rò GDI (đã sửa ở `HdcCapture`) nên có test hồi quy bằng cách gọi `HdcCapture.Capture()` N lần rồi so `GetGuiResources(GR_GDIOBJECTS)`.
- **Ngày ghi**: 2026-11-30.
