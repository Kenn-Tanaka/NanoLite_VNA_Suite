# NanoLite VNA Suite (C++17 / wxWidgets Standalone VNA & Impedance Suite)

Windows 向けの単一静的実行ファイル（`NanoLiteVNA.exe` / `NanoLiteVNA_MCP.exe`）として動作する、NanoVNA 派生ハードウェア（NanoVNA V2 `S-A-A-2`・LiteVNA 62/64・NanoVNA-H / H4）対応の総合 VNA・インピーダンス測定スイートです。  
外部ランタイム DLL（MinGW / wxWidgets / Python 等）への依存なしに配布・実行でき、ビルド時には `build\` への非圧縮 `.exe` 出力と同時に `dist\NanoLite_VNA_Suite_win64.zip`（バイナリ配布パッケージ）および `dist\NanoLite_VNA_Suite_builder.zip`（MinGW 未導入 PC でもソースからビルド可能なスタンドアロン・ビルダーパッケージ）が自動生成されます。

---

## 主な機能 / Features

- **NanoVNA V2 & NanoVNA-H/H4 デュアルプロトコル自動制御** (Win32 API / SetupAPI による `VID_04B4&PID_0008` [V2] および `VID_0483&PID_5740` [H/H4] 自動検出・自動判別)
  - 新旧 NanoVNA-H ファームウェア両対応（DiSlord 等 `scan ... 7` 一括出力と `v0.2.x`–`v0.4.x` 旧 3 引数 `scan` + `frequencies` / `data 0` / `data 1` を自動判別し、本体ファーム更新なしで動作）
  - **IFBW 設定**（Auto / 4000 Hz 〜 50 Hz: LiteVNA / V2 はレジスタ `0x40`、NanoVNA-H/H4 は `bandwidth` コマンドを自動切替）
  - 201 点超 (V2) / 101 点超 (NanoVNA-H) の自動分割スイープ対応、平均化、シングル／連続測定、安全停止（切断・停止時に V2 USB モード解除および NanoVNA-H `resume` 復帰）
- **VNA 測定全般**
  - $S_{11} / S_{21}$ グラフ表示（LogMag, LinearMag, Phase, Unwrapped Phase, VSWR, Return Loss, Group Delay）および **縦軸（Y軸）自動／手動スケール設定**（VNA・LCR Y1/Y2・TDR 全グラフ対応）
  - **スミスチャート**（定抵抗・定リアクタンス円、VSWR=2 円、インタラクティブマーカー）
  - **高精度 VNA キャリブレーション**:
    - 1/2ポート SOLT 校正（電気長補正 Port Extension、`.cal` v1/v2 保存・読込）
    - **Keysight / NanoVNA-Saver 互換校正キット定義**（Open $C_0..C_3$・Short $L_0..L_3$ 3次多項式、任意 RLC Load、表皮効果損失オフセット線路、Enhanced Response Port 2 $e_{22}$ 補正、`85031B APC 7` / `85032F Type N` / `85033D/E 3.5 mm` プリセットおよびサンプル JSON 同梱）
    - **実測データ標準器 (Data-Based Standard)**（他 VNA 等の `.s1p`/`.s2p` 実測値読込・アンラップ極座標補間・基準 $Z_0$ 自動変換、校正済スイープの標準器登録）
    - **8項 TRL / マルチライン TRL / 低域 TRM フィクスチャ除去**（複数 Line 自動位相選択、順・逆反転測定による非対称2ポート完全 $2\times 2$ ディエンベディング）
  - リファレンストレース保存・重ね合わせ
  - **内蔵リファレンスマニュアル**: アプリ内メニュー「ヘルプ」→「リファレンスマニュアル (`F1`)」からスタンドアロン閲覧可能（文書版: [docs/REFERENCE_MANUAL.md](docs/REFERENCE_MANUAL.md) / [docs/REFERENCE_MANUAL_EN.md](docs/REFERENCE_MANUAL_EN.md)）
- **インピーダンス測定 (LCR アナライザ)**
  - 3 種類の測定方式: **S11 反射法** / **S21 直列スルー法** / **S21 シャントスルー法**
  - $|Z| \cdot \theta$（両対数）、$R_s / X_s$、$R_p / X_p$、$L_s / L_p / Q$、$C_s / C_p / D(\tan\delta)$ グラフと数値表示
  - **自己共振周波数 (SRF)** 自動検出
- **TDR（時間領域反射測定）＆タイムドメインゲーティング**:
  - IFFT（Rect / Hann / Blackman 窓、インパルス／ステップ／バンドパス包絡線応答、波長短縮率 VF 設定、ピーク位置検出）
  - **タイムドメインゲーティング**: Bandpass（抽出）/ Notch（除去）、窓形状 4 段階（Min / Normal / Wide / Max）、S11/S21/Both 対応、距離 (m) / 時間 (ns) 切替、帯域端正規化、**TDR グラフ上でのマウスドラッグ調整**、VNA タブでのゲート前後重ね表示
- **入出力**: Touchstone (`.s1p` / `.s2p`) インポート・エクスポート、CSV エクスポート、グラフ PNG 保存
- **UI 言語**: メニュー「言語 / Language」から **日本語 / English** をリアルタイム切替

---

## ビルド方法 / How to Build

Windows 上で日本語などの非 ASCII 文字を含むフォルダに配置されている場合でも確実にビルドできるよう、一時ドライブマッピング（`subst V:`）を使う [build.bat](build.bat) を同梱しています。

> [!NOTE]
> **コンパイラと開発ルール / Compiler Policy ([AGENTS.md](AGENTS.md))**:
> 本プロジェクトは **MinGW-w64 `g++` + 全ライブラリ静的リンク専用** です（MSVC / Visual Studio ジェネレータは `CMakeLists.txt` で禁止しています）。
> **Dropbox 等で別の PC に同期して再ビルドする場合**は、`build\` フォルダに元 PC のパスやキャッシュが残るため削除してから `build.bat` を実行してください（`build.bat` は古い MSVC キャッシュを検出した場合に自動で `build\` を削除します）。詳細な開発経緯・技術メモ・トラブルシュート記録は [docs/DEVELOPMENT_LOG.md](docs/DEVELOPMENT_LOG.md) にまとめています。

### 0. かんたんビルド＆配布パッケージ生成（推奨・MinGW 未導入環境も自動対応 / Recommended）
```cmd
build.bat
```
（またはビルダーパッケージ展開先でテストまで一括実行する **`setup_and_build.bat`**）

- **MinGW-w64 / CMake 未導入の Windows 10/11 (x64) PC でもそのまま実行可能**: システム `PATH` に x86_64 MinGW-w64 (`gcc`/`g++`/`windres`/`ninja`) または CMake が無い場合、[scripts/bootstrap_toolchain.ps1](scripts/bootstrap_toolchain.ps1) が純 ASCII ローカルパス（`%LOCALAPPDATA%\NanoLiteVNA\toolchain` または `C:\Users\Public\NanoLiteVNA\toolchain`）へポータブル版ツールチェーンを自動取得・展開し、wxWidgets 3.2.6 を含む全ライブラリを完全静的ビルドします（管理者権限不要・システム環境変数を変更しません）。
- **完全オフライン PC 向け事前キャッシュ**: オンライン PC で `prepare_offline_cache.bat` を実行して `toolchain_cache\` を同梱すれば、インターネット非接続 PC でもゼロからビルドできます（詳細は [docs/BUILDER_GUIDE.md](docs/BUILDER_GUIDE.md) を参照）。
- **生成される成果物**:
  - 非圧縮実行ファイル: `build\NanoLiteVNA.exe`（GUI 本体）、`build\NanoLiteVNA_MCP.exe`（MCP サーバー）、`build\vna_core_tests.exe`（テスト）
  - バイナリ配布パッケージ: `dist\NanoLite_VNA_Suite_win64.zip`（実行ファイル2種＋リファレンスマニュアル・MCP ガイド＋サンプル校正キット JSON 一式）
  - ビルダーパッケージ: `dist\NanoLite_VNA_Suite_builder.zip`（配布先 PC でソースから完全静的ビルドできる自己完結ソース＆自動ブートストラップ一式）

### 1. 事前ビルド済み静的 wxWidgets を使用する場合（本環境・ASCII パス上）
```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++ -DWX_ROOT="C:/wxWidgets-3.2.6-src"
cmake --build build -j
```

### 2. 配布先 PC で wxWidgets を含めてゼロから静的ビルドする場合
配布先 PC に CMake、MinGW-w64 (`gcc`/`g++`)、インターネット接続があれば、wxWidgets 3.2.6 ソースの取得と静的ビルドを CMake が自動実行します（非 ASCII パスの場合は `build.bat` をお使いください）:
```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++ -DUSE_FETCHCONTENT_WX=ON
cmake --build build -j
```
（※ `Ninja` がない場合は `-G "MinGW Makefiles"` と `mingw32-make` でもビルドできます）

---

## テスト実行 / Running Tests

```powershell
# 単体テスト (SOLT校正, インピーダンス計算, TDR, Touchstone I/O, MCP)
.\build\vna_core_tests.exe

