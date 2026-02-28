# TSan Fuzzing Corpus: Thread Safety and Data Races in gr-rake RAKE Receiver

Corpus specification for ThreadSanitizer (TSan) fuzzing. Two execution contexts: **worker** (continuous `work()` with signal data) and **main** (reconfiguration via `set_gps_speed()`, `set_delays()`, `set_gains()`, `parse_gps_data()`). Adaptive mode causes `set_gps_speed()` to call `apply_speed_category()`, which writes `d_num_fingers`, `d_path_search_rate_hz`, `d_tracking_bandwidth_hz`, `d_reassignment_period_s` without any synchronization. The implementation has **no mutex or atomic** around this shared state.

---

## 1. Shared State Targets

### 1.1 Finger count read by work() while set_gps_speed() modifies it

| Field | Value |
|-------|--------|
| **Interleaving** | Worker: enters `work()`, reads `d_num_fingers` for loop bound. Main: `set_gps_speed(16)` -> `apply_speed_category()` writes `d_num_fingers` (e.g. 3 -> 4 or 4 -> 3 at 15/16 km/h boundary). |
| **Shared variables** | `d_num_fingers` (int). |
| **Synchronization** | None. |
| **Expected failure** | **Torn read**: work() may see a partially updated value (less likely for int on most arches) or **stale loop bound**: work() iterates 0..old_count while main has set new_count; if new_count > old_count and d_delays/d_gains were not resized, work() can read **out-of-bounds** (d_delays[finger], d_gains[finger]). If new_count < old_count, work() may iterate more fingers than intended (writes to d_delays are by set_delays only; d_num_fingers alone changing can leave work() using stale finger count). |

### 1.2 Delay and gain vectors iterated in work() while set_delays() / set_gains() replace them

| Field | Value |
|-------|--------|
| **Interleaving** | Worker: inside `work()` loop, reading `d_delays[finger]`, `d_gains[finger]`. Main: `set_delays(new_delays)` copies into `d_delays[i]`; or `set_gains(new_gains)` copies into `d_gains[i]`. |
| **Shared variables** | `d_delays` (vector<int>), `d_gains` (vector<float>). set_delays/set_gains write element-wise; they do not replace the vector object. |
| **Synchronization** | None. |
| **Expected failure** | **Torn read**: worker may see half-updated element (e.g. 32-bit int/float on 64-bit arch could tear). **Stale index**: if main later calls set_history() from set_delays(), block's history() can change; next work() call may use new history while worker mid-iteration is using old delay values. |

### 1.3 Correlation pattern read mid-correlation while set_pattern() writes

| Field | Value |
|-------|--------|
| **Interleaving** | Worker: in inner loop `finger_output += delayed_input[j] * std::conj(d_pattern[j])`. Main: `set_pattern(pattern)` executes `d_pattern = pattern` (vector copy/replace). |
| **Shared variables** | `d_pattern` (vector<gr_complex>). set_pattern replaces the whole vector. |
| **Synchronization** | None. |
| **Expected failure** | **Use-after-free / use-after-resize**: worker holds pointer or iterator into `d_pattern`; main replaces `d_pattern`, invalidating the underlying buffer. Worker's next access to `d_pattern[j]` can be **stale pointer dereference** or **out-of-bounds** if new pattern length differs. **Silent data corruption** if realloc happens to reuse memory and worker reads new content mid-correlation. |

### 1.4 Lock threshold and path detection threshold read during path search while GPS speed update rewrites them

| Field | Value |
|-------|--------|
| **Interleaving** | Worker: work() does not currently read `d_lock_threshold` or `d_path_detection_threshold` (those are used by path search / lock logic that may live elsewhere or in future code). Main: `set_gps_speed()` -> `apply_speed_category()` writes `d_path_search_rate_hz`, `d_tracking_bandwidth_hz`, `d_reassignment_period_s`. |
| **Shared variables** | `d_path_detection_threshold`, `d_lock_threshold`, `d_path_search_rate_hz`, `d_tracking_bandwidth_hz`, `d_reassignment_period_s`. |
| **Synchronization** | None. |
| **Expected failure** | If any path-search or lock-detection code runs in worker and reads these: **torn read** (float), or **stale value** leading to wrong branch (lock vs no-lock). **Silent data corruption** if thresholds are used in decisions that affect output. |

