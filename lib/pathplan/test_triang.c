#include <math.h>
#include <stdbool.h>
#include <stdio.h>

#define NO_CONFIG

#include "triang.c"

#define EPSILON 1e-7

// --- The New Robust Implementation ---
static bool between_new(Ppoint_t a, Ppoint_t b, Ppoint_t c) {
  // Cross product for collinearity check
  if (fabs((b.y - a.y) * (c.x - a.x) - (c.y - a.y) * (b.x - a.x)) > EPSILON)
    return false;
  // Dot product "clamping"
  return ((b.x - a.x) * (c.x - a.x) + (b.y - a.y) * (c.y - a.y) >= -EPSILON) &&
         ((b.x - c.x) * (a.x - c.x) + (b.y - c.y) * (a.y - c.y) >= -EPSILON);
}

// --- The Original Implementation (Buggy) ---
static bool between_old(Ppoint_t pa, Ppoint_t pb, Ppoint_t pc) {
  const Ppoint_t pba = {.x = pb.x - pa.x, .y = pb.y - pa.y};
  const Ppoint_t pca = {.x = pc.x - pa.x, .y = pc.y - pa.y};
  // Note: pca.x * pba.x + pca.y * pba.y is (C-A) dot (B-A)
  return pca.x * pba.x + pca.y * pba.y >= 0 &&
         pca.x * pca.x + pca.y * pca.y <= pba.x * pba.x + pba.y * pba.y;
}

static void test_between(const char *label, Ppoint_t a, Ppoint_t b, Ppoint_t c,
                         bool expected) {
  bool old_res = between_old(a, b, c);
  bool new_res = between_new(a, b, c);
  bool lib_res = between(a, b, c);

  printf("[%s]\n", label);
  printf("  Expected: %s\n", expected ? "TRUE" : "FALSE");
  printf("  Old Code: %s %s\n", old_res ? "TRUE " : "FALSE",
         (old_res == expected) ? "✓" : "❌");
  printf("  New Code: %s %s\n\n", new_res ? "TRUE " : "FALSE",
         (new_res == expected) ? "✓" : "❌");
  printf("  Library Code: %s %s\n\n", lib_res ? "TRUE " : "FALSE",
         (lib_res == expected) ? "✓" : "❌");
  fflush(stdout);
  assert(lib_res == expected);
}

static void verify_between() {
  printf("\n--- Testing Between ---\n");

  Ppoint_t A = {0, 0}, C = {10, 10};

  // 1. Standard Case: B is in the middle
  test_between("Point in middle", A, (Ppoint_t){5, 5}, C, true);

  // 2. The "Short Vector" Bug: B is on the line but far past C
  // The old code fails here because (C-A) is shorter than (B-A)
  test_between("Point beyond C", A, (Ppoint_t){15, 15}, C, false);

  // 3. The "Reverse Direction" Bug: B is behind A
  test_between("Point behind A", A, (Ppoint_t){-5, -5}, C, false);

  // 4. Coincident Case: B is exactly A
  test_between("B is exactly A", A, A, C, true);

  // 5. Precision Case: Tiny vertical offset
  test_between("Near-miss (1e-9 offset)", A, (Ppoint_t){5, 5.000000001}, C,
               true);
}

static void verify_intersects() {
  printf("--- Testing Intersects ---\n");

  // Case 1: Standard X-crossing
  Ppoint_t a = {0, 0}, b = {10, 10}, c = {0, 10}, d = {10, 0};
  bool case1 = intersects(a, b, c, d);
  printf("Standard Cross: %s\n", case1 ? "PASS" : "FAIL");
  fflush(stdout);
  assert(case1);

  // Case 2: T-junction (Endpoint on line)
  Ppoint_t e = {5, 5}; // Midpoint of AB
  bool case2 = intersects(a, b, e, (Ppoint_t){5, 0});
  printf("T-Junction:     %s\n", case2 ? "PASS" : "FAIL");
  fflush(stdout);
  assert(case2);

  // Case 3: Parallel Near-Miss (AABB should catch this)
  Ppoint_t f = {0, 1}, g = {10, 11};
  bool case3 = !intersects(a, b, f, g);
  printf("Parallel Miss:  %s\n", case3 ? "PASS" : "FAIL");
  fflush(stdout);
  assert(case3);
}

int main() {
  verify_between();
  verify_intersects();

  return 0;
}
