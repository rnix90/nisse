/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Tests of user32 pointer, touch hit-testing and window feedback functions. */

#define _WIN32_WINNT 0x0A00
#define WINVER 0x0A00
#include <windows.h>
#include <stdio.h>
#include <string.h>

typedef BOOL (WINAPI *get_pointer_device_fn)(HANDLE, POINTER_DEVICE_INFO *);
typedef BOOL (WINAPI *skip_frame_fn)(UINT32);
typedef BOOL (WINAPI *get_transform_fn)(UINT32, UINT32, INPUT_TRANSFORM *);
typedef BOOL (WINAPI *prox_rect_fn)(const RECT *, const TOUCH_HIT_TESTING_INPUT *,
                                    TOUCH_HIT_TESTING_PROXIMITY_EVALUATION *);
typedef BOOL (WINAPI *prox_poly_fn)(UINT32, const POINT *, const TOUCH_HIT_TESTING_INPUT *,
                                    TOUCH_HIT_TESTING_PROXIMITY_EVALUATION *);
typedef LRESULT (WINAPI *pack_prox_fn)(const TOUCH_HIT_TESTING_INPUT *,
                                       const TOUCH_HIT_TESTING_PROXIMITY_EVALUATION *);
typedef BOOL (WINAPI *set_feedback_fn)(HWND, FEEDBACK_TYPE, DWORD, UINT32, const void *);
typedef BOOL (WINAPI *get_feedback_fn)(HWND, FEEDBACK_TYPE, DWORD, UINT32 *, void *);
typedef void (WINAPI *destroy_synth_fn)(HSYNTHETICPOINTERDEVICE);
typedef HSYNTHETICPOINTERDEVICE (WINAPI *create_synth_fn)(POINTER_INPUT_TYPE, ULONG,
                                                          POINTER_FEEDBACK_MODE);

static get_pointer_device_fn p_GetPointerDevice;
static skip_frame_fn p_SkipPointerFrameMessages;
static get_transform_fn p_GetPointerInputTransform;
static prox_rect_fn p_EvaluateProximityToRect;
static prox_poly_fn p_EvaluateProximityToPolygon;
static pack_prox_fn p_PackTouchHitTestingProximityEvaluation;
static set_feedback_fn p_SetWindowFeedbackSetting;
static get_feedback_fn p_GetWindowFeedbackSetting;
static destroy_synth_fn p_DestroySyntheticPointerDevice;
static create_synth_fn p_CreateSyntheticPointerDevice;

#define LOAD(fn, type, name) \
    do { \
        fn = (type)GetProcAddress(m, name); \
        if (!fn) printf("%s: missing\n", name); \
    } while (0)

/* Answer strings of a loop, to print only the values that differ from the usual one. */
#define MAXV 40
static char keys[MAXV][200];
static unsigned long vals[MAXV];
static int nvals;

static void add_val(unsigned long v, const char *key)
{
    if (nvals < MAXV) {
        vals[nvals] = v;
        strcpy(keys[nvals], key);
        nvals++;
    }
}

/* Print the usual answer once, and each value whose answer differs from it. */
static void report(const char *name, const char *what)
{
    int best = 0, bestcount = 0, i, j, count;

    for (i = 0; i < nvals; i++) {
        count = 0;
        for (j = 0; j < nvals; j++)
            if (!strcmp(keys[i], keys[j])) count++;
        if (count > bestcount) {
            bestcount = count;
            best = i;
        }
    }
    printf("%s: usual answer for %d of %d values (%s): %s\n", name, bestcount, nvals, what, keys[best]);
    for (i = 0; i < nvals; i++)
        if (strcmp(keys[i], keys[best]))
            printf("%s: %s %lu: %s\n", name, what, vals[i], keys[i]);
    nvals = 0;
}

/* Says whether a buffer still holds the 0x5A fill that the test wrote before the call. */
static const char *state(const void *p, size_t n)
{
    const unsigned char *c = p;
    size_t i;

    for (i = 0; i < n; i++)
        if (c[i] != 0x5A) return "changed";
    return "unchanged";
}

static RECT mkrect(LONG l, LONG t, LONG r, LONG b)
{
    RECT x;
    x.left = l;
    x.top = t;
    x.right = r;
    x.bottom = b;
    return x;
}

static const char *tf(BOOL b)
{
    return b ? "TRUE" : "FALSE";
}

