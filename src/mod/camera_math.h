#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace ge::third_person::math
{
  struct Vec3
  {
    float x{}, y{}, z{};
    Vec3 operator+(Vec3 b) const { return {x + b.x, y + b.y, z + b.z}; }
    Vec3 operator-(Vec3 b) const { return {x - b.x, y - b.y, z - b.z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
    float Length() const { return std::sqrt(x * x + y * y + z * z); }
    bool Finite() const { return std::isfinite(x) && std::isfinite(y) && std::isfinite(z); }
  };
  inline Vec3 Cross(Vec3 a, Vec3 b)
  {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
  }
  inline float Dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
  inline Vec3 Normalize(Vec3 v) { return v * (1.f / std::max(v.Length(), 1e-8f)); }
  using Quaternion = std::array<float, 4>; // x, y, z, w, as stored by the game.
  // The view direction of a camera rotation: the third basis column, as
  // LookDirection below builds it.
  inline Vec3 Forward(Quaternion q)
  {
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    return {2 * (x * z + w * y), 2 * (y * z - w * x), 1 - 2 * (x * x + y * y)};
  }
  struct Basis
  {
    Vec3 right, up, forward;
  };

  // Player yaw and pitch, without the first-person weapon's animated roll/sway.
  inline Basis ControlAxes(float yaw, float pitch)
  {
    const float sy = std::sin(yaw), cy = std::cos(yaw);
    const float sp = std::sin(pitch), cp = std::cos(pitch);
    const Vec3 right{cy, 0, -sy}, forward{sy * cp, -sp, cy * cp};
    return {right, Cross(forward, right), forward};
  }

  // Critically damped height follow with an exact response to a linearly moving
  // target. Unlike a single exponential, it keeps vertical velocity continuous
  // when the character steps onto the next tread. Horizontal follow is unchanged.
  inline Vec3 FollowPivot(Vec3 previous, Vec3 old_target, Vec3 target, float dt, float &height_velocity)
  {
    if (!std::isfinite(dt) || dt > .1f || (target - old_target).Length() > 3.f)
    {
      height_velocity = 0.f;
      return target;
    }
    if (dt <= 0.f)
      return previous;
    const auto axis = [dt](float value, float old_goal, float goal, float rate)
    {
      const float t = rate * dt;
      const float blend = -std::expm1(-t);
      return value + (old_goal - value) * blend + (goal - old_goal) * (1.f - blend / t);
    };
    constexpr double rate = 24.; // Same steady climbing lag as the old 12/s exponential.
    const double speed = double(target.y - old_target.y) / dt;
    const double error = double(previous.y - old_target.y) + 2. * speed / rate;
    const double velocity = height_velocity - speed;
    const double linear = velocity + rate * error;
    const double decay = std::exp(-rate * dt);
    const float height = float(target.y - 2. * speed / rate + (error + linear * dt) * decay);
    height_velocity = float(speed + (velocity - rate * linear * dt) * decay);
    return {axis(previous.x, old_target.x, target.x, 20.f), height,
            axis(previous.z, old_target.z, target.z, 20.f)};
  }

  inline bool Valid(Quaternion q)
  {
    float n = 0;
    for (float v : q)
      n += v * v;
    return std::isfinite(n) && n > .99f && n < 1.01f;
  }
  inline Quaternion LookDirection(Vec3 direction, Vec3 up_hint)
  {
    const Vec3 f = Normalize(direction);
    Vec3 r = Cross(up_hint, f);
    if (r.Length() < 1e-4f)
      r = Cross(std::abs(f.y) < .9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0}, f);
    r = Normalize(r);
    const Vec3 u = Cross(f, r);
    // Column-vector matrix with the three basis vectors as columns.
    const float m[3][3] = {{r.x, u.x, f.x}, {r.y, u.y, f.y}, {r.z, u.z, f.z}};
    Quaternion q{};
    const float trace = m[0][0] + m[1][1] + m[2][2];
    if (trace > 0)
    {
      const float s = std::sqrt(trace + 1.f) * 2;
      q = {(m[2][1] - m[1][2]) / s, (m[0][2] - m[2][0]) / s, (m[1][0] - m[0][1]) / s, s * .25f};
    }
    else
    {
      const int i = m[0][0] > m[1][1] ? (m[0][0] > m[2][2] ? 0 : 2) : (m[1][1] > m[2][2] ? 1 : 2);
      const int j = (i + 1) % 3, k = (i + 2) % 3;
      const float s = std::sqrt(1.f + m[i][i] - m[j][j] - m[k][k]) * 2;
      q[i] = s * .25f;
      q[j] = (m[j][i] + m[i][j]) / s;
      q[k] = (m[k][i] + m[i][k]) / s;
      q[3] = (m[k][j] - m[j][k]) / s;
    }
    return q;
  }
  inline float WallFraction(float hit, float length, float margin = .15f)
  {
    return length > 1e-4f ? std::clamp((hit - margin) / length, 0.f, 1.f) : 1.f;
  }
  inline float EaseDistance(float previous, float free, float dt)
  {
    return free < previous ? free
                           : previous + (free - previous) * (1.f - std::exp(-8.f * std::clamp(dt, 0.f, .1f)));
  }
} // namespace ge::third_person::math