### 1.5 Reassignment period counter accessed from both threads simultaneously

| Field | Value |
|-------|--------|
| **Interleaving** | Worker: (if reassignment logic runs inside or adjacent to work()) reads `d_reassignment_period_s`. Main: `set_gps_speed()` -> `apply_speed_category()` writes `d_reassignment_period_s`. |
| **Shared variables** | `d_reassignment_period_s` (float). |
| **Synchronization** | None. |
| **Expected failure** | **Torn read**: float read/write not atomic. **Stale value**: worker uses old period for timing, causing incorrect reassignment cadence. |

---

## 2. Timing Patterns

### 2.1 Reconfiguration at the very start of a work() call

| Field | Value |
|-------|--------|
| **Interleaving** | Worker: enters work(), reads d_num_fingers (or history()). Main: immediately calls set_gps_speed(X) or set_delays(D). Worker: proceeds with loop using possibly stale d_num_fingers / d_delays / history(). |
| **Shared variables** | d_num_fingers, d_delays, d_gains, history (if set_delays runs). |
| **Synchronization** | None. |
| **Expected failure** | First iteration uses new state, rest may use old; or first iteration uses old, then main changes state mid-work. **Inconsistent output** or **OOB** if d_num_fingers increases and vectors not resized. |

### 2.2 Reconfiguration mid-correlation loop

| Field | Value |
|-------|--------|
| **Interleaving** | Worker: for (i...) { for (finger...) { for (j...) { ... d_pattern[j] ... } } }. Main: between two j-iterations or two finger-iterations, calls set_pattern(P) or set_gps_speed(S). |
| **Shared variables** | d_pattern (if set_pattern), or d_num_fingers / adaptive params (if set_gps_speed). |
| **Synchronization** | None. |
| **Expected failure** | **Use-after-free** if set_pattern replaces d_pattern; **torn read** of d_pattern[j]; **loop bound change** if d_num_fingers changes (worker may advance finger past new bound or read extra elements). |

### 2.3 Reconfiguration during finger reassignment already in progress

| Field | Value |
|-------|--------|
| **Interleaving** | Main: set_gps_speed(14) -> apply_speed_category() starts writing d_num_fingers, d_path_search_rate_hz, ... Main: before returning, second call set_delays(D) or set_gains(G) (e.g. from another thread or re-entrant GPS callback). Worker: in work() reading d_delays, d_gains. |
| **Shared variables** | All adaptive and finger state. |
| **Synchronization** | None. |
| **Expected failure** | **Interleaved writes** to d_delays/d_gains and d_num_fingers; worker sees mixed view. **Torn read**, **OOB**, or **silent corruption**. |

### 2.4 Rapid successive reconfigurations faster than one work() buffer duration

| Field | Value |
|-------|--------|
| **Interleaving** | Main: set_gps_speed(10); set_gps_speed(20); set_delays(D1); set_gains(G1); set_gps_speed(5) in tight sequence. Worker: single work(n) call in progress (n = e.g. 256 samples). |
| **Shared variables** | d_num_fingers, d_delays, d_gains, d_path_search_rate_hz, d_tracking_bandwidth_hz, d_reassignment_period_s. |
| **Synchronization** | None. |
| **Expected failure** | Worker observes a **non-consistent snapshot** (e.g. d_num_fingers from one call, d_delays from another). **OOB** if d_num_fingers grows and d_delays/d_gains size does not. |

### 2.5 Speed transition across category boundary timed with active processing

| Field | Value |
|-------|--------|
| **Interleaving** | Main: set_gps_speed(14) then set_gps_speed(16) (crosses 15 km/h: pedestrian vs low-speed; d_num_fingers can flip 3 <-> 4). Worker: in work() at same time. |
| **Shared variables** | d_num_fingers (and all adaptive params). |
| **Synchronization** | None. |
| **Expected failure** | **d_num_fingers** changes from 3 to 4 (or 4 to 3). work() loop uses d_num_fingers; if it increases to 4 but d_delays/d_gains were sized for 3 at construction, **d_delays[3], d_gains[3]** are **out-of-bounds**. If it decreases to 3, work() may have already iterated finger=3 with old bound 4; no OOB but **stale iteration**. |
| **Boundary values** | 14 -> 16 km/h (5/15 boundary); 59 -> 61 km/h (15/60); 119 -> 121 km/h (60/120). |