/* GetPointerDevice: parameter checks and the no-device answers. */
static void test_get_pointer_device(void)
{
    static const char *labels[] = { "device NULL", "device INVALID_HANDLE_VALUE", "device 1" };
    HANDLE devs[3];
    POINTER_DEVICE_INFO info;
    BOOL ret;
    int i;

    devs[0] = NULL;
    devs[1] = INVALID_HANDLE_VALUE;
    devs[2] = (HANDLE)(ULONG_PTR)1;
    for (i = 0; i < 3; i++) {
        memset(&info, 0x5A, sizeof info);
        SetLastError(0xdeadbeef);
        ret = p_GetPointerDevice(devs[i], &info);
        if (ret)
            printf("GetPointerDevice: %s: TRUE\n", labels[i]);
        else
            printf("GetPointerDevice: %s: FALSE err %lu, output %s\n", labels[i],
                   GetLastError(), state(&info, sizeof info));
    }
}

/* SkipPointerFrameMessages: no window owned by this thread has pointer input. */
static void test_skip_frame(void)
{
    static const UINT32 ids[4] = { 0, 1, 2, 0xFFFFFFFF };
    BOOL ret;
    int i;

    for (i = 0; i < 4; i++) {
        SetLastError(0xdeadbeef);
        ret = p_SkipPointerFrameMessages(ids[i]);
        if (ret)
            printf("SkipPointerFrameMessages: pointerId %lu: TRUE\n", (unsigned long)ids[i]);
        else
            printf("SkipPointerFrameMessages: pointerId %lu: FALSE err %lu\n",
                   (unsigned long)ids[i], GetLastError());
    }
}

/* GetPointerInputTransform: no message has been retrieved, so there is no transform. */
static void test_transform(void)
{
    INPUT_TRANSFORM tr[8];
    UINT32 count;
    BOOL ret;
    char key[200];

    nvals = 0;
    for (count = 0; count <= 4; count++) {
        memset(tr, 0x5A, sizeof tr);
        SetLastError(0xdeadbeef);
        ret = p_GetPointerInputTransform(0, count, tr);
        if (ret)
            sprintf(key, "TRUE, output %s", state(tr, sizeof tr));
        else
            sprintf(key, "FALSE err %lu, output %s", GetLastError(), state(tr, sizeof tr));
        add_val(count, key);
    }
    report("GetPointerInputTransform", "historyCount");

    memset(tr, 0x5A, sizeof tr);
    SetLastError(0xdeadbeef);
    ret = p_GetPointerInputTransform(0xFFFFFFFF, 1, tr);
    if (ret)
        printf("GetPointerInputTransform: pointerId 4294967295 historyCount 1: TRUE\n");
    else
        printf("GetPointerInputTransform: pointerId 4294967295 historyCount 1: FALSE err %lu, output %s\n",
               GetLastError(), state(tr, sizeof tr));
}

/* Two calls with different fill bytes: a value both calls write the same way is printed. */
static void prox_rect(const char *label, RECT box, UINT32 id, LONG x, LONG y,
                      RECT bb, RECT nob, UINT32 orient)
{
    TOUCH_HIT_TESTING_INPUT in;
    TOUCH_HIT_TESTING_PROXIMITY_EVALUATION ev1, ev2;
    RECT b = box;
    BOOL r1, r2;
    DWORD e1;

    memset(&in, 0, sizeof in);
    in.pointerId = id;
    in.point.x = x;
    in.point.y = y;
    in.boundingBox = bb;
    in.nonOccludedBoundingBox = nob;
    in.orientation = orient;
    memset(&ev1, 0x5A, sizeof ev1);
    SetLastError(0xdeadbeef);
    r1 = p_EvaluateProximityToRect(&b, &in, &ev1);
    e1 = GetLastError();
    memset(&ev2, 0xA5, sizeof ev2);
    r2 = p_EvaluateProximityToRect(&b, &in, &ev2);
    if (r1) {
        if (ev1.score >= 0xFFE)
            printf("EvaluateProximityToRect: %s: TRUE score %u, point not printed (farthest)\n", label,
                   (unsigned)ev1.score);
        else if (r2 && ev1.score == ev2.score && ev1.adjustedPoint.x == ev2.adjustedPoint.x
            && ev1.adjustedPoint.y == ev2.adjustedPoint.y)
            printf("EvaluateProximityToRect: %s: TRUE score %u point %ld,%ld\n", label,
                   (unsigned)ev1.score, (long)ev1.adjustedPoint.x, (long)ev1.adjustedPoint.y);
        else
            printf("EvaluateProximityToRect: %s: TRUE score %u, point not set the same way twice\n",
                   label, (unsigned)ev1.score);
    } else {
        printf("EvaluateProximityToRect: %s: FALSE err %lu, output %s\n", label,
               (unsigned long)e1, state(&ev1, sizeof ev1));
    }
}

