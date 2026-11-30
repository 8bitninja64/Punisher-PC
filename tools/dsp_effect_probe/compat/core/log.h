#pragma once
#include <cstdio>
#define LOGR(...) do { std::fprintf(stderr, __VA_ARGS__); std::fputc('\n', stderr); } while (0)
