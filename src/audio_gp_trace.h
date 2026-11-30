/* Private diagnostic wire format, version 1, little endian Windows x64. */
#pragma once
#include <stdint.h>
enum { GP_TRACE_MAGIC=0x52545047, GP_TRACE_VERSION=1,
    GP_TRACE_READ=1,GP_TRACE_READ_RESULT,GP_TRACE_WRITE,GP_TRACE_BUS_READ,
    GP_TRACE_BUS_WRITE,GP_TRACE_REG_READ,GP_TRACE_REG_WRITE,GP_TRACE_FRAME,
    GP_TRACE_FRAME_RESULT,GP_TRACE_FLOAT_INPUT,GP_TRACE_END };
typedef struct GpTraceRecord {uint32_t kind,a,b,bytes;} GpTraceRecord;
