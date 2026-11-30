/*
 * Linux-only support for the native host (experimental).
 *
 * - punisher_sha256_file: XBE identity check (OpenSSL, already a framework
 *   dependency on POSIX).
 * - The project's D3D11 renderer is not built on Linux. probe_graphics.c asks
 *   it whether an image copy can be prepared on the GPU; answering 0 selects
 *   the documented reference path (the caller finishes all pending software
 *   GPU work first), and there is no GPU-side copy to record writes for.
 * - PFB capture is a Windows diagnostic; only its registration hooks exist.
 */
#include <openssl/evp.h>
#include <stdio.h>

int punisher_sha256_file(const char *path, char out_hex[65])
{
    unsigned char buf[1 << 16], md[32];
    unsigned int md_len = 0;
    size_t n;
    FILE *f = fopen(path, "rb");
    if (!f)
        return 0;
    EVP_MD_CTX *ctx = EVP_MD_CTX_new();
    int ok = ctx && EVP_DigestInit_ex(ctx, EVP_sha256(), NULL);
    while (ok && (n = fread(buf, 1, sizeof(buf), f)) > 0)
        ok = EVP_DigestUpdate(ctx, buf, n);
    ok = ok && !ferror(f) && EVP_DigestFinal_ex(ctx, md, &md_len) && md_len == 32;
    EVP_MD_CTX_free(ctx);
    fclose(f);
    for (unsigned i = 0; ok && i < 32; i++)
        snprintf(out_hex + 2 * i, 3, "%02x", md[i]);
    return ok;
}

__attribute__((weak)) int probe_renderer_prepare_copy(unsigned source, unsigned source_bytes,
                                unsigned destination, unsigned destination_bytes)
{
    (void)source; (void)source_bytes; (void)destination; (void)destination_bytes;
    return 0; /* reference path */
}

__attribute__((weak)) void probe_renderer_note_write(unsigned destination, unsigned bytes)
{
    (void)destination; (void)bytes;
}

/* The rest of the renderer interface src/probe_graphics_core.inc uses (see
 * src/renderer/d3d11_renderer.h), for a build without the D3D11 renderer
 * (weak: when it is linked, its own definitions serve every renderer mode).
 * The GL and software renderers are synchronous: no release or fence event is
 * ever queued, which is what the D3D11 renderer answers with
 * PUNISHER_ASYNC_SEMAPHORE/FENCE off. */
__attribute__((weak)) void probe_renderer_drain_releases(void) {}
__attribute__((weak)) void probe_renderer_poll_releases(void) {}
__attribute__((weak)) int probe_renderer_take_release(unsigned int va, unsigned int value) { (void)va; (void)value; return 0; }
__attribute__((weak)) void probe_renderer_set_event_signal(int (*signal)(unsigned int event)) { (void)signal; }
__attribute__((weak)) int probe_renderer_defer_event(unsigned int event) { (void)event; return 0; }
__attribute__((weak)) int probe_renderer_async_fence(void) { return 0; }
__attribute__((weak)) void probe_renderer_idle(void) {}
__attribute__((weak)) int probe_renderer_gpu_frame(unsigned int fb_va, unsigned int pitch, unsigned int width,
                                                   unsigned int height, void **handle)
{
    (void)fb_va; (void)pitch; (void)width; (void)height; (void)handle;
    return 0;
}

/* probe_pfb_* are the shared src/probe_pfb_capture.inc (renderer_support_linux.c). */
