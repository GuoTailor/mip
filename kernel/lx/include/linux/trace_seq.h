#ifndef _LX_LINUX_TRACE_SEQ_H
#define _LX_LINUX_TRACE_SEQ_H
/* trace events are not compiled in; the enums their definitions mention are simply left empty */
#ifndef TRACE_DEFINE_ENUM
#define TRACE_DEFINE_ENUM(x)
#endif
#ifndef tracepoint_string
#define tracepoint_string(s) (s)
#endif
#endif
