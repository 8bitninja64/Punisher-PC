/* The isolated host-effect fixture supplies a bounded state-memory read. */
#pragma once
#include <cstdint>
namespace kernel { uint32_t R32(uint32_t address); }
