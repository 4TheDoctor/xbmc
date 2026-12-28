/*
 *  Definitions for weak references that the native-app converter cannot leave
 *  unresolved (it requires every undefined symbol to come from a Sony stub).
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <stddef.h>

/* zstd tracing hooks (weak in libzstd; 0 = tracing disabled). */
typedef unsigned long long ZSTD_TraceCtx;
ZSTD_TraceCtx ZSTD_trace_compress_begin(const void* cctx) { (void)cctx; return 0; }
void ZSTD_trace_compress_end(ZSTD_TraceCtx ctx, const void* trace) { (void)ctx; (void)trace; }
ZSTD_TraceCtx ZSTD_trace_decompress_begin(const void* dctx) { (void)dctx; return 0; }
void ZSTD_trace_decompress_end(ZSTD_TraceCtx ctx, const void* trace) { (void)ctx; (void)trace; }

/*
 * C++ thread_local init functions (_ZTH<mangled-name>): the compiler references
 * them weakly from every TU that touches a thread_local, and they resolve to
 * null when the variable has no dynamic initializer (the defining TU emits
 * nothing). The native-app converter rejects any undefined symbol, weak or
 * not, so give them a no-op body: the TLS wrapper calls it, nothing happens,
 * the variable keeps its static (zero) initialization - which is correct
 * precisely because no dynamic init exists.
 *
 *   XBMCAddon::xbmcgui::InterceptorBase::upcallTls  (a plain thread_local
 *   pointer in xbmc/interfaces/legacy/Window.cpp; Python GUI bindings)
 */
void _ZTHN9XBMCAddon7xbmcgui15InterceptorBase9upcallTlsE(void)
{
}
