#pragma once
// =====================================================================
//  里程計用的純數學（不依賴 Arduino，可以在電腦上直接測：tools/test_nav_math.cpp）
//  座標系以「停在水站上」為原點：
//    +x = 車頭停靠時朝的方向（往水站裡面），+y = 左邊，角度正 = 左轉
//    → 水站正前方的進場點是 (-距離, 0)
// =====================================================================
#include <math.h>

constexpr float NAV_RAD_PER_DEG = 0.01745329252f;

struct Pose { float x = 0, y = 0, thDeg = 0; };   // 公分、公分、度
struct Goal { float distCm, turnDeg; };           // 離目標多遠、要轉幾度

inline float wrapDeg(float d) {   // 換到 (-180, 180]
  while (d > 180.0f)   d -= 360.0f;
  while (d <= -180.0f) d += 360.0f;
  return d;
}

// 這一小段走了 distCm、同時轉了 dThDeg（用中間角度近似圓弧）
inline void integratePose(Pose& p, float distCm, float dThDeg) {
  float mid = (p.thDeg + dThDeg * 0.5f) * NAV_RAD_PER_DEG;
  p.x += distCm * cosf(mid);
  p.y += distCm * sinf(mid);
  p.thDeg = wrapDeg(p.thDeg + dThDeg);
}

inline Goal goalFrom(const Pose& p, float tx, float ty) {
  float dx = tx - p.x, dy = ty - p.y;
  return { sqrtf(dx * dx + dy * dy), wrapDeg(atan2f(dy, dx) / NAV_RAD_PER_DEG - p.thDeg) };
}
