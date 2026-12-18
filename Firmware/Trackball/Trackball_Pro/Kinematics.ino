#include "Config.h"

struct KinematicsOutput {
  int16_t dx;
  int16_t dy;
  int16_t vWheel;
  int16_t hWheel;
  int16_t tx, ty, tz;
  int16_t rx, ry, rz;
};

void computeBlendWeights(uint32_t c2, uint32_t z2, uint16_t &wCursorQ8, uint16_t &wScrollQ8) {
  wCursorQ8 = 256;
  wScrollQ8 = 0;
  uint32_t startSq = (uint32_t)cfg.blendStartR10 * cfg.blendStartR10;
  if (c2 == 0 || (uint64_t)z2 * 100ULL <= (uint64_t)c2 * startSq) return;

  uint32_t maxR10 = max(cfg.cursorZeroR10, cfg.scrollFullR10);
  uint64_t maxSq  = (uint64_t)maxR10 * maxR10;
  if ((uint64_t)z2 * 100ULL >= (uint64_t)c2 * maxSq) {
    wCursorQ8 = 0;
    wScrollQ8 = 256;
    return;
  }

  uint32_t ratioSq100 = (uint32_t)(((uint64_t)z2 * 100ULL) / c2);
  uint32_t r10 = cfg.blendStartR10;
  while ((r10 + 1) * (r10 + 1) <= ratioSq100) r10++;

  if (cfg.cursorZeroR10 > cfg.blendStartR10) {
    wCursorQ8 = (r10 >= cfg.cursorZeroR10) ? 0
      : (uint16_t)(((cfg.cursorZeroR10 - r10) * 256) / (cfg.cursorZeroR10 - cfg.blendStartR10));
  }
  uint32_t sStart = cfg.blendStartR10 + 1;
  wScrollQ8 = (r10 <= sStart) ? 0
    : (r10 >= cfg.scrollFullR10) ? 256
    : (uint16_t)(((r10 - sStart) * 256) / max(1U, (uint32_t)(cfg.scrollFullR10 - sStart)));
}

KinematicsOutput processKinematics(int16_t s1_dx, int16_t s1_dy, int16_t s2_dx, int16_t s2_dy, int32_t rawEnc, uint8_t resMult) {
  KinematicsOutput out = {0};
  static int32_t remXQ8 = 0, remYQ8 = 0, remZQ8 = 0, fallbackEnc = 0;

  // 1. Dedicated Scroll Ring -> Vertical Scroll (or Z Zoom in 6DOF mode)
  int16_t ringTicks = 0;
  if (rawEnc != 0) {
    if (resMult == 1) {
      ringTicks = rawEnc * cfg.encoderStep;
    } else {
      fallbackEnc += rawEnc;
      ringTicks = fallbackEnc / 4;
      fallbackEnc %= 4;
    }
  }

  if (s1_dx == 0 && s1_dy == 0 && s2_dx == 0 && s2_dy == 0) {
    if (is3DofActive) out.tz = ringTicks;
    else out.vWheel = ringTicks;
    return out;
  }

  // 2. 45° South Q8 Ball Angular Velocity Vector
  int32_t wx = ((int32_t)(s2_dy - s1_dy)) << 8;
  int32_t wy = -362L * (int32_t)(s1_dx - s2_dx);
  int32_t wz = -362L * (int32_t)(s1_dx + s2_dx);

  // 3. 6DOF Mode: Physical Ball Rotation -> Rx/Ry/Rz (or Pan X/Y), Ring -> Z
  if (is3DofActive) {
    remXQ8 += wx;
    remYQ8 += wy;
    remZQ8 += wz;
    int16_t ax = constrain((int16_t)(remXQ8 >> 8), -350, 350);
    int16_t ay = constrain((int16_t)(remYQ8 >> 8), -350, 350);
    int16_t az = constrain((int16_t)(remZQ8 >> 8), -350, 350);
    remXQ8 -= ((int32_t)ax << 8);
    remYQ8 -= ((int32_t)ay << 8);
    remZQ8 -= ((int32_t)az << 8);

    if (isPanModActive) {
      out.tx = ax;
      out.ty = ay;
    } else {
      out.rx = ax;
      out.ry = ay;
      out.rz = az;
    }
    out.tz = constrain(ringTicks, -350, 350);
    return out;
  }

  // 4. Standard Mouse Mode: Dynamic Split Blend Curve + Q8 Sub-pixel Remainders
  uint32_t wx_s = abs(wx) >> 8, wy_s = abs(wy) >> 8, wz_s = abs(wz) >> 8;
  uint16_t wCursorQ8 = 256, wScrollQ8 = 0;
  computeBlendWeights((wx_s * wx_s) + (wy_s * wy_s), wz_s * wz_s, wCursorQ8, wScrollQ8);

  remXQ8 += (wx * (int32_t)wCursorQ8) >> 8;
  remYQ8 += (wy * (int32_t)wCursorQ8) >> 8;
  out.dx = (int16_t)(remXQ8 >> 8);
  out.dy = (int16_t)(remYQ8 >> 8);
  remXQ8 -= ((int32_t)out.dx << 8);
  remYQ8 -= ((int32_t)out.dy << 8);

  int32_t wWz = (wz * (int32_t)wScrollQ8) >> 8;
  uint16_t gain = (resMult == 1) ? cfg.twistGainQ8 : 20;
  remZQ8 += (wWz * (int32_t)gain) >> 8;
  int16_t twistTicks = (int16_t)(remZQ8 >> 8);
  remZQ8 -= ((int32_t)twistTicks << 8);

  if (isPanModActive) {
    out.hWheel = ringTicks + twistTicks;
  } else {
    out.vWheel = ringTicks + twistTicks;
  }
  return out;
}