# 実機テスト (接続済み NanoVNA V2 / LiteVNA / NanoVNA-H で自動認識・スイープ)
.\build\vna_core_tests.exe --hardware

# GUI スモークテスト (日英切替・オフスクリーン描画・内蔵マニュアル・アイコン確認)
.\build\NanoLiteVNA.exe --smoke-test
```

---

## MCP サーバー (`NanoLiteVNA_MCP.exe`)

本プロジェクトには、[build.bat](build.bat) で同時ビルドされる単一静的実行ファイル **`build\NanoLiteVNA_MCP.exe`**（stdio / JSON-RPC 2.0）が含まれています。GUI アプリ (`NanoLiteVNA.exe`) と同じ `vna_core` を共有しており、AI エージェントや MCP クライアントから以下 19 個のツールを直接利用できます。

- **詳細ガイド・クライアント設定例**: [docs/MCP_SERVER.md](docs/MCP_SERVER.md)（Antigravity / Claude Desktop / Cursor / VS Code / CLI 向け設定と全ツール一覧）
- **リファレンスマニュアル（校正理論・実測標準補間仕様）**: [docs/REFERENCE_MANUAL.md](docs/REFERENCE_MANUAL.md)

- **接続・設定**: `list_ports`, `connect`, `disconnect`, `get_status`, `set_ifbw`
- **測定・トレース**: `sweep`, `get_trace`
- **校正 (SOLT / Cal Kit / TRL)**: `capture_calibration`, `configure_calibration`, `configure_cal_kit`, `configure_trl`, `save_calibration`, `load_calibration`
- **解析**: `measure_impedance` (LCR / Q / D / SRF), `compute_tdr`, `configure_time_gate`
- **入出力**: `import_touchstone`, `export_touchstone`, `export_csv`

> [!NOTE]
> シリアルポートは排他利用のため、MCP サーバーから VNA 実機へ接続する際は `NanoLiteVNA.exe` 側の接続を切断（または終了）してください。

### MCP クライアント設定例 (`mcp_config.json` / `claude_desktop_config.json` / `.cursor/mcp.json`)

```json
{
  "mcpServers": {
    "nanolite-vna": {
      "command": "C:\\Users\\User\\Dropbox\\2026年\\ソフトウェア開発\\NanoVNA_V2\\build\\NanoLiteVNA_MCP.exe",
      "args": []
    }
  }
}
```

---

## ライセンス / License

- **MIT License** — `Copyright (c) 2026 Kenichiro Tanaka`（詳細は [LICENSE](LICENSE) を参照）
- 静的リンクされているサードパーティライブラリ（wxWidgets 3.2.6、IJG JPEG、LibTIFF、Expat、Tcl regex、libpng、zlib、MinGW-w64 ランタイム）の著作権・ライセンス表記は [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) に記載しています（*This software is based in part on the work of the Independent JPEG Group.*）。
