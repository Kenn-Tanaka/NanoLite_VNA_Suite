# NanoLite VNA Suite — Reference Manual

This manual documents **NanoLite VNA Suite** (`NanoLiteVNA.exe`) and its companion stdio MCP server (`NanoLiteVNA_MCP.exe`).  
Special emphasis is placed on **VNA calibration methods (Ideal SOLT, Keysight / NanoVNA-Saver compatible Calibration Kits, Enhanced Response, Data-Based measured standards, and TRL / Multiline TRL / TRM de-embedding)** and how measured standard datasets are interpolated and renormalized.

---

## 1. Overview & Supported Hardware

### 1.1 Key Architecture

- **100% Standalone Single Executable**: Statically linked with C++17, wxWidgets, and the MinGW runtime—no external DLLs or Python runtime required. This manual is compiled directly into `NanoLiteVNA.exe`, so it is always accessible via **Help -> Reference Manual... (`F1`)** even when distributing only the `.exe`.
- **Real-Time Bilingual UI**: Instant switching between Japanese and English under the **Language** menu.
- **Companion MCP Server**: `NanoLiteVNA_MCP.exe` shares the exact `vna_core` engine and exposes 19 JSON-RPC 2.0 tools for AI-driven VNA automation.

### 1.2 Supported VNA Devices

| Device Family | USB VID/PID | Protocol | Max Native Segment | IFBW Control |
|---|---|---|---|---|
| **NanoVNA V2 (S-A-A-2 / V2_2 / Plus / Plus4)** | `VID_04B4&PID_0008` | V2 Binary FIFO | 201 pts (auto-segmented beyond) | Register `0x40` |
| **LiteVNA 62 / LiteVNA 64** | `VID_04B4&PID_0008` | V2 Binary FIFO | 201 pts (up to 4001 pts segmented) | Register `0x40` |
| **NanoVNA-H** (Legacy v0.2–v0.4 & DiSlord v1.x) | `VID_0483&PID_5740` | ChibiOS Text Shell | 101 pts (auto-segmented) | `bandwidth` command |
| **NanoVNA-H4** | `VID_0483&PID_5740` | ChibiOS Text Shell | 401 pts (auto-segmented) | `bandwidth` command |

---

## 2. Connection, Sweep Settings & IFBW Control

- **Connection & Safe Disconnect**: Click **Refresh** to auto-detect VNA COM ports, then **Connect**. On **Disconnect** (or sweep stop / exit), USB data mode is exited (`0x26 = 0x02` on V2/LiteVNA; `resume` on NanoVNA-H) so standalone LCD sweeping resumes cleanly.
- **Start/Stop & Center/Span**: Bidirectionally synchronized on focus change.
- **Points (2–4001) & Averages (1–100)**: Sweeps exceeding native device segment limits are automatically partitioned and stitched seamlessly.
- **IFBW (`Auto` / `4000 Hz` down to `50 Hz`)**: Lower IFBW improves dynamic range and lowers the noise floor at the expense of sweep speed. On V2/LiteVNA hardware, register `0x40` is synchronized inside USB data mode with a 1-record barrier so the very first sweep after an IFBW change is free of mid-sweep FIFO resets.

---

## 3. VNA Calibration Pipeline & Methods Overview

### 3.1 Signal Processing Order

For live measurements (`skipCalibration == false`), corrections are applied in the following strict order:

1. **Tier-1 Calibration (SOL / Generalized SOLT / Enhanced Response)** using the active Calibration Kit definition (`Ideal`, `Parametric`, or `Data-Based`).
2. **TRL / Multiline TRL / Low-Frequency TRM De-embedding** (either **Tier-2** on top of Tier-1 SOLT, or **Tier-1 Direct** on raw data).
3. **Port Extension** phase shift: $S_{11} \leftarrow S_{11} e^{+j 4\pi f \tau_{\text{ext}}}$ where $\tau_{\text{ext}}$ is the one-way electrical delay in picoseconds.
4. **Time Domain Gating** (Bandpass or Notch filtering on calibrated spectra).

### 3.2 Comparison of Calibration Methods

