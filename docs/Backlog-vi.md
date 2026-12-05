# Backlog TqkLibrary.WindowCapture

Mục `[Cao]` xếp đầu. Xử lý xong mục nào thì xoá mục đó trong cùng commit với bản sửa.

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
- **Vì sao**: rò GDI (đã sửa ở `HdcCapture`) nên có test hồi quy bằng cách gọi `HdcCapture.Capture()` N lần rồi so `GetGuiResources(GR_GDIOBJECTS)`.
- **Ngày ghi**: 2026-11-30.