/* EvaluateProximityToRect: pure arithmetic, many shapes. */
static void test_prox_rect(void)
{
    RECT box = mkrect(0, 0, 100, 50);
    RECT b1 = mkrect(40, 20, 60, 30);

    prox_rect("point inside contact inside box", box, 0, 50, 25, b1, b1, 0);
    prox_rect("contact equal to box", box, 0, 50, 25, box, box, 0);
    prox_rect("contact right of box, no overlap", box, 0, 150, 25, mkrect(140, 20, 160, 30), mkrect(140, 20, 160, 30), 0);
    prox_rect("contact crosses right edge", box, 0, 110, 25, mkrect(95, 20, 125, 30), mkrect(95, 20, 125, 30), 0);
    prox_rect("contact crosses left edge", box, 0, -5, 25, mkrect(-10, 20, 5, 30), mkrect(-10, 20, 5, 30), 0);
    prox_rect("contact crosses top edge", box, 0, 50, -3, mkrect(40, -8, 60, 2), mkrect(40, -8, 60, 2), 0);
    prox_rect("contact crosses bottom edge", box, 0, 50, 53, mkrect(40, 45, 60, 60), mkrect(40, 45, 60, 60), 0);
    prox_rect("contact on bottom-right corner", box, 0, 100, 50, mkrect(95, 45, 105, 55), mkrect(95, 45, 105, 55), 0);
    prox_rect("contact on top-left corner", box, 0, 0, 0, mkrect(-5, -5, 5, 5), mkrect(-5, -5, 5, 5), 0);
    prox_rect("zero-size contact on edge", box, 0, 100, 25, mkrect(100, 25, 100, 25), mkrect(100, 25, 100, 25), 0);
    prox_rect("zero-size box", mkrect(50, 25, 50, 25), 0, 50, 25, mkrect(45, 20, 55, 30), mkrect(45, 20, 55, 30), 0);
    prox_rect("inverted box", mkrect(100, 50, 0, 0), 0, 50, 25, b1, b1, 0);
    prox_rect("inverted contact", box, 0, 50, 25, mkrect(60, 30, 40, 20), mkrect(60, 30, 40, 20), 0);
    prox_rect("empty non-occluded box", box, 0, 50, 25, b1, mkrect(0, 0, 0, 0), 0);
    prox_rect("non-occluded larger than contact", box, 0, 50, 25, b1, mkrect(0, 0, 200, 200), 0);
    prox_rect("orientation 90", box, 0, 50, 25, b1, b1, 90);
    prox_rect("orientation 180", box, 0, 50, 25, b1, b1, 180);
    prox_rect("orientation 4294967295", box, 0, 50, 25, b1, b1, 0xFFFFFFFF);
    prox_rect("large coordinates", mkrect(0, 0, 100000, 50000), 0, 50000, 25000,
              mkrect(49990, 24990, 50010, 25010), mkrect(49990, 24990, 50010, 25010), 0);
    prox_rect("negative coordinates", mkrect(-100, -50, -10, -5), 0, -50, -25,
              mkrect(-60, -30, -40, -20), mkrect(-60, -30, -40, -20), 0);
    prox_rect("point far from box and contact", box, 0, 500, 500, b1, b1, 0);
    prox_rect("contact touches box edge only", box, 0, 105, 25, mkrect(100, 20, 110, 30), mkrect(100, 20, 110, 30), 0);
    prox_rect("contact covers box, point in box", box, 0, 90, 25, mkrect(0, 0, 200, 50), mkrect(0, 0, 200, 50), 0);
    prox_rect("contact larger than box, point in box", box, 0, 50, 25, mkrect(-50, -50, 150, 100), mkrect(-50, -50, 150, 100), 0);
    prox_rect("point outside box, contact inside box", box, 0, -10, 25, mkrect(0, 20, 20, 30), mkrect(0, 20, 20, 30), 0);
    prox_rect("pointerId 4294967295", box, 0xFFFFFFFF, 50, 25, b1, b1, 0);
    prox_rect("point on box edge", box, 0, 0, 25, mkrect(-5, 20, 5, 30), mkrect(-5, 20, 5, 30), 0);
    prox_rect("inverted non-occluded box", box, 0, 50, 25, b1, mkrect(60, 30, 40, 20), 0);
}