| Method | Required Standards | Corrected Error Terms | Recommended Use Case |
|---|---|---|---|
| **1-Port Ideal SOL** | Open, Short, Load | $e_{00}$ (directivity), $e_{11}$ (source match), $e_{10}e_{01}$ (reflection tracking) | Low-frequency (< a few hundred MHz) 1-port antenna / LCR checks |
| **Generalized SOLT (Non-Ideal Cal Kit)** | O, S, L, (Iso), Thru + Kit model | Above 3 terms + standard fringing $C(f)$ / residual $L(f)$ / offset delay & skin-effect loss + $e_{30}, e_{10}e_{32}$ | Accurate coaxial measurements up to 6+ GHz (SMA / 3.5 mm / Type-N / APC-7) |
| **Enhanced Response SOLT** | Above SOLT (auto-records Thru $S_{11}$) | Above SOLT + **Port 2 load match $e_{22}$ during Thru** + **Port 1 source-match $e_{11}$ interaction** | Minimizing $S_{21}$ mismatch ripple on 3-receiver VNAs (NanoVNA / LiteVNA) |
| **Data-Based SOLT** | `.s1p` / `.s2p` characterized standards | Arbitrary measured frequency response of custom or lab-characterized standards | Adapter-tip calibration or standards measured on a reference VNA |
| **Tier-2 TRL / Multiline TRL (+TRM)** | PCB Thru, Reflect, Line 1..4 (, Match) after SOLT | Full 8-term Left/Right fixture error boxes $(\mathbf{X}, \mathbf{Z})$ up to DUT reference planes | On-board PCB filter, amplifier, RF IC, and SMD package-plane characterization |

---

## 4. Non-Ideal Calibration Kit Models (Keysight / NanoVNA-Saver Compatible)

### 4.1 Offset Transmission Line Model (Skin-Effect Loss)

Each standard's offset transmission line is defined by one-way **Offset Delay** $\tau$ [ps], **Offset Loss** $L_{\text{loss}}$ [GΩ/s at 1 GHz], and **Offset $Z_0$** $Z_{\text{off}}$ [Ω]:

$$\alpha\ell = \frac{(L_{\text{loss}}\cdot 10^9)\,\tau}{2 Z_{\text{off}}}\sqrt{\frac{f}{10^9}}, \qquad \beta\ell = 2\pi f \tau + \alpha\ell$$

$$Z_{\text{skin}}(f) = \frac{L_{\text{loss}}\cdot 10^9}{4\pi f}\sqrt{\frac{f}{10^9}}, \qquad Z_c(f) = (Z_{\text{off}} + Z_{\text{skin}}) - j\,Z_{\text{skin}}$$

With interface reflection $\Gamma_1 = \frac{Z_c - Z_{\text{ref}}}{Z_c + Z_{\text{ref}}}$ and termination reflection $\Gamma_T = \frac{Z_T - Z_c}{Z_T + Z_c}$, the exact input reflection at the calibration plane is:

$$\Gamma_{\text{std}}(f) = \frac{\Gamma_1 + \Gamma_T e^{-2\gamma\ell}}{1 + \Gamma_1 \Gamma_T e^{-2\gamma\ell}}$$

When `Offset Delay = 0 ps` (e.g., Keysight 85031B APC-7 Broadband Load and Short), $e^{-2\gamma\ell} = 1$ and $Z_c$ cancels identically, yielding exact $\Gamma_{\text{Load}} = 0$ and $\Gamma_{\text{Short}} = -1$.

### 4.2 Polynomial & RLC Terminations

- **Open Capacitance**: $C(f) = C_0\cdot 10^{-15} + C_1\cdot 10^{-27} f + C_2\cdot 10^{-36} f^2 + C_3\cdot 10^{-45} f^3$ [F], $Z_T = \frac{1}{j 2\pi f C(f)}$.
- **Short Inductance**: $L(f) = L_0\cdot 10^{-12} + L_1\cdot 10^{-24} f + L_2\cdot 10^{-33} f^2 + L_3\cdot 10^{-42} f^3$ [H], $Z_T = j 2\pi f L(f)$.
- **Load**: Broadband matched $Z_T = Z_{\text{off}}$, or arbitrary RLC model $Z_T = \frac{R}{1 + j 2\pi f R C} + j 2\pi f L$.
- **Non-Ideal Thru**: Full symmetric 2-port S-matrix $(T_{11}, T_{21}, T_{12}, T_{22})$ of the lossy offset line.

