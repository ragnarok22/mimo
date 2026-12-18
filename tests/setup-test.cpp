#include "mimo/setup-input.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>

using namespace mimo;

static void setup_credentials() {
  SetupWifi wifi;
  SetupWifi::Random bytes{3, 0, 42, 1};
  wifi.assign("Mimo ab1234", bytes);
  assert(std::strcmp(wifi.network, "Mimo-Cloudy42") == 0);
  assert(wifi.device == "Mimo ab1234");
  const auto initial = wifi.passphrase;

  bytes[0] = 1;
  bytes[2] = 7;
  wifi.assign("Mimo ab1234", bytes);
  assert(std::strcmp(wifi.network, "Mimo-Boop07") == 0);
  assert(wifi.device == "Mimo ab1234" && wifi.passphrase == initial);
  for (size_t i = 3; i < bytes.size(); ++i) {
    const auto original = bytes[i];
    bytes[i] = 255;
    wifi.assign("Mimo ab1234", bytes);
    assert(wifi.passphrase != initial);
    assert(std::strcmp(wifi.network, "Mimo-Boop07") == 0);
    bytes[i] = original;
  }
  for (unsigned i = 0; i < 256; ++i) {
    bytes.fill(i);
    wifi.assign("Mimo ab1234", bytes);
    const std::string ssid(wifi.network);
    assert(ssid.starts_with("Mimo-"));
    assert(ssid.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ", 5) ==
           ssid.size() - 2);
    assert(ssid.find_last_not_of("0123456789") == ssid.size() - 3);
    // Equal word selectors in bytes 0 and 3 must pick the same dictionary entry.
    const auto word = ssid.substr(5, ssid.size() - 7);
    assert(wifi.passphrase.starts_with(word + '-'));
    assert(wifi.passphrase.size() <= 26 &&
           std::count(wifi.passphrase.begin(), wifi.passphrase.end(), '-') == 4);
    assert(wifi.passphrase.find_first_of(";:,\\") == std::string::npos);
  }
}

static void onboarding() {
  Onboarding o;
  o.status(true, false, false);
  assert(!o.active());
  o.step = Step::Waiting;
  o.status(true, false, false);
  assert(o.step == Step::Scan);
  o.status(true, true, false);
  assert(o.step == Step::Joining);
  o.status(true, false, true);
  assert(o.step == Step::Retry);
  o.link("10.0.0.9");
  assert(o.step == Step::Link);
  o.connection(true);
  o.connection(false);
  assert(o.step == Step::Link);
  assert(o.expire() && !o.expire());
  assert(!o.status(true, false, false));
  assert(!o.connection(true));
  assert(!o.link("10.0.0.10", true));
  assert(o.step == Step::Expired);
  o.step = Step::Waiting;
  assert(o.link("10.0.0.10", true));
  assert(o.step == Step::Ready && !o.expire());
}

static void choose_provider() {
  Onboarding setup;
  setup.step = Step::Waiting;
  setup.profiles = {4, 0};
  assert(setup.link("localhost", true) && setup.step == Step::Choose);
  assert(!setup.connection(true) && !setup.choose(ProviderId::Assist));
  assert(setup.choose(ProviderId::Hermes) && setup.step == Step::Link);
  assert(setup.connection(true) && setup.step == Step::Ready);
  assert(setup.connection(false) && setup.step == Step::Link);
  assert(setup.expire() && !setup.connection(true));
}

static void confirm_and_cancel() {
  Onboarding setup;
  setup.step = Step::Link;
  SetupInput input;
  auto tap = [&](bool can_reset) {
    input.handle({Phase::Press, 233, 365, 0}, setup, true, can_reset);
    input.handle({Phase::Release, 233, 365, 100}, setup, true, can_reset);
  };
  tap(false);
  assert(setup.step == Step::Link);
  tap(true);
  assert(setup.step == Step::Reset);
  tap(true);
  assert(setup.step == Step::Ready); // The provider became available during confirmation.
  setup.step = Step::Off;
  setup.confirm_reset();
  tap(true);
  assert(!setup.active());
}

static void reset_requires_continuous_contact() {
  SetupInput input;
  Onboarding setup;
  setup.confirm_reset();
  auto send = [&](Phase phase, uint32_t now, int x = 233) {
    return input.handle({phase, x, 293, now}, setup, false, true);
  };
  send(Phase::Press, 0);
  assert(input.holding() && input.progress(1500) == 105);
  send(Phase::Move, 100, 250);
  assert(!input.holding() && send(Phase::Move, 3100) == Action::None);
  send(Phase::Press, 3500);
  send(Phase::Lost, 4000);
  assert(!input.holding() && send(Phase::Move, 6600) == Action::None);
  send(Phase::Press, UINT32_MAX - 1499);
  assert(send(Phase::Move, 1499) != Action::Erase);
  assert(send(Phase::Move, 1500) == Action::Erase);
  assert(send(Phase::Move, 1501) == Action::None);
}

int main() {
  setup_credentials();
  onboarding();
  choose_provider();
  confirm_and_cancel();
  reset_requires_continuous_contact();
  std::puts("Mimo setup checks passed");
}
