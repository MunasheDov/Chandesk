/*
 * Minimal Freestanding Win64 CRT & Math Shims for Static WebM Codecs
 * (libvpx, libopus, stb_vorbis, nestegg).
 *
 * Keeps bin/chandesk.exe 100% CRT-free (zero msvcrt.dll).
 * Pure C11 + Win64 x86_64 inline asm for _setjmp / longjmp.
 */

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

extern void *os_mem_alloc(size_t size);
extern void *os_mem_calloc(size_t count, size_t elem_size);
extern void *os_mem_realloc(void *ptr, size_t size);
extern void  os_mem_free(void *ptr);

/* ---- Heap Wrappers ---- */

void *malloc(size_t size) {
    return os_mem_alloc(size);
}

void *calloc(size_t count, size_t elem_size) {
    return os_mem_calloc(count, elem_size);
}

void *realloc(void *ptr, size_t size) {
    return os_mem_realloc(ptr, size);
}

void free(void *ptr) {
    os_mem_free(ptr);
}

/* ---- String, Sort & Diagnostic Stubs ---- */

int strcmp(const char *a, const char *b) {
    const unsigned char *pa = (const unsigned char *)a;
    const unsigned char *pb = (const unsigned char *)b;
    while (*pa && *pa == *pb) {
        ++pa;
        ++pb;
    }
    return (int)*pa - (int)*pb;
}

static void swap_bytes(unsigned char *a, unsigned char *b, size_t size) {
    if (a == b) return;
    for (size_t i = 0; i < size; ++i) {
        unsigned char t = a[i];
        a[i] = b[i];
        b[i] = t;
    }
}

static void sift_down(unsigned char *base, size_t start, size_t end, size_t size,
                      int (*cmp)(const void *, const void *)) {
    size_t root = start;
    while (root * 2 + 1 <= end) {
        size_t child = root * 2 + 1;
        size_t sw = root;
        if (cmp(base + sw * size, base + child * size) < 0) sw = child;
        if (child + 1 <= end && cmp(base + sw * size, base + (child + 1) * size) < 0) sw = child + 1;
        if (sw == root) return;
        swap_bytes(base + root * size, base + sw * size, size);
        root = sw;
    }
}

void qsort(void *base_ptr, size_t nmemb, size_t size, int (*cmp)(const void *, const void *)) {
    if (!base_ptr || nmemb < 2 || size == 0 || !cmp) return;
    unsigned char *base = (unsigned char *)base_ptr;
    for (size_t start = nmemb / 2; start > 0; --start) {
        sift_down(base, start - 1, nmemb - 1, size, cmp);
    }
    for (size_t end = nmemb - 1; end > 0; --end) {
        swap_bytes(base, base + end * size, size);
        sift_down(base, 0, end - 1, size, cmp);
    }
}

double __mingw_strtod(const char *s, char **endptr) {
    if (endptr) *endptr = (char *)s;
    if (!s) return 0.0;
    if ((s[0] == 'N' || s[0] == 'n') && (s[1] == 'A' || s[1] == 'a') && (s[2] == 'N' || s[2] == 'n')) {
        if (endptr) *endptr = (char *)(s + 3);
        return __builtin_nan("");
    }
    return 0.0;
}

int __mingw_vsnprintf(char *buf, size_t cap, const char *fmt, va_list ap) {
    (void)ap;
    if (!buf || cap == 0) return 0;
    if (!fmt) {
        buf[0] = 0;
        return 0;
    }
    size_t i = 0;
    while (fmt[i] && i + 1 < cap) {
        buf[i] = fmt[i];
        ++i;
    }
    buf[i] = 0;
    return (int)i;
}

/* ---- Win64 x86_64 _setjmp / longjmp (No SEH unwind, 100% CRT-free) ---- */

#if defined(_WIN64) && (defined(__x86_64__) || defined(_M_X64))

