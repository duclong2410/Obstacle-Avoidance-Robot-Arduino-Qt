#include <AFMotor_R4.h> //động cơ
#include <NewPing.h> //ulltrasonic
#include <Servo.h> 
#include <EEPROM.h> //bộ nhớ

//PWM từ 0 đến 255, khoảng cách tính bằng cm.
const byte PWM_TRAI = 60;
const byte PWM_PHAI = 106;
const byte PWM_RE_TRAI = 95;
const byte PWM_RE_PHAI = 95;
const int KHOANG_CACH_AN_TOAN = 30;
const byte GOC_GIUA = 90;
const byte GOC_TRAI = 170;
const byte GOC_PHAI = 10;

// Các thời gian bên dưới tính bằng mili giây.
const unsigned long CHO_SAU_KHI_BAT_PIN = 5000;
const unsigned long THOI_GIAN_LUI = 800;
const unsigned long THOI_GIAN_RE = 400;
const unsigned long MAT_LENH_MS = 250;

NewPing sonar(A0, 2, 400); // TRIG A0, ECHO D2, đo tối đa 400 cm.
Servo servo; //khai báo servo
AF_DCMotor* banhXe; //con trỏ bánh xe
int tocDoDangDat[4] = {0, 0, 0, 0}; //mảng tốc độ 4 bánh
const byte CHAN_SERVO = 10; //chân D10 arduino

enum CheDo { DANG_DUNG = 'X', MANUAL = 'M', AUTO_BANG_PIN = 'B' };
CheDo cheDo = DANG_DUNG; //giá trị ban đầu là dừng
char phimDangGiu = 'S';
char huongDangChay = 'S';
unsigned long lucNhanLenh;
unsigned long lucDungBanh;
unsigned long lucBatDauTien;
byte soLanReLienTiep = 0; //đếm số lần rẽ

// EEPROM nhớ yêu cầu Auto khi rút USB. Mã này chỉ dùng một lần.
const int DIA_CHI_AUTO_PIN = 16; //lưu địa chỉ eeprom 
const uint16_t VE_AUTO_PIN = 0xA71C; //kiểu số nguyên không dấu, 16 bit
// khai báo hàm
void docLenhTuMayTinh(); 
void laiBangPhimMuiTen();
void tuChayNeVatCan();
void kiemTraAutoDaLuu();

void setup() { // hàm setup được gọi 1 lần khi ctrinh chạy
  // Giữ các đầu ra motor tắt trước khi khởi tạo shield.
  digitalWrite(7, HIGH); //vô hiệu hoá đầu ra
  pinMode(7, OUTPUT); //chân D7 output
  const byte chanPWM[] = {11, 3, 6, 5}; //D11 D3 D6 D5
  for (byte chan : chanPWM) {
    digitalWrite(chan, LOW);
    pinMode(chan, OUTPUT);
  }
  static AF_DCMotor bonBanh[] = { //tạo 4 đối tượng động cơ
    AF_DCMotor(1), AF_DCMotor(2), AF_DCMotor(3), AF_DCMotor(4)
  };
  banhXe = bonBanh; // con trỏ banhxe trỏ tới mảng bonbanh
  Serial.begin(115200); //điều khiển bằng qt với tốc độ truyền 115200

  kiemTraAutoDaLuu(); //gọi hàm kiểm tra auto trong eeprom
}

void loop() { // được gọi liên tục
  docLenhTuMayTinh();

  if (cheDo == MANUAL) {
    laiBangPhimMuiTen();
  } else if (cheDo == AUTO_BANG_PIN) {
    tuChayNeVatCan();
  }
}

