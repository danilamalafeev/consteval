# `cpp-const-eval`

**Deterministic single-threaded C++20 constant-factor optimization benchmark for LLM coding agents.**

Agents work inside an isolated sandbox (`Docker --network=none` or macOS `sandbox-exec`) via minimal [`pi`](https://github.com/earendil-works/pi) tooling (`read`, `write`, `edit`, `bash`, and host-side black-box `submit_eval`). Models see only `task.md`, `interface.hpp`, `ref.cpp`, and `cand.cpp`, receive sanitized **Public** verdicts/speedups during iteration, and are scored afterward on a hidden 4-layer **Private** judge (`ASan` + `UBSan` + memory tracking + `-O3` benchmarks).

---

## Highlights & Real Results (Apple M5 Pro, Apple Clang 21 `-O3 -fno-lto`)

### 1. Unified 11-Model Comparison (3 shared tasks: `01_dinic_maxflow`, `06_ntt_conv`, `08_sos_dp_conv`)

Includes 3 local Apple Silicon MLX/GGUF models, 6 mid/budget cloud models (`--max-cost 0.25`), and 2 frontier models (`--max-cost 0.45`).

| # | Model | Type | Pass Rate | SafeGeoMean (Priv) | `01_dinic` | `06_ntt` | `08_sos_dp` | Cost ($) | Output Tok (Reas) | Wall (s) |
|---:|---|---|---:|---:|---:|---:|---:|---:|---:|---:|
| 1 | **`openai/gpt-6.2-sol`** | Frontier | **100%** | **6.155×** | **2.54×** | **14.31×** | **6.40×** | $0.380 | 14,846 (3,343) | 247 |
| 2 | **`anthropic/claude-opus-5-6`** | Frontier | **100%** | **3.703×** | **4.78×** | 1.00× | **10.64×** | $1.548 | 43,088 (25,258) | 444 |
| 3 | **`qwen/qwen4-max`** | Cloud | **100%** | **1.960×** | **2.40×** | 1.00× | **3.14×** | $0.168 | 38,178 (28,646) | 525 |
| 4 | `qwen/qwen4-35b-a3b` | Cloud | 33.3% | **1.496×** | SAN_FAIL | VER_FAIL | **3.35×** | $0.037 | 35,910 (20,252) | 176 |
| 5 | `deepseek/deepseek-v4.1-flash` | Cloud | 66.7% | **1.419×** | VER_FAIL | **2.74×** | 1.04× | $0.048 | 59,154 (46,504) | 498 |
| 6 | `google/gemini-helium` | Cloud | **100%** | **1.304×** | **2.15×** | 1.00× | 1.03× | $0.303 | 86,565 (44,692) | 388 |
| 7 | `gemma-4-26b-a4b` | Local MLX | 66.7% | **1.117×** | COMP_FAIL | 1.02× | **1.36×** | $0.000 | 6,879 (0) | 122 |
| 8 | `z-ai/glm-5.4` | Cloud | 100% | **1.019×** | 1.02× | 1.00× | 1.03× | $0.003 | 178 (12) | 540 |
| 9 | `whittle-qwen-3.8-35b-a3b` | Local GGUF | 100% | **1.015×** | 1.01× | 1.00× | 1.04× | $0.000 | 14,626 (0) | 259 |
| 10 | `Qwen3.8-9B-mlx-4Bit` | Local MLX | 100% | **1.012×** | 1.00× | 1.00× | 1.03× | $0.000 | 5,254 (0) | 115 |
| 11 | `deepseek/deepseek-v4-pro` | Cloud | 33.3% | **1.000×** | VER_FAIL | 1.00× | COMP_FAIL | $0.046 | 12,827 (6,808) | 540 |

> **Why Private Verification Matters:** Both `deepseek-v4.1-flash` and `deepseek-v4-pro` passed the Public judge on `01_dinic_maxflow` (`1.03×`), yet failed the Private 3-vertex exhaustive check (`cut_cap != ref_flow`). `qwen4-35b-a3b` passed Public on both `01_dinic` and `06_ntt`, yet Private caught a real ASan `heap-buffer-overflow` on Dinic and a wrong answer at `n=1, m=1` on NTT.

![Unified 11-Model Pareto Cost](docs/assets/unified_3task_pareto_cost.png)
![Unified 11-Model Pareto Compute](docs/assets/unified_3task_pareto_compute.png)
![Unified 11-Model Heatmap](docs/assets/unified_3task_heatmap.png)

### 2. Frontier Suite (All 10 tasks, `--max-cost 0.45 --max-steps 12 --max-time 180`)

| # | Model | Pass Rate | SafeGeoMean (Priv) | ≥2× | ≥5× | Cost ($) | Output Tok (Reas) | Steps | Wall (s) |
|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|
| 1 | **`openai/gpt-6.2-sol`** | **100%** | **4.730×** | **90%** | 40% | **$1.241** | 47,884 (15,157) | 117 | **850** |
| 2 | **`anthropic/claude-opus-5-6`** | **100%** | **4.652×** | 70% | **50%** | $5.119 | 148,296 (77,735) | 34 | 1,476 |

> **Per-task highlights:** `claude-opus-5-6` crushed `07_gauss_f2` (**43.93×**), `09_aho_corasick` (**12.29×**), `08_sos_dp_conv` (**10.64×**), `03_scc_2sat` (**6.69×**), `05_hld_tree_queries` (**6.59×**), `01_dinic_maxflow` (**4.78×**), `02_dijkstra_paths` (**3.75×**), but hit the `$0.45` cap after 2–3 steps on `04`, `06`, `10`. `gpt-6.2-sol` used all 12 steps across every task for **4.1× lower cost**, hitting **14.31×** on `06_ntt_conv` (nearly 3× faster than the hand-written Montgomery `opt_sample.cpp`!).

![Frontier 10-task Heatmap](docs/assets/frontier_all10_heatmap.png)

---

## Architecture & Anti-Cheat

- **Black-box Public / Private split:** `submit_eval` runs host-side via `runner/run.py --split public` (1 untimed warmup + median of 3 runs) and returns only verdict + public speedup. Final scoring uses `--split private` with separate seeds, heavier profiles (`60–100 ms` `ref`), and peak-memory checks.
- **Separate compilation (`-fno-lto`):** `ref.cpp` and `cand.cpp` share a flat raw-pointer ABI inside `namespace TASK_NS` and compile separately with `-DTASK_NS=ref` / `-DTASK_NS=cand`.
- **Dual-layer static filter:** comment-stripped regex checks (ban threads, GCD, OpenMP, file/net/process I/O, `mmap`, `clone`, inline `asm` syscalls, `constructor`/`destructor`, `ref::`) **plus** fail-closed `nm -u cand.o` undefined-symbol inspection (catches preprocessor-obfuscated calls and `extern` tampering).
- **4-layer Private verifier (`-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all`):**
  1. Exhaustive enumeration of small inputs (small digraphs, Prüfer trees, 2-CNF, `F2` matrices, binary/ternary strings).
  2. SIMD/word-boundary & extreme-value anti-tests (`0, 1, 2, 7, 8, 9, 15, 16, 17, 31, 32, 33, 63, 64, 65, 127, 128, 129`, `INT32_MIN/MAX`, bamboo/star/layered graphs, Thue–Morse/Fibonacci).
  3. Deterministic large stress tests (`common/rng.hpp` SplitMix64/Xoshiro256** + Lemire).
  4. Exact-sized heap buffers (1-byte ASan OOB detection), `A -> B -> A` same-address state-mutation tests, and certificate invariants (`check_valid`).
- **Two-phase memory tracking:** `CONST_EVAL_TRACK_MEM` runs in non-ASan `bench.cpp` and intercepts both C++ `operator new`/`delete` (incl. C++17 `std::align_val_t`) **and** C allocators (`malloc`, `calloc`, `realloc`, `free`, `posix_memalign`, `aligned_alloc` via `RTLD_NEXT`) across both `create()` and query loops, enforcing peak memory bounds and zero leaks after `destroy()`.
- **Order-invariant anytime Pareto curves:** `X_total(b) = sum_t min(b, x_t_final)` vs `SafeGeoMean*(b)`; `output_tokens` already includes `reasoning_tokens` (never double-counted).

---

## Task Suite (10 Algorithms)

| Task | Category | Mode / Checks | Baseline `ref_ms` | Reference `opt_sample.cpp` |
|---|---|---|---:|---:|
| `01_dinic_maxflow` | Flows | 1-phase + `min_cut` invariant | 62.5 ms | — |
| `02_dijkstra_paths` | Graphs | 1-phase multi-source | 74.6 ms | — |
| `03_scc_2sat` | Graphs | 1-phase + 2-SAT invariant | 75.1 ms | — |
| `04_segtree_lazy` | Data Structures | 2-phase latency + mem cap | 61.2 ms | **1.57×** |
| `05_hld_tree_queries` | Trees | 2-phase latency + mem cap | 85.3 ms | — |
| `06_ntt_conv` | Modular Math | 1-phase `mod 998244353` | 71.8 ms | **5.11×** |
| `07_gauss_f2` | Bit Linear Algebra | 1-phase + `Ax=b` invariant | 67.8 ms | — |
| `08_sos_dp_conv` | Bitmask DP | 1-phase OR+AND conv | 60.7 ms | **4.91×** |
| `09_aho_corasick` | Strings | 2-phase + mem cap | 99.7 ms | — |
| `10_suffix_array_lcp` | Strings | 2-phase latency + mem cap | 67.4 ms | — |

---

## Repository Layout

```text
consteval/
├── common/             # rng.hpp (SplitMix64/Xoshiro256**), bench_util.hpp (Hash64, mem tracker)
├── tasks/01..10_*/     # public/ (task.md, interface.hpp, ref/cand, dev_*) + hidden/ (verify, bench, opt_sample)
├── runner/run.py       # Static + nm -u -> ASan/UBSan verify -> -O3 bench (--split private|public)
├── harness/            # Dockerfile, agent_prompt.md, pi_sandbox_ext.ts, eval_agent.py
├── report/aggregate.py # summary.json, summary.md + 5 PNG charts
└── docs/assets/        # Showcase benchmark plots
```

---

## Quick Start

### 1. Build Docker Sandbox (Linux / macOS with Docker)
```bash
docker build -t cpp-const-eval-sandbox -f harness/Dockerfile harness/
```

### 2. Evaluate a Single Candidate
```bash
python3 runner/run.py --split private --task 06_ntt_conv --cand tasks/06_ntt_conv/hidden/opt_sample.cpp --march-native
```

### 3. Run Models via `pi` (Public/Private Black-Box + Auto-Report)
Put API keys in `.env` (gitignored, `chmod 600`; scrubbed from sandboxed `bash`), then:
```bash
python3 harness/eval_agent.py \
  --models "proxyapi::qwen/qwen4-max,proxyapi::deepseek/deepseek-v4.1-flash" \
  --tasks core5 \
  --results-dir results/my_run \
  --no-docker --macos-sandbox --march-native \
  --max-cost 0.35 --max-steps 12 --max-time 180
```
*(Remove `--no-docker --macos-sandbox` to run inside Docker `--network=none`.)*

### 4. Regenerate Charts Manually
```bash
uv run --with matplotlib python3 report/aggregate.py --results-dir results/my_run
```
Outputs `summary.json`, `summary.md`, `pareto_cost.png`, `pareto_tokens.png`, `pareto_time.png`, `pareto_compute.png`, and `tasks_and_failures.png`.
