# NanoVNA V2 開発・検証記録 (Development Log)

最終更新日: 2026-12-09  
リポジトリパス（開発元 PC）: `C:\Users\User\Dropbox\2026年\ソフトウェア開発\NanoVNA_V2`

---

## 1. プロジェクト概要・現在地

本ディレクトリには、以下 2 系統の成果物が含まれています。

1. **実機 NanoVNA V2 (`board_v2_2` / GD32F303) の疎通テスト＆ファームウェア更新ツール群**
   - Python (`uv run`) による USB バイナリプロトコル診断 ([test_nanovna_v2.py](../test_nanovna_v2.py)) およびシリアルブートローダー書き込み ([flash_nanovna_v2.py](../flash_nanovna_v2.py))。
   - 実機は **DiSlord UI 統合版 v1.3 (`nanovna-v2/NanoVNA2-firmware`, `git-20210915-d9c768b`, ILI9341 ビルド)** へ更新済みで、液晶・タッチパネル・ボタン・USB 計測すべて正常動作確認済み。
2. **配布可能・静的リンク C++17 / wxWidgets 3.2.6 PC アプリケーション (`NanoVNA_V2_Analyzer.exe`)**
   - VNA 測定全般（S11/S21, スミスチャート, SOLT 校正, TDR, Touchstone/CSV 入出力）とインピーダンス / LCR 測定（S11 反射法 / S21 直列スルー / S21 シャントスルー, Q/D, SRF 検出）を実装。
   - **日本語 / English** リアルタイム切替対応。外部 DLL 非依存の単一実行ファイルとしてビルド・検証済み。

---

## 2. ハードウェア＆ファームウェア記録

### 2.1 実機個体仕様（実測確認済み）
- **USB 識別子**: `USB\VID_04B4&PID_0008\DEMO`（初期 PC では `COM7` に割り当て）
- **初期状態（更新前）**:
  - `CONFIG -> VERSION`: `Board: NanoVNA V2_2`, `Version: git-20200501-47b2b83`, `Port Info: GD32F303`
  - USB レジスタ: `deviceVariant=0x02`, `protocolVersion=0x01`, `hardwareRevision=0x02`, `firmware=1.1`
- **液晶ディスプレイ仕様に関する重要知見**:
  - 物理画面サイズは **4.3 インチ** だが、実機の液晶コントローラは **`ILI9341` 互換** である。
  - `DISPLAY_ST7796` ビルド ([dislord-v2_2-st7796.bin](../firmware/dislord-v2_2-st7796.bin)) を書き込んだ際は「真っ白な画面の中にうっすら表示が見え、タッチ・ボタンが無反応」となった。
  - **`ILI9341` ビルド ([dislord-v2_2-ili9341.bin](../firmware/dislord-v2_2-ili9341.bin)) を書き込むことで液晶表示・タッチパネル・ボタンすべてが正常動作した。**

### 2.2 現在の実機導入済みファームウェア
- **ソース**: `https://github.com/nanovna-v2/NanoVNA2-firmware`（DiSlord の `Font7x13b.c` / `lc_matching.c` / UI 拡張統合済み、`git-20210915-d9c768b`）
- **ビルド設定**: `BOARDNAME=board_v2_2`, `EXTRA_CFLAGS="-DSWEEP_POINTS_MAX=201 -DSAVEAREA_MAX=7"`, `LDSCRIPT=./gd32f303cc_with_bootloader.ld`
- **バイナリ**: [firmware/dislord-v2_2-ili9341.bin](../firmware/dislord-v2_2-ili9341.bin)
  - サイズ: `102,412` バイト（`0x08004000` 配置、`112 KB` ROM 領域の `89.30%`、RAM `43,168 / 49,144 B` = `87.84%`）
  - Vector Table: `Initial SP = 0x2000BFF8`, `Reset Vector = 0x08018CC1`
  - SHA256: `9bac5c77198f89b925c2f4dca5addb71b121962086f432dbbe49ec3185a69094`
- **再起動後 USB 応答**: `deviceVariant=2`, `protocolVersion=1`, `hardwareRevision=2`, `firmwareMajor=1`, `firmwareMinor=3`

