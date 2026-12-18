#include "mimo/provider-options.h"
#include <cassert>
#include <cstdio>
using namespace mimo;

int main() {
  constexpr auto assist = ProviderId::Assist;
  constexpr auto hermes = ProviderId::Hermes;
  constexpr ProviderOptions both{6, 2};
  static_assert(both.resolve(hermes).id == hermes && !both.resolve(hermes).wake);
  static_assert(both.next(assist) == hermes && both.next(hermes) == assist);
  static_assert(both.resolve(static_cast<ProviderId>(255)).id == assist);
  constexpr ProviderOptions single{2, 2};
  static_assert(single.next(assist) == assist && single.resolve(hermes).wake);
  static_assert(ProviderOptions{}.resolve(assist).id == ProviderId::Offline);
  std::puts("Provider selection checks passed");
}