__attribute__((naked, used))
int _setjmp(void *buf, void *frame) {
    (void)buf;
    (void)frame;
    __asm__ volatile(
        "movq %%rbx,   0(%%rcx)\n\t"
        "movq %%rbp,   8(%%rcx)\n\t"
        "movq %%rsi,  16(%%rcx)\n\t"
        "movq %%rdi,  24(%%rcx)\n\t"
        "movq %%r12,  32(%%rcx)\n\t"
        "movq %%r13,  40(%%rcx)\n\t"
        "movq %%r14,  48(%%rcx)\n\t"
        "movq %%r15,  56(%%rcx)\n\t"
        "leaq 8(%%rsp), %%rax\n\t"
        "movq %%rax,  64(%%rcx)\n\t"
        "movq (%%rsp), %%rax\n\t"
        "movq %%rax,  72(%%rcx)\n\t"
        "movdqu %%xmm6,   80(%%rcx)\n\t"
        "movdqu %%xmm7,   96(%%rcx)\n\t"
        "movdqu %%xmm8,  112(%%rcx)\n\t"
        "movdqu %%xmm9,  128(%%rcx)\n\t"
        "movdqu %%xmm10, 144(%%rcx)\n\t"
        "movdqu %%xmm11, 160(%%rcx)\n\t"
        "movdqu %%xmm12, 176(%%rcx)\n\t"
        "movdqu %%xmm13, 192(%%rcx)\n\t"
        "movdqu %%xmm14, 208(%%rcx)\n\t"
        "movdqu %%xmm15, 224(%%rcx)\n\t"
        "xorl %%eax, %%eax\n\t"
        "ret\n\t"
        :::
    );
}

__attribute__((naked, used))
void longjmp(void *buf, int val) {
    (void)buf;
    (void)val;
    __asm__ volatile(
        "movq   0(%%rcx), %%rbx\n\t"
        "movq   8(%%rcx), %%rbp\n\t"
        "movq  16(%%rcx), %%rsi\n\t"
        "movq  24(%%rcx), %%rdi\n\t"
        "movq  32(%%rcx), %%r12\n\t"
        "movq  40(%%rcx), %%r13\n\t"
        "movq  48(%%rcx), %%r14\n\t"
        "movq  56(%%rcx), %%r15\n\t"
        "movdqu  80(%%rcx), %%xmm6\n\t"
        "movdqu  96(%%rcx), %%xmm7\n\t"
        "movdqu 112(%%rcx), %%xmm8\n\t"
        "movdqu 128(%%rcx), %%xmm9\n\t"
        "movdqu 144(%%rcx), %%xmm10\n\t"
        "movdqu 160(%%rcx), %%xmm11\n\t"
        "movdqu 176(%%rcx), %%xmm12\n\t"
        "movdqu 192(%%rcx), %%xmm13\n\t"
        "movdqu 208(%%rcx), %%xmm14\n\t"
        "movdqu 224(%%rcx), %%xmm15\n\t"
        "movl %%edx, %%eax\n\t"
        "testl %%eax, %%eax\n\t"
        "jnz 1f\n\t"
        "movl $1, %%eax\n\t"
        "1:\n\t"
        "movq  64(%%rcx), %%rsp\n\t"
        "jmp *72(%%rcx)\n\t"
        :::
    );
}

#endif

/* ---- Pure IEEE-754 Double Math (for stb_vorbis MDCT & codebooks) ---- */

static inline uint64_t f64_to_u64(double x) {
    union { double d; uint64_t u; } v;
    v.d = x;
    return v.u;
}

static inline double u64_to_f64(uint64_t u) {
    union { double d; uint64_t u; } v;
    v.u = u;
    return v.d;
}

static inline int f64_is_nan_or_inf(double x) {
    return ((f64_to_u64(x) >> 52) & 0x7FFu) == 0x7FFu;
}

double floor(double x) {
    if (f64_is_nan_or_inf(x) || x == 0.0) return x;
    double ax = x < 0.0 ? -x : x;
    if (ax >= 4503599627370496.0) return x; /* 2^52 */
    int64_t i = (int64_t)x;
    double di = (double)i;
    return (x < di) ? (di - 1.0) : di;
}

double ldexp(double x, int e) {
    if (x == 0.0 || f64_is_nan_or_inf(x) || e == 0) return x;
    while (e > 512) {
        x *= u64_to_f64((uint64_t)(1023 + 512) << 52);
        e -= 512;
    }
    while (e < -512) {
        x *= u64_to_f64((uint64_t)(1023 - 512) << 52);
        e += 512;
    }
    return x * u64_to_f64((uint64_t)(1023 + e) << 52);
}

static double sin_poly(double r) {
    double r2 = r * r;
    return r * (1.0 + r2 * (-1.66666666666666324348e-1
              + r2 * ( 8.33333333332248946124e-3
              + r2 * (-1.98412698298579493134e-4
              + r2 * ( 2.75573137070700676789e-6
              + r2 * (-2.50507602534068634195e-8
              + r2 * ( 1.58969099521155010221e-10)))))));
}