static void prox_poly(const char *label, UINT32 n, const POINT *pts, LONG x, LONG y,
                      RECT bb, RECT nob, UINT32 orient)
{
    TOUCH_HIT_TESTING_INPUT in;
    TOUCH_HIT_TESTING_PROXIMITY_EVALUATION ev1, ev2;
    BOOL r1, r2;
    DWORD e1;

    memset(&in, 0, sizeof in);
    in.point.x = x;
    in.point.y = y;
    in.boundingBox = bb;
    in.nonOccludedBoundingBox = nob;
    in.orientation = orient;
    memset(&ev1, 0x5A, sizeof ev1);
    SetLastError(0xdeadbeef);
    r1 = p_EvaluateProximityToPolygon(n, pts, &in, &ev1);
    e1 = GetLastError();
    memset(&ev2, 0xA5, sizeof ev2);
    r2 = p_EvaluateProximityToPolygon(n, pts, &in, &ev2);
    if (r1) {
        if (ev1.score >= 0xFFE)
            printf("EvaluateProximityToPolygon: %s, vertices %lu: TRUE score %u, point not printed (farthest)\n",
                   label, (unsigned long)n, (unsigned)ev1.score);
        else if (r2 && ev1.score == ev2.score && ev1.adjustedPoint.x == ev2.adjustedPoint.x
            && ev1.adjustedPoint.y == ev2.adjustedPoint.y)
            printf("EvaluateProximityToPolygon: %s, vertices %lu: TRUE score %u point %ld,%ld\n", label,
                   (unsigned long)n, (unsigned)ev1.score, (long)ev1.adjustedPoint.x,
                   (long)ev1.adjustedPoint.y);
        else
            printf("EvaluateProximityToPolygon: %s, vertices %lu: TRUE score %u, point not set the same way twice\n",
                   label, (unsigned long)n, (unsigned)ev1.score);
    } else {
        printf("EvaluateProximityToPolygon: %s, vertices %lu: FALSE err %lu, output %s\n", label,
               (unsigned long)n, (unsigned long)e1, state(&ev1, sizeof ev1));
    }
}