// Tốc độ dương chạy tiến, số âm chạy lùi, số 0 dừng.
void chayMotBanh(byte soBanh, int tocDo) {
  byte viTri = soBanh - 1; // Bánh đánh số 1–4, mảng bắt đầu ở 0.
  if (tocDoDangDat[viTri] == tocDo) return; //tốc độ mới = tốc độ đã lưu thoát hàm

  banhXe[viTri].setSpeed(0); //đặt tốc độ = 0
  if (tocDo > 0) { //tocdo duong tiến
    banhXe[viTri].run(FORWARD);
    banhXe[viTri].setSpeed(tocDo);
  } else if (tocDo < 0) { //tocdo âm lùi
    banhXe[viTri].run(BACKWARD);
    banhXe[viTri].setSpeed(-tocDo);
  } else { //tocdo = 0 dừng điều khiển
    banhXe[viTri].run(RELEASE);
  }
  tocDoDangDat[viTri] = tocDo; //cập nhật trạng thái
}

void chayHaiBen(int trai, int phai) { //khai báo hàm, chon toc do
  chayMotBanh(1, trai); // 1 2 la trai
  chayMotBanh(2, trai);
  chayMotBanh(3, phai); // 3 4 la phai
  chayMotBanh(4, phai);
}

void dungBanhXe() { //hàm dừng xe
  chayHaiBen(0, 0);
}

void doiCheDo(CheDo cheDoMoi) { //đổi giữa 3 chế độ
  dungBanhXe(); //dừng xe trước khi đổi chế độ
  if (servo.attached()) servo.detach(); //servo gắn chân điều khiển thì ngừng đk

  cheDo = cheDoMoi; //cập nhật chế độ mới
  phimDangGiu = 'S';
  huongDangChay = 'S';
  lucDungBanh = millis(); //đặt lại đồng hồ thời gian
  lucNhanLenh = lucDungBanh;
  soLanReLienTiep = 0; //đặt lại số lần rẽ khi đổi chedo
  if (cheDo == DANG_DUNG) Serial.println(F("IDLE")); //robot dừng, ardu gửi IDLE cho QT
}

// Qt gửi từng ký tự. Đọc một nhóm trước để STOP luôn được ưu tiên.
void docLenhTuMayTinh() {
  bool canDung = false; //có nhận lệnh dừng không
  bool nhaPhim = false; //có nhận lệnh nhả phím k
  bool chonManual = false;
  bool luuAuto = false;
  char phimMoi = 'S'; //phimoi ghi hướng mới nhất

  for (byte dem = 0; dem < 32 && Serial.available(); dem++) {
    char lenh = Serial.read(); //đọc ký tự
    switch (lenh) {
      case '?': //QT gửi ? để xác nhân robot
        Serial.println(F("ROBOT_DUAL_V3"));
        if (cheDo == AUTO_BANG_PIN) canDung = true; //nếu auto thì dừng
        break;
      case 'X': canDung = true; break; //robot dung
      case 'M': chonManual = true; break; //vao che do manual
      case 'B': luuAuto = true; break; //luu auto cho lan khoi dong sau
      case 'S': nhaPhim = true; break; //nha phim
      case 'U': case 'D': case 'L': case 'R':
        phimMoi = lenh;
        break;
    }
  }
// ưu tiên lệnh dừng
  if (canDung) {
    doiCheDo(DANG_DUNG);
    EEPROM.put(DIA_CHI_AUTO_PIN, uint16_t(0)); //ghi số 0 vào vị trí mã lưu Auto, xoá yêu cầu auto
    return;
  }
  if (chonManual && cheDo != MANUAL) { //chuyển sang manual
    EEPROM.put(DIA_CHI_AUTO_PIN, uint16_t(0)); //xoá yêu cầu auto
    doiCheDo(MANUAL);
    return;
  }
  if (luuAuto && cheDo == DANG_DUNG) { //chuẩn bị auto
    EEPROM.put(DIA_CHI_AUTO_PIN, VE_AUTO_PIN); //lưu mã 0xA71C vào EEPROM để arduino biết đã chuyển cđ auto
    Serial.println(F("PIN_READY")); //gửi ready về qt
    return;
  }

  if (cheDo != MANUAL) return; //không phải manual thì thoát
  if (nhaPhim) { //nếu nhả phím true thì stop
    phimDangGiu = 'S';
  } else if (phimMoi != 'S') {
    phimDangGiu = phimMoi; //cập nhật lệnh điều khiển
    lucNhanLenh = millis(); //lưu lại thời điểm nhận lệnh điều hướng
  } else if (millis() - lucNhanLenh >= MAT_LENH_MS) { //tự ngừng khi mất lệnh quá 250ms, quá 250ms từ lúc nhận lệnh điều hướng gần nhất
    phimDangGiu = 'S'; //ngừng di chuyển
  }
}

