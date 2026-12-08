#include <AFMotor_R4.h>
#include <NewPing.h>
#include <Servo.h>
#include <EEPROM.h>

const byte PWM_TRAI = 60;
const byte PWM_PHAI = 106;
const byte PWM_RE_TRAI = 95;
const byte PWM_RE_PHAI = 95;
const int KHOANG_CACH_AN_TOAN = 30;
const byte GOC_GIUA = 90;
const byte GOC_TRAI = 170;
const byte GOC_PHAI = 10;

const unsigned long CHO_SAU_KHI_BAT_PIN = 5000;
const unsigned long THOI_GIAN_LUI = 800;
const unsigned long THOI_GIAN_RE = 400;
const unsigned long MAT_LENH_MS = 250;

NewPing sonar(A0, 2, 400);
Servo servo;
AF_DCMotor* banhXe;
int tocDoDangDat[4] = {0, 0, 0, 0};
const byte CHAN_SERVO = 10;

enum CheDo { DANG_DUNG = 'X', MANUAL = 'M', AUTO_BANG_PIN = 'B' };
CheDo cheDo = DANG_DUNG;
char phimDangGiu = 'S';
char huongDangChay = 'S';
unsigned long lucNhanLenh;
unsigned long lucDungBanh;
unsigned long lucBatDauTien;
byte soLanReLienTiep = 0;

const int DIA_CHI_AUTO_PIN = 16;
const uint16_t VE_AUTO_PIN = 0xA71C;

void docLenhTuMayTinh();
void laiBangPhimMuiTen();
void tuChayNeVatCan();
void kiemTraAutoDaLuu();

void setup() {
  digitalWrite(7, HIGH);
  pinMode(7, OUTPUT);
  const byte chanPWM[] = {11, 3, 6, 5};
  for (byte chan : chanPWM) {
    digitalWrite(chan, LOW);
    pinMode(chan, OUTPUT);
  }
  static AF_DCMotor bonBanh[] = {
    AF_DCMotor(1), AF_DCMotor(2), AF_DCMotor(3), AF_DCMotor(4)
  };
  banhXe = bonBanh;
  Serial.begin(115200);

  kiemTraAutoDaLuu();
}

void loop() {
  docLenhTuMayTinh();

  if (cheDo == MANUAL) {
    laiBangPhimMuiTen();
  } else if (cheDo == AUTO_BANG_PIN) {
    tuChayNeVatCan();
  }
}

void chayMotBanh(byte soBanh, int tocDo) {
  byte viTri = soBanh - 1;
  if (tocDoDangDat[viTri] == tocDo) return;

  banhXe[viTri].setSpeed(0);
  if (tocDo > 0) {
    banhXe[viTri].run(FORWARD);
    banhXe[viTri].setSpeed(tocDo);
  } else if (tocDo < 0) {
    banhXe[viTri].run(BACKWARD);
    banhXe[viTri].setSpeed(-tocDo);
  } else {
    banhXe[viTri].run(RELEASE);
  }
  tocDoDangDat[viTri] = tocDo;
}

void chayHaiBen(int trai, int phai) {
  chayMotBanh(1, trai);
  chayMotBanh(2, trai);
  chayMotBanh(3, phai);
  chayMotBanh(4, phai);
}

void dungBanhXe() {
  chayHaiBen(0, 0);
}

void doiCheDo(CheDo cheDoMoi) {
  dungBanhXe();
  if (servo.attached()) servo.detach();

  cheDo = cheDoMoi;
  phimDangGiu = 'S';
  huongDangChay = 'S';
  lucDungBanh = millis();
  lucNhanLenh = lucDungBanh;
  soLanReLienTiep = 0;
  if (cheDo == DANG_DUNG) Serial.println(F("IDLE"));
}

void docLenhTuMayTinh() {
  bool canDung = false;
  bool nhaPhim = false;
  bool chonManual = false;
  bool luuAuto = false;
  char phimMoi = 'S';

  for (byte dem = 0; dem < 32 && Serial.available(); dem++) {
    char lenh = Serial.read();
    switch (lenh) {
      case '?':
        Serial.println(F("ROBOT_DUAL_V3"));
        if (cheDo == AUTO_BANG_PIN) canDung = true;
        break;
      case 'X': canDung = true; break;
      case 'M': chonManual = true; break;
      case 'B': luuAuto = true; break;
      case 'S': nhaPhim = true; break;
      case 'U': case 'D': case 'L': case 'R':
        phimMoi = lenh;
        break;
    }
  }

  if (canDung) {
    doiCheDo(DANG_DUNG);
    EEPROM.put(DIA_CHI_AUTO_PIN, uint16_t(0));
    return;
  }
  if (chonManual && cheDo != MANUAL) {
    EEPROM.put(DIA_CHI_AUTO_PIN, uint16_t(0));
    doiCheDo(MANUAL);
    return;
  }
  if (luuAuto && cheDo == DANG_DUNG) {
    EEPROM.put(DIA_CHI_AUTO_PIN, VE_AUTO_PIN);
    Serial.println(F("PIN_READY"));
    return;
  }

  if (cheDo != MANUAL) return;
  if (nhaPhim) {
    phimDangGiu = 'S';
  } else if (phimMoi != 'S') {
    phimDangGiu = phimMoi;
    lucNhanLenh = millis();
  } else if (millis() - lucNhanLenh >= MAT_LENH_MS) {
    phimDangGiu = 'S';
  }
}

