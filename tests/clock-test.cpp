#include "mimo/clock-editor.h"
#include <cassert>
#include <cstdio>

using namespace mimo;

int main() {
  ClockSample sample{1704067200, {1, 0, 1, 1, 2024}}; // Midnight UTC on January 1.
  assert(sample.at({}) == sample.local);
  assert((sample.at({-12}) == Clock{21, 0, 31, 12, 2023}));
  assert((sample.at({23}) == Clock{5, 45, 1, 1, 2024}));
  assert(!ClockSample{}.at({4}).valid());
  assert((!Zone{57}.valid() && !Zone{-49}.valid()));
  ClockEditor edit;
  assert(!edit.tap(104, 240) && edit.draft.quarters == -4);
  assert(!edit.tap(276, 240) && edit.draft.quarters == -3);
  assert(edit.tap(233, 370));
  edit.draft.adjust(999);
  assert(edit.draft.quarters == 56);
  edit.draft.adjust(-999);
  assert(edit.draft.quarters == -48);
  assert(!edit.tap(233, 305) && !edit.draft.fixed());
  std::puts("Clock checks passed");
}
