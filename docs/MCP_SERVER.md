# NanoLite VNA Suite — MCP サーバー利用・設定ガイド (Ver. 20261217.1)

`NanoLiteVNA_MCP.exe`（`--version` で `Ver. 20261217.1` を出力）は、GUI アプリケーション（`NanoLiteVNA.exe`）と同じ測定・解析コア（`vna_core`）を共有する、**完全静的リンクの単一実行ファイル（stdio / JSON-RPC 2.0）MCP サーバー**です。  
Python・Node.js・外部ランタイム DLL は一切不要で、対応する AI エージェントや IDE から USB 接続された VNA 実機および Touchstone / `.cal` ファイルを直接操作できます。

- **実行バイナリ**: `build\NanoLiteVNA_MCP.exe`（配布 ZIP `dist\NanoLite_VNA_Suite_win64.zip` 内にも同梱。ビルド手順は [README.md](../README.md) / [AGENTS.md](../AGENTS.md) を参照）
- **対応ハードウェア**:
  - **NanoVNA V2 (`S-A-A-2`) / LiteVNA 62・64**（バイナリプロトコル、`VID_04B4&PID_0008`、IFBW レジスタ `0x40`。※2022年以降の公式ロック版 FW を適用した `V2 Plus4 / Plus4 Pro` は独自スクランブルのため未対応）
  - **初代 NanoVNA / NanoVNA-H / H4**（ChibiOS テキストシェル、`VID_0483&PID_5740`、新旧ファームウェア両対応）
  - ※ 未対応・制限あり派生モデル（`NanoVNA-F V2/V3`、`SV4401A/SV6301A`、非シリアル通信の `LibreVNA` 等）とその理由の一覧は [REFERENCE_MANUAL.md](REFERENCE_MANUAL.md) 第 1.3 節を参照してください（`.s1p`/`.s2p` インポートによるオフライン解析は全モデルのデータで利用可能）。
- **MCP プロトコル**: `2024-11-05` / `2025-03-26` / `2025-06-18`（改行区切り JSON-RPC 2.0 および `Content-Length` フレーミング両対応）

---

## 1. クライアント別 MCP 設定例

各設定ファイルの `"command"` には、お使いの PC 上の `NanoLiteVNA_MCP.exe` の**絶対パス**を指定してください。  
JSON 内ではバックスラッシュを `\\` と二重にエスケープします（日本語ディレクトリ名 `2026年\ソフトウェア開発` もそのまま指定できます）。

### 1.1 Antigravity
- 設定ファイル: `C:\Users\<ユーザー名>\.gemini\antigravity\mcp_config.json`（UI の「MCP Servers / Manage MCP Servers」からも編集可能）

```json
{
  "mcpServers": {
    "nanovna": {
      "command": "C:\\Users\\User\\Dropbox\\2026年\\ソフトウェア開発\\NanoVNA_V2\\build\\NanoLiteVNA_MCP.exe",
      "args": []
    }
  }
}
```

### 1.2 Claude Desktop (Windows)
- 設定ファイル: `%APPDATA%\Claude\claude_desktop_config.json`

```json
{
  "mcpServers": {
    "nanovna": {
      "command": "C:\\Users\\User\\Dropbox\\2026年\\ソフトウェア開発\\NanoVNA_V2\\build\\NanoLiteVNA_MCP.exe",
      "args": []
    }
  }
}
```

### 1.3 Cursor
- 設定ファイル: プロジェクト内の `.cursor\mcp.json` または `%USERPROFILE%\.cursor\mcp.json`

```json
{
  "mcpServers": {
    "nanovna": {
      "command": "C:\\Users\\User\\Dropbox\\2026年\\ソフトウェア開発\\NanoVNA_V2\\build\\NanoLiteVNA_MCP.exe",
      "args": []
    }
  }
}
```

### 1.4 Visual Studio Code (GitHub Copilot MCP)
- 設定ファイル: ワークスペース内の `.vscode\mcp.json`

```json
{
  "servers": {
    "nanovna": {
      "type": "stdio",
      "command": "C:\\Users\\User\\Dropbox\\2026年\\ソフトウェア開発\\NanoVNA_V2\\build\\NanoLiteVNA_MCP.exe",
      "args": []
    }
  }
}
```

### 1.5 Claude Code CLI / Codex CLI
- **Claude Code CLI**（コマンド登録）:
  ```powershell
  claude mcp add nanovna -- "C:\Users\User\Dropbox\2026年\ソフトウェア開発\NanoVNA_V2\build\NanoLiteVNA_MCP.exe"
  ```
- **Codex CLI**（`%USERPROFILE%\.codex\config.toml`）:
  ```toml
  [mcp_servers.nanovna]
  command = "C:\\Users\\User\\Dropbox\\2026年\\ソフトウェア開発\\NanoVNA_V2\\build\\NanoLiteVNA_MCP.exe"
  args = []
  ```

---

## 2. 運用上の注意点（マルチ PC・COM ポート排他）

1. **別 PC へ同期した場合のパス変更**:  
   Dropbox ユーザー名が別の PC で異なる場合は、設定ファイル内の `"command"` をその PC での実際の配置パスに合わせて書き換えてください。