static double cos_poly(double r) {
    double r2 = r * r;
    return 1.0 + r2 * (-0.5
               + r2 * ( 4.16666666666666019037e-2
               + r2 * (-1.38888888888741095749e-3
               + r2 * ( 2.48015872894767294178e-5
               + r2 * (-2.75573143513906633035e-7
               + r2 * ( 2.08757232129817482790e-9
               + r2 * (-1.13596475577881948265e-11)))))));
}

static void trig_reduce(double x, double *out_r, int *out_q) {
    const double inv_pio2 = 0.63661977236758138243;
    const double pio2_hi  = 1.57079632673412561417;
    const double pio2_lo  = 6.07710050650619224932e-11;
    double kd = floor(x * inv_pio2 + 0.5);
    int64_t k = (int64_t)kd;
    *out_r = (x - kd * pio2_hi) - kd * pio2_lo;
    *out_q = (int)(k & 3);
}

double sin(double x) {
    if (f64_is_nan_or_inf(x)) return __builtin_nan("");
    double r = 0.0;
    int q = 0;
    trig_reduce(x, &r, &q);
    switch (q) {
        case 0: return  sin_poly(r);
        case 1: return  cos_poly(r);
        case 2: return -sin_poly(r);
        default: return -cos_poly(r);
    }
}

double cos(double x) {
    if (f64_is_nan_or_inf(x)) return __builtin_nan("");
    double r = 0.0;
    int q = 0;
    trig_reduce(x, &r, &q);
    switch (q) {
        case 0: return  cos_poly(r);
        case 1: return -sin_poly(r);
        case 2: return -cos_poly(r);
        default: return  sin_poly(r);
    }
}

double exp(double x) {
    if (f64_is_nan_or_inf(x)) return x < 0.0 ? 0.0 : x;
    if (x < -745.0) return 0.0;
    if (x > 709.782712893384) return __builtin_inf();
    const double inv_ln2 = 1.44269504088896340736;
    const double ln2_hi  = 0.69314718036912381649;
    const double ln2_lo  = 1.90821492927058770002e-10;
    double kd = floor(x * inv_ln2 + 0.5);
    int k = (int)kd;
    double r = (x - kd * ln2_hi) - kd * ln2_lo;
    double p = 1.0 + r * (1.0 + r * (0.5
             + r * (1.66666666666666657415e-1
             + r * (4.16666666666666643537e-2
             + r * (8.33333333333333321769e-3
             + r * (1.38888888888888894190e-3
             + r * (1.98412698412698412529e-4
             + r * (2.48015873015873015661e-5
             + r * (2.75573192239858925107e-6
             + r * (2.75573192239858882747e-7))))))))));
    return ldexp(p, k);
}

double log(double x) {
    if (x != x || x < 0.0) return __builtin_nan("");
    if (x == 0.0) return -__builtin_inf();
    if (f64_is_nan_or_inf(x)) return x;

    int k = 0;
    uint64_t u = f64_to_u64(x);
    int e = (int)((u >> 52) & 0x7FFu);
    if (e == 0) {
        x *= 4503599627370496.0; /* normalize subnormal: * 2^52 */
        k -= 52;
        u = f64_to_u64(x);
        e = (int)((u >> 52) & 0x7FFu);
    }
    k += e - 1023;
    double m = u64_to_f64((u & 0x000FFFFFFFFFFFFFull) | ((uint64_t)1023 << 52));
    if (m > 1.41421356237309504880) {
        m *= 0.5;
        k += 1;
    }
    double t = (m - 1.0) / (m + 1.0);
    double t2 = t * t;
    double s = 1.0 + t2 * (1.0 / 3.0
             + t2 * (1.0 / 5.0
             + t2 * (1.0 / 7.0
             + t2 * (1.0 / 9.0
             + t2 * (1.0 / 11.0
             + t2 * (1.0 / 13.0
             + t2 * (1.0 / 15.0
             + t2 * (1.0 / 17.0))))))));
    const double ln2 = 0.69314718055994530942;
    return 2.0 * t * s + (double)k * ln2;
}

double pow(double x, double y) {
    if (y == 0.0 || x == 1.0) return 1.0;
    if (x != x || y != y) return __builtin_nan("");
    if (x == 0.0) return y > 0.0 ? 0.0 : __builtin_inf();
    if (x < 0.0) {
        double fy = floor(y);
        if (fy != y) return __builtin_nan("");
        int64_t iy = (int64_t)fy;
        double res = exp(y * log(-x));
        return (iy & 1) ? -res : res;
    }
    return exp(y * log(x));
}
