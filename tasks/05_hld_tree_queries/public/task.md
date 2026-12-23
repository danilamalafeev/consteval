# Task 05: HLD Tree Path & Subtree Queries

Implement a two-phase dynamic tree query structure supporting path/subtree additions and sums on a rooted tree of `n` vertices (0-indexed, root `0`).

## Interface

See `interface.hpp`:

- `Context* create(size_t n, const int32_t* u, const int32_t* v, const int64_t* init_vals);`
  Builds the structure for a tree with `n` vertices, `n - 1` undirected edges `(u[i], v[i])`, and initial vertex values `init_vals[0..n-1]`. When `n == 0`, must succeed safely without dereferencing input arrays.
- `int64_t apply_op(Context* ctx, uint32_t op, int32_t u, int32_t v, int64_t val);`
  - `op == 0`: add `val` to every vertex on the simple path between `u` and `v` (inclusive). Return `0`.
  - `op == 1`: add `val` to every vertex in the subtree of `u` (inclusive; `v` ignored). Return `0`.
  - `op == 2`: return the sum of vertex values on the simple path between `u` and `v` (inclusive).
  - `op == 3`: return the sum of vertex values in the subtree of `u` (inclusive; `v` ignored).
- `void destroy(Context* ctx);`
  Frees all resources owned by `ctx`.

## Constraints & Evaluation

- `ref.cpp` uses recursive Heavy-Light Decomposition + Lazy Segment Tree (`{val, add, ass}` nodes).
- Verification checks correctness across exhaustive small trees (Prüfer codes), boundary/shape stress tests, ASan/UBSan safety, and exact `A -> B -> A` memory reuse.
- Benchmark measures build time (`create` + `destroy`), query latency on a dependent chain (`last_ans` mixed into subsequent queries), and peak heap memory via `operator new` tracking.