### 4.3 Generalized $3\times 3$ Complex SOL Solver & Enhanced Response

At each frequency, $(e_{00}, e_{11}, \Delta_e)$ is solved via partial-pivoting Gaussian elimination from the exact system $e_{00} + \Gamma_k M_k e_{11} - \Gamma_k \Delta_e = M_k$ ($k \in \{O, S, L\}$), with $e_{10}e_{01} = e_{00}e_{11} - \Delta_e$.  
When **Enhanced Response** is enabled, Port 2 load match $e_{22}$ is extracted from the 1-port-corrected Thru reflection $\Gamma_{\text{in,Thru}}$, removing Thru mismatch ripple from $e_{10}e_{32}$ and compensating Port 1 source-match interaction via $S_{21} = \frac{(M_{21} - e_{30})(1 - e_{11}\Gamma_{\text{in,DUT}})}{e_{10}e_{32}}$.

### 4.4 Standard Gender Selection Rule (`-M-` vs `-F-`)

For sexed kits (`Keysight 85032F Type N`, `85033D/E 3.5 mm (SMA)`), select **the gender of the physical calibration standard attached to your test port**:
- Female test port cable -> attaches a **Male (`-M-`)** standard -> select **`Male Standards (-M-)`**.
- Male test port cable -> attaches a **Female (`-F-`)** standard -> select **`Female Standards (-F-)`**.

---

## 5. Data-Based Calibration Standards (Handling Measured Standards)

### 5.1 Registering Measured Standards

In **Cal Kit / TRL... -> Tab 1**, select Open, Short, Load, or Thru and either:
1. Click **Load Touchstone (.s1p/.s2p)...** to import characterization data measured on another VNA (`Hz`/`kHz`/`MHz`/`GHz`, `RI`/`MA`/`DB`, and `# ... R <Z0>` are parsed automatically).
2. Click **Register Current Calibrated Sweep** to turn a live calibrated measurement into a reusable Data-Based standard (and export it via **Export Standard Touchstone...** at full 15-digit precision).

### 5.2 Frequency Grid Mismatch Handling (Interpolation & Out-of-Range Clamping)

When the Touchstone file's frequency points $(f_0, \dots, f_{M-1})$ do not coincide with the calibration/measurement sweep frequencies:

1. **Within Measured Span ($f_{\min} \le f \le f_{\max}$) — Unwrapped Polar Linear Interpolation**:
   - Interpolating Cartesian `(Re, Im)` directly across a rotating high-reflection standard ($|\Gamma| \approx 1$) cuts across the **chord** of the unit circle, introducing artificial magnitude loss between sample points.
   - Instead, for $|v_k| \ge 10^{-4}$ and $|v_{k+1}| \ge 10^{-4}$ (fraction $t = \frac{f - f_k}{f_{k+1} - f_k}$), magnitude and shortest-arc unwrapped phase difference $\Delta\theta = \operatorname{remainder}(\arg v_{k+1} - \arg v_k,\, 2\pi)$ are interpolated independently:
     $$|v(f)| = (1 - t)|v_k| + t|v_{k+1}|, \qquad \arg v(f) = \arg v_k + t\,\Delta\theta$$
   - **Near-Zero Fallback ($|v_k| < 10^{-4}$ or $|v_{k+1}| < 10^{-4}$)**: Near matched loads ($\Gamma \approx 0$) where phase angle is noise-dominated, interpolation automatically switches to Cartesian linear blending $(1 - t)v_k + t v_{k+1}$.
   - **Sampling Guideline**: Shortest-arc phase unwrapping requires $< 180^\circ$ phase rotation between adjacent Touchstone points ($< 45^\circ$ per step recommended for long offset standards).
