#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>

/* ---------------------------------------------------------------
   Interpolation search vs binary search, and index (block) search,
   on students sorted by total score.
   usage: IndexSearch [csv_path]
   --------------------------------------------------------------- */

typedef struct {
    int id;
    char name[32];
    char gender;
    int kor, eng, math, total;
} Student;

enum { MAX_N = 40000, MAX_KEYS = 20000 };

static long long cmp_cnt;     /* one comparison of the key with one array/index element = 1 */

static int cmp3(int key, int v) { cmp_cnt++; return (key > v) - (key < v); }

/* ================= CSV loading / data preparation (not measured) ================= */
static int load_csv(const char *path, Student *arr, int cap) {
    FILE *fp = fopen(path, "r");
    if (!fp) { printf("Cannot open '%s'\n", path); return 0; }
    char line[256];
    int n = 0, first = 1;
    while (fgets(line, sizeof line, fp) && n < cap) {
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = '\0';
        if (len == 0) continue;
        if (first) { first = 0; continue; }
        Student s;
        memset(&s, 0, sizeof s);
        if (sscanf(line, "%d,%31[^,],%c,%d,%d,%d", &s.id, s.name, &s.gender, &s.kor, &s.eng, &s.math) != 6) continue;
        s.total = s.kor + s.eng + s.math;
        arr[n++] = s;
    }
    fclose(fp);
    return n;
}
static int cmp_student(const void *a, const void *b) {
    const Student *x = (const Student *)a, *y = (const Student *)b;
    if (x->total != y->total) return (x->total > y->total) - (x->total < y->total);
    return (x->id > y->id) - (x->id < y->id);
}

/* ================= Binary search (early exit on equality) ================= */
static int binary_core(const int *a, int n, int key) {
    int lo = 0, hi = n - 1;
    while (lo <= hi) {
        int mid = lo + (hi - lo) / 2;
        int c = cmp3(key, a[mid]);
        if (c == 0) return mid;
        if (c < 0) hi = mid - 1; else lo = mid + 1;
    }
    return -1;
}

/* ================= Interpolation search =================
   probe = lo + (key - a[lo]) * (hi - lo) / (a[hi] - a[lo]), clamped into [lo, hi] (index checks only).
   Exactly one key comparison per iteration, the same counting rule as binary search.
   If a[lo] == a[hi] the probe is lo. */
static int interp_core(const int *a, int n, int key) {
    int lo = 0, hi = n - 1;
    while (lo <= hi) {
        int pos;
        if (a[hi] == a[lo]) pos = lo;
        else {
            long long p = (long long)lo + ((long long)key - a[lo]) * (hi - lo) / ((long long)a[hi] - a[lo]);
            pos = (p < lo) ? lo : (p > hi ? hi : (int)p);
        }
        int c = cmp3(key, a[pos]);
        if (c == 0) return pos;
        if (c < 0) hi = pos - 1; else lo = pos + 1;
    }
    return -1;
}

/* After one equal element is found, compare the neighbours on both sides to collect all equal totals.
   Every neighbour comparison (including the one that fails) is counted. Same rule for both searches. */
static void expand_dups(const int *a, int n, int key, int pos, int *first, int *last) {
    int i = pos - 1;
    while (i >= 0 && cmp3(key, a[i]) == 0) i--;
    *first = i + 1;
    i = pos + 1;
    while (i < n && cmp3(key, a[i]) == 0) i++;
    *last = i - 1;
}

/* full searches: return the number of matching students, [first,last] positions */
static int binary_search_all(const int *a, int n, int key, int *first, int *last) {
    int pos = binary_core(a, n, key);
    if (pos < 0) { *first = *last = -1; return 0; }
    expand_dups(a, n, key, pos, first, last);
    return *last - *first + 1;
}
static int interp_search_all(const int *a, int n, int key, int *first, int *last) {
    int pos = interp_core(a, n, key);
    if (pos < 0) { *first = *last = -1; return 0; }
    expand_dups(a, n, key, pos, first, last);
    return *last - *first + 1;
}

/* ================= Index table (block) search ================= */
typedef struct { int m; int *max_total; int *start; } Index;

static void index_build(Index *t, const int *a, int n, int m) {
    t->m = m;
    for (int i = 0; i < m; i++) {
        t->start[i] = (int)((long long)i * n / m);
        int end = (i + 1 < m) ? (int)((long long)(i + 1) * n / m) : n;
        t->max_total[i] = a[end - 1];
    }
}
/* scan the index table sequentially for the first block whose max >= key, then scan sequentially from the
   start of that block. The scan goes on while elements equal the key (equal totals may continue into the
   next block) and stops at the first element greater than the key. */