### 2.6 Two reconfigurations of different types interleaved

| Field | Value |
|-------|--------|
| **Interleaving** | Main: set_gps_speed(50); immediately set_delays(D) (manual reconfig). Worker: in work() reading d_delays, d_gains, d_num_fingers. |
| **Shared variables** | d_num_fingers (from speed), d_delays (from set_delays), set_history() from set_delays. |
| **Synchronization** | None. |
| **Expected failure** | set_delays validates size against d_num_fingers; if adaptive just set d_num_fingers to 3 and set_delays(D) has size 4, **invalid_argument**. If sizes match but worker is mid-loop, **torn read** of d_delays. **history()** change from set_delays can make next work() call see different history than current in-flight buffers. |

---

## 3. Signal Content During Races

### 3.1 Signal in lock (high correlation) when reconfiguration hits

| Field | Value |
|-------|--------|
| **Interleaving** | Worker: work() with input that produces high correlation (pattern-aligned). Main: set_gps_speed() or set_pattern() during work(). |
| **Shared variables** | As in 1.1, 1.2, 1.3. |
| **Synchronization** | None. |
| **Expected failure** | Same as above; high correlation increases chance that inner loop (d_pattern access) is active when set_pattern() runs -> **use-after-free** or torn read of d_pattern. |

### 3.2 Signal transitioning lock to loss-of-lock during reconfiguration

| Field | Value |
|-------|--------|
| **Interleaving** | Input buffer: first half aligned to pattern (lock), second half drifts (loss-of-lock). Worker: work() over full buffer. Main: reconfig (e.g. set_gps_speed) mid-buffer. |
| **Shared variables** | Adaptive and finger state. |
| **Synchronization** | None. |
| **Expected failure** | Worker may be in high-activity correlation loop when reconfig hits; same **d_pattern / d_num_fingers** races. |

### 3.3 All-zero input during reconfiguration

| Field | Value |
|-------|--------|
| **Interleaving** | Worker: work() with in[i] = 0 for all i. Main: set_gps_speed / set_delays / set_pattern during work(). |
| **Shared variables** | All shared state. |
| **Synchronization** | None. |
| **Expected failure** | No divide-by-zero or NaN from all-zero signal in current work() math; races on shared state unchanged -> **torn read**, **OOB**, **use-after-free** as above. |

### 3.4 NaN and Inf samples during reconfiguration

| Field | Value |
|-------|--------|
| **Interleaving** | Worker: work() with in[] containing NaN/Inf. Main: reconfig during work(). |
| **Shared variables** | All shared state. |
| **Synchronization** | None. |
| **Expected failure** | **FP propagation**: combined += and * can propagate NaN/Inf to output. **Race** still possible; TSan may fire on shared state; **silent corruption** (NaN out) if reconfig changes d_gains/d_pattern mid-loop. |

### 3.5 Buffer boundary: reconfiguration at exact sample where one work() ends and next begins

| Field | Value |
|-------|--------|
| **Interleaving** | Worker: work(N) returns; immediately work(N) called again. Main: set_gps_speed() or set_delays() between the two work() returns. |
| **Shared variables** | d_num_fingers, d_delays, d_gains, history(). |
| **Synchronization** | None. |
| **Expected failure** | First work() used state A; second work() uses state B (new history, new finger count). If history() increased, second work() may request more input; if d_num_fingers decreased, second work() may read fewer fingers (safe). If d_num_fingers increased without resize of d_delays/d_gains, **OOB** on second work(). |

---

## 4. GPS Input Timing

### 4.1 NMEA sentence arriving while GPSD message is already being parsed

| Field | Value |
|-------|--------|
| **Interleaving** | Main: parse_gps_data(gpsd_json_long) starts (parse_gps_speed -> set_gps_speed). Before it returns, second thread (or re-entrant callback): parse_gps_data(nmea_sentence). Both call set_gps_speed() and thus update_adaptive_parameters() / apply_speed_category(). |
| **Shared variables** | d_gps_speed_kmh, d_num_fingers, d_path_search_rate_hz, d_tracking_bandwidth_hz, d_reassignment_period_s. |
| **Synchronization** | None. |
| **Expected failure** | **Interleaved apply_speed_category()**: two writers to same variables; **torn read** for floats; **inconsistent state** (e.g. d_num_fingers from one parse, d_reassignment_period_s from the other). |