void laiBangPhimMuiTen() { //khai báo hàm
  unsigned long bayGio = millis(); //trả về thời gian từ khi arduno chạy
  if (phimDangGiu != huongDangChay) { //kiểm tra có đổi hướng không
    dungBanhXe();
    if (huongDangChay != 'S') lucDungBanh = bayGio; //ghi thời điểm vào lucdungbanh, chờ trước khi đổi hướng
    huongDangChay = 'S';

    // Dừng bánh một lúc trước khi đổi hướng.
    if (phimDangGiu == 'S' || bayGio - lucDungBanh < 75) return; //Nếu đã nhả phím hoặc chưa chờ đủ 75 ms thì chưa thực hiện hướng mới.
    huongDangChay = phimDangGiu; //bắt đầu hướng di chuyển mới
    lucBatDauTien = bayGio; //ghi nhớ thời điểm bắt đầu hướng mới
  }

  switch (huongDangChay) { //lựa chọn hướng di chuyển
    case 'U': // Tiến: bánh M2 đề-pa trước.
      chayMotBanh(2, PWM_TRAI);
      if (bayGio - lucBatDauTien >= 50) { //sau 50ms
        chayMotBanh(1, PWM_TRAI);
        chayMotBanh(4, PWM_PHAI);
      }
      if (bayGio - lucBatDauTien >= 100) chayMotBanh(3, PWM_PHAI); //sau 100ms
      break;
    case 'D': chayHaiBen(-PWM_TRAI, -PWM_PHAI); break;
    case 'L': chayHaiBen(-PWM_RE_TRAI, PWM_RE_TRAI); break;
    case 'R': chayHaiBen(PWM_RE_PHAI, -PWM_RE_PHAI); break;
  }
}

// Trong lúc chờ, vẫn đọc Serial để nhận STOP. auto lùi 800ms, sau 300ms bấm stop
bool choTrongAuto(unsigned long thoiGian) { //trả về true false
  unsigned long batDau = millis(); //ghi nhớ thời điểm bắt đầu
  while (true) {
    docLenhTuMayTinh();
    if (cheDo != AUTO_BANG_PIN) return false; //nếu không phải auto
    if (millis() - batDau >= thoiGian) return true; //đủ tgian và vẫn auto thì trả về true
    delay(1);
  }
}

void kiemTraAutoDaLuu() { //kiểm tra xem trước khi mất nguồn, người dùng có lưu auto k
  uint16_t maDaLuu;
  EEPROM.get(DIA_CHI_AUTO_PIN, maDaLuu); //đọc mã auto
  if (maDaLuu != VE_AUTO_PIN) return; //kiểm tra mã auto

  EEPROM.put(DIA_CHI_AUTO_PIN, uint16_t(0)); //ghi 0 vào vị trí lưu mã auto để tránh lần nào bật cũng là auto
  doiCheDo(AUTO_BANG_PIN); //đổi sang chế độ auto
  choTrongAuto(CHO_SAU_KHI_BAT_PIN); //chờ 5 giây
}

int doKhoangCach() { //khai báo hàm đo khoảng cách
  int cm = sonar.ping_cm(); //đo khoảng cách
  docLenhTuMayTinh(); //kiểm tra qt có gửi lệnh mới không
  if (cheDo != AUTO_BANG_PIN) return 0;
  if (cm == 0) return 200; // Sonar không nhận echo: coi như đường xa.
  return cm;
}

int nhinSang(byte goc) { //hàm nhìn sang một hướng 90/170/10
  servo.write(goc); //servo xoay đến góc cần được truyền vào
  if (!choTrongAuto(600)) return 0; //chờ servo quay để ổn định
  return doKhoangCach(); //đo và trả về khoảng cách
}