static int index_search_all(const int *a, int n, const Index *t, int key, int *first, int *last,
                            long long *idx_cmps, long long *in_cmps) {
    long long c0 = cmp_cnt;
    int j = 0;
    while (j < t->m) {
        if (cmp3(key, t->max_total[j]) <= 0) break;
        j++;
    }
    long long c1 = cmp_cnt;
    *idx_cmps = c1 - c0;
    *first = *last = -1;
    if (j == t->m) { *in_cmps = 0; return 0; }
    int i = t->start[j];
    while (i < n) {
        int c = cmp3(key, a[i]);
        if (c > 0) { i++; continue; }
        if (c == 0) { if (*first < 0) *first = i; *last = i; i++; continue; }
        break;
    }
    *in_cmps = cmp_cnt - c1;
    return (*first < 0) ? 0 : *last - *first + 1;
}

/* ================= Timer ================= */
static double now_ms(void) {
    static long long base_sec = -1;
    struct timespec ts;
    timespec_get(&ts, TIME_UTC);
    if (base_sec < 0) base_sec = (long long)ts.tv_sec;
    return (double)((long long)ts.tv_sec - base_sec) * 1000.0 + (double)ts.tv_nsec / 1e6;
}
static volatile long long g_sink;

/* ================= Experiment helpers ================= */
typedef int (*FullFn)(const int *, int, int, int *, int *);
typedef int (*CoreFn)(const int *, int, int);

typedef struct {
    double avg_cmp, avg_core_cmp, avg_dup_cmp;   /* per search */
    double ns_full, ns_core;                      /* average time per search in ns */
    int mismatches;
} Exp1Row;

/* reference answer for verification: first/last position of each total, from prefix sums of the histogram
   (built once in main, independent of the search algorithms) */
static int g_ref_first[512], g_ref_last[512];
static void reference(const int *a, int n, int key, int *first, int *last) {
    (void)a; (void)n;
    if (key < 0 || key >= 512) { *first = *last = -1; return; }
    *first = g_ref_first[key];
    *last = g_ref_last[key];
}

static Exp1Row run_exp1(const int *a, int n, const int *keys, int nkeys, FullFn full, CoreFn core) {
    Exp1Row r;
    memset(&r, 0, sizeof r);
    /* exact comparison counts (one pass over all keys) + verification */
    long long total = 0, core_total = 0;
    for (int k = 0; k < nkeys; k++) {
        int f, l, rf, rl;
        cmp_cnt = 0;
        int cnt = full(a, n, keys[k], &f, &l);
        total += cmp_cnt;
        cmp_cnt = 0;
        core(a, n, keys[k]);
        core_total += cmp_cnt;
        reference(a, n, keys[k], &rf, &rl);
        if (f != rf || l != rl || cnt != (rf < 0 ? 0 : rl - rf + 1)) r.mismatches++;
    }
    r.avg_cmp = (double)total / nkeys;
    r.avg_core_cmp = (double)core_total / nkeys;
    r.avg_dup_cmp = r.avg_cmp - r.avg_core_cmp;
    /* timing: about 500,000 searches per round, 3 rounds */
    int passes = 500000 / nkeys;
    if (passes < 1) passes = 1;
    double tf = 0, tc = 0;
    for (int round = 0; round < 3; round++) {
        long long acc = 0;
        int f, l;
        double t0 = now_ms();
        for (int p = 0; p < passes; p++)
            for (int k = 0; k < nkeys; k++) acc += full(a, n, keys[k], &f, &l);
        tf += now_ms() - t0;
        g_sink = acc; acc = 0;
        t0 = now_ms();
        for (int p = 0; p < passes; p++)
            for (int k = 0; k < nkeys; k++) acc += core(a, n, keys[k]);
        tc += now_ms() - t0;
        g_sink = acc;
    }
    double searches = 3.0 * passes * nkeys;
    r.ns_full = tf * 1e6 / searches;
    r.ns_core = tc * 1e6 / searches;
    return r;
}

typedef struct { double idx_cmp, in_cmp, total_cmp, ns; double build_us; int mismatches; } Exp2Row;