/* EvaluateProximityToPolygon: pure arithmetic, many shapes. */
static void test_prox_poly(void)
{
    static const POINT tri[3] = { { 0, 0 }, { 100, 0 }, { 50, 100 } };
    static const POINT tri_rev[3] = { { 0, 0 }, { 50, 100 }, { 100, 0 } };
    static const POINT sq[4] = { { 0, 0 }, { 100, 0 }, { 100, 50 }, { 0, 50 } };
    static const POINT pent[5] = { { 50, 0 }, { 100, 38 }, { 81, 100 }, { 19, 100 }, { 0, 38 } };
    static const POINT oct[8] = { { 30, 0 }, { 70, 0 }, { 100, 30 }, { 100, 70 },
                                  { 70, 100 }, { 30, 100 }, { 0, 70 }, { 0, 30 } };
    static const POINT col[3] = { { 0, 0 }, { 50, 0 }, { 100, 0 } };
    static const POINT same3[3] = { { 10, 10 }, { 10, 10 }, { 10, 10 } };
    static const POINT bow[4] = { { 0, 0 }, { 100, 50 }, { 100, 0 }, { 0, 50 } };
    static const POINT concave[4] = { { 0, 0 }, { 100, 0 }, { 50, 20 }, { 0, 50 } };
    static const POINT neg[3] = { { -100, -100 }, { -20, -100 }, { -60, -20 } };
    RECT b1 = mkrect(40, 20, 60, 30);
    RECT zero = mkrect(0, 0, 0, 0);

    prox_poly("triangle, point inside", 3, tri, 50, 25, b1, b1, 0);
    prox_poly("triangle, point outside", 3, tri, 150, 25, mkrect(140, 20, 160, 30), mkrect(140, 20, 160, 30), 0);
    prox_poly("triangle, reversed order", 3, tri_rev, 50, 25, b1, b1, 0);
    prox_poly("square, point on corner", 4, sq, 0, 0, mkrect(-5, -5, 5, 5), mkrect(-5, -5, 5, 5), 0);
    prox_poly("square, contact crosses edge", 4, sq, 110, 25, mkrect(95, 20, 125, 30), mkrect(95, 20, 125, 30), 0);
    prox_poly("pentagon, point inside", 5, pent, 50, 50, mkrect(40, 40, 60, 60), mkrect(40, 40, 60, 60), 0);
    prox_poly("octagon, point inside", 8, oct, 50, 50, mkrect(40, 40, 60, 60), mkrect(40, 40, 60, 60), 0);
    prox_poly("octagon, point near edge", 8, oct, 50, -2, mkrect(40, -8, 60, 4), mkrect(40, -8, 60, 4), 0);
    prox_poly("collinear vertices", 3, col, 50, 0, mkrect(40, -5, 60, 5), mkrect(40, -5, 60, 5), 0);
    prox_poly("all vertices equal", 3, same3, 10, 10, mkrect(5, 5, 15, 15), mkrect(5, 5, 15, 15), 0);
    prox_poly("self-intersecting bowtie", 4, bow, 50, 25, b1, b1, 0);
    prox_poly("concave quad, point in notch", 4, concave, 40, 15, mkrect(30, 10, 50, 20), mkrect(30, 10, 50, 20), 0);
    prox_poly("negative coordinates", 3, neg, -50, -50, mkrect(-60, -60, -40, -40), mkrect(-60, -60, -40, -40), 0);
    prox_poly("point on vertex", 3, tri, 0, 0, mkrect(-5, -5, 5, 5), mkrect(-5, -5, 5, 5), 0);
    prox_poly("point on edge midpoint", 3, tri, 50, 0, mkrect(45, -5, 55, 5), mkrect(45, -5, 55, 5), 0);
    prox_poly("empty bounding boxes", 3, tri, 50, 25, zero, zero, 0);
    prox_poly("orientation 90", 3, tri, 50, 25, b1, b1, 90);
    prox_poly("two vertices", 2, tri, 50, 25, b1, b1, 0);
    prox_poly("one vertex", 1, tri, 50, 25, b1, b1, 0);
    prox_poly("zero vertices", 0, tri, 50, 25, b1, b1, 0);
    prox_poly("first three points of square", 3, sq, 50, 25, b1, b1, 0);
}

static void pack_case(const char *label, UINT16 score, LONG x, LONG y)
{
    TOUCH_HIT_TESTING_INPUT in;
    TOUCH_HIT_TESTING_PROXIMITY_EVALUATION ev;
    LRESULT r;
    unsigned long low;

    memset(&in, 0, sizeof in);
    in.point.x = 10;
    in.point.y = 20;
    in.boundingBox = mkrect(0, 0, 100, 50);
    in.nonOccludedBoundingBox = mkrect(0, 0, 100, 50);
    memset(&ev, 0, sizeof ev);
    ev.score = score;
    ev.adjustedPoint.x = x;
    ev.adjustedPoint.y = y;
    r = p_PackTouchHitTestingProximityEvaluation(&in, &ev);
    low = (unsigned long)((ULONG_PTR)r & 0xFFFFFFFFUL);
    /* Shifted in two steps: a 32-bit build has no high word, so it prints 0. */
    printf("PackTouchHitTestingProximityEvaluation: %s: low 32 bits 0x%08lX, high 32 bits 0x%08lX\n",
           label, low, (unsigned long)(((unsigned long long)(ULONG_PTR)r >> 16) >> 16));
}

/* PackTouchHitTestingProximityEvaluation: the packed value of several evaluations. */
static void test_pack(void)
{
    pack_case("score 0, point 0,0", 0, 0, 0);
    pack_case("score 1, point 1,2", 1, 1, 2);
    pack_case("score 0xFFF, point -1,-2", 0xFFF, -1, -2);
    pack_case("score 0xFFFF, point 0,0", 0xFFFF, 0, 0);
    pack_case("score 0x0100, point 305419896,-1", 0x0100, 0x12345678, -1);
    pack_case("score 0, point 100,50", 0, 100, 50);
    pack_case("score 0x8000, point -100,-50", 0x8000, -100, -50);
}

/* Says what a 16-byte config buffer holds after a call: untouched, or its first BOOL. */
static void cfg_txt(char *out, const unsigned char *cfg)
{
    if (!strcmp(state(cfg, 16), "unchanged"))
        strcpy(out, "unchanged");
    else
        sprintf(out, "written, first BOOL %ld", (long)*(const BOOL *)cfg);
}

