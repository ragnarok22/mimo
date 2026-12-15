#pragma once

#include "assistant.h"
#include <algorithm>
#include <cmath>

namespace mimo {

struct Expression {
  float width = 62, height = 108, tilt = 0;
  float x = 0, y = 0;
  float mouth = 54, smile = 14, open = 0;
  float light = 1, warmth = 0;
  bool operator==(const Expression&) const = default;
};

class Animation {
public:
  void seed(uint32_t seed) { seed_ = seed; }

  bool update(State state, uint32_t now, float motion, float amplitude) {
    const auto previous = frame;
    const float dt = std::min<uint32_t>(now - last_, 80);
    last_ = now;
    if (state != state_) {
      state_ = state;
      entered_ = now;
      from_ = pose_;
    }
    const float age = (now - entered_) * 0.001f;
    phase_ = std::fmod(phase_ + dt * 0.001f, 120.0f);
    const float breath = std::sin(phase_ * 1.571f);
    if (now - looked_ >= look_delay_) {
      looked_ = now;
      look_delay_ = 1300 + random() % 3200;
      look_x_ = static_cast<int>(random() % 23) - 11;
      look_y_ = static_cast<int>(random() % 11) - 5;
    }
    const float follow = 1 - std::exp(-dt / 115.0f);
    gaze_x_ += (look_x_ - gaze_x_) * follow;
    gaze_y_ += (look_y_ - gaze_y_) * follow;

    Expression target;
    switch (state) {
    case State::Booting: {
      const float rise = smooth(age / 1.1f);
      target = {14 + 28 * rise, 14 + 28 * rise, 0, 0, 25 - 25 * rise, 14, 0, 0, rise};
      break;
    }
    case State::Idle:
      target.x = gaze_x_ * motion;
      target.y = gaze_y_ * motion;
      target.tilt = gaze_x_ * 0.36f * motion;
      target.smile += 0.24f * std::abs(target.x);
      break;
    case State::Listening: {
      const float pulse = motion * std::sin(age * 4);
      target = {75 + pulse * 3, 132 + pulse * 4, 5, 0, -6, 25, 0, 19 + pulse * 3};
      break;
    }
    case State::Thinking:
      target = {56, 82, 16, 19, -24, 38, 0};
      break;
    case State::Speaking: {
      const float level = std::clamp(amplitude, 0.0f, 1.0f);
      jaw_ += (level - jaw_) * (1 - std::exp(-dt / (level > jaw_ ? 32.0f : 85.0f)));
      const float voice = jaw_ * (0.4f + 0.6f * motion);
      target = {62, 100 + 9 * voice, -3, 0, -5 - voice * 4, 60 - voice * 18, 5, voice * 38};
      break;
    }
    case State::Sleeping:
      target = {64, 9, 0, 0, 21, 25, 3, 0, 0.52f};
      break;
    case State::Muted:
      target = {60, 49, 0, 0, 7, 41, 0, 0, 0.65f};
      break;
    case State::Disconnected:
      target = {51, 76, -17, -10, 12, 38, -8, 0, 0.85f, 0.64f};
      break;
    case State::Error:
      target = {58, 60, 0, 0, 0, 47, -12, 0, 1, 1};
      break;
    }
    if (state != State::Speaking)
      jaw_ = 0;
    target.y += motion * breath * (state == State::Sleeping ? 5 : 3);
    target.height += motion * breath * 2;
    mix(target, smooth(age / 0.32f));
    frame = pose_;

    // A quick close followed by a softer, slightly longer reopening.
    const uint32_t elapsed = now - blink_;
    if (elapsed > blink_delay_ + 180) {
      blink_ = now;
      blink_delay_ = 2400 + random() % 4600;
    } else if (elapsed > blink_delay_ && age > 0.35f && state != State::Sleeping &&
               state != State::Error && state != State::Booting) {
      const float t = elapsed - blink_delay_;
      const float shut = smooth(t < 65 ? t / 65 : (180 - t) / 115);
      frame.height += (9 - frame.height) * shut;
      frame.tilt *= 1 - shut;
    }
    const float step = dt / 240;
    auto fade = [step](float value, bool visible) {
      return std::clamp(value + (visible ? step : -step), 0.0f, 1.0f);
    };
    const float previous_overlay = dots + cross + sealed;
    dots = fade(dots, state == State::Thinking);
    cross = fade(cross, state == State::Error);
    sealed = fade(sealed, state == State::Muted);
    wave = phase_ * 5.5f;
    intensity = motion;

    // Keep the continuous pose for interpolation, but skip identical pixel frames.
    frame.x = std::round(frame.x);
    frame.y = std::round(frame.y);
    frame.height = std::round(frame.height);
    frame.tilt = std::round(frame.tilt);
    frame.smile = std::round(frame.smile);
    return frame != previous || dots > 0 || previous_overlay != dots + cross + sealed;
  }

  Expression frame;
  float dots = 0, cross = 0, sealed = 0, wave = 0, intensity = 0;

private:
  static float smooth(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
  }
  uint32_t random() {
    seed_ = seed_ * 1664525u + 1013904223u;
    return seed_ >> 8;
  }

  void mix(const Expression& to, float t) {
    auto blend = [t](float a, float b) { return a + (b - a) * t; };
    pose_ = {blend(from_.width, to.width), blend(from_.height, to.height),
             blend(from_.tilt, to.tilt),   blend(from_.x, to.x),
             blend(from_.y, to.y),         blend(from_.mouth, to.mouth),
             blend(from_.smile, to.smile), blend(from_.open, to.open),
             blend(from_.light, to.light), blend(from_.warmth, to.warmth)};
  }

  State state_ = State::Idle;
  Expression pose_{12, 12, 0, 0, 25, 12, 0, 0, 0}, from_ = pose_;
  uint32_t seed_ = 1, entered_ = 0, last_ = 0, looked_ = 0, look_delay_ = 2800;
  uint32_t blink_ = 0, blink_delay_ = 3500;
  float phase_ = 0, gaze_x_ = 0, gaze_y_ = 0, look_x_ = 0, look_y_ = 0, jaw_ = 0;
};

} // namespace mimo