### 2.3 Bootload (DFU) モードと書き込み手順
GD32F303 版 NanoVNA V2 は STM32 標準の USB DFU ではなく **シリアルブートローダー**（アドレス `0x08004000`）を使用する。

1. 電源 **OFF** → **一番左のボタン（JOG LEFT）を押したまま** 電源 **ON**（白一色画面になれば Bootload モード）。
2. 確認: `uv run flash_nanovna_v2.py --check` で `firmwareMajor == 0xFF` を確認。
3. 書き込み: `uv run flash_nanovna_v2.py -f firmware\dislord-v2_2-ili9341.bin`
   - `flash_nanovna_v2.py` は `0x22 0xE0` で書き込み先 `0x08004000` を指定し、`0x28 0xE4` (WRITEFIFO) で最大 255B 単位に分割送信し、完了後 `0x20 0xEF 0x5E` で自動再起動する。また書き込み前にサイズ (`20,000..114,688` B)・SP (`0x20000000..0x2000C000`)・Reset Vector (`0x08004000..0x0801FFFF`) を検証する。

### 2.4 ファームウェアを WSL で再ビルドする際の注意点（解決済み地雷）
1. `DiSlord/NanoVNA-V2-firmware` (`7efbc0c`) は `main2.cpp` で `currDPCnt` / `lastFreqIndex` / `currDP` 宣言抜けのコンパイルエラーがあるため、その修正（`6dc487a`）と v1.3 修正（`c999992`）が入った `nanovna-v2/NanoVNA2-firmware` を使うこと。
2. 同梱 `libopencm3/Makefile` は GNU Make 4.3+ 環境で `SRCLIBDIR := $(subst $(space),\$(space),$(realpath lib))` が末尾 `\` を生み `/bin/sh: Syntax error: Unterminated quoted string` を起こす。ビルド時は以下のように明示指定する:
   ```bash
   make -C libopencm3 TARGETS="stm32/f1 gd32/f3_nofpu" \
     SRCLIBDIR="$(pwd)/libopencm3/lib" -j"$(nproc)"
   ```
3. `Makefile` のデフォルト `LDSCRIPT` は Plus4 用 (`0x08008000`) になっており、さらに `GENLNK` ルールが `gd32f303cc_with_bootloader.ld` を上書きする場合がある。ビルド直前に以下を必ず実行し、`LDSCRIPT=./gd32f303cc_with_bootloader.ld` を渡して、ビルド後に `git diff --exit-code gd32f303cc_with_bootloader.ld` で変更されていないことを確認すること:
   ```bash
   git checkout -- gd32f303cc_with_bootloader.ld
   touch gd32f303cc_with_bootloader.ld
   ```
4. WSL の `/tmp` はアイドルシャットダウンで消去されるため、ツールチェイン (`gcc-arm-none-eabi-9-2020-q2-update`) やソースは `$HOME/.cache/nanovna_v2_build` に置くと安定する。

---

## 3. PC アプリケーション設計・ファイル一覧

### 3.1 リポジトリ構成
| パス | 役割 |
|---|---|
| [CMakeLists.txt](../CMakeLists.txt) | CMake 3.20+ / C++17 静的リンクビルド定義（`vna_core`, `NanoVNA_V2_Analyzer`, `vna_core_tests`） |
| [build.bat](../build.bat) | 日本語パス対応 (`subst V:`) ビルドスクリプト。ローカル `WX_ROOT` 無しなら `USE_FETCHCONTENT_WX=ON` に自動切替 |
| [README.md](../README.md) | ビルド・テスト実行手順 |
| [resources/app.manifest](../resources/app.manifest), [resources/app.rc](../resources/app.rc) | Common Controls v6 / PerMonitorV2 DPI / UTF-8 activeCodePage マニフェスト |
| [src/vna_math.hpp](../src/vna_math.hpp), [src/vna_math.cpp](../src/vna_math.cpp) | SOLT 校正（補間・Port Extension・`.cal` IO）、VNA 形式変換、インピーダンス 3 方式、LCR/Q/D/SRF、TDR (IFFT)、Touchstone (`.s1p`/`.s2p`)・CSV IO |
| [src/serial_win32.hpp](../src/serial_win32.hpp), [src/serial_win32.cpp](../src/serial_win32.cpp) | SetupAPI COM ポート列挙（`VID_04B4&PID_0008` 検出）・Win32 シリアル通信 RAII ラッパー |
| [src/nanovna_v2.hpp](../src/nanovna_v2.hpp), [src/nanovna_v2.cpp](../src/nanovna_v2.cpp) | NanoVNA V2 バイナリプロトコル・201点超自動分割スイープ・平均化・中断・USB モード終了 (`0x20 0x26 0x02`) |
| [src/i18n.hpp](../src/i18n.hpp), [src/i18n.cpp](../src/i18n.cpp) | 日本語 / 英語 (`Lang::JA` / `Lang::EN`) 翻訳テーブル |
| [src/plot_panel.hpp](../src/plot_panel.hpp), [src/plot_panel.cpp](../src/plot_panel.cpp) | `XYPlotPanel`（2軸・片/両対数・リファレンス重ね・4マーカー・PNG出力）、`SmithChartPanel` |
| [src/main_frame.hpp](../src/main_frame.hpp), [src/main_frame.cpp](../src/main_frame.cpp) | メインウィンドウ（接続/スイープ/校正パネル、4タブ、ワーカースレッド + `CallAfter`） |
| [src/main.cpp](../src/main.cpp) | エントリポイント（`--smoke-test` で GUI 自動検証） |
| [tests/test_vna_core.cpp](../tests/test_vna_core.cpp) | 単体テスト＋`--hardware` 実機テスト |
| [test_nanovna_v2.py](../test_nanovna_v2.py), [flash_nanovna_v2.py](../flash_nanovna_v2.py) | Python (`uv run`) 診断・ファーム書き込み補助ツール |
| [firmware/](../firmware/) | ビルド済み `board_v2_2` 用バイナリ（`dislord-v2_2-ili9341.bin`, `dislord-v2_2-st7796.bin`） |

### 3.2 主要数式・実装仕様
- **1ポート SOL 3項校正**: Open ($\Gamma=+1$), Short ($\Gamma=-1$), Load ($\Gamma=0$) から $e_{00}=M_L$, $e_{11}=\frac{\Delta_O+\Delta_S}{\Delta_O-\Delta_S}$, $e_{10}e_{01}=\Delta_O(1-e_{11})$ を求め、$\Gamma = \frac{M-e_{00}}{e_{10}e_{01}+e_{11}(M-e_{00})}$ を計算（ターゲット周波数グリッドへ線形補間対応）。
- **2ポート応答校正**: $\frac{M_{21}-M_I}{M_T-M_I}$。
- **インピーダンス 3 方式**:
  - S11 反射法: $Z = Z_0 \frac{1+S_{11}}{1-S_{11}}$
  - S21 直列スルー法: $Z = 2 Z_0 \frac{1-S_{21}}{S_{21}}$
  - S21 シャントスルー法: $Z = \frac{Z_0}{2} \frac{S_{21}}{1-S_{21}}$
  - 直列 ($R_s, X_s, L_s, C_s$) / 並列 ($R_p, X_p, L_p, C_p$) / $Q$ / $D$ / SRF ($X_s$ ゼロクロス補間) を算出。
- **タイムドメインゲーティング (`applyTimeDomainGate`, `2026-12-09` 追加)**:
  - `Raw -> Calibrated (s11Cal/s21Cal) -> Active (s11/s21)` の 3 段階パイプラインにより、再測定なしでゲート ON/OFF・範囲変更・ゲート前後比較を即時反映。
  - **方式**: Bandpass（抽出） / Notch（除去）、**窓形状**: Minimum (Rect) / Normal (Kaiser $\beta=6$) / Wide ($\beta=8$) / Maximum ($\beta=10$) のフラットトップ＋テーパー窓、**対象**: S11（往復換算）/ S21（片道換算）/ Both、**単位**: 距離 (m) / 時間 (ns)。
  - 負の時間遅延（Port Extension 後）・非等間隔周波数リサンプリング・帯域端ロールオフ補正（Edge Normalization、ゲイン下限 `0.15` でノイズ増幅抑制）に対応。
  - TDR グラフ上のゲートハイライト領域の左右ハンドルおよび中央帯をマウスドラッグして直接操作可能（ドラッグ中はデータ表再構築をスキップし、ドロップ時に同期）。

---

## 4. ビルド環境・解決済みトラブル・別 PC での開発継続手順

### 4.1 開発元 PC のツールチェイン（参考）
- **Compiler**: `g++.exe (MinGW-W64 x86_64-ucrt-posix-seh, built by Brecht Sanders, r8) 13.2.0` (`C:\Strawberry\c\bin\g++.exe`)
- **CMake / Ninja**: `cmake 3.29.2`, `ninja`
- **wxWidgets 3.2.6 (static)**: `C:\wxWidgets-3.2.6-src\lib\gcc_lib`

### 4.2 解決済みのビルド・リンク問題（再発防止メモ）
1. **日本語パス (`2026年\ソフトウェア開発`) での CMake/Ninja/MinGW Make 失敗**:
   - Windows CP932 環境で非 ASCII パスを渡すと Ninja が `manifest 'build.ninja' still dirty after 100 tries` で停止し、MinGW Makefiles も `DependInfo.cmake` エラーになる（8.3 短縮パスにも日本語が残るため回避不可）。
   - **対策**: [build.bat](../build.bat) で一時的に `subst V: "<repo>"` を張り、`V:/` からビルドして終了時に `subst V: /D` で解除する。
2. **`libuuid.a` と `liboleacc.a` のリンク順競合**:
   - `oleacc` が `uuid` より先にあると `multiple definition of 'IID_IAccessible'` が発生する。[CMakeLists.txt](../CMakeLists.txt) では **`uuid` を `oleacc` より前** に配置して解決済み。
3. **`wxGraphicsContext::Create(dc)` の基底クラス `wxDC&` 非対応**:
   - `plot_panel.cpp` では `wxDynamicCast` で `wxWindowDC` / `wxMemoryDC` へ分岐する `createGraphicsContext(wxDC&)` を使用。
4. **`--smoke-test` の終了コード**:
   - `wxApp::OnInit()` から `false` を返すと終了コード `-1` になるため、`OnInit()` は `true` を返し `OnRun()` をオーバーライドして `smokeTestOk_ ? 0 : 1` を返す実装にしている。
5. **別 PC（Dropbox 同期環境）での MSVC 混入防止（2026-12-09 追加）**:
   - 他 PC でのビルド時に Visual Studio / MSVC (`cl.exe` / `vc_x64_lib`) が選ばれたり、MSVC 由来の `build\CMakeCache.txt` が同期されてビルドが壊れる問題を防ぐため、[AGENTS.md](../AGENTS.md) に「全ライブラリ静的リンク・MinGW-w64 `g++` 必須・MSVC 禁止」を明文化した。
   - 併せて [CMakeLists.txt](../CMakeLists.txt) から MSVC 分岐を削除して Visual Studio ジェネレータ / `MSVC` / 非 MinGW コンパイラを `FATAL_ERROR` で拒否するようにし、[build.bat](../build.bat) でも Visual Studio フォールバックを削除して `gcc`/`g++` 明示指定および古い MSVC キャッシュ自動削除を追加した。
6. **NanoVNA-H / H4 ファームウェア更新と PC アプリ対応（2026-12-09 追加）**:
   - 実機 NanoVNA-H (`COM3` / `USB\VID_0483&PID_5740` / `STM32F072xB`) の既存 `v0.2.3-2-g8ac9166` (128 KB) を `firmware/nanovna-h-backup-v0.2.3.bin` へバックアップ後、`dfu-util 0.11` にて DiSlord `v1.2.46` (`firmware/NanoVNA.H.v1.2.46.bin`) へ更新した。
   - `serial_win32` / `nanovna_v2` / `main_frame` を拡張し、`VID_04B4&PID_0008` (NanoVNA V2 バイナリプロトコル) に加えて `VID_0483&PID_5740` (NanoVNA-H/H4 ChibiOS テキストシェル) を接続時に自動判別。接続時の `scan` usage 確認で `outmask` 対応版 (`scan ... 7`) と旧ファーム (`v0.4.0` 等: 3 引数 `scan` + `frequencies` / `data 0` / `data 1`) の双方へ自動対応し、101 点超の分割スイープおよび停止／切断時の `resume` 復帰を実装・実機確認した。
7. **LiteVNA 64 ファームウェア更新と IFBW 設定機能追加（2026-12-09 追加）**:
   - Zeenko 公式配布フォルダより **LiteVNA 64** 用最新ファームウェア (`firmware/liteVNA64-260713.bin`, `FW Version: v1.4.10`) を取得し、`flash_nanovna_v2.py` の SRAM/Flash 範囲を AT32F403A 向けに拡張して書き込み完了（`COM8` / `USB\VID_04B4&PID_0008\V1.0`）。
   - `MainFrame` のスイープ設定に **IFBW** (`Auto / 4000 Hz 〜 50 Hz`) を追加。LiteVNA / NanoVNA V2 ではレジスタ `0x40` (`REG_V2_AVERAGE_SETTING`: `1`〜`80`)、NanoVNA-H/H4 (`v1.x`) では `bandwidth <Hz>` コマンドへ自動切替し、`Auto` 選択時は接続時の初期値へ戻す設計とした。
8. **総合コードレビューに伴う信頼性・精度修正（2026-12-09 追加）**:
   - `vna_math`: UTF-8 日本語パス入出力 (`std::filesystem::u8path`)、全ストリームへの `std::locale::classic()` 適用、Touchstone インポート時の SOLT 二重適用防止 (`skipCalibration`)・`R <z0>` 反映・列数自動判別、`computeTdr()` の窓ゲイン正規化 (`winSum`) と非均一グリッドリサンプリングを実装。
   - `serial_win32` / `nanovna_v2`: `readExact()` / V2 バイナリセグメントへの即時キャンセル対応、`help` ベースの非侵襲 `bandwidth` 判定、`LiteVNA` ラベル判別を追加。
   - `plot_panel` / `main_frame`: `EVT_MOUSE_CAPTURE_LOST` ハンドリング、Shift+クリックでの M1〜M4 マルチマーカー追加・右クリック削除、`自動スケール` トグル、世代カウンタ (`workerGen_`) による遅延 `CallAfter` ガード、スミスチャート PNG 保存メニューを追加し、`.gitignore` を整備した。
9. **スタンドアロン MCP サーバー `NanoVNA_V2_MCP.exe` 追加（2026-12-09 追加）**:
   - 最小 RFC 8259 JSON パーサ/シリアライザ (`src/json_mini.hpp/.cpp`)、MCP JSON-RPC 2.0 サーバーコア (`src/mcp_server.hpp/.cpp`)、および Windows バイナリモード対応 stdio エントリポイント (`src/mcp_main.cpp`) を実装した。
   - `vna_core` を共有し、17 ツール（`list_ports` / `connect` / `sweep` / `get_trace` / `set_ifbw` / `capture_calibration` / `configure_calibration` / `save_calibration` / `load_calibration` / `measure_impedance` / `compute_tdr` / `configure_time_gate` / `import_touchstone` / `export_touchstone` / `export_csv` / `get_status` / `disconnect`）を公開する単一静的 `.exe` を `CMakeLists.txt` へ追加した。
10. **GUI 縦軸スケールのマニュアル設定機能追加（2026-12-10 追加）**:
   - `XYPlotPanel` に最終描画 Y1/Y2 範囲の取得と手動スケール異常値（`min >= max`、対数軸 `min <= 0` 等）保護ガードを追加した。
   - VNA タブ（Y1）、インピーダンスタブ（左Y1・右Y2 独立）、TDR タブ（Y1）に `Y自動` / `Y最小` / `Y最大` コントロールを追加し、手動切替時は直前の自動スケール範囲を初期値として引き継ぐよう実装した（表示形式・グラフモードごとに設定保持、`--smoke-test` で手動・縮退境界描画を検証済み）。

### 4.3 Dropbox 経由で別の PC で開発を再開する手順
1. **前提ツールを用意**: CMake (3.20+), MinGW-w64 (`g++`, UCRT 版推奨, Ninja または mingw32-make)。
2. **`build\` フォルダを必ず削除してからビルドする**:
   - Dropbox で同期された `build\CMakeCache.txt` や `build\build.ninja` には元 PC のコンパイラパスや `C:/wxWidgets-3.2.6-src` パスが記録されているため、**別 PC で最初にビルドする前に `build` フォルダを削除**すること。
3. **ビルド実行**:
   - リポジトリルートで `build.bat` を実行する（`C:\wxWidgets-3.2.6-src\lib\gcc_lib` が無ければ自動で `USE_FETCHCONTENT_WX=ON` となり、wxWidgets 3.2.6 を取得して静的ビルドする）。
   - 別パスにビルド済み wxWidgets がある場合は、手動で `subst V: .` のうえ `-DWX_ROOT="<path>"` を指定してもよい。
4. **動作確認**:
   - `.\build\vna_core_tests.exe`（単体テスト）
   - `.\build\vna_core_tests.exe --hardware`（NanoVNA V2 実機接続テスト）
   - `.\build\NanoVNA_V2_Analyzer.exe --smoke-test`（GUI スモークテスト）

---

## 5. 検証済みテスト結果 (2026-12-09 時点)

- **ビルド出力**:
  - `build\NanoVNA_V2_Analyzer.exe`: `14,256,886` バイト
  - `build\vna_core_tests.exe`: `3,458,809` バイト
- **静的リンク確認 (`objdump -p build\NanoVNA_V2_Analyzer.exe | Select-String "DLL Name"`)**:
  - Windows 標準システム DLL のみ（`ADVAPI32.dll`, `COMCTL32.dll`, `comdlg32.dll`, `GDI32.dll`, `KERNEL32.dll`, `api-ms-win-crt-*-l1-1-0.dll`, `ole32.dll`, `OLEACC.dll`, `OLEAUT32.dll`, `SETUPAPI.dll`, `SHELL32.dll`, `SHLWAPI.dll`, `USER32.dll`, `UxTheme.dll`, `VERSION.dll`, `WINSPOOL.DRV`）。`libgcc` / `libstdc++` / `libwinpthread` / `wx*.dll` への依存ゼロ。
- **単体＋実機テスト (`.\build\vna_core_tests.exe --hardware`)**: 終了コード `0`
  - `[PASS] SOLT calibration & .cal persistence`
  - `[PASS] Impedance (S11 Refl / S21 Series / S21 Shunt), LCR, Q/D, SRF=50.3305 MHz`
  - `[PASS] TDR (peak=2.99799 m) & Touchstone S2P roundtrip`
  - `[PASS] Time Domain Gating (rawPk1=0.398651, BP rej=-108.926 dB, Notch rej=-75.0331 dB)`
  - `[HW] Connected: variant=2 proto=1 hwRev=2 fw=1.3` (`COM7`)
  - `[HW] 11-pt sweep OK. Sample @ 100 MHz: S11=0.296889 dB, |Z|=495.49 Ohm`
  - `[PASS] Live NanoVNA V2 hardware test`
- **GUI スモークテスト (`.\build\NanoVNA_V2_Analyzer.exe --smoke-test`)**: 終了コード `0`（Bandpass/Notch ゲーティング描画、JA/EN 切替、`verifyLeftPaneLayoutForTest()` 含む）

---

## 6. 今後の拡張候補（Next Steps）

1. **実機校正済みデータでの部品実測検証**: 実際の抵抗・インダクタ・コンデンサ・水晶振動子を用いた OSL 校正〜LCR/SRF 測定精度の確認と、`S21 Series-Thru` / `Shunt-Thru` 治具測定の検証。
2. **設定永続化**: 前回接続ポート、周波数レンジ、最後に選択した言語（JA/EN）、$Z_0$、Port Extension の INI/JSON 保存。
3. **グラフ操作強化**: Y 軸手動スケール固定、マウスホイールズーム、複数マーカーの Δ（差分）表示、スミスチャート上への定 SWR 円追加設定。
4. **デバイス制御拡張**: NanoVNA V2 レジスタ `0x40` (Average) / `0x41` (LowFrequencyPower) 設定 UI、ファームウェア書き込み画面の統合。
