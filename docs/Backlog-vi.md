# Backlog TqkLibrary.WindowCapture

Mục `[Cao]` xếp đầu. Xử lý xong mục nào thì xoá mục đó trong cùng commit với bản sửa.

### [Cao] `HdcCapture` rò một GDI bitmap mỗi frame

- **Vấn đề**: `Render` và `CaptureImage` gọi `SelectObject(_hdc, hBitmap)` nhưng không chọn lại object cũ (`obj`) trước khi `DeleteObject(hBitmap)`. `DeleteObject` sẽ thất bại với bitmap đang được chọn vào DC. Tới frame sau, bitmap cũ bị đẩy ra khỏi DC mà không còn ai xoá nó. Ngoài ra `GetDIBits` yêu cầu bitmap không được chọn vào DC lúc gọi.
- **Vị trí**: `TqkLibrary.WindowCapture.Native/HdcCapture.cpp:115,131` (`Render`), `TqkLibrary.WindowCapture.Native/HdcCapture.cpp:148,170-175,184` (`CaptureImage`).
- **Vì sao**: capture liên tục thì GDI handle tăng đều, chạm quota 10.000 GDI object của process là mọi thao tác GDI (cả UI của app) đều hỏng. Cần `SelectObject(_hdc, obj)` trước `GetDIBits`/`DeleteObject`.
- **Ngày ghi**: 2026-11-30.

### [Cao] `WinrtGraphicCapture` dùng cùng `ID3D11DeviceContext` từ hai thread mà không khoá

- **Vấn đề**: callback `FrameArrived` (thread của frame pool) gọi `d3dDeviceCtx->CopyResource(_tmpFrame, ...)` ngoài `_mtx_lockFrame`; trong khi đó `CaptureImage` (thread của caller) gọi `Map/Unmap` trên cùng immediate context, cũng ngoài khoá (khoá chỉ bọc lúc lấy con trỏ). Device được tạo không có multithread protection (`D3DClass.cpp:43-44`, không gọi `SetMultithreadProtected`).
- **Vị trí**: `TqkLibrary.WindowCapture.Native/WinrtGraphicCapture.cpp:274` (CopyResource), `TqkLibrary.WindowCapture.Native/WinrtGraphicCapture.cpp:338-384` (CaptureImage), `TqkLibrary.WindowCapture.Native/D3DClass.cpp:43-44`.
- **Vì sao**: immediate context của D3D11 không thread-safe, nên khi đua sẽ crash driver hoặc đọc ra frame rách (đang copy dở). Cần giữ một khoá chung quanh mọi lệnh dùng context, hoặc bật `ID3D11Multithread::SetMultithreadProtected(TRUE)`.
- **Ngày ghi**: 2026-11-30.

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

### [Thấp] Chưa có test tự động

- **Vấn đề**: chỉ có `WpfTest` để thử bằng tay.
- **Vị trí**: `WpfTest/`.
- **Vì sao**: rò GDI ở mục `[Cao]` test được bằng cách gọi `HdcCapture.Capture()` N lần rồi so `GetGuiResources(GR_GDIOBJECTS)`.
- **Ngày ghi**: 2026-11-30.
