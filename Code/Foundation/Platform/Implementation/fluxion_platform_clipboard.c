/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The clipboard's text: valid UTF-8 in, lines ended by \n out. */
#include "fluxion_platform_internal.h"

fx_platform_error fx_platform_set_clipboard_text(fx_platform_context *ctx, const char *text, size_t len) {
    if (!fx__utf8_valid(text, len) || !ctx->vt->set_clipboard_text) return FX_PLATFORM_UNAVAILABLE;
    return ctx->vt->set_clipboard_text(ctx->impl, text, len);
}

fx_platform_error fx_platform_clipboard_text(fx_platform_context *ctx, const char **text, size_t *len) {
    ctx->clipboard.len = 0;
    *text = "", *len = 0;
    if (!ctx->vt->clipboard_text) return FX_PLATFORM_UNAVAILABLE;
    fx_platform_error err = ctx->vt->clipboard_text(ctx->impl, &ctx->clipboard);
    if (err) return err;
    if (!fx__normalize_text(&ctx->clipboard)) return FX_PLATFORM_OUT_OF_MEMORY;
    if (ctx->clipboard.items) *text = ctx->clipboard.items, *len = ctx->clipboard.len;
    return FX_PLATFORM_OK;
}

bool fx_platform_has_clipboard_text(fx_platform_context *ctx) {
    return ctx->vt->has_clipboard_text && ctx->vt->has_clipboard_text(ctx->impl);
}