/* GetWindowFeedbackSetting on window w: returns the answer as text. */
static void get_fb_key(HWND w, DWORD type, DWORD flags, UINT32 size_in, char *key)
{
    unsigned char cfg[16];
    char ctxt[80];
    UINT32 size = size_in;
    BOOL ret;

    memset(cfg, 0x5A, sizeof cfg);
    SetLastError(0xdeadbeef);
    ret = p_GetWindowFeedbackSetting(w, (FEEDBACK_TYPE)type, flags, &size, cfg);
    cfg_txt(ctxt, cfg);
    if (ret)
        sprintf(key, "TRUE, size %lu, config %s", (unsigned long)size, ctxt);
    else
        sprintf(key, "FALSE err %lu, size %lu, config %s", GetLastError(),
                (unsigned long)size, ctxt);
}

/* Set a feedback value on w, read it back, then reset it: returns the answers as text. */
static void roundtrip_key(HWND w, DWORD type, DWORD flags, char *key)
{
    unsigned char cfg[16];
    UINT32 size = 4;
    BOOL one = TRUE, s, g, r;
    DWORD e1, e2;
    char get_txt[80];

    memset(cfg, 0, sizeof cfg);
    *(BOOL *)cfg = 1;
    SetLastError(0xdeadbeef);
    s = p_SetWindowFeedbackSetting(w, (FEEDBACK_TYPE)type, flags, 4, &one);
    e1 = GetLastError();
    memset(cfg, 0x5A, sizeof cfg);
    SetLastError(0xdeadbeef);
    g = p_GetWindowFeedbackSetting(w, (FEEDBACK_TYPE)type, 0, &size, cfg);
    e2 = GetLastError();
    if (g)
        sprintf(get_txt, "get TRUE value %ld", (long)*(BOOL *)cfg);
    else
        sprintf(get_txt, "get FALSE err %lu", (unsigned long)e2);
    r = p_SetWindowFeedbackSetting(w, (FEEDBACK_TYPE)type, 0, 0, NULL);
    if (s)
        sprintf(key, "set TRUE; %s; reset %s", get_txt, tf(r));
    else
        sprintf(key, "set FALSE err %lu; %s; reset %s", (unsigned long)e1, get_txt, tf(r));
}