void reVeBenThoang(bool reTrai) { //true rẽ trái, false rẽ phải
  byte goc = GOC_PHAI; //mặc định rẽ phải
  int tocDoBenTrai = PWM_RE_PHAI;
  if (reTrai) { //nếu rẽ trái
    goc = GOC_TRAI;
    tocDoBenTrai = -PWM_RE_TRAI;
  }

  // Đo lại phía định rẽ trước khi cho hai bên bánh xoay ngược nhau.
  if (nhinSang(goc) < KHOANG_CACH_AN_TOAN) return;
  chayHaiBen(tocDoBenTrai, -tocDoBenTrai); //điều khiển bánh xe rẽ

  unsigned long batDau = millis(); //tính thời gian rẽ
  unsigned long daRe = 0;
  while (daRe < THOI_GIAN_RE) { //vòng lặp điều khiển thời gian rẽ <400
    unsigned long conLai = THOI_GIAN_RE - daRe; //tính thời gian rẽ còn lại
    if (conLai <= 100) {
      choTrongAuto(conLai);
      break;
    }
    if (!choTrongAuto(70) || doKhoangCach() < KHOANG_CACH_AN_TOAN) break; //kiểm tra an toàn trong lúc rẽ
    daRe = millis() - batDau; //cập nhật thời gian rẽ, chạy dòng 245 xem cần rẽ tiếp k
  }
  dungBanhXe(); //dừng ko rẽ nữa
}

void tuChayNeVatCan() { //hàm tự động tránh vật cản
  if (!servo.attached()) { //servo chưa hđ thì thực hiện bên trong
    servo.attach(CHAN_SERVO); //gắn chân servo
    servo.write(GOC_GIUA); //đưa về 90 độ
    if (!choTrongAuto(300)) return; //chờ 300ms
  }

  // 1. Đường trước mặt thoáng: tiến và chuẩn bị đo lại.
  int khoangCachTruoc = doKhoangCach(); //lưu kq vào khoangcachtruoc
  if (cheDo != AUTO_BANG_PIN) return; //nếu ko ở chế độ auto thì kết thúc
  if (khoangCachTruoc >= KHOANG_CACH_AN_TOAN) { //đường thoáng thì tiến
    soLanReLienTiep = 0;
    chayHaiBen(PWM_TRAI, PWM_PHAI);
    choTrongAuto(70);
    return;
  }

  // 2. Gặp cản: dừng, rồi lùi một đoạn.
  dungBanhXe();
  if (soLanReLienTiep >= 3) { //rẽ 3 lần mà chưa tìm được đường thoáng
    doiCheDo(DANG_DUNG); //dừng
    return;
  }
  if (!choTrongAuto(80)) return; //chờ 80ms rồi đổi tiến sang lùi
  chayHaiBen(-PWM_TRAI, -PWM_PHAI);
  if (!choTrongAuto(THOI_GIAN_LUI)) return; //lùi 800ms
  dungBanhXe();

  // 3. Đứng yên đo hai bên. Nếu cả hai bên bị chặn, dừng hẳn.
  int khoangCachTrai = nhinSang(GOC_TRAI); //đo trái lưu kq
  if (cheDo != AUTO_BANG_PIN) return; //ko auto thì thoát
  int khoangCachPhai = nhinSang(GOC_PHAI); //đo phải lưu kq
  if (cheDo != AUTO_BANG_PIN) return;
  if (khoangCachTrai < KHOANG_CACH_AN_TOAN && khoangCachPhai < KHOANG_CACH_AN_TOAN) { //hai bên bị chặn thì dừng hẳn
    doiCheDo(DANG_DUNG);
    return;
  }

  // 4. Rẽ về phía thoáng hơn, rồi đưa cảm biến về giữa.
  soLanReLienTiep++; //tăng số lần rẽ lên 1
  reVeBenThoang(khoangCachTrai >= khoangCachPhai); //chọn bên rẽ, nếu bằng nhau ưu tiên trái
  if (cheDo == AUTO_BANG_PIN) {
    servo.write(GOC_GIUA); //đưa cảm biến về giữa
    choTrongAuto(300); //chờ 300ms để đưa cảm biến về giữa
  }
}
