# AVTokyo 2022 Badge — ハードウェア解析 & I/O 検証

AVTokyo 2022 の電子バッジ(ESP32)を**自作ファームで再利用**するための、ハードウェア情報・確定ピンマップ・実機検証結果のまとめ。

- 公式: <https://www.avtokyo.org/avtokyo2022/badge>
- 設計元リポジトリ(回路図・元ファーム): <https://github.com/epremeaux/AVTokyo_2022_Badge>
- 設計者: Emery Premeaux(PCB)/ Taylan Ayken(Soft)ほか

---

## クイックスタート(クローンしてビルド)

**必要なもの**: [arduino-cli](https://arduino.github.io/arduino-cli/)(または Arduino IDE 2.x)。macOS / Linux / Windows いずれも可。

```sh
# 1. クローン
git clone https://github.com/pokibon3/avtokyo2022-badge.git
cd avtokyo2022-badge

# 2. ツールチェーン(初回のみ)。検証済み: esp32 コア 3.3.7 / LovyanGFX 1.3.1
arduino-cli core update-index
arduino-cli core install esp32:esp32
arduino-cli lib install LovyanGFX

# 3. 接続中のバッジ(CH340)のポートを確認
arduino-cli board list
#   macOS  : /dev/cu.usbserial-XXXX
#   Linux  : /dev/ttyUSB0
#   Windows: COM3 など

# 4. コンパイル(パックマン)
arduino-cli compile --fqbn esp32:esp32:esp32 badge_pacman

# 5. 書き込み(<PORT> を実際の値に。CH340 は 115200 が安定)
arduino-cli upload -p <PORT> \
  --fqbn esp32:esp32:esp32:UploadSpeed=115200 badge_pacman
```

- **I/O テストを焼くとき**は `badge_pacman` を `badge_iotest` に置き換え。
- **自動リセットに失敗する**(`No serial data received` / `chip stopped responding`)場合は、**BOOT(IO0)を押しながら RST を一瞬押して**ダウンロードモードに入れてから書き込み。
- **macOS で `~/Library/Caches` に書けずビルドが失敗する**場合は、ビルドキャッシュをプロジェクト内へ:
  ```sh
  export ARDUINO_BUILD_CACHE_PATH="$PWD/.ardcache"
  arduino-cli compile --fqbn esp32:esp32:esp32 --build-path "$PWD/.ardbuild" badge_pacman
  ```
- Arduino IDE 2.x 同梱の arduino-cli を直接使う例は [§5](#5-ビルド--書き込みarduino-cli) を参照。

書き込み後、シリアルモニタ(115200 bps)に `sprite OK` / `PAC-MAN classic ready, dots=244` が出れば成功。操作はジョイスティックで移動、A/B または押し込みでスタート。

---

## 1. ハードウェア概要

| 項目 | 内容 |
|---|---|
| MCU | ESP32-D0WD-V3(rev v3.0)、デュアルコア 240MHz、Wi-Fi/BT |
| フラッシュ | 8MB(3.3V) |
| 水晶 | 40MHz |
| ディスプレイ | **ST7789 240×280**(スマートウォッチ流用パネル)。`setRotation(1)` で横 280×240 |
| 温湿度センサ | **SHTC3**(I2C 0x70) |
| 加速度センサ | **KXTJ3-1057**(I2C 0x0E、WHO_AM_I=0x35) |
| 入力 | ジョイスティック(4方向+押込)+ ボタン A/B |
| その他 | ユーザーLED、電池電圧センス、拡張5ピンヘッダ |
| USB-UART | CH340(VID:PID 1A86:7523) |
| MAC | 24:4C:AB:17:1E:AC(個体) |

---

## 2. 確定ピンマップ

出典: 設計リポジトリ(`variables.h` / `main.cpp` / `Setup999_AVTokyo_ST7789.h`)+ 実機レジスタ測定 + 基板シルク。**全ピン実機検証済み**。

### LCD(ST7789, SPI)
| 信号 | GPIO | 備考 |
|---|---|---|
| SCLK | 18 | |
| MOSI | 23 | |
| MISO | 19 | 未使用(書込専用) |
| DC | 2 | ストラップ |
| RST | 4 | |
| **CS** | **5** | ⚠️ リポジトリのコメントは "Not connected" だが**実際はGPIO5を駆動する必要あり**(`pin_cs=-1`だと `init()` は true でも画面真っ黒) |
| BL | 27 | バックライト。LEDC PWM(active-high)。常時HIGHで最大輝度 |

### I2C(センサ)
| 信号 | GPIO |
|---|---|
| SDA | 21 |
| SCL | 22 |

外部プルアップ実装済み。SHTC3 @0x70 / KXTJ3-1057 @0x0E。

### ジョイスティック(デジタル5入力、外部プルアップ)
| 方向 | GPIO | 注意 |
|---|---|---|
| RIGHT | 32 | |
| DOWN | 33 | |
| UP | 34 | **入力専用**(内部プルアップ不可) |
| LEFT | 35 | **入力専用** |
| SELECT(押込) | 39 | **入力専用** |

### ボタン / その他
| 機能 | GPIO | 備考 |
|---|---|---|
| ボタン A | 25 | 押下で LOW(1K直列、内部プルアップ使用可) |
| ボタン B | 26 | 同上 |
| ユーザーLED | 14 | 赤色LED D3 を駆動(回路図確定) |
| 電池電圧(VBAT) | 36 | ADC1_CH0、入力専用。**R25/R26=10K/10K の ÷2 分圧**(実電圧 = `adc_mV × 2`) |

### 拡張ヘッダ(5ピン: GND / 3V3 / IO12 / IO13 / IO15)
コネクタ J1(回路図確定)。
| シルク | GPIO | 起動時の注意 |
|---|---|---|
| IO13 | 13 | **完全フリー**。増設はまずここ |
| IO12 | 12 | ⚠️ ストラップ(フラッシュ電圧 MTDI)。**ブート時にHIGHへ引っ張らない**(起動失敗の恐れ) |
| IO15 | 15 | ストラップ(MTDO)。起動時は開放/High推奨 |

### その他の空きピン / 未接続
回路図ネットリストで確認:
- **GPIO16 / GPIO17**(ラベル U2RXD/U2TXD、第2UART想定)… ESP32側はどこにも未接続=**空きとして使える**。
- **加速度センサ KXTJ3 の INT(割り込み)線は ESP32 に未接続**(`ACC_INT` は KXTJ3 単独ノード)。**加速度の割り込みは使えない → I2Cポーリングで取得**。

### 使用時の制約まとめ
- **入力専用ピン**: 34, 35, 36, 39 … 出力・内部プルアップ不可。
- **ストラップピン**: 2, 4, 5, 12, 15 … ブート時の電位に注意(DC=2/RST=4/CS=5 はLCDで使用)。

---

## 3. I/O 検証結果(実機, 2026-12-23 — 全 PASS)

`badge_iotest/` のテストファームで確認。

| I/O | 判定 | 実測 |
|---|---|---|
| LCD ST7789 | ✅ | RGBスプラッシュ+ダッシュボード表示(CS=5、BL=27直結) |
| I2C バス | ✅ | スキャンで 0x0E / 0x70 検出 |
| SHTC3 | ✅ | 22.3°C / 44% |
| KXTJ3-1057 | ✅ | WHO_AM_I=0x35、Z=1.01g(平置き重力) |
| VBAT ADC | ✅ | ≈ 4.09V |
| ユーザーLED | ✅ | 点滅 |
| 拡張ヘッダ | ✅ | io12=0 / io13=1 / io15=1 |
| ボタン A/B・ジョイ5方向 | ✅ | 押下で検出(LCDドット緑 + シリアル `1`) |

---

## 4. 動作確認済み LovyanGFX 設定(Arduino)

重要な2点:
1. **CS は GPIO5 を駆動**(`pin_cs = 5`)。
2. **バックライトは GPIO27 を直接 HIGH**(LovyanGFX の `Light_PWM` 経由だと点灯しなかったため、`pinMode(27,OUTPUT); digitalWrite(27,HIGH);`)。

```cpp
// LovyanGFX LGFX config (抜粋)
cfg(bus):   spi_host=SPI3_HOST, freq_write=40MHz, sclk=18, mosi=23, miso=-1, dc=2
cfg(panel): pin_cs=5, pin_rst=4,
            memory 240x320, panel 240x280, offset_x=0, offset_y=20,
            invert=true
setRotation(1);                 // 横 280x240
pinMode(27,OUTPUT); digitalWrite(27,HIGH);   // backlight 最大輝度
```

- `offset_y=20`: 240×280 パネルが 240×320 CGRAM の中央に載るため。表示がズレる場合はここを調整。
- `invert=true`: 色が反転して見える場合は false に。
- 調光したいときは 27 を LEDC PWM に(`ledcAttach(27,1000,8)` → `ledcWrite(27, 0..255)`)。

---

## 5. ビルド & 書き込み(arduino-cli)

Arduino IDE 2.x 同梱の arduino-cli を使用。esp32 コア 3.3.7、LovyanGFX 1.3.1。

```sh
ACLI="/Applications/Arduino IDE.app/Contents/Resources/app/lib/backend/resources/arduino-cli"
export ARDUINO_DIRECTORIES_DATA="$HOME/Library/Arduino15"
# ビルドキャッシュをプロジェクト内へ(macOS の ~/Library/Caches が書けない環境向け)
export ARDUINO_BUILD_CACHE_PATH="$PWD/.ardcache"

# 依存ライブラリ(初回のみ)
"$ACLI" lib install LovyanGFX

# コンパイル
"$ACLI" compile --fqbn esp32:esp32:esp32 \
  --build-path "$PWD/.ardbuild" badge_iotest

# 書き込み(CH340 は低速が安定)
"$ACLI" upload -p /dev/cu.usbserial-31420 \
  --fqbn esp32:esp32:esp32:UploadSpeed=115200 \
  --input-dir "$PWD/.ardbuild" badge_iotest
```

ポートは `/dev/cu.usbserial-31420`(環境により番号が変わる)。シリアルモニタは 115200 bps。

---

## 6. 元のAVTokyoファームへ復元

フラッシュ全体を `firmware_dump/` にダンプ済み。`0x0` から丸ごと書き戻せば元の状態に戻る。

```sh
ESPTOOL="$HOME/Library/Arduino15/packages/esp32/tools/esptool_py/5.1.0/esptool"
"$ESPTOOL" --port /dev/cu.usbserial-31420 --baud 230400 \
  write-flash 0x0 firmware_dump/esp32_244cab171eac_*_8MB.bin
```

- ダンプSHA-256: `32f49816798779987bbbd5d740108b7152c599b0b9b03564f4de33b19bcd4099`
- ⚠️ このダンプには NVS 内の **過去のWi-Fi SSID/パスワードが平文**で含まれる。**公開・共有・コミット禁止**。

---

## 7. ファイル構成

| パス | 内容 |
|---|---|
| `badge_iotest/badge_iotest.ino` | 全I/Oテスト(LovyanGFX ダッシュボード + シリアルレポート) |
| `badge_pacman/badge_pacman.ino` | パックマン(LovyanGFX 全画面スプライト、ジョイ操作、4ゴーストAI) |
| `badge_pacman/maze.txt` | クラシック 28×31 迷路(ASCII、ソースが参照) |
| `testfw/platformio.ini` | PlatformIO 用の環境定義 |

> **リポジトリ非公開(`.gitignore` 済み・ローカルのみ)** — 下記はクローンには含まれません。
>
> | パス | 内容 | 除外理由 |
> |---|---|---|
> | `firmware_dump/` | 元ファームのフルダンプ・逆アセンブル・IOレジスタ | **NVSにWi-Fi平文パスワードを含むため公開禁止** |
> | `reference/AVTokyo_2022_Badge/` | [公式リポジトリ](https://github.com/epremeaux/AVTokyo_2022_Badge)のクローン | 他者の著作物・容量(各自クローン) |
> | `reference/avt.net` | 回路図から出力した KiCad ネットリスト | 上と同様 |
> | `.ardbuild/`, `.ardcache/` | arduino-cli のビルド出力/キャッシュ | 生成物 |

---

## 8. 元ファームの素性(参考)

- Arduino-ESP32(ESP-IDF v3.3.5)/ PlatformIO 製。TcMenu + TFT_eSPI 使用。
- 機能: ゲーム(Game of Life / Snek / Quiz)、WiFiスキャナ、BLEスキャナ、センサ表示・グラフ、MQTT送信(トピック `/AVTokyo2022/[ID]/...`)。
- パーティション: app0 単一(2面OTAなし)、storage(FAT, 空)。
