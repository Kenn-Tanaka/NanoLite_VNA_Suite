# NanoLite VNA Suite — ビルダーパッケージ利用ガイド (Builder Guide)

本書は、ビルダーパッケージ **`NanoLite_VNA_Suite_builder.zip`** を用いて、**MinGW-w64・CMake・Ninja・wxWidgets が一切インストールされていない配布先 Windows PC** で `NanoLiteVNA.exe`（GUI 本体）、`NanoLiteVNA_MCP.exe`（MCP サーバー）、および配布用バイナリ ZIP（`dist\NanoLite_VNA_Suite_win64.zip`）をソースコードからビルドする手順を説明します。

---

## 1. 動作要件（配布先ビルド環境）

| 項目 | 要件 |
|---|---|
| **対応 OS** | Windows 10 (Version 1803 以降) または Windows 11 (64-bit / x64) |
| **事前インストール** | **不要**（MinGW-w64、CMake、Visual Studio、Python、Git、7-Zip 等すべて不要） |
| **管理者権限** | **不要**（システム環境変数 `PATH` やレジストリを一切変更しません） |
| **空きディスク容量** | 約 **2.5 GB** 以上（ポータブル MinGW-w64・CMake の展開および wxWidgets 3.2.6 静的ビルド中間ファイル用） |
| **ネットワーク接続** | 初回ビルド時のみインターネット接続（HTTPS / GitHub Releases から公式アーカイブを自動取得）。※完全オフライン PC 向け手順も後述のセクション 4 で対応 |

---

## 2. 最短ワンクリックビルド手順（MinGW 未導入 PC 対応）

1. **`NanoLite_VNA_Suite_builder.zip` を任意のフォルダに展開**します。
   - 日本語や空白を含むパス（例：`C:\Users\山田太郎\デスクトップ\NanoLite_VNA_Suite_builder`）でもそのまま動作します（ビルド中のみ空きドライブ文字 `V:` 等へ一時 `subst` マッピングを行い、Windows の 260 文字パス上限や非 ASCII パス問題を自動回避します）。
2. 展開したフォルダ内の **`setup_and_build.bat`** をダブルクリック（またはコマンドプロンプト／PowerShell から実行）します。
   ```cmd
   setup_and_build.bat
   ```
3. 初回のみ以下が**全自動でローカル環境へセットアップ・静的ビルド**されます（システム環境変数やレジストリは一切汚しません）：
   - `%LOCALAPPDATA%\NanoLiteVNA\toolchain\mingw64\`（Windows ユーザー名に日本語等が含まれる場合は自動的に ASCII パス `C:\Users\Public\NanoLiteVNA\toolchain\mingw64\` を選択）— ポータブル **WinLibs MinGW-w64 UCRT x86_64**（`gcc`, `g++`, `windres`, `ninja`, `cmake`, `mingw32-make`, `objdump` 同梱）。※ GCC / `ld.exe` が日本語パス配下にあると内部の `GetFinalPathNameByHandleW` 解決によりリンクエラーとなる問題を防ぐため、ツールチェーン本体は常に純 ASCII パスへ展開されます。
   - `build\_deps\wxwidgets-src\` — **wxWidgets 3.2.6** 公式ソースの自動取得と必要モジュール（`base`, `core`, `adv`, `html` + 組込画像ライブラリ）のみの高速静的ビルド
   - アプリ本体・MCP サーバー・単体テストのビルド、および **単体テスト (`vna_core_tests.exe`) と GUI スモークテスト (`NanoLiteVNA.exe --smoke-test`) の自動検証**

4. `[SUCCESS] Build and verification completed successfully!` と表示されれば完了です。

### 生成される成果物

- `build\NanoLiteVNA.exe` — 完全スタンドアロン GUI アプリケーション（非圧縮・外部 DLL 不要）
- `build\NanoLiteVNA_MCP.exe` — 完全スタンドアロン MCP サーバー（非圧縮・外部 DLL 不要）
- `build\vna_core_tests.exe` — コア単体テスト＆実機接続テスト実行ファイル
- `dist\NanoLite_VNA_Suite_win64.zip` — 他 PC へそのまま配布できる実行ファイル＋マニュアル＋サンプル校正キット JSON 同梱パッケージ
- `dist\NanoLite_VNA_Suite_builder.zip` — 再現ビルド用ビルダーパッケージ

> [!TIP]
> 2 回目以降のビルドでは `.toolchain\` と `build\` 内のビルド済み静的 wxWidgets がそのまま再利用されるため、`build.bat` の実行は数秒で完了します。

---

## 3. コマンドラインオプション（`build.bat` / `setup_and_build.bat`）

コマンドプロンプトや PowerShell から以下のオプションを指定できます。

```cmd
REM 通常ビルド（システムに x86_64 MinGW-w64 / CMake があれば利用し、無ければ .toolchain\ へ自動取得）
build.bat