static Exp2Row run_exp2(const int *a, int n, Index *t, int m, const int *keys, int nkeys, int do_time) {
    Exp2Row r;
    memset(&r, 0, sizeof r);
    index_build(t, a, n, m);
    long long idx_total = 0, in_total = 0;
    for (int k = 0; k < nkeys; k++) {
        int f, l, rf, rl;
        long long ic, nc;
        int cnt = index_search_all(a, n, t, keys[k], &f, &l, &ic, &nc);
        idx_total += ic; in_total += nc;
        reference(a, n, keys[k], &rf, &rl);
        if (f != rf || l != rl || cnt != (rf < 0 ? 0 : rl - rf + 1)) r.mismatches++;
    }
    r.idx_cmp = (double)idx_total / nkeys;
    r.in_cmp = (double)in_total / nkeys;
    r.total_cmp = r.idx_cmp + r.in_cmp;
    if (do_time) {
        int passes = 100000 / nkeys;
        if (passes < 1) passes = 1;
        double tt = 0;
        for (int round = 0; round < 3; round++) {
            long long acc = 0;
            int f, l;
            long long ic, nc;
            double t0 = now_ms();
            for (int p = 0; p < passes; p++)
                for (int k = 0; k < nkeys; k++) acc += index_search_all(a, n, t, keys[k], &f, &l, &ic, &nc);
            tt += now_ms() - t0;
            g_sink = acc;
        }
        r.ns = tt * 1e6 / (3.0 * passes * nkeys);
        /* index build cost, measured separately */
        int builds = 2000;
        double t0 = now_ms();
        for (int b = 0; b < builds; b++) { index_build(t, a, n, m); g_sink = t->max_total[m - 1]; }
        r.build_us = (now_ms() - t0) * 1000.0 / builds;
        index_build(t, a, n, m);
    }
    return r;
}

static void print_exp1_block(const char *title, const Exp1Row *bin, const Exp1Row *itp) {
    printf("%s\n", title);
    printf("Method                 Avg.Comparisons   (search part + duplicate check)   Avg.Time    (search part only)\n");
    printf("--------------------------------------------------------------------------------------------------------\n");
    printf("Binary Search          %-17.2f (%-8.2f + %-8.2f)             %-9.1f ns (%.1f ns)\n", bin->avg_cmp, bin->avg_core_cmp, bin->avg_dup_cmp, bin->ns_full, bin->ns_core);
    printf("Interpolation Search   %-17.2f (%-8.2f + %-8.2f)             %-9.1f ns (%.1f ns)\n", itp->avg_cmp, itp->avg_core_cmp, itp->avg_dup_cmp, itp->ns_full, itp->ns_core);
    printf("(result mismatches vs linear-scan reference: binary %d, interpolation %d)\n\n", bin->mismatches, itp->mismatches);
}

