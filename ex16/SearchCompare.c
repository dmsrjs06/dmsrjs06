#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------
   Sequential search vs (quick sort + binary search) on student names
   usage: SearchCompare [csv_path] [name1 name2 ...]
   --------------------------------------------------------------- */

typedef struct {
    int id;
    char name[32];
    char gender;
    int kor, eng, math, total;
} Student;

enum { MAX_MATCH = 256, NAME_LEN = 32 };

static long long cmp_cnt;   /* every name comparison (one strcmp call) counts as 1 */

static int name_cmp(const char *a, const char *b) { cmp_cnt++; return strcmp(a, b); }

/* ---------------- CSV loading (not counted) ---------------- */
static Student *load_csv(const char *path, int *out_n) {
    FILE *fp = fopen(path, "r");
    if (!fp) { printf("Cannot open '%s'\n", path); return NULL; }
    char line[256];
    int cap = 1024, n = 0;
    Student *arr = (Student *)malloc(cap * sizeof(Student));
    int first = 1;
    while (fgets(line, sizeof line, fp)) {
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = '\0';
        if (len == 0) continue;
        if (first) { first = 0; continue; }          /* header line */
        Student s;
        memset(&s, 0, sizeof s);
        if (sscanf(line, "%d,%31[^,],%c,%d,%d,%d", &s.id, s.name, &s.gender, &s.kor, &s.eng, &s.math) != 6) continue;
        s.total = s.kor + s.eng + s.math;
        if (n == cap) { cap *= 2; arr = (Student *)realloc(arr, cap * sizeof(Student)); }
        arr[n++] = s;
    }
    fclose(fp);
    *out_n = n;
    return arr;
}

/* ---------------- Quick sort by name (Median-of-Three pivot) ---------------- */
static void swap_st(Student *x, Student *y) { Student t = *x; *x = *y; *y = t; }

static int median_index(const Student *a, int l, int r) {
    int m = l + (r - l) / 2;
    const char *x = a[l].name, *y = a[m].name, *z = a[r].name;
    if (name_cmp(x, y) < 0) {
        if (name_cmp(y, z) < 0) return m;
        return (name_cmp(x, z) < 0) ? r : l;
    } else {
        if (name_cmp(x, z) < 0) return l;
        return (name_cmp(y, z) < 0) ? r : m;
    }
}
static int partition(Student *a, int l, int r) {
    int p = median_index(a, l, r);
    if (p != l) swap_st(&a[l], &a[p]);
    const char *pv = a[l].name;           /* a[l] is not modified until the final swap */
    int i = l, j = r + 1;
    for (;;) {
        for (;;) { i++; if (i > r) break; if (name_cmp(a[i].name, pv) >= 0) break; }
        for (;;) { j--; if (name_cmp(a[j].name, pv) <= 0) break; }
        if (i >= j) break;
        swap_st(&a[i], &a[j]);
    }
    if (l != j) swap_st(&a[l], &a[j]);
    return j;
}
static void quick_sort(Student *a, int l, int r) {
    if (l >= r) return;
    int p = partition(a, l, r);
    quick_sort(a, l, p - 1);
    quick_sort(a, p + 1, r);
}

/* ---------------- Searches ---------------- */
static void sort_ids(int *ids, int cnt) {         /* tiny insertion sort, not counted */
    for (int i = 1; i < cnt; i++) {
        int v = ids[i], j = i - 1;
        while (j >= 0 && ids[j] > v) { ids[j + 1] = ids[j]; j--; }
        ids[j + 1] = v;
    }
}

/* Sequential search: unsorted array, scan everything so that ALL students with the name are found.
   cost_full = comparisons really performed (always n);
   cost_early = comparisons if the scan could stop at the first match (supplementary). */