REM ビルド後に単体テストと GUI スモークテストを自動実行
build.bat --test

REM システムに導入済みのコンパイラや C:\wxWidgets-* を無視し、完全に .toolchain\ + FetchContent のみでクリーン検証ビルド
build.bat --portable --test

REM build\ キャッシュを削除してフルリビルド
build.bat --clean

REM バッチ終了時のキー入力待ちを省略（CI / 自動スクリプト向け）
setup_and_build.bat --no-pause
```

---

## 4. 完全オフライン（インターネット非接続）PC でビルドする場合

社内閉域網や測定室など、インターネットに接続できない PC でソースからビルドしたい場合は、以下の手順で行えます。

1. **インターネットに接続できる Windows PC** で `NanoLite_VNA_Suite_builder.zip` を展開し、同梱の **`prepare_offline_cache.bat`** を実行します：
   ```cmd
   prepare_offline_cache.bat
   ```
   これにより、`toolchain_cache\` フォルダに以下の公式アーカイブ（合計約 260 MB）が事前ダウンロードされます：
   - `winlibs-x86_64-posix-seh-gcc-14.3.0-mingw-w64ucrt-12.0.0-r1.zip`（GCC 14.3.0 + MinGW-w64 UCRT + Ninja + CMake 同梱）
   - `wxWidgets-3.2.6.tar.bz2`
2. **`toolchain_cache\` を含むフォルダ一式**を USB メモリ等でオフライン PC へコピーします。
3. **オフライン PC** で `setup_and_build.bat`（または `build.bat`）を実行します。
   - ブートストラップスクリプトおよび CMake が `toolchain_cache\` 内のローカルアーカイブを自動検出し、**ネットワーク通信ゼロで MinGW-w64・CMake・wxWidgets 3.2.6 の展開と完全静的ビルドを完了**します。

---

## 5. コンパイラ方針と静的リンク検証

- 本プロジェクトは配布先での DLL 欠落やランタイム不整合を防ぐため、**MinGW-w64 `gcc` / `g++` + 全ライブラリ完全静的リンク (`-static -static-libgcc -static-libstdc++`, `wxBUILD_SHARED=OFF`) 専用**です。
- Visual Studio / MSVC (`cl.exe`) は意図的に無効化しています（システムに Visual Studio がインストールされている PC でも、`build.bat` は MSVC を使わずポータブル MinGW-w64 を自動構成してビルドします）。
- ビルド後に外部 DLL 依存が無いことを確認するには、以下を実行してください：
  ```powershell
  & "$env:LOCALAPPDATA\NanoLiteVNA\toolchain\mingw64\bin\objdump.exe" -p .\build\NanoLiteVNA.exe | Select-String "DLL Name"
  ```
  Windows OS 標準システム DLL（`KERNEL32.dll`, `USER32.dll`, `GDI32.dll`, `SETUPAPI.dll`, `gdiplus.dll`, `api-ms-win-crt-*.dll` / `msvcrt.dll` 等）のみが表示されます。

---

## 6. トラブルシューティング

- **プロキシ環境でダウンロードに失敗する場合**:
  Windows 環境変数 `HTTPS_PROXY` を設定してからコマンドプロンプトで `build.bat` を実行するか、別 PC で `prepare_offline_cache.bat` を実行して `toolchain_cache\` をコピーしてください。
- **ビルド途中で中断・別フォルダへ移動した後に再ビルドしたい場合**:
  `build.bat --clean` を実行すると古い CMake キャッシュが自動削除されます（ポータブルツールチェーンは再ダウンロード不要でそのまま利用されます）。
- **ツールチェーン自体を最初から取得し直したい場合**:
  `%LOCALAPPDATA%\NanoLiteVNA\toolchain`（または `C:\Users\Public\NanoLiteVNA\toolchain`）フォルダを削除してから `setup_and_build.bat` を再実行してください。
