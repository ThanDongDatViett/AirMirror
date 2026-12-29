# AirMirror

Chiếu màn hình iPhone lên máy tính Windows qua Wi-Fi, không cần cài gì trên iPhone.

- Hai chế độ: **Nhanh** (trễ thấp nhất) và **Mượt** (hình đều hơn, tiếng khớp hình)
- Chọn độ phân giải 720p, 1080p, 1440p và 30 hoặc 60 FPS (iPhone có thể gửi thấp hơn mức bạn chọn)
- Chụp ảnh (F8), quay video có tiếng (F9), toàn màn hình (F11)

## Cài đặt

**Cần có:** Windows 10 (từ bản 1809) hoặc Windows 11, loại 64-bit. iPhone và máy tính dùng chung mạng Wi-Fi hoặc router.

1. Vào trang [Releases](https://github.com/ThanDongDatViett/AirMirror/releases) và tải file `AirMirror-Setup-...exe`.
2. Chạy file vừa tải. Nếu Windows hiện cảnh báo màu xanh, bấm **More info** rồi **Run anyway**. Cảnh báo xuất hiện vì app chưa có chữ ký số.
3. Đồng ý khi Windows hỏi quyền quản trị, rồi làm theo hướng dẫn.
4. Mở **Cài đặt Windows → Mạng và Internet**, chọn mạng đang dùng và đặt là **Mạng riêng tư (Private)**. Xem [hướng dẫn có hình](docs/Huong-dan-dat-mang-Private.pdf).

## Sử dụng

1. Mở AirMirror trên máy tính.
2. Trên iPhone, mở Trung tâm điều khiển và bấm **Phản chiếu màn hình** (Screen Mirroring).
3. Chọn tên máy tính, mặc định là **AirMirror**. Bạn đổi tên được trong **Cài đặt**.

Ảnh và video được lưu trong thư mục `Videos\AirMirror`.

## Khi gặp lỗi

| Hiện tượng | Cách xử lý |
|---|---|
| iPhone không thấy máy tính | Kiểm tra hai máy dùng chung mạng và mạng trên máy tính là **Riêng tư**. Tắt VPN trên cả hai máy. Wi-Fi công cộng hoặc Wi-Fi khách thường chặn các máy thấy nhau |
| Hình giật hoặc trễ | Dùng Wi-Fi 5 GHz, nối máy tính bằng dây mạng nếu được, hoặc giảm xuống 720p hay 30 FPS |
| Một số app xem phim chỉ hiện màn hình đen | App đó chặn phản chiếu nội dung có bản quyền, AirMirror không thay đổi được |

## Tự build từ mã nguồn

Nhánh `main` chứa giao diện (C#, WPF) và bộ cài. Nhánh `uxplay-core` chứa phần lõi, là [UxPlay](https://github.com/FDH2/UxPlay) đã chỉnh sửa.

1. Tải hai nhánh:
   ```
   git clone https://github.com/ThanDongDatViett/AirMirror.git airmirror
   cd airmirror
   git clone -b uxplay-core https://github.com/ThanDongDatViett/AirMirror.git uxplay-src
   ```
2. Cài [MSYS2](https://www.msys2.org) vào thư mục `msys64` trong `airmirror`, rồi cài các gói UCRT64 (`mingw-w64-ucrt-x86_64-...`): `gcc cmake ninja pkgconf openssl libplist gstreamer gst-plugins-base gst-plugins-good gst-plugins-bad gst-libav python`.
3. Build phần lõi trong Git Bash: `bash build-core.sh`
4. Build giao diện (cần .NET 8 SDK): `dotnet build app/AirMirror -c Release`
5. Tạo bộ cài (cần Inno Setup 6): `packaging\build.ps1`

Các bài thử không cần iPhone nằm trong `app/tools`.

## Giấy phép

AirMirror theo giấy phép [GPL phiên bản 3](LICENSE), giống UxPlay. AirPlay, iPhone và Apple là nhãn hiệu của Apple Inc. AirMirror không phải sản phẩm của Apple.
