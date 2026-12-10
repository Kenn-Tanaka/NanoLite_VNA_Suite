# AGENTS.md — NanoLite VNA Suite (NanoVNA_V2) プロジェクト共通開発ルール

このリポジトリは Dropbox 経由で複数の Windows PC 間で共有・開発されます。  
すべての AI エージェントおよび開発者は、PC 環境の違いによって MSVC や動的リンクが混入するのを防ぐため、以下のルールを厳守してください。

---

## 1. コンパイラ方針（MinGW-w64 `g++` 必須 / MSVC 使用禁止）

- 本プロジェクトの C++17 アプリケーション（`NanoLiteVNA.exe` / `NanoLiteVNA_MCP.exe` / `vna_core_tests.exe`）は **必ず MinGW-w64 の `gcc` / `g++`**（UCRT x86_64 推奨）でビルドすること。
- **MSVC（`cl.exe`、Visual Studio ジェネレータ、`vcvars64.bat`、`vc_x64_lib` 等）は一切使用禁止**。
  - [CMakeLists.txt](CMakeLists.txt) には MSVC および Visual Studio ジェネレータを `FATAL_ERROR` で拒否するガードが入っている。これを削除したり、`if(MSVC)` 分岐を再追加したりしないこと。
  - [build.bat](build.bat) に Visual Studio / `cl.exe` フォールバックを追加しないこと。
- 手動で `cmake` を呼ぶ場合も、必ず `-G Ninja` または `-G "MinGW Makefiles"` と `-DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++` を明示すること（Windows 環境で CMake が MSVC を自動選択するのを防ぐため）。

---

## 2. ライブラリの静的リンク方針（完全スタンドアロン配布）

- 配布先 PC で外部ランタイム DLL や Python 環境なしに単一 `.exe` として動作させるため、**すべてのライブラリおよび C/C++ ランタイムを静的リンク**すること。
  - GCC/MinGW ランタイム: `-static -static-libgcc -static-libstdc++` を必須とする。
  - wxWidgets (3.2.6): 静的ライブラリ（事前ビルド済み `lib/gcc_lib/libwx*.a` / `lib/gcc_x64_lib/libwx*.a`、または FetchContent 時の `wxBUILD_SHARED=OFF`）のみを使用する。
  - Win32 システムライブラリ結合順（[CMakeLists.txt](CMakeLists.txt)）では、`uuid` を必ず `oleacc` より前に置くこと（MinGW での `multiple definition of 'IID_IAccessible'` 回避のため）。
- 出力バイナリ `NanoLiteVNA.exe`、`NanoLiteVNA_MCP.exe`、および `vna_core_tests.exe` のインポート DLL は **Windows 標準システム DLL のみ**でなければならない。
  - `libgcc_*.dll`、`libstdc++-*.dll`、`libwinpthread-*.dll`、`wx*.dll`、`VCRUNTIME*.dll`、`MSVCP*.dll` 等の非 Windows DLL 依存が発生した場合はビルド設定誤りとして即修正すること。
- C++ 本体（`src/` 配下）に Python や外部スクリプトランタイムへの依存を持ち込まないこと。

---

## 3. Dropbox マルチ PC・非 ASCII パスでのビルド手順

- リポジトリパスに日本語（非 ASCII 文字：`2026年\ソフトウェア開発`）が含まれるため、CMake / Ninja / MinGW Makefiles のパス問題を回避する一時ドライブ割り当て（`subst V:`）付き [build.bat](build.bat) を使ってビルドすること。
  ```cmd
  cmd /c build.bat
  ```
- 別 PC から Dropbox 同期直後にビルドする場合、`build\` に前 PC の `CMakeCache.txt` が残って構成エラーやコンパイラ不整合を起こすことがある。
  - [build.bat](build.bat) は MSVC 由来のキャッシュを検出すると自動で `build\` を削除するが、別 PC へ切り替えた初回やパス不整合時は手動でも `build\` を削除してからビルドすること。
- ビルド時には、`build\` フォルダに非圧縮の実行ファイル（`build\NanoLiteVNA.exe`、`build\NanoLiteVNA_MCP.exe`、`build\vna_core_tests.exe`）が出力されると同時に、`dist\` フォルダへ以下の 2 パッケージが自動生成される：
  - **`dist\NanoLite_VNA_Suite_win64.zip`**: バイナリ配布パッケージ（実行ファイル＋ドキュメント類＋サンプル校正キット JSON を同梱）
  - **`dist\NanoLite_VNA_Suite_builder.zip`**: 配布先ビルド用ビルダーパッケージ（MinGW-w64 / CMake 未導入の Windows 10/11 x64 PC でも純 ASCII パス `%LOCALAPPDATA%\NanoLiteVNA\toolchain` 等へポータブル版 MinGW-w64 UCRT x86_64 + CMake を自動取得して完全静的ビルドできる一式。手順書は [docs/BUILDER_GUIDE.md](docs/BUILDER_GUIDE.md)）
- ビルド中断時を含め、`subst <DRV>: /D` で一時仮想ドライブ（`V:` 等）が解除されていることを確認すること。

---

## 4. 検証チェックリスト（ビルド・変更後の必須確認）

コードやビルド設定を変更したら、必ず以下をすべて実行し、すべて成功（終了コード 0）することを確認する。

1. **MinGW 静的ビルド**
   ```cmd
   cmd /c build.bat
   ```
2. **静的リンク（DLL 依存）確認**
   ```powershell
   objdump -p build\NanoLiteVNA.exe | Select-String "DLL Name"
   ```
   ※ Windows 標準 DLL（`KERNEL32.dll`, `USER32.dll`, `GDI32.dll`, `ADVAPI32.dll`, `SHELL32.dll`, `COMCTL32.dll`, `COMDLG32.dll`, `ole32.dll`, `OLEAUT32.dll`, `SETUPAPI.dll`, `gdiplus.dll`, `UxTheme.dll`, `api-ms-win-crt-*.dll` / `msvcrt.dll` 等）のみであることを確認する。
3. **コア単体テスト**
   ```powershell
   .\build\vna_core_tests.exe
   ```
   （実機 USB 接続時：`.\build\vna_core_tests.exe --hardware`）
4. **GUI スモークテスト & 配布 ZIP 生成確認**
   ```powershell
   Start-Process -FilePath .\build\NanoLiteVNA.exe -ArgumentList "--smoke-test" -Wait -PassThru
   ```
   ※ `src/main_frame.cpp` の `verifyLeftPaneLayoutForTest()` による左ペインレイアウト回帰チェックを維持・通過させ、`dist\NanoLite_VNA_Suite_win64.zip` が最新バイナリで更新されていることを確認すること。

---

## 5. ハードウェア・ファームウェア参考情報

- 対象実機・ファームウェア（`NanoVNA V2_2` / `VID_04B4&PID_0008`、4.3 インチ液晶 `ILI9341`、DiSlord v1.3 ビルド記録）やこれまでの開発履歴は [docs/DEVELOPMENT_LOG.md](docs/DEVELOPMENT_LOG.md) を参照すること。