static int seq_search(const Student *a, int n, const char *key, int *ids, long long *cost_early) {
    int cnt = 0, first = -1;
    for (int i = 0; i < n; i++) {
        if (name_cmp(key, a[i].name) == 0) {
            if (first < 0) first = i;
            if (cnt < MAX_MATCH) ids[cnt++] = a[i].id;
        }
    }
    *cost_early = (first < 0) ? n : first + 1;
    sort_ids(ids, cnt);
    return cnt;
}

/* Binary search on the name-sorted copy; after one match is found, neighbours on both sides
   are compared too (those comparisons are counted). */
static int bin_search(const Student *a, int n, const char *key, int *ids) {
    int lo = 0, hi = n - 1, found = -1;
    while (lo <= hi) {
        int mid = lo + (hi - lo) / 2;
        int c = name_cmp(key, a[mid].name);
        if (c == 0) { found = mid; break; }
        if (c < 0) hi = mid - 1; else lo = mid + 1;
    }
    if (found < 0) return 0;
    int first = found, last = found;
    while (first - 1 >= 0 && name_cmp(key, a[first - 1].name) == 0) first--;
    while (last + 1 < n && name_cmp(key, a[last + 1].name) == 0) last++;
    int cnt = 0;
    for (int i = first; i <= last && cnt < MAX_MATCH; i++) ids[cnt++] = a[i].id;
    sort_ids(ids, cnt);
    return cnt;
}

static const Student *find_by_id(const Student *a, int n, int id) {   /* for printing only */
    for (int i = 0; i < n; i++) if (a[i].id == id) return &a[i];
    return NULL;
}
static void print_result(const Student *orig, int n, const char *name, const int *ids, int cnt) {
    printf("Search Result\nName    : %s\n", name);
    if (cnt == 0) { printf("Result  : not found\n\n"); return; }
    printf("Matches : %d\n", cnt);
    for (int i = 0; i < cnt; i++) {
        const Student *s = find_by_id(orig, n, ids[i]);
        printf("  [%d] ID      : %d\n", i + 1, s->id);
        printf("      Name    : %s (%c)\n", s->name, s->gender);
        printf("      Korean  : %d\n      English : %d\n      Math    : %d\n      Total   : %d\n", s->kor, s->eng, s->math, s->total);
    }
    printf("\n");
}

/* ---------------- Search list generation (not counted) ---------------- */
static int absent_in_sorted(const Student *sorted, int n, const char *key) {   /* plain strcmp: not counted */
    int lo = 0, hi = n - 1;
    while (lo <= hi) {
        int mid = lo + (hi - lo) / 2, c = strcmp(key, sorted[mid].name);
        if (c == 0) return 0;
        if (c < 0) hi = mid - 1; else lo = mid + 1;
    }
    return 1;
}
static void random_absent_name(const Student *sorted, int n, char *out) {
    do {
        int len = 4 + rand() % 6;
        out[0] = (char)('A' + rand() % 26);
        for (int i = 1; i < len; i++) out[i] = (char)('a' + rand() % 26);
        out[len] = '\0';
    } while (!absent_in_sorted(sorted, n, out));
}
static void make_list(char (*names)[NAME_LEN], int kmax, int pct_existing, const Student *orig, const Student *sorted, int n) {
    for (int k = 0; k < kmax; k++) {
        if (rand() % 100 < pct_existing) strcpy(names[k], orig[rand() % n].name);
        else random_absent_name(sorted, n, names[k]);
    }
}

/* ---------------- One K-experiment over a search list ---------------- */
typedef struct {
    long long *seq_full, *seq_early, *bin;   /* per-search costs */
    int mismatches;                           /* result differences between the two methods */
} Run;