static void test_feedback(void)
{
    HINSTANCE inst = GetModuleHandleA(NULL);
    HWND parent, child, gone;
    unsigned char cfg[16];
    UINT32 size;
    DWORD t;
    BOOL ret;
    char key[200];
    char ctxt[80];
    static const UINT32 vals_set[5] = { 0, 1, 2, 0x100, 0xFFFFFFFF };
    static const UINT32 sizes[6] = { 0, 0, 1, 8, 4, 4 };
    static const int with_cfg[6] = { 1, 0, 1, 1, 1, 1 };
    int i;

    parent = CreateWindowExA(0, "STATIC", "gap", WS_POPUP, 0, 0, 10, 10, NULL, NULL, inst, NULL);
    child = CreateWindowExA(0, "STATIC", "gap", WS_CHILD, 0, 0, 5, 5, parent, NULL, inst, NULL);
    gone = CreateWindowExA(0, "STATIC", "gap", WS_POPUP, 0, 0, 10, 10, NULL, NULL, inst, NULL);
    if (gone) DestroyWindow(gone);
    if (!parent || !child || !gone) {
        printf("GetWindowFeedbackSetting: no test window\n");
        printf("SetWindowFeedbackSetting: no test window\n");
        return;
    }

    /* Get on a window with no setting, every feedback type. */
    nvals = 0;
    for (t = 0; t <= 12; t++) {
        get_fb_key(parent, t, 0, 4, key);
        add_val(t, key);
    }
    get_fb_key(parent, 0xFFFFFFFF, 0, 4, key);
    add_val(0xFFFFFFFF, key);
    report("GetWindowFeedbackSetting", "feedback type");

    /* Get with size values: the size is in and out. */
    for (i = 0; i < 6; i++) {
        size = sizes[i];
        memset(cfg, 0x5A, sizeof cfg);
        SetLastError(0xdeadbeef);
        ret = p_GetWindowFeedbackSetting(parent, 1, 0, &size, with_cfg[i] ? cfg : NULL);
        cfg_txt(ctxt, cfg);
        if (ret)
            printf("GetWindowFeedbackSetting: size in %lu, config %s: TRUE, size out %lu, config %s\n",
                   (unsigned long)sizes[i], with_cfg[i] ? "buffer" : "NULL", (unsigned long)size, ctxt);
        else
            printf("GetWindowFeedbackSetting: size in %lu, config %s: FALSE err %lu, size out %lu, config %s\n",
                   (unsigned long)sizes[i], with_cfg[i] ? "buffer" : "NULL", GetLastError(),
                   (unsigned long)size, with_cfg[i] ? ctxt : "not used");
    }

    /* Get with bad windows. */
    get_fb_key(NULL, 1, 0, 4, key);
    printf("GetWindowFeedbackSetting: window NULL: %s\n", key);
    get_fb_key(gone, 1, 0, 4, key);
    printf("GetWindowFeedbackSetting: window destroyed: %s\n", key);

    /* Set every feedback type, read back, reset. */
    nvals = 0;
    for (t = 0; t <= 12; t++) {
        roundtrip_key(parent, t, 0, key);
        add_val(t, key);
    }
    roundtrip_key(parent, 0xFFFFFFFF, 0, key);
    add_val(0xFFFFFFFF, key);
    report("SetWindowFeedbackSetting", "feedback type");

    /* Set with flags: reserved, must be 0. */
    nvals = 0;
    for (t = 0; t <= 3; t++) {
        roundtrip_key(parent, 1, t, key);
        add_val(t, key);
    }
    roundtrip_key(parent, 1, 0x80000000, key);
    add_val(0x80000000, key);
    roundtrip_key(parent, 1, 0xFFFFFFFF, key);
    add_val(0xFFFFFFFF, key);
    report("SetWindowFeedbackSetting", "dwFlags");

    /* Set with size and config variants; reset before each. */
    for (i = 0; i < 6; i++) {
        unsigned char buf[16];
        BOOL v;
        UINT32 rsize = 4;
        DWORD e1;
        BOOL s, g;

        p_SetWindowFeedbackSetting(parent, 1, 0, 0, NULL);
        memset(buf, 0, sizeof buf);
        *(BOOL *)buf = 1;
        SetLastError(0xdeadbeef);
        s = p_SetWindowFeedbackSetting(parent, 1, 0, sizes[i], with_cfg[i] ? buf : NULL);
        e1 = GetLastError();
        memset(cfg, 0x5A, sizeof cfg);
        g = p_GetWindowFeedbackSetting(parent, 1, 0, &rsize, cfg);
        v = g ? *(BOOL *)cfg : 0;
        if (s)
            printf("SetWindowFeedbackSetting: size %lu, config %s: TRUE; get %s value %ld\n",
                   (unsigned long)sizes[i], with_cfg[i] ? "buffer" : "NULL",
                   tf(g), (long)v);
        else
            printf("SetWindowFeedbackSetting: size %lu, config %s: FALSE err %lu; get %s value %ld\n",
                   (unsigned long)sizes[i], with_cfg[i] ? "buffer" : "NULL",
                   (unsigned long)e1, tf(g), (long)v);
    }
    p_SetWindowFeedbackSetting(parent, 1, 0, 0, NULL);

    /* Stored BOOL values read back as they were stored. */
    for (i = 0; i < 5; i++) {
        BOOL v = (BOOL)vals_set[i];
        BOOL g_val = 0;
        UINT32 rsize = 4;
        BOOL s, g;

        s = p_SetWindowFeedbackSetting(parent, 1, 0, 4, &v);
        g = p_GetWindowFeedbackSetting(parent, 1, 0, &rsize, &g_val);
        printf("SetWindowFeedbackSetting: stored %lu: set %s; get %s value %ld\n",
               (unsigned long)vals_set[i], tf(s), tf(g), (long)g_val);
        p_SetWindowFeedbackSetting(parent, 1, 0, 0, NULL);
    }

    /* Bad windows for Set. */
    {
        BOOL one = TRUE;

        SetLastError(0xdeadbeef);
        ret = p_SetWindowFeedbackSetting(NULL, 1, 0, 4, &one);
        if (ret) printf("SetWindowFeedbackSetting: window NULL: TRUE\n");
        else printf("SetWindowFeedbackSetting: window NULL: FALSE err %lu\n", GetLastError());
        SetLastError(0xdeadbeef);
        ret = p_SetWindowFeedbackSetting(gone, 1, 0, 4, &one);
        if (ret) printf("SetWindowFeedbackSetting: window destroyed: TRUE\n");
        else printf("SetWindowFeedbackSetting: window destroyed: FALSE err %lu\n", GetLastError());
    }

    /* Feedback set on the parent applies to the child only with GWFS_INCLUDE_ANCESTORS. */
    {
        BOOL one = TRUE;
        ret = p_SetWindowFeedbackSetting(parent, 1, 0, 4, &one);
        printf("GetWindowFeedbackSetting: ancestors: parent set %s\n", tf(ret));
        get_fb_key(child, 1, 0, 4, key);
        printf("GetWindowFeedbackSetting: child without ancestors flag: %s\n", key);
        get_fb_key(child, 1, 1, 4, key);
        printf("GetWindowFeedbackSetting: child with ancestors flag: %s\n", key);
        get_fb_key(parent, 1, 0, 4, key);
        printf("GetWindowFeedbackSetting: parent without ancestors flag: %s\n", key);

        nvals = 0;
        for (t = 0; t <= 15; t++) {
            get_fb_key(child, 1, t, 4, key);
            add_val(t, key);
        }
        get_fb_key(child, 1, 0x80000000, 4, key);
        add_val(0x80000000, key);
        get_fb_key(child, 1, 0xFFFFFFFF, 4, key);
        add_val(0xFFFFFFFF, key);
        report("GetWindowFeedbackSetting", "dwFlags on child");

        p_SetWindowFeedbackSetting(parent, 1, 0, 0, NULL);
        get_fb_key(child, 1, 1, 4, key);
        printf("GetWindowFeedbackSetting: child with ancestors flag after reset: %s\n", key);
    }

    DestroyWindow(parent);
}

