/* Eligible physical mask-7 batches only. Preserve each attribute's original
 * bounds, defaults and position/color/UV read order. No retained guest data. */
static void probe_decode7(const uint8_t *mem, uint32_t index, float *out) {
    const VertexAttr *a=&s_gpu.attr[0];
    uint64_t at=(uint64_t)a->offset+(uint64_t)index*a->stride;
    out[0]=out[1]=out[2]=0.0f;out[3]=1.0f;
    if(a->offset && guest_span_ok(at,12)) {
        const float *p=(const float *)(mem+at);
        out[0]=p[0];out[1]=p[1];out[2]=p[2];
    }
    a=&s_gpu.attr[1];at=(uint64_t)a->offset+(uint64_t)index*a->stride;
    out[4]=out[5]=out[6]=0.0f;out[7]=1.0f;
    if(a->offset && guest_span_ok(at,4)) {
        const uint8_t *p=mem+at;
        out[4]=(float)p[2]/255.0f;out[5]=(float)p[1]/255.0f;
        out[6]=(float)p[0]/255.0f;out[7]=(float)p[3]/255.0f;
    }
    a=&s_gpu.attr[2];at=(uint64_t)a->offset+(uint64_t)index*a->stride;
    out[8]=out[9]=out[10]=0.0f;out[11]=1.0f;
    if(a->offset && guest_span_ok(at,8)) {
        const float *p=(const float *)(mem+at);out[8]=p[0];out[9]=p[1];
    }
}
