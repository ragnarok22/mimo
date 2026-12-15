#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace mimo {

enum class Page { Face, Settings, Info, Style, Metrics };

class Navigation {
public:
  static constexpr int width = 466;
  static int position(Page page) {
    return page == Page::Face ? 0 : page == Page::Settings ? width : 2 * width;
  }
  Page page() const { return page_; }
  Page detail() const { return detail_; }
  int offset() const { return offset_; }
  bool sliding() const { return offset_ != position(page_); }

  bool go(Page page, uint32_t now) {
    if (page_ == page)
      return false;
    page_ = page;
    // Keep the outgoing detail visible until it has slid out of view.
    if (page == Page::Style || page == Page::Info || page == Page::Metrics)
      detail_ = page;
    start_ = now;
    from_ = offset_;
    return true;
  }

  bool advance(uint32_t now) {
    if (!sliding())
      return false;
    const float t = std::min(1.0f, (now - start_) / 265.0f);
    offset_ = from_ + std::lround((position(page_) - from_) * t * t * (3 - 2 * t));
    return true;
  }

private:
  Page page_ = Page::Face, detail_ = Page::Info;
  int offset_ = 0, from_ = 0;
  uint32_t start_ = 0;
};

} // namespace mimo
