#pragma once
#include "planeslate/domain.hpp"

#if (defined(PLANESLATE_MICRO) + defined(PLANESLATE_MINI) + defined(PLANESLATE_PLUS)) != 1
#error Select exactly one PlaneSlate product at build time.
#endif

namespace planeslate {
#if defined(PLANESLATE_MICRO)
#if defined(PLANESLATE_MICRO_480)
inline constexpr Product product = micro_480;
#elif defined(PLANESLATE_MICRO_466)
inline constexpr Product product = micro_466;
#elif defined(PLANESLATE_MICRO_240)
inline constexpr Product product = micro_240;
#else
inline constexpr Product product = micro;
#endif
#elif defined(PLANESLATE_PLUS)
inline constexpr Product product = plus;
#else
inline constexpr Product product = mini;
#endif
}