static Run run_list(const Student *orig, const Student *sorted, int n, char (*names)[NAME_LEN], int kmax) {
    Run r;
    r.seq_full = (long long *)malloc(kmax * sizeof(long long));
    r.seq_early = (long long *)malloc(kmax * sizeof(long long));
    r.bin = (long long *)malloc(kmax * sizeof(long long));
    r.mismatches = 0;
    int ids_s[MAX_MATCH], ids_b[MAX_MATCH];
    for (int k = 0; k < kmax; k++) {
        long long early, before;
        before = cmp_cnt;
        int cs = seq_search(orig, n, names[k], ids_s, &early);
        r.seq_full[k] = cmp_cnt - before;
        r.seq_early[k] = early;
        before = cmp_cnt;
        int cb = bin_search(sorted, n, names[k], ids_b);
        r.bin[k] = cmp_cnt - before;
        if (cs != cb || memcmp(ids_s, ids_b, cs * sizeof(int)) != 0) r.mismatches++;
    }
    return r;
}
static void free_run(Run *r) { free(r->seq_full); free(r->seq_early); free(r->bin); }

/* totals for the first k searches */
static long long total_of(const long long *v, int k) { long long t = 0; for (int i = 0; i < k; i++) t += v[i]; return t; }

/* smallest K such that (quick + binary) < sequential; also the last K where binary is NOT ahead (+1) */
static void crossover(const long long *seq, const long long *bin, int kmax, long long qcost, int *first_k, int *stable_k) {
    long long s = 0, b = qcost;
    *first_k = -1; *stable_k = 1;
    for (int k = 1; k <= kmax; k++) {
        s += seq[k - 1]; b += bin[k - 1];
        if (b < s && *first_k < 0) *first_k = k;
        if (b >= s) *stable_k = k + 1;
    }
}