2. **Outside Measured Span ($f < f_{\min}$ or $f > f_{\max}$) — Endpoint Clamping & Warning**:
   - Values are clamped to $v(f_{\min})$ or $v(f_{\max})$ rather than linearly extrapolated (preventing non-passive $|\Gamma| > 1$ divergence), and a range warning is surfaced on the left-pane calibration status tooltip. Always ensure Data-Based files span your entire sweep range.

### 5.3 Automatic Reference Impedance ($Z_0$) Renormalization

If a Touchstone standard was measured at $Z_{\text{file}}$ (e.g., `# MHz S RI R 75`) while the VNA reference impedance is $Z_{\text{sys}}$ (e.g., $50\,\Omega$), the interpolated standard is automatically renormalized via $r = \frac{Z_{\text{sys}} - Z_{\text{file}}}{Z_{\text{sys}} + Z_{\text{file}}}$:
- **1-Port**: $\Gamma_{\text{new}} = \frac{\Gamma_{\text{file}} - r}{1 - r\,\Gamma_{\text{file}}}$
- **2-Port Thru**: $\mathbf{S}_{\text{new}} = (\mathbf{S}_{\text{file}} - r\mathbf{I})(\mathbf{I} - r\mathbf{S}_{\text{file}})^{-1}$

---

## 6. TRL / Multiline TRL / Low-Frequency TRM Calibration

### 6.1 8-Term Error-Box Solver & Tier Modes

Using wave cascading matrices $\mathbf{M} = \mathbf{X}\,\mathbf{T}_{\text{DUT}}\,\mathbf{Z}^{-1}$, the Engen-Hoer eigenvalue formulation solves Left/Right fixture boxes $(\mathbf{X}, \mathbf{Z})$, complex propagation $e^{-\gamma\Delta\ell}$, and the unknown Reflect coefficient $\Gamma_R(f)$ without requiring known Line loss or exact Open/Short reactance.

- **Tier-2 Fixture De-embedding (after SOLT — Recommended)**: Perform coaxial SOLT first, then capture PCB TRL standards to remove fixture launches cleanly on 3-receiver VNAs.
- **Tier-1 Direct 8-Term TRL**: Solves TRL directly on uncalibrated raw data or imported `.s2p` files.

### 6.2 Multiline TRL & Low-Frequency TRM Match Fallback

- **Multiline TRL (1–4 Lines)**: A single Line becomes singular near $\Delta\theta = 0^\circ$ or $180^\circ$ ($n\lambda/2$). When multiple Lines with different delays are registered, the solver automatically selects at each frequency the Line maximizing phase margin $\min(|\Delta\theta|, 180^\circ - |\Delta\theta|)$.
- **Low-Frequency Match (TRM)**: When an optional **Low-Freq Match** standard is provided, any low-frequency point where all Lines fall below $20^\circ$ phase margin automatically switches to the exact **TRM (Thru-Reflect-Match)** equations, extending coverage down toward DC.
- **Thru Delay (`0 ps` vs `> 0 ps`)**: `0 ps` sets reference planes at a zero-length Thru junction; `> 0 ps` shifts reference planes outward by $\tau_{\text{Thru}}/2$ on each side.

### 6.3 Asymmetric Full 2-Port DUT Measurement (Forward + Flipped Reverse)

On a 3-receiver VNA, an asymmetric or non-reciprocal 2-port DUT ($S_{11} \ne S_{22}$ or $S_{21} \ne S_{12}$) inside asymmetric fixtures ($\mathbf{X} \ne \mathbf{Z}$) can be fully de-embedded in two sweeps:
1. Measure DUT in normal orientation -> click **1. Store Forward DUT**.
2. Flip the DUT between Port 1 and Port 2 -> click **2. Apply Reverse (Flipped) DUT**.
The exact closed-form solver accounts for both Left fixture source match $L_{22}$ and Right fixture load match $R_{11}$, recovering all four parameters $(S_{11}, S_{21}, S_{12}, S_{22})$ for display and **Export Full 2-Port (.s2p)...**.

---