2. **COM ポートの排他制御**:  
   Windows のシリアルポートは 1 プロセス占有です。MCP クライアントから `connect` / `sweep` を実行する際は、GUI アプリ（`NanoLiteVNA.exe`）やターミナルソフト側で対象ポートを**切断（または終了）**しておいてください。接続中に別プロセスから開くと `Win32 error 5: アクセスが拒否されました` になります。
3. **オフライン解析のみの利用**:  
   `import_touchstone` / `load_calibration` / `measure_impedance` / `compute_tdr` / `configure_time_gate` / `get_trace` / `export_touchstone` / `export_csv` は、VNA 実機を接続しなくても単独で動作します。

---

## 3. 公開ツール一覧（全 22 ツール・4 チャネル対応）

`*` は必須パラメータです。測定・校正・解析・ファイル入出力系の各ツールはオプション引数 **`channel`（整数 `1`〜`4`、`get_trace` と `compute_tdr` では `vna_channel` も指定可、省略時は現在のアクティブチャネル）** を受け取り、`Ch1`〜`Ch4` に独立した測定データ・校正・ゲート設定を保持できます。

| カテゴリ | ツール名 | 主なパラメータ | 概要 |
|---|---|---|---|
| **接続** | `list_ports` | なし | COM ポート一覧と NanoVNA V2 / LiteVNA / NanoVNA-H 判定を返す |
| **接続** | `connect` | `port` (省略可) | 指定または自動検出された VNA へ接続し、機種・FW・セグメント上限等を返す |
| **接続** | `disconnect` | なし | VNA から切断し、本体側のスタンドアロンスイープを再開 (`resume` / USB 解除) |
| **状態** | `get_status` | `channel` (1..4, 省略可) | 接続状態・アクティブ Ch・対象 Ch の IFBW/掃引方式 (`sweep_spacing`)/校正/TRL/タイムゲート詳細および全 4 チャネルの一覧サマリ (`channels`) を取得 |
| **チャネル** | `configure_channel` | `channel` (1..4), `select`, `sweep_enabled`, `spacing` (`linear`/`log`), `copy_from` (1..4), `include_calibration`=true, `include_measurement`=false, `reset` | アクティブチャネルの切替、掃引方式 (`linear`/`log`) 設定、チャネル間の設定・校正データ複製、チャネル初期化を実行 |
| **IFBW** | `set_ifbw` | `ifbw_hz`*, `channel` (1..4) | IFBW を Hz 指定 (`0`=自動 / `4000`, `2000`, `1000`, `400`, `200`, `100`, `50` 等) し対象 Ch に保持 |
| **測定** | `sweep` | `start_mhz`*, `stop_mhz`*, `points`=101, `averages`=1, `ifbw_hz`, `spacing` (`linear`/`log`), `z0_ohm`, `max_samples`=21, `channel` (1..4) | 対象 Ch で S11/S21 スイープ（線形または擬似対数）を実行し、校正＋TRL＋ゲート適用後のサマリとサンプル点を返す |
| **トレース** | `get_trace` | `vna_channel` (1..4), `s_param` / `channel` (`s11`/`s21`), `format` (`log_mag`/`linear_mag`/`phase_deg`/`unwrapped_phase_deg`/`vswr`/`return_loss`/`group_delay_ns`), `ungated`, `query_freq_mhz`, `max_points`=51 | 対象 Ch の任意の表示形式トレースや指定周波数近傍の値を取得 |
| **校正** | `capture_calibration` | `standard`* (`open`/`short`/`load`/`isolation`/`thru`), `start_mhz`, `stop_mhz`, `points`, `averages`, `ifbw_hz`, `spacing` (`linear`/`log`), `channel` (1..4) | 各標準器を測定して対象 Ch の SOLT 校正標準として登録（Thru S11 も同時保存） |
| **校正** | `configure_calibration` | `enabled`, `port_extension_ps`, `z0_ohm`, `reset`, `channel` (1..4) | 対象 Ch の校正適用 ON/OFF、電気長補正 (ps)、基準 $Z_0$ 設定、校正リセット |
| **校正キット** | `configure_cal_kit` | `preset` (`ideal`/`85031B`/`85032F`/`85033E`), `load_path`, `save_path`, `gender` (`NONE`/`MALE`/`FEMALE`), `enhanced_response`, `standard` (`open`/`short`/`load`/`thru`), `source` (`ideal`/`parametric`/`data_based`), `c0_ff`..`c3_e45`, `l0_ph`..`l3_e42`, `data_file`, `register_current_sweep`, `channel` (1..4) 等 | Keysight / NanoVNA-Saver 互換の非理想校正キット定義（[Keysight_85031B_APC7.calkit.json](../calkits/Keysight_85031B_APC7.calkit.json), [Keysight_85032F_TypeN_50.calkit.json](../calkits/Keysight_85032F_TypeN_50.calkit.json) 等）や Touchstone 実測データ標準器を設定 |
| **TRL校正** | `configure_trl` | `enabled`, `tier_mode` (`tier2_after_solt`/`tier1_direct`), `dut_mode` (`one_port_ch0`/`symmetric_two_port`/`full_two_port`), `reflect_sign`, `thru_delay_ps`, `capture_standard` (`thru`/`reflect1`/`reflect2`/`line`/`match`/`dut_forward`/`dut_reverse`), `capture_source`, `touchstone_path`, `line_delay_ps`, `solve`, `export_full_2port_path`, `channel` (1..4) | 8項 TRL / マルチライン TRL / 低域 TRM フィクスチャ除去、および順・逆反転測定による完全 2×2 S 行列ディエンベディング |
| **校正保存** | `save_calibration` | `path`*, `channel` (1..4) | 対象 Ch の SOLT・校正キット・TRL 校正データを `.cal` (v2) へ保存（UTF-8 日本語パス対応） |
| **校正読込** | `load_calibration` | `path`*, `channel` (1..4) | `.cal` (v1/v2) から対象 Ch へ校正データを読み込み再適用 |
| **LCR** | `measure_impedance` | `method` (`s11_reflection`/`s21_series_thru`/`s21_shunt_thru`), `z0_ohm`, `query_freq_mhz`, `max_points`=21, `channel` (1..4) | $\|Z\|, \theta, R_s/X_s, L_s/C_s, R_p/X_p, L_p/C_p, Q, D$ と自己共振周波数 (SRF) を算出 |
| **TDR** | `compute_tdr` | `vna_channel` (1..4), `s_param` / `channel` (`s11`/`s21`), `velocity_factor`=0.66, `window` (`hann`/`rectangular`/`blackman`), `ungated`, `max_points`=31 | インパルス／ステップ／バンドパス包絡線とピーク距離・時間を算出 |
| **ゲート** | `configure_time_gate` | `enabled`, `mode` (`bandpass`/`notch`), `shape` (`minimum`/`normal`/`wide`/`maximum`), `target` (`s11`/`s21`/`both`), `unit` (`distance_m`/`time_ns`), `start_value`, `stop_value`, `velocity_factor`, `edge_renormalize`, `channel` (1..4) | タイムドメインゲートを対象 Ch に設定し測定データへ即適用 |
| **I/O** | `import_touchstone` | `path`*, `channel` (1..4) | `.s1p` / `.s2p` を対象 Ch に読込（二重校正防止有効、ファイル内の `R <z0>` 反映） |
| **I/O** | `export_touchstone` | `path`*, `format` (`s1p`/`s2p`), `channel` (1..4) | 対象 Ch の校正・ゲート適用済みデータを Touchstone 形式で保存 |
| **I/O** | `export_csv` | `path`*, `impedance_method`, `channel` (1..4) | 対象 Ch の S パラメータとインピーダンス・LCR 列を CSV 保存 |
| **状態保存** | `save_state` | `path`*, `scope` (`full`[既定] / `calibration_only` / `settings_only`) | 全 4 チャネルの設定および／または校正済み状態（SOLT/CalKit/TRL/PortExt）を GUI 互換 `.vnas.json` / `.vnacal.json` へ保存 |
| **状態呼出** | `load_state` | `path`*, `mode` (`auto`[既定] / `full` / `calibration_only` / `settings_only`) | GUI または MCP で保存した `.vnas.json` / `.vnacal.json` から全 4 Ch の設定・校正済み状態を再校正なしで呼び戻し |

