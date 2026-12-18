#include "mimo/controls.h"
#include <cassert>
#include <cstdio>

using namespace mimo;

static void gestures() {
  Touch t;
  t.press(10, 10, 0);
  assert(t.release(10, 10, 100) == Gesture::None);
  t.press(233, 233, 0);
  t.move(310, 233);
  assert(t.release(233, 233, 300) == Gesture::None);
  t.press(233, 233, 0);
  assert(t.release(90, 400, 300) == Gesture::None);
  t.press(350, 230, 0);
  assert(t.release(180, 265, 500) == Gesture::Left);
  t.press(100, 245, 0);
  assert(t.release(305, 260, 300) == Gesture::Right);
  t.press(233, 233, 0);
  assert(t.release(235, 240, 250) == Gesture::Tap);
  assert(t.release(235, 240, 250) == Gesture::None);
}

static void navigation() {
  Navigation nav;
  assert(!nav.advance(0) && !nav.sliding());
  assert(nav.go(Page::Style, UINT32_MAX - 99));
  assert(nav.advance(32) && nav.sliding());
  const auto midway = nav.offset();
  assert(midway > 0 && midway < Navigation::width * 2);
  assert(nav.go(Page::Face, 32));
  assert(nav.detail() == Page::Style && nav.advance(32) && nav.offset() == midway);
  assert(nav.advance(297) && nav.offset() == 0 && !nav.sliding());
  assert(nav.go(Page::Info, 400) && nav.advance(665));
  assert(nav.go(Page::Metrics, 666) && !nav.sliding());
  assert(nav.detail() == Page::Metrics && !nav.go(Page::Metrics, 667));
}

static void controls() {
  Controls input;
  Settings settings;
  Appearance style;
  auto event = [&](Phase phase, int x, int y, Page page = Page::Settings) {
    return input.handle({phase, x, y, 1}, page, settings, style);
  };
  assert(event(Phase::Press, 233, 137) == Action::Apply && settings.volume == 50);
  assert(event(Phase::Move, 500, 137) == Action::Apply && settings.volume == 100);
  assert(event(Phase::Release, 390, 137) == Action::Redraw && !input.down());
  assert(event(Phase::Press, 90, 209) == Action::Apply && settings.brightness == 10);
  event(Phase::Lost, 0, 0);
  assert(input.dragging() == Slider::None && !input.down());
  assert(event(Phase::Release, 233, 400) == Action::None);
  assert(event(Phase::Press, 90, 326, Page::Style) == Action::Redraw);
  assert(settings.motion == 0 && settings.brightness == 10);
  input.cancel();
  assert(event(Phase::Press, 376, 246, Page::Style) == Action::Redraw);
  assert(style.hues[0] == 255 && style.hues[1] == 151);
  input.cancel();
  auto tap = [&](Page page, int x, int y) {
    event(Phase::Press, x, y, page);
    return event(Phase::Release, x, y, page);
  };
  assert(tap(Page::Face, 233, 233) == Action::Talk);
  assert(tap(Page::Settings, 347, 65) == Action::Language);
  assert(tap(Page::Settings, 233, 268) == Action::Style);
  assert(tap(Page::Info, 233, 178) == Action::Provider);
  assert(tap(Page::Info, 308, 112) == Action::Clock);
  assert(tap(Page::Info, 145, 94) == Action::Metrics);
  assert(tap(Page::Metrics, 121, 65) == Action::Info);
  assert(tap(Page::Style, 233, 387) == Action::Dial);
  for (int i = 0; i < 5; ++i) {
    tap(Page::Style, 105 + 64 * i, 191);
    assert(style.selected == i);
  }
}

int main() {
  gestures();
  navigation();
  controls();
  std::puts("Mimo input checks passed");
}
