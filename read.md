# ---
Đây là bo mạch phát triển ESP32-S3 tích hợp màn hình tròn 1.28 inch (loại all-in-one nhỏ gọn, cổng nạp USB-C). Thông số chính của nó gồm:

Chip xử lý: ESP32-S3 (nhân kép 32-bit LX7 240MHz, có sẵn Wi-Fi 2.4GHz và Bluetooth 5.0 BLE).

Bộ nhớ: Bản N16R8 có 16MB Flash và 8MB Octal PSRAM (dư sức gánh đồ họa mượt và xử lý AI/âm thanh nhẹ); bản N16R16 sẽ có 16MB PSRAM.

Màn hình: Tấm nền IPS tròn 1.28 inch, độ phân giải 240x240, 65K màu, dùng IC điều khiển GC9A01 (giao tiếp SPI hoặc I80).

Cảm ứng: Tùy phân loại bạn chọn sẽ có cảm ứng điện dung (CST816) hoặc không cảm ứng (No Touch).

Bo mở rộng đi kèm: Cắm qua cáp FPC để đưa ra các cổng JST (UART/I2C/GPIO), giúp nối thêm cảm biến, loa, mic hoặc động cơ mà không cần hàn nhiều.

# --
2. Làm được những project gì?
Nhờ dáng tròn đẹp, có Wi-Fi/BLE và PSRAM lớn, con này rất hợp với các dự án hiển thị đồ họa hoặc tương tác nhỏ gọn:

Mắt robot / Thú cưng AI để bàn (Desktop Companion): Làm mặt hoặc mắt biểu cảm nháy mắt, đổi cảm xúc cho robot mini hoặc trợ lý AI (kiểu Xiaozhi AI). Có 8MB PSRAM nên chạy LVGL hoặc double-buffer cho khung hình 240x240 rất mượt, nối thêm mic/loa qua cổng mở rộng là thành một con bot tương tác giọng nói.

Bảng điều khiển Smart Home mini: Nếu bản của bạn có cảm ứng CST816, có thể nạp ESPHome kết nối Home Assistant để bật/tắt đèn, quạt, xem nhiệt độ phòng ngay trên bàn làm việc.

Màn hình phụ theo dõi PC (System Monitor) / Đồng hồ đo thông số: Hiển thị % CPU, RAM, nhiệt độ GPU qua USB Serial hoặc Wi-Fi; hoặc gắn lên xe mô hình/robot để làm đồng hồ báo pin, tốc độ, góc nghiêng.

Đồng hồ thông minh / Đồng hồ Pomodoro: Làm đồng hồ để bàn hiển thị giờ analog/digital, thời tiết lấy từ API, lịch hoặc bộ đếm giờ tập trung.

Núm điều khiển / Macro Pad không dây (BLE HID): Dùng màn hình cảm ứng (hoặc gắn thêm rotary encoder) để chỉnh âm lượng, chuyển nhạc, kích hoạt phím tắt cho máy tính qua Bluetooth.

# ---
Mặt sau của bo này tích hợp sẵn cụm xử lý trung tâm, mạch nguồn pin và các cổng mở rộng để bạn gắn thêm ngoại vi mà không cần thêm bo mạch ngoài:

Chip trung tâm & Bộ nhớ: Chip ESP32-S3 kèm chip nhớ Winbond (dòng ghi N16/32 R8/16, tức 16MB/32MB Flash và 8MB/16MB PSRAM), xử lý toàn bộ Wi-Fi, Bluetooth và đồ họa màn hình.

Ăng-ten kép (góc trên bên trái): Có sẵn ăng-ten gốm màu đỏ (C3) bắt Wi-Fi/BLE trực tiếp, kèm thêm đầu cắm IPEX/U.FL bên cạnh nếu bạn muốn gắn ăng-ten ngoài cho sóng khỏe hơn khi nhét mạch vào vỏ kín.

Cổng USER IO (cáp bẹ trắng trên cùng): Đưa các chân giao tiếp (GPIO, I2C, UART, nguồn 3.3V/GND) ra bo chia cổng JST đi kèm, giúp cắm thêm cảm biến, nút xoay hoặc module ngoài mà không phải hàn trực tiếp lên mạch chính.

3 nút nhấn bên hông trái: Dùng làm nút điều hướng menu hoặc gán chức năng tùy ý trong code; nút dưới cùng gần chữ ON thường kiêm nút nguồn/đánh thức mạch khi chạy pin.

Hệ thống nguồn & Sạc pin (cạnh dưới):

Cổng USB-C: Nạp code, debug Serial và cấp nguồn 5V.

Chân hàn B+ / -: Hàn trực tiếp pin Lithium 3.7V (mạch có sẵn IC sạc qua cổng Type-C, biến con này thành thiết bị cầm tay hoặc đồng hồ đeo tay không dây).