---

## 4. 利用例（AI への指示イメージ）

1. **アンテナ・フィルタの実機測定**:
   > 「`nanovna` で `connect` して、140〜150 MHz を 201 点・IFBW 400 Hz でスイープし、VSWR が最小になる周波数と S11 Return Loss を教えて。」
2. **インダクタ・コンデンサの自己共振測定**:
   > 「LiteVNA で 1〜300 MHz を測定して、`s11_reflection` で 50 MHz 付近の Ls / Q と SRF を計算して。」
3. **ケーブルの障害点探索とタイムドメインゲーティング**:
   > 「50〜1500 MHz を 201 点・VF=0.66 で TDR を計算し、1.0 m〜2.0 m を `bandpass` ゲートで抽出して `.s1p` に保存して。」
4. **Keysight 校正キット定義とマルチライン TRL フィクスチャ除去**:
   > 「`calkits/Keysight_85032F_TypeN_50.calkit.json` を `MALE` 標準で読み込んで SOLT 校正を適用したあと、基板上の Thru / Reflect / Line 1 / Line 2 から Tier-2 マルチライン TRL を解いて DUT のフィクスチャをディエンベッドして。」

---

## 5. 単体疎通テストコマンド（手動確認用）

MCP クライアントを介さず PowerShell から直接 `initialize` ＋ `tools/list` 応答を確認する例:

```powershell
$reqs = @(
  '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-03-26"}}',
  '{"jsonrpc":"2.0","method":"notifications/initialized"}',
  '{"jsonrpc":"2.0","id":2,"method":"tools/list"}'
) -join "`n"
"$reqs`n" | .\build\NanoLiteVNA_MCP.exe
```