int main(int argc, char **argv) {
    const char *path = (argc > 1) ? argv[1] : "dataset_id_ascending.csv";
    int n = 0;
    Student *orig = load_csv(path, &n);
    if (!orig || n == 0) { printf("usage: %s [csv_path] [name ...]\n", argv[0]); return 1; }

    /* sorted copy (quick sort cost is counted once) */
    Student *sorted = (Student *)malloc(n * sizeof(Student));
    memcpy(sorted, orig, n * sizeof(Student));
    cmp_cnt = 0;
    quick_sort(sorted, 0, n - 1);
    long long quick_cost = cmp_cnt;

    int ok_sorted = 1, distinct = 1;
    for (int i = 0; i + 1 < n; i++) {
        int c = strcmp(sorted[i].name, sorted[i + 1].name);
        if (c > 0) ok_sorted = 0;
        if (c != 0) distinct++;
    }
    printf("Students loaded : %d (distinct names: %d)\n", n, distinct);
    printf("Quick sort (by name, Median-of-Three) comparisons : %lld  [sorted correctly: %s]\n\n", quick_cost, ok_sorted ? "YES" : "NO");

    /* ---- demo searches ---- */
    const char *defaults[3] = {"Ryan", "Zzyzx", "Nobodyhere"};
    int demo_n = (argc > 2) ? argc - 2 : 3;
    int ids_s[MAX_MATCH], ids_b[MAX_MATCH];
    int demo_ok = 1;
    for (int d = 0; d < demo_n; d++) {
        const char *key = (argc > 2) ? argv[2 + d] : defaults[d];
        long long early, c0 = cmp_cnt;
        int cs = seq_search(orig, n, key, ids_s, &early);
        long long cost_s = cmp_cnt - c0;
        c0 = cmp_cnt;
        int cb = bin_search(sorted, n, key, ids_b);
        long long cost_b = cmp_cnt - c0;
        if (cs != cb || memcmp(ids_s, ids_b, cs * sizeof(int)) != 0) demo_ok = 0;
        print_result(orig, n, key, ids_s, cs);
        printf("(comparisons: sequential %lld, binary %lld)\n\n", cost_s, cost_b);
    }
    printf("Sequential and binary search results identical for the demo names: %s\n\n", demo_ok ? "YES" : "NO");

    /* ---- main experiment: 80% existing names, 20% absent names ---- */
    int kmax = 10000;
    srand(20240601);
    char (*names)[NAME_LEN] = (char (*)[NAME_LEN])malloc((size_t)kmax * NAME_LEN);
    make_list(names, kmax, 80, orig, sorted, n);
    Run main_run = run_list(orig, sorted, n, names, kmax);

    int Ks[] = {1, 2, 5, 10, 15, 20, 25, 30, 40, 50, 100, 200, 500, 1000, 2000, 5000, 10000};
    int nk = (int)(sizeof Ks / sizeof Ks[0]);

    printf("Comparison Results (search list: %d%% existing names, %d%% absent names)\n\n", 80, 20);
    printf("%-7s %-16s %-16s %s\n", "K", "Sequential", "Quick + Binary", "Fewer");
    printf("--------------------------------------------------------\n");
    for (int i = 0; i < nk; i++) {
        long long sq = total_of(main_run.seq_full, Ks[i]);
        long long bn = quick_cost + total_of(main_run.bin, Ks[i]);
        printf("%-7d %-16lld %-16lld %s\n", Ks[i], sq, bn, bn < sq ? "Quick + Binary" : "Sequential");
    }
    int fk, sk;
    crossover(main_run.seq_full, main_run.bin, kmax, quick_cost, &fk, &sk);
    printf("\nFirst K where Quick + Binary < Sequential : %d (stays ahead from K = %d)\n", fk, sk);
    {
        long long s = total_of(main_run.seq_full, fk), b = quick_cost + total_of(main_run.bin, fk);
        long long s1 = total_of(main_run.seq_full, fk - 1), b1 = quick_cost + total_of(main_run.bin, fk - 1);
        printf("  K=%d: Sequential %lld, Quick + Binary %lld | K=%d: Sequential %lld, Quick + Binary %lld\n", fk - 1, s1, b1, fk, s, b);
    }

    printf("\n--- Supplementary: breakdown and early-stop sequential search ---\n\n");
    printf("%-7s %-14s %-14s %-14s %-14s\n", "K", "Seq(full scan)", "Seq(early stop)", "Binary part", "Quick part");
    for (int i = 0; i < nk; i++)
        printf("%-7d %-14lld %-15lld %-14lld %-14lld\n", Ks[i], total_of(main_run.seq_full, Ks[i]), total_of(main_run.seq_early, Ks[i]),
               total_of(main_run.bin, Ks[i]), quick_cost);
    int fk2, sk2;
    crossover(main_run.seq_early, main_run.bin, kmax, quick_cost, &fk2, &sk2);
    printf("\nEarly-stop sequential: first K where Quick + Binary < Sequential : %d (stays ahead from K = %d)\n", fk2, sk2);
    printf("Average comparisons per search (K=%d): sequential full %.1f, sequential early %.1f, binary %.2f\n", kmax,
           (double)total_of(main_run.seq_full, kmax) / kmax, (double)total_of(main_run.seq_early, kmax) / kmax,
           (double)total_of(main_run.bin, kmax) / kmax);
    printf("Result mismatches between the two methods over %d searches: %d\n", kmax, main_run.mismatches);

    /* ---- sensitivity: all existing / all absent ---- */
    int kmax2 = 2000;
    const int pcts[2] = {100, 0};
    const char *labels[2] = {"100% existing names", "100% absent names"};
    printf("\n--- Sensitivity of the crossover K to the search list (K up to %d) ---\n", kmax2);
    for (int t = 0; t < 2; t++) {
        make_list(names, kmax2, pcts[t], orig, sorted, n);
        Run r = run_list(orig, sorted, n, names, kmax2);
        int a1, a2, b1, b2;
        crossover(r.seq_full, r.bin, kmax2, quick_cost, &a1, &a2);
        crossover(r.seq_early, r.bin, kmax2, quick_cost, &b1, &b2);
        printf("%-20s full scan: first K %d (stable from %d) | early stop: first K %d (stable from %d) | binary avg %.2f | mismatches %d\n",
               labels[t], a1, a2, b1, b2, (double)total_of(r.bin, kmax2) / kmax2, r.mismatches);
        free_run(&r);
    }

    free_run(&main_run);
    free(names); free(sorted); free(orig);
    return 0;
}