/* DestroySyntheticPointerDevice: a device made by CreateSyntheticPointerDevice, if it can be made. */
static void test_destroy(void)
{
    HSYNTHETICPOINTERDEVICE dev;

    if (!p_CreateSyntheticPointerDevice) {
        printf("DestroySyntheticPointerDevice: no device made, not called\n");
        return;
    }
    SetLastError(0xdeadbeef);
    dev = p_CreateSyntheticPointerDevice(PT_TOUCH, 1, POINTER_FEEDBACK_NONE);
    if (!dev) {
        printf("DestroySyntheticPointerDevice: device not made (err %lu), not called\n", GetLastError());
        return;
    }
    printf("DestroySyntheticPointerDevice: device made: valid\n");
    p_DestroySyntheticPointerDevice(dev);
    printf("DestroySyntheticPointerDevice: device destroyed: returned\n");
}

int main(void)
{
    HMODULE m = GetModuleHandleA("user32.dll");

    if (!m) {
        printf("user32: missing\n");
        return 1;
    }
    LOAD(p_GetPointerDevice, get_pointer_device_fn, "GetPointerDevice");
    LOAD(p_SkipPointerFrameMessages, skip_frame_fn, "SkipPointerFrameMessages");
    LOAD(p_GetPointerInputTransform, get_transform_fn, "GetPointerInputTransform");
    LOAD(p_EvaluateProximityToRect, prox_rect_fn, "EvaluateProximityToRect");
    LOAD(p_EvaluateProximityToPolygon, prox_poly_fn, "EvaluateProximityToPolygon");
    LOAD(p_PackTouchHitTestingProximityEvaluation, pack_prox_fn, "PackTouchHitTestingProximityEvaluation");
    LOAD(p_SetWindowFeedbackSetting, set_feedback_fn, "SetWindowFeedbackSetting");
    LOAD(p_GetWindowFeedbackSetting, get_feedback_fn, "GetWindowFeedbackSetting");
    LOAD(p_DestroySyntheticPointerDevice, destroy_synth_fn, "DestroySyntheticPointerDevice");
    LOAD(p_CreateSyntheticPointerDevice, create_synth_fn, "CreateSyntheticPointerDevice");

    if (p_GetPointerDevice) test_get_pointer_device();
    if (p_SkipPointerFrameMessages) test_skip_frame();
    if (p_GetPointerInputTransform) test_transform();
    if (p_EvaluateProximityToRect) test_prox_rect();
    if (p_EvaluateProximityToPolygon) test_prox_poly();
    if (p_PackTouchHitTestingProximityEvaluation) test_pack();
    if (p_SetWindowFeedbackSetting && p_GetWindowFeedbackSetting) test_feedback();
    if (p_DestroySyntheticPointerDevice) test_destroy();
    return 0;
}
