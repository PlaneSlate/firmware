#pragma once
#include "mini_diagnostic_state.hpp"
namespace planeslate::esp::mini_diag {
#if (defined(PLANESLATE_MINI_DIAGNOSTICS) && defined(PLANESLATE_MINI)) || (defined(PLANESLATE_PLUS_DIAGNOSTICS) && defined(PLANESLATE_PLUS))
void start();
void mark(Lane,Phase);
void add(Counter);
void i2c_ok();
void frame();
void touch_flags(bool raw,bool clock,bool wake);
#else
inline void start(){}
inline void mark(Lane,Phase){}
inline void add(Counter){}
inline void i2c_ok(){}
inline void frame(){}
inline void touch_flags(bool,bool,bool){}
#endif
}