void laiBangPhimMuiTen() {
  unsigned long bayGio = millis();
  if (phimDangGiu != huongDangChay) {
    dungBanhXe();
    if (huongDangChay != 'S') lucDungBanh = bayGio;
    huongDangChay = 'S';

    if (phimDangGiu == 'S' || bayGio - lucDungBanh < 75) return;
    huongDangChay = phimDangGiu;
    lucBatDauTien = bayGio;
  }

  switch (huongDangChay) {
    case 'U':
      chayMotBanh(2, PWM_TRAI);
      if (bayGio - lucBatDauTien >= 50) {
        chayMotBanh(1, PWM_TRAI);
        chayMotBanh(4, PWM_PHAI);
      }
      if (bayGio - lucBatDauTien >= 100) chayMotBanh(3, PWM_PHAI);
      break;
    case 'D': chayHaiBen(-PWM_TRAI, -PWM_PHAI); break;
    case 'L': chayHaiBen(-PWM_RE_TRAI, PWM_RE_TRAI); break;
    case 'R': chayHaiBen(PWM_RE_PHAI, -PWM_RE_PHAI); break;
  }
}

bool choTrongAuto(unsigned long thoiGian) {
  unsigned long batDau = millis();
  while (true) {
    docLenhTuMayTinh();
    if (cheDo != AUTO_BANG_PIN) return false;
    if (millis() - batDau >= thoiGian) return true;
    delay(1);
  }
}

void kiemTraAutoDaLuu() {
  uint16_t maDaLuu;
  EEPROM.get(DIA_CHI_AUTO_PIN, maDaLuu);
  if (maDaLuu != VE_AUTO_PIN) return;

  EEPROM.put(DIA_CHI_AUTO_PIN, uint16_t(0));
  doiCheDo(AUTO_BANG_PIN);
  choTrongAuto(CHO_SAU_KHI_BAT_PIN);
}

int doKhoangCach() {
  int cm = sonar.ping_cm();
  docLenhTuMayTinh();
  if (cheDo != AUTO_BANG_PIN) return 0;
  if (cm == 0) return 200;
  return cm;
}

int nhinSang(byte goc) {
  servo.write(goc);
  if (!choTrongAuto(600)) return 0;
  return doKhoangCach();
}

void reVeBenThoang(bool reTrai) {
  byte goc = GOC_PHAI;
  int tocDoBenTrai = PWM_RE_PHAI;
  if (reTrai) {
    goc = GOC_TRAI;
    tocDoBenTrai = -PWM_RE_TRAI;
  }

  if (nhinSang(goc) < KHOANG_CACH_AN_TOAN) return;
  chayHaiBen(tocDoBenTrai, -tocDoBenTrai);

  unsigned long batDau = millis();
  unsigned long daRe = 0;
  while (daRe < THOI_GIAN_RE) {
    unsigned long conLai = THOI_GIAN_RE - daRe;
    if (conLai <= 100) {
      choTrongAuto(conLai);
      break;
    }
    if (!choTrongAuto(70) || doKhoangCach() < KHOANG_CACH_AN_TOAN) break;
    daRe = millis() - batDau;
  }
  dungBanhXe();
}

void tuChayNeVatCan() {
  if (!servo.attached()) {
    servo.attach(CHAN_SERVO);
    servo.write(GOC_GIUA);
    if (!choTrongAuto(300)) return;
  }

  int khoangCachTruoc = doKhoangCach();
  if (cheDo != AUTO_BANG_PIN) return;
  if (khoangCachTruoc >= KHOANG_CACH_AN_TOAN) {
    soLanReLienTiep = 0;
    chayHaiBen(PWM_TRAI, PWM_PHAI);
    choTrongAuto(70);
    return;
  }

  dungBanhXe();
  if (soLanReLienTiep >= 3) {
    doiCheDo(DANG_DUNG);
    return;
  }
  if (!choTrongAuto(80)) return;
  chayHaiBen(-PWM_TRAI, -PWM_PHAI);
  if (!choTrongAuto(THOI_GIAN_LUI)) return;
  dungBanhXe();

  int khoangCachTrai = nhinSang(GOC_TRAI);
  if (cheDo != AUTO_BANG_PIN) return;
  int khoangCachPhai = nhinSang(GOC_PHAI);
  if (cheDo != AUTO_BANG_PIN) return;
  if (khoangCachTrai < KHOANG_CACH_AN_TOAN && khoangCachPhai < KHOANG_CACH_AN_TOAN) {
    doiCheDo(DANG_DUNG);
    return;
  }

  soLanReLienTiep++;
  reVeBenThoang(khoangCachTrai >= khoangCachPhai);
  if (cheDo == AUTO_BANG_PIN) {
    servo.write(GOC_GIUA);
    choTrongAuto(300);
  }
}
