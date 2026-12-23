# Task 09: Aho-Corasick Multi-Pattern Matching

Implement a fast, memory-bounded Aho-Corasick matcher over the lowercase ASCII alphabet `'a'..'z'`.

## Interface (`interface.hpp`)

```cpp
struct Context;
Context* create(const char* pat_blob, const uint32_t* offsets,
                const uint32_t* lengths, size_t num_pats);
int64_t count_matches(const Context* ctx, const char* text, size_t len);
void destroy(Context* ctx);
```

## Specification

- `pat_blob`, `offsets`, and `lengths` describe `num_pats` patterns over `'a'..'z'`. Pattern `i` is `pat_blob[offsets[i] .. offsets[i] + lengths[i] - 1]`.
- Duplicate patterns are allowed and each occurrence of every pattern must be counted separately.
- Nested and overlapping patterns are allowed; count all occurrences (multiplicity included).
- If `lengths[i] == 0`, increment the root's `end_cnt` (matching the reference automaton behavior where `cnt` is accumulated on each character step `0..len-1` of `text`).
- If `num_pats == 0`, `count_matches` returns `0`.
- `count_matches` may be called multiple times on the same `Context*` with different texts, and multiple `Context*` instances may coexist or be destroyed and recreated.
- `destroy(nullptr)` must be safe. Do not leak heap memory.

## Performance & Memory

- Benchmarks measure `build_ms` (`create` + `destroy`) and `query_ms` (median of 7 runs of `count_matches` across multiple texts) separately. Total score uses `ref_ms / cand_ms`.
- Heap allocations during `create` / `count_matches` / `destroy` are tracked in the hidden benchmark and must stay within the memory limit (`>= 1.4x` reference peak, approximately `256 * sum_pat_len + 65536` bytes or adjusted higher if required by the reference).
- Avoid forbidden headers/APIs (no threading, I/O, syscalls, OpenMP, or `ref::` references).

## Local Check

```bash
./dev_check.sh
```