/* ================= main ================= */
int main(int argc, char **argv) {
    const char *path = (argc > 1) ? argv[1] : "dataset_id_ascending.csv";
    static Student st[MAX_N];
    static int tot[MAX_N];
    int n = load_csv(path, st, MAX_N);
    if (n == 0) { printf("usage: %s [csv_path]\n", argv[0]); return 1; }
    qsort(st, n, sizeof(Student), cmp_student);            /* sorting by total is data preparation: not measured */
    for (int i = 0; i < n; i++) tot[i] = st[i].total;

    /* ---- distribution of the total scores ---- */
    static int hist[400];
    int mn = tot[0], mx = tot[n - 1], distinct = 0;
    double mean = 0, var = 0;
    for (int i = 0; i < n; i++) { hist[tot[i]]++; mean += tot[i]; }
    mean /= n;
    for (int i = 0; i < n; i++) var += (tot[i] - mean) * (tot[i] - mean);
    var /= n;
    int top = 0, top_total = 0;
    for (int t = 0; t < 400; t++) { if (hist[t]) distinct++; if (hist[t] > top) { top = hist[t]; top_total = t; } }
    {
        int run = 0;
        for (int t = 0; t < 512; t++) { g_ref_first[t] = -1; g_ref_last[t] = -1; }
        for (int t = 0; t < 400; t++) {
            if (hist[t]) { g_ref_first[t] = run; g_ref_last[t] = run + hist[t] - 1; run += hist[t]; }
        }
    }
    printf("Students: %d, total score range %d..%d, distinct totals: %d (avg %.1f students per total, max %d at total %d)\n",
           n, mn, mx, distinct, (double)n / distinct, top, top_total);
    printf("Mean %.2f, std dev %.2f\n", mean, sqrt(var));
    printf("Distribution of total scores (one # = 200 students):\n");
    for (int lo = 0; lo < 300; lo += 20) {
        int s = 0;
        for (int t = lo; t < lo + 20 && t < 400; t++) s += hist[t];
        printf("  %3d-%3d %6d ", lo, lo + 19, s);
        for (int k = 0; k < s / 200; k++) putchar('#');
        putchar('\n');
    }
    printf("Totals missing inside the range %d..%d:", mn, mx);
    for (int t = mn; t <= mx; t++) if (!hist[t]) printf(" %d", t);
    printf("\n\n");

    /* ---- demo ---- */
    {
        int demo_keys[3] = {150, 6, 300};
        for (int d = 0; d < 3; d++) {
            int f, l, f2, l2;
            long long ic, nc;
            static Index it0; static int mx0[64], st0[64];
            it0.max_total = mx0; it0.start = st0; index_build(&it0, tot, n, 50);
            cmp_cnt = 0; int cb = binary_search_all(tot, n, demo_keys[d], &f, &l); long long c_b = cmp_cnt;
            cmp_cnt = 0; int ci = interp_search_all(tot, n, demo_keys[d], &f2, &l2); long long c_i = cmp_cnt;
            int f3, l3; int cx = index_search_all(tot, n, &it0, demo_keys[d], &f3, &l3, &ic, &nc);
            printf("Search Result (total = %d): %s\n", demo_keys[d], cb ? "found" : "not found");
            if (cb) {
                printf("  %d students have this total (positions %d..%d in the sorted array); first three:\n", cb, f, l);
                for (int i = f; i < f + 3 && i <= l; i++)
                    printf("   ID %d  %-12s K %d  E %d  M %d  Total %d\n", st[i].id, st[i].name, st[i].kor, st[i].eng, st[i].math, st[i].total);
            }
            printf("  comparisons: binary %lld, interpolation %lld, index(m=50) %lld | results identical: %s\n\n", c_b, c_i, ic + nc,
                   (cb == ci && ci == cx && f == f2 && f == f3 && l == l2 && l == l3) ? "YES" : "NO");
        }
    }

    /* ---- key sets ---- */
    static int keys_distinct[400], keys_weighted[MAX_KEYS], keys_infail[8], keys_outfail[16], keys_mixed[MAX_KEYS];
    int n_distinct = 0, n_weighted = 10000, n_in = 0, n_out = 0, n_mixed = 0;
    for (int t = mn; t <= mx; t++) if (hist[t]) keys_distinct[n_distinct++] = t;
    srand(20240601);
    for (int i = 0; i < n_weighted; i++) keys_weighted[i] = tot[(((rand() & 0x7FFF) << 15 | (rand() & 0x7FFF)) % n)];
    for (int t = mn; t <= mx; t++) if (!hist[t]) keys_infail[n_in++] = t;
    { int outs[9] = {0, 1, 2, 3, 4, 296, 297, 300, 400}; for (int i = 0; i < 9; i++) keys_outfail[n_out++] = outs[i]; }
    /* mixed list for the index experiment: 9000 successes (frequency weighted) + 1000 failures */
    for (int i = 0; i < 9000; i++) keys_mixed[n_mixed++] = keys_weighted[i];
    for (int i = 0; i < 1000; i++) keys_mixed[n_mixed++] = (i % 2 == 0) ? keys_infail[(i / 2) % n_in] : keys_outfail[(i / 2) % n_out];

    /* ---------------- Experiment 1 ---------------- */
    printf("[Experiment 1] Binary search vs Interpolation search (n = %d, comparisons = key-vs-element comparisons)\n\n", n);
    Exp1Row b1, i1;
    b1 = run_exp1(tot, n, keys_weighted, n_weighted, binary_search_all, binary_core);
    i1 = run_exp1(tot, n, keys_weighted, n_weighted, interp_search_all, interp_core);
    print_exp1_block("(a) Success, keys drawn from random students (10000 keys, popular totals appear more often)", &b1, &i1);
    b1 = run_exp1(tot, n, keys_distinct, n_distinct, binary_search_all, binary_core);
    i1 = run_exp1(tot, n, keys_distinct, n_distinct, interp_search_all, interp_core);
    print_exp1_block("(b) Success, every distinct total once (287 keys, popular and rare totals equally weighted)", &b1, &i1);
    b1 = run_exp1(tot, n, keys_infail, n_in, binary_search_all, binary_core);
    i1 = run_exp1(tot, n, keys_infail, n_in, interp_search_all, interp_core);
    print_exp1_block("(c) Failure inside the range (totals 6, 10, 292, 294 do not exist)", &b1, &i1);
    b1 = run_exp1(tot, n, keys_outfail, n_out, binary_search_all, binary_core);
    i1 = run_exp1(tot, n, keys_outfail, n_out, interp_search_all, interp_core);
    print_exp1_block("(d) Failure outside the range (totals 0,1,2,3,4,296,297,300,400)", &b1, &i1);

    /* per-key look at the interpolation behaviour: search-part comparisons for a few totals */
    printf("Search-part comparisons for selected existing totals (binary / interpolation):\n");
    int probe_keys[8] = {5, 40, 80, 120, 150, 200, 250, 295};
    for (int i = 0; i < 8; i++) {
        cmp_cnt = 0; binary_core(tot, n, probe_keys[i]); long long cb = cmp_cnt;
        cmp_cnt = 0; interp_core(tot, n, probe_keys[i]); long long ci = cmp_cnt;
        printf("  total %3d (%3d students): %2lld / %2lld\n", probe_keys[i], hist[probe_keys[i]], cb, ci);
    }
    printf("\n");

    /* ---------------- Experiment 2 ---------------- */
    static int idx_max[MAX_N], idx_start[MAX_N];
    static Index it;
    it.max_total = idx_max; it.start = idx_start;
    printf("[Experiment 2] Index search (n = %d, index scanned sequentially, then the block scanned sequentially)\n", n);
    printf("Keys: %d (9000 successes drawn from random students + 1000 failures), the same list for every m\n\n", n_mixed);
    int table_m[] = {1, 2, 5, 10, 20, 30, 50, 75, 100, 150, 179, 200, 300, 500, 1000, 5000, 32033};
    int nt = (int)(sizeof table_m / sizeof table_m[0]);
    printf("Index Size (m)   Avg.Comparisons   (index + block)       Avg.Time     Build time   Index memory\n");
    printf("-----------------------------------------------------------------------------------------------\n");
    double best_ns = 1e30; int best_ns_m = 0;
    int idx_mismatch = 0;
    for (int q = 0; q < nt; q++) {
        int m = table_m[q];
        if (m > n) continue;
        static int mx_big[MAX_N], st_big[MAX_N];
        it.max_total = mx_big; it.start = st_big;
        Exp2Row r = run_exp2(tot, n, &it, m, keys_mixed, n_mixed, 1);
        idx_mismatch += r.mismatches;
        printf("%-16d %-17.2f (%-8.2f + %-8.2f)   %-9.1f ns  %-9.3f us  %d bytes\n", m, r.total_cmp, r.idx_cmp, r.in_cmp, r.ns, r.build_us, m * 8);
        if (r.ns < best_ns) { best_ns = r.ns; best_ns_m = m; }
    }
    printf("(result mismatches vs linear-scan reference over all listed m: %d)\n\n", idx_mismatch);

    /* fine sweep over m for the comparison count (exact, no timing) */
    double best_cmp = 1e30; int best_cmp_m = 0;
    static double sweep_cmp[2000]; static int sweep_m[2000]; int ns_ = 0;
    for (int m = 5; m <= 1000; m += (m < 60 ? 1 : (m < 400 ? 5 : 20))) {
        static int mx_big[MAX_N], st_big[MAX_N];
        it.max_total = mx_big; it.start = st_big;
        Exp2Row r = run_exp2(tot, n, &it, m, keys_mixed, n_mixed, 0);
        sweep_m[ns_] = m; sweep_cmp[ns_++] = r.total_cmp;
        if (r.total_cmp < best_cmp) { best_cmp = r.total_cmp; best_cmp_m = m; }
    }
    /* finer search around the best value */
    for (int m = best_cmp_m - 4; m <= best_cmp_m + 4; m++) {
        if (m < 1) continue;
        static int mx_big[MAX_N], st_big[MAX_N];
        it.max_total = mx_big; it.start = st_big;
        Exp2Row r = run_exp2(tot, n, &it, m, keys_mixed, n_mixed, 0);
        if (r.total_cmp < best_cmp) { best_cmp = r.total_cmp; best_cmp_m = m; }
    }
    printf("Best Index Size by comparisons : %d (%.2f comparisons per search; sqrt(n) = %.1f)\n", best_cmp_m, best_cmp, sqrt((double)n));
    printf("Best Index Size by time (among the table above): %d (%.1f ns per search)\n\n", best_ns_m, best_ns);

    printf("Comparison curve (sweep over m, average comparisons per search):\n  m:    ");
    for (int i = 0; i < ns_; i += 1) if (sweep_m[i] == 1 || sweep_m[i] == 5 || sweep_m[i] == 10 || sweep_m[i] == 20 || sweep_m[i] == 40 || sweep_m[i] == 55
        || sweep_m[i] == 100 || sweep_m[i] == 150 || sweep_m[i] == 180 || sweep_m[i] == 200 || sweep_m[i] == 250 || sweep_m[i] == 300 || sweep_m[i] == 400 || sweep_m[i] == 500 || sweep_m[i] == 600 || sweep_m[i] == 800 || sweep_m[i] == 1000)
        printf("%7d", sweep_m[i]);
    printf("\n  cmp:  ");
    for (int i = 0; i < ns_; i += 1) if (sweep_m[i] == 1 || sweep_m[i] == 5 || sweep_m[i] == 10 || sweep_m[i] == 20 || sweep_m[i] == 40 || sweep_m[i] == 55
        || sweep_m[i] == 100 || sweep_m[i] == 150 || sweep_m[i] == 180 || sweep_m[i] == 200 || sweep_m[i] == 250 || sweep_m[i] == 300 || sweep_m[i] == 400 || sweep_m[i] == 500 || sweep_m[i] == 600 || sweep_m[i] == 800 || sweep_m[i] == 1000)
        printf("%7.0f", sweep_cmp[i]);
    printf("\n\n");

    printf("Full sweep (m:comparisons):");
    for (int i = 0; i < ns_; i++) printf("%s%d:%.1f", (i % 8 == 0) ? "\n  " : " ", sweep_m[i], sweep_cmp[i]);
    printf("\n\n");

    /* best m depends on which keys are searched */
    {
        static int mx_big[MAX_N], st_big[MAX_N];
        it.max_total = mx_big; it.start = st_big;
        const int *lists[3] = {keys_weighted, keys_distinct, keys_outfail};
        const int lens[3] = {n_weighted, n_distinct, n_out};
        const char *lab[3] = {"success, random students", "success, each distinct total once", "failure outside range"};
        printf("Best m for other key lists (comparisons, sweep as above):\n");
        for (int q = 0; q < 3; q++) {
            double bc = 1e30; int bm = 0;
            for (int m = (q == 2 ? 1 : 5); m <= 1000; m += (m < 60 ? 1 : (m < 400 ? 5 : 20))) {
                Exp2Row r = run_exp2(tot, n, &it, m, lists[q], lens[q], 0);
                if (r.total_cmp < bc) { bc = r.total_cmp; bm = m; }
            }
            printf("  %-36s best m = %d (%.2f comparisons)\n", lab[q], bm, bc);
        }
    }

    /* ---------------- Supplementary: effect of the key distribution on interpolation search ---------------- */
    {
        printf("\n[Supplementary] Distribution effect, n = %d distinct sorted keys, every key searched once\n\n", n);
        static int uni[MAX_N], skew[MAX_N], bell[MAX_N];
        for (int i = 0; i < n; i++) uni[i] = 7 * i + 3;                                   /* evenly spaced */
        for (int i = 0; i < n; i++) skew[i] = i + (int)exp(i * 0.00064);                   /* grows exponentially */
        { /* bell: the quantile function of the real total scores spread over distinct integers */
            int prev = -1;
            for (int i = 0; i < n; i++) { int v = tot[i] * 100 + (i % 100); if (v <= prev) v = prev + 1; bell[i] = v; prev = v; }
        }
        const int *arrs[3] = {uni, bell, skew};
        const char *lab[3] = {"evenly spaced (uniform)", "bell-shaped like the real totals", "exponentially growing (skewed)"};
        printf("Distribution                          avg binary   avg interpolation   worst interpolation\n");
        for (int q = 0; q < 3; q++) {
            long long sb = 0, si = 0; long long wi = 0;
            for (int i = 0; i < n; i++) {
                cmp_cnt = 0; binary_core(arrs[q], n, arrs[q][i]); sb += cmp_cnt;
                cmp_cnt = 0; interp_core(arrs[q], n, arrs[q][i]); si += cmp_cnt;
                if (cmp_cnt > wi) wi = cmp_cnt;
            }
            printf("%-37s %-12.2f %-19.2f %lld\n", lab[q], (double)sb / n, (double)si / n, wi);
        }
    }
    return 0;
}