### 4.2 Valid speed followed immediately by invalid/malformed message

| Field | Value |
|-------|--------|
| **Interleaving** | Main: parse_gps_data("$GPRMC,...,022.4,...") -> set_gps_speed(41.5); then parse_gps_data("invalid") -> parse_gps_speed returns -1, no set_gps_speed. Worker: work() during first set_gps_speed. |
| **Shared variables** | Adaptive state (written once by valid message). |
| **Synchronization** | None. |
| **Expected failure** | Single update; race only if worker is in work() during the valid parse_gps_data. **Torn read** or **stale read** of d_num_fingers etc. |

### 4.3 Speed values on category boundaries repeatedly toggling

| Field | Value |
|-------|--------|
| **Interleaving** | Main: set_gps_speed(14); set_gps_speed(16); set_gps_speed(14); set_gps_speed(16); ... (or parse_gps_data with "14" then "16" repeatedly). Worker: work() in loop. |
| **Shared variables** | d_num_fingers (toggles 3/4 at 15 km/h boundary), other adaptive params. |
| **Synchronization** | None. |
| **Expected failure** | **d_num_fingers** toggles; work() may read 3 then 4 then 3. If block was constructed with 4 fingers, d_delays.size()=4; when d_num_fingers=3 work() reads 3 fingers (safe). When d_num_fingers=4 work() reads 4 (safe). If constructed with 3 fingers, when d_num_fingers=4 work() reads d_delays[3], d_gains[3] -> **OOB**. So construction with 3 fingers + adaptive toggling across 15 km/h is the **critical case**. |

---

## 5. Corpus File Format (for TSan harness)

Each scenario can be encoded as a small input file for the concurrent harness (`fuzz_rake_adaptive_concurrent` or a TSan-specific driver):

- **Byte 0**: number of work() chunks before first reconfig.
- **Byte 1**: reconfig type (0=set_gps_speed, 1=set_delays, 2=set_gains, 3=parse_gps_data).
- **Bytes 2+**: parameters (e.g. speed float, or delay/gain payloads, or GPS string length + payload).
- **Timing**: harness can interpret bytes as "do N work() calls, then reconfig, then M work() calls, then reconfig..." to approximate "reconfig at start", "mid-correlation", "rapid successive", "buffer boundary".

Suggested corpus file names and content:

| File | Scenario |
|------|----------|
| `reconfig_at_work_start` | 0 work chunks, then set_gps_speed(16). |
| `reconfig_mid_correlation` | 1 work chunk (small n), then set_pattern(new_pattern). |
| `speed_cross_15_kmh` | set_gps_speed(14), work, set_gps_speed(16), work. |
| `speed_cross_60_kmh` | set_gps_speed(59), work, set_gps_speed(61), work. |
| `rapid_speed_then_delays` | set_gps_speed(10), set_gps_speed(20), set_delays(D), work. |
| `nmea_then_gpsd` | parse_gps_data(nmea_valid), parse_gps_data(gpsd_valid) in tight succession. |
| `signal_in_lock` | work with pattern-aligned input; reconfig during work (timing in harness). |
| `signal_nan_during_reconfig` | work with NaN in buffer; reconfig during work. |
| `boundary_14_16_toggle` | set_gps_speed(14), set_gps_speed(16), set_gps_speed(14), set_gps_speed(16). |

Build with TSan: `-fsanitize=thread` (and no ASan, or use TSan+ASan if supported). Run concurrent harness with corpus dir pointing at these scenario files so mutations stay near these timing patterns.

**Note:** The current `fuzz_rake_adaptive_concurrent` harness consumes raw fuzz bytes via FuzzedDataProvider; it does not parse the seed file format above. The seed files in this directory are for documentation and for a future harness that could interpret bytes as (reconfig_type, speed_value, num_work_chunks) to force specific interleavings. TSan will still report races when the fuzzer happens to trigger an interleaving that violates the memory model.