## 7. VNA Plots, Impedance (LCR), TDR & Time Domain Gating

- **VNA Formats & Manual Y-Scale**: LogMag, LinearMag, Phase, Unwrapped Phase, VSWR, Return Loss, and Group Delay, with per-format Auto/Manual Y-axis limits and up to 4 synchronized markers (`Shift+Click` to add, `Right-Click` to remove).
- **Impedance / LCR Topologies**: **S11 Reflection** ($Z = Z_0\frac{1+S_{11}}{1-S_{11}}$), **S21 Series-Thru** ($Z = 2Z_0\frac{1-S_{21}}{S_{21}}$, high-$Z$), and **S21 Shunt-Thru** ($Z = \frac{Z_0}{2}\frac{S_{21}}{1-S_{21}}$, milliohm low-$Z$), extracting Series/Parallel R, X, L, C, $Q$, $D$, and **Self-Resonant Frequency (SRF)**.
- **TDR & Interactive Time Domain Gating**: Impulse, Step, and Bandpass envelope responses with velocity factor VF; drag the green (Bandpass) or red (Notch) gate handles directly on the TDR plot to isolate or remove reflections in real time.

---

## 8. File I/O & MCP Server

- **Touchstone / CSV / PNG / `.cal` v2**: Imported Touchstone files automatically apply `# ... R <Z0>` and set `skipCalibration = true` to prevent double-calibration. `.cal` v2 files persist raw SOLT standards, active Cal Kit definitions (including inline Data-Based tables), Thru $S_{11}$, and solved TRL error boxes in a single file while remaining backward-compatible with `.cal` v1.
- **MCP Server (`NanoLiteVNA_MCP.exe`)**: Exposes 19 JSON-RPC 2.0 tools over stdio (`list_ports`, `connect`, `disconnect`, `get_status`, `set_ifbw`, `sweep`, `get_trace`, `capture_calibration`, `configure_calibration`, `configure_cal_kit`, `configure_trl`, `save_calibration`, `load_calibration`, `measure_impedance`, `compute_tdr`, `configure_time_gate`, `import_touchstone`, `export_touchstone`, `export_csv`). See `docs/MCP_SERVER.md` for client setup examples.

### 8.3 Copyright, License & Third-Party Notices

- **Software License**: **NanoLite VNA Suite** is distributed under the **MIT License** (`Copyright (c) 2026 Kenichiro Tanaka`). See `LICENSE` for full terms.
- **Statically Linked Third-Party Components**:
  - **wxWidgets 3.2.6**: wxWindows Library Licence, Version 3.1 (Exception Notice Clause 2 explicitly permits static linking and binary distribution under the distributor's own terms).
  - **Independent JPEG Group (`wxjpeg`)**: *This software is based in part on the work of the Independent JPEG Group.* (Copyright (C) 1991-2020, Thomas G. Lane, Guido Vollbeding)
  - **LibTIFF (`wxtiff`)**: Copyright (c) 1988-1997 Sam Leffler, Copyright (c) 1991-1997 Silicon Graphics, Inc. (Provided "AS-IS" without warranty)
  - **Expat (`wxexpat`)**: Copyright (c) 1998-2000 Thai Open Source Software Center Ltd and Clark Cooper, Copyright (c) 2001-2019 Expat maintainers (MIT License)
  - **Henry Spencer / Tcl Regular Expressions (`wxregexu`)**: Copyright (c) 1998, 1999 Henry Spencer; Regents of the University of California, Sun Microsystems, Inc., Scriptics Corporation, ActiveState Corporation.
  - **libpng & zlib**: Copyright (c) 1995-2019 The PNG Reference Library Authors; Copyright (C) 1995-2022 Jean-loup Gailly and Mark Adler.
  - **MinGW-w64 Runtime / `winpthreads` / GCC Runtime**: GCC Runtime Library Exception v3.1, ZPL 2.1 / MIT / 3-Clause BSD (`Copyright (c) 2011-2024 mingw-w64 project contributors`).
  - Complete verbatim notices are provided in `THIRD_PARTY_NOTICES.md`.