Chân hàn VIN / GND: Cấp nguồn ngoài 5V trực tiếp nếu không dùng cổng USB-C.

Các chân chờ linh kiện chưa hàn (để độ chế thêm): Trên mạch in sẵn chân chờ nhưng nhà sản xuất chưa hàn linh kiện gồm chip đồng hồ thời gian thực (PCF85063 + chân pin nuôi RTC), cảm biến gia tốc/con quay hồi chuyển 6 trục (IMU), mạch khuếch đại loa (SPK+ / SPK-), micro I2S (MIC), LED RGB (2812) và 2 điểm test RST / IO0.   
1395fd7b33deb380eacf.jpg

Với mặt sau này, ngoài việc cắm USB-C chạy màn hình hiển thị thông thường, bạn có thể hàn thêm một viên pin LiPo 3.7V vào cực B+/- để làm đồng hồ/máy theo dõi bỏ túi dùng 3 nút bấm bên hông để chuyển màn hình, hoặc cắm cáp vào cổng USER IO để nối thêm cảm biến, động cơ servo hay mạch loa/mic rời làm bot mini.

Bạn định cấp nguồn qua cổng Type-C để bàn hay hàn pin rời dùng di động, và có cần mình viết mẫu code đọc 3 nút bấm bên hông này trên PlatformIO luôn không?

# --
1. Cắm mỗi cáp USB-C (Chạy ngay, không cần hàn thêm)Màn hình giám sát PC / Server / AI Agent: Chạy một service nhỏ (Python, Go hoặc Rust) trên máy tính đẩy dữ liệu qua USB Serial hoặc WebSocket. Màn hình hiển thị % CPU/RAM, trạng thái container, tiến độ chạy model hay trạng thái các agent đang làm việc; dùng 3 nút bên hông để chuyển trang hiển thị.   Mặt biểu cảm cho trợ lý để bàn (Desktop Companion): Dùng LVGL vẽ đôi mắt hoặc khuôn mặt chuyển động mượt (nháy mắt, liếc mắt, đổi cảm xúc vui/ngủ/đang suy nghĩ) rồi đồng bộ trực tiếp với trợ lý ảo trên máy tính qua USB-C hoặc Wi-Fi.Bộ điều khiển phím tắt / Macro Pad (USB hoặc BLE HID): Tận dụng khả năng giả lập bàn phím và phím media của ESP32-S3 kết hợp 3 nút cứng (bấm đơn, đúp, nhấn giữ) để chỉnh âm lượng, tắt mic, chuyển nhạc hoặc kích hoạt script trên Windows, còn màn hình tròn hiển thị icon của từng chế độ.   Đồng hồ để bàn / Bảng thông tin IoT: Kéo giờ qua Wi-Fi (NTP), hiển thị thời tiết, lịch làm việc, giá coin/tỷ giá hoặc bật tắt thiết bị Smart Home qua MQTT/Home Assistant.2. Gắn thêm linh kiện qua cổng USER IOBot AI nói chuyện mini (kiểu Xiaozhi AI): Do mạch chưa hàn sẵn chip âm thanh, bạn nối thêm mạch loa (như MAX98357 hoặc PAM8403) và mic rời qua cổng USER IO, kết nối Wi-Fi tới server AI để nói chuyện trực tiếp trong khi màn hình tròn đóng vai trò khuôn mặt biểu cảm.Màn hình HUD / Mắt cho Robot: Nối UART hoặc I2C từ cổng USER IO sang bo xử lý chính (STM32, Raspberry Pi, Orange Pi...) để vừa làm mặt cho robot, vừa bấm nút xem nhanh điện áp pin, địa chỉ IP Wi-Fi, tốc độ motor hay chế độ hoạt động mà không cần mở laptop debug.Trạm cảm biến tương tác để bàn: Gắn thêm cảm biến nhiệt độ/độ ẩm (SHT3x) hoặc cảm biến đo khoảng cách (ToF) qua I2C trên USER IO để đo môi trường phòng, hoặc tự bật sáng màn hình và đổi biểu cảm mỗi khi bạn đưa tay lại gần.3. Hàn thêm pin LiPo 3.7V vào chân B+ / - (Chạy không dây)Đồng hồ thông minh / Đồng hồ Pomodoro bỏ túi: Thiết kế in 3D một vỏ tròn mỏng kẹp pin LiPo 3.7V phía sau, dùng 3 nút cứng để chuyển mặt đồng hồ, bật bộ đếm tập trung Pomodoro hoặc chơi các mini-game đơn giản.Remote điều khiển từ xa (ESP-NOW): Dùng giao thức ESP-NOW độ trễ thấp giữa các mạch ESP32, dùng 3 nút bên hông (hoặc nối thêm joystick mini qua USER IO) để điều khiển xe/robot từ xa và nhận ngược thông số pin, trạng thái về hiển thị ngay trên màn hình tròn.