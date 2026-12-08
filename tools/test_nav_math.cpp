// 在電腦上測 firmware/plantpet/nav_math.h
//   g++ -std=c++17 tools/test_nav_math.cpp -o test_nav && ./test_nav
#include <cstdio>
#include <cstdlib>
#include "../firmware/plantpet/nav_math.h"

static int failures = 0;
static void expectNear(const char* what, float got, float want, float tol) {
  if (fabsf(got - want) > tol) { printf("FAIL %s: got %.3f want %.3f\n", what, got, want); failures++; }
}
static float noise(float a) { return a * (2.0f * rand() / RAND_MAX - 1.0f); }

int main() {
  Pose p;
  integratePose(p, 100, 0);
  expectNear("forward x", p.x, 100, 0.01f);
  integratePose(p, 0, 90);
  integratePose(p, 50, 0);
  expectNear("left then forward y", p.y, 50, 0.01f);

  // 走一個正方形要回到原點
  Pose sq;
  for (int i = 0; i < 4; i++) { integratePose(sq, 30, 0); integratePose(sq, 0, 90); }
  expectNear("square x", sq.x, 0, 0.01f);
  expectNear("square y", sq.y, 0, 0.01f);

  // 剛停在站上：進場點在正後方 60 cm
  Goal g = goalFrom(Pose{}, -60, 0);
  expectNear("approach dist", g.distCm, 60, 0.01f);
  expectNear("approach turn", fabsf(g.turnDeg), 180, 0.01f);

  expectNear("wrap 270", wrapDeg(270), -90, 0.01f);
  expectNear("wrap -180", wrapDeg(-180), 180, 0.01f);

  // 回站迴圈（跟 planHome 同樣的做法）：轉向有誤差也要能收斂到進場點
  srand(1);
  int worst = 0;
  for (int trial = 0; trial < 2000; trial++) {
    Pose r{noise(400), noise(400), noise(180)};
    float jitter = 50;
    int steps = 0;
    for (; steps <= 40; steps++) {
      Goal t = goalFrom(r, -60, 0);
      if (t.distCm <= 20) break;
      integratePose(r, 0, wrapDeg(t.turnDeg + noise(jitter)) * (1 + noise(0.1f)));  // 時間估轉角 ±10%
      integratePose(r, fminf(t.distCm, 40) * (1 + noise(0.2f)), 0);
      jitter = fmaxf(4, jitter * 0.6f);
    }
    if (steps > worst) worst = steps;
  }
  printf("homing: worst case %d steps\n", worst);
  if (worst > 40) { printf("FAIL homing did not converge\n"); failures++; }

  printf(failures ? "%d FAILED\n" : "all passed\n", failures);
  return failures ? 1 : 0;
}
