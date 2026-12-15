#pragma once
#include <cstddef>
int mbedtls_platform_set_calloc_free(void*(*)(std::size_t,std::size_t),void(*)(void*));
