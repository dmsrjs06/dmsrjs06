#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>

/* ---------------------------------------------------------------
   Hash table (open addressing, linear probing, m buckets x s slots)
   usage: HashCompare [csv_path]
   --------------------------------------------------------------- */

typedef struct {
    int id;
    char name[32];
    char gender;
    int kor, eng, math, total;
} Student;

enum { MAX_STUDENTS = 1000, MAX_BUCKETS = 512 };

/* ================= CSV loading ================= */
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

/* ================= Hash functions: key -> bucket number in [0, m-1] ================= */
typedef int (*HashFn)(int id, int m);

/* Division method: H(id) = id mod m */
static int hash_division(int id, int m) { return id % m; }

/* Mid-square method: square the key (64-bit), drop the lowest 4 digits, keep the next 4 digits
   (a number 0..9999 taken from the middle of the 11~12-digit square), then scale it to 0..m-1:
   bucket = mid * m / 10000. */
static int hash_midsquare(int id, int m) {
    long long sq = (long long)id * (long long)id;
    int mid = (int)((sq / 10000) % 10000);
    return (int)(((long long)mid * m) / 10000);
}

/* Folding method (shift folding): split the key into 3-digit groups from the right,
   add the groups (e.g. 100141 -> 100 + 141 = 241) and take the sum mod m. */
static int hash_folding(int id, int m) {
    int sum = 0, k = id;
    while (k > 0) { sum += k % 1000; k /= 1000; }
    return sum % m;
}

/* ================= Hash table ================= */
typedef struct {
    int m, s, cap;
    int slots[MAX_BUCKETS * 8];      /* index into the student array, -1 = empty */
    long long collisions;            /* occupied slots met while inserting (sum over all inserts) */
    int max_probe;                   /* max number of slots examined by a single insert */
    int colliding_keys;              /* keys that met at least one occupied slot */
} Table;

static void table_init(Table *t, int m, int s) {
    t->m = m; t->s = s; t->cap = m * s;
    for (int i = 0; i < t->cap; i++) t->slots[i] = -1;
    t->collisions = 0; t->max_probe = 0; t->colliding_keys = 0;
}
/* insert one student; returns the number of slots examined (0 if the table is full) */
static int table_insert(Table *t, const Student *st, int idx, HashFn fn) {
    int slot = fn(st[idx].id, t->m) * t->s;      /* first slot of the home bucket */
    int probes = 0;
    while (probes < t->cap) {
        probes++;
        if (t->slots[slot] < 0) {
            t->slots[slot] = idx;
            t->collisions += probes - 1;
            if (probes > 1) t->colliding_keys++;
            if (probes > t->max_probe) t->max_probe = probes;
            return probes;
        }
        slot = (slot + 1) % t->cap;             /* wrap around at the end of the table */
    }
    return 0;
}
/* search with the same probe order; stops at an empty slot (no deletions are used) */
static int table_find(const Table *t, const Student *st, int id, HashFn fn, int *probes_out) {
    int slot = fn(id, t->m) * t->s, probes = 0;
    while (probes < t->cap) {
        probes++;
        int idx = t->slots[slot];
        if (idx < 0) break;
        if (st[idx].id == id) { if (probes_out) *probes_out = probes; return idx; }
        slot = (slot + 1) % t->cap;
    }
    if (probes_out) *probes_out = probes;
    return -1;
}

/* build a table with the given function; the keys are inserted in array order */
static void build(Table *t, const Student *st, int n, int m, int s, HashFn fn) {
    table_init(t, m, s);
    for (int i = 0; i < n; i++) table_insert(t, st, i, fn);
}

/* ================= Bucket key density ================= */
typedef struct { int count[MAX_BUCKETS]; int hist[8]; int max_load, empty, overflow; double stddev; } Density;

static void density(const Student *st, int n, int m, int s, HashFn fn, Density *d) {
    memset(d, 0, sizeof *d);
    for (int i = 0; i < n; i++) d->count[fn(st[i].id, m)]++;
    double mean = (double)n / m, var = 0;
    for (int b = 0; b < m; b++) {
        int c = d->count[b];
        d->hist[c > 6 ? 7 : c]++;
        if (c > d->max_load) d->max_load = c;
        if (c == 0) d->empty++;
        if (c > s) d->overflow += c - s;     /* keys that cannot fit in their home bucket */
        var += (c - mean) * (c - mean);
    }
    d->stddev = sqrt(var / m);
}
static void print_density(const Density *d, int n, int m, int s) {
    printf("  Bucket key distribution (keys hashed to each bucket, m=%d):\n", m);
    for (int b = 0; b < m; b += 20) {
        printf("   [%3d-%3d]", b, (b + 19 < m - 1) ? b + 19 : m - 1);
        for (int k = b; k < b + 20 && k < m; k++) printf(" %d", d->count[k]);
        printf("\n");
    }
    printf("  Load histogram (number of buckets holding 0,1,2,3,4,5,6,7+ keys):");
    for (int c = 0; c < 8; c++) printf(" %d", d->hist[c]);
    printf("\n  Empty buckets: %d, max load: %d, std dev: %.3f (mean %.3f), keys above slot count s=%d: %d\n",
           d->empty, d->max_load, d->stddev, (double)n / m, s, d->overflow);
}

/* ================= Utilities ================= */
static int is_prime(int x) {
    if (x < 2) return 0;
    for (int i = 2; i * i <= x; i++) if (x % i == 0) return 0;
    return 1;
}
static int cmp_by_id(const void *a, const void *b) {
    int x = ((const Student *)a)->id, y = ((const Student *)b)->id;
    return (x > y) - (x < y);
}
static double now_ms(void) {
    static long long base_sec = -1;
    struct timespec ts;
    timespec_get(&ts, TIME_UTC);
    if (base_sec < 0) base_sec = (long long)ts.tv_sec;
    return (double)((long long)ts.tv_sec - base_sec) * 1000.0 + (double)ts.tv_nsec / 1e6;
}

/* binary search on an id-sorted array */
static int bin_find(const Student *sorted, int n, int id, int *cmps) {
    int lo = 0, hi = n - 1, c = 0;
    while (lo <= hi) {
        int mid = lo + (hi - lo) / 2;
        c++;
        if (sorted[mid].id == id) { if (cmps) *cmps = c; return mid; }
        if (id < sorted[mid].id) hi = mid - 1; else lo = mid + 1;
    }
    if (cmps) *cmps = c;
    return -1;
}

static void print_student(const Student *s) {
    printf("  ID      : %d\n  Name    : %s\n  Korean  : %d\n  English : %d\n  Math    : %d\n  Total   : %d\n",
           s->id, s->name, s->kor, s->eng, s->math, s->total);
}

/* ================= main ================= */
int main(int argc, char **argv) {
    const char *path = (argc > 1) ? argv[1] : "dataset_id_ascending_100_sampled_.csv";
    static Student st[MAX_STUDENTS], sorted[MAX_STUDENTS];
    int n = load_csv(path, st, MAX_STUDENTS);
    if (n == 0) { printf("usage: %s [csv_path]\n", argv[0]); return 1; }
    printf("Students loaded: %d (inserted in file order)\n\n", n);

    static Table T;      /* large, keep it static */

    /* ---------------- Experiment 1 ---------------- */
    printf("[Experiment 1] Prime vs Non-Prime (division method, H(id) = id mod m)\n\n");
    printf("m     s     Capacity     Collisions   Colliding keys   Max probe\n");
    printf("--------------------------------------------------------------\n");
    int pairs[2][2] = {{101, 2}, {100, 2}};
    for (int i = 0; i < 2; i++) {
        build(&T, st, n, pairs[i][0], pairs[i][1], hash_division);
        printf("%-5d %-5d %-12d %-12lld %-16d %d   (%s)\n", pairs[i][0], pairs[i][1], pairs[i][0] * pairs[i][1],
               T.collisions, T.colliding_keys, T.max_probe, is_prime(pairs[i][0]) ? "prime" : "not prime");
    }
    {
        Density d;
        for (int i = 0; i < 2; i++) {
            density(st, n, pairs[i][0], pairs[i][1], hash_division, &d);
            printf("\nm=%d, s=%d\n", pairs[i][0], pairs[i][1]);
            print_density(&d, n, pairs[i][0], pairs[i][1]);
        }
    }

    /* ---------------- Experiment 2 ---------------- */
    HashFn fns[3] = {hash_division, hash_midsquare, hash_folding};
    const char *fname[3] = {"Division", "Mid-Square", "Folding"};
    int m2 = 101, s2 = 2;
    printf("\n[Experiment 2] Hash Functions (m = %d, s = %d, capacity = %d)\n\n", m2, s2, m2 * s2);
    printf("Method       Collisions    Max Probe Length   Colliding keys\n");
    printf("-------------------------------------------------------------\n");
    for (int f = 0; f < 3; f++) {
        build(&T, st, n, m2, s2, fns[f]);
        printf("%-12s %-13lld %-18d %d\n", fname[f], T.collisions, T.max_probe, T.colliding_keys);
    }
    printf("\nBucket key distribution of each function:\n");
    for (int f = 0; f < 3; f++) {
        Density d;
        density(st, n, m2, s2, fns[f], &d);
        printf("\n %s\n", fname[f]);
        print_density(&d, n, m2, s2);
    }
    printf("\nSupplementary: same functions with the non-prime m = 100, s = 2\n");
    printf("Method       Collisions    Max Probe Length\n");
    for (int f = 0; f < 3; f++) {
        build(&T, st, n, 100, 2, fns[f]);
        printf("%-12s %-13lld %d\n", fname[f], T.collisions, T.max_probe);
    }

    /* ---------------- Experiment 3 ---------------- */
    printf("\n[Experiment 3] Search Performance (hash table m=%d, s=%d, division method)\n\n", 101, 2);
    build(&T, st, n, 101, 2, hash_division);          /* build time is not measured */
    memcpy(sorted, st, n * sizeof(Student));
    qsort(sorted, n, sizeof(Student), cmp_by_id);     /* sorting time is not measured */

    srand(20240601);
    int target_idx = rand() % n;
    int target_id = st[target_idx].id;
    int hp = 0, bc = 0;
    int hi = table_find(&T, st, target_id, hash_division, &hp);
    int bi = bin_find(sorted, n, target_id, &bc);
    printf("Search Result for ID %d (randomly chosen)\n", target_id);
    print_student(&st[hi]);
    printf("  [hash: slot probes = %d | binary: comparisons = %d | same student: %s]\n\n", hp, bc, (hi >= 0 && bi >= 0 && st[hi].id == sorted[bi].id) ? "YES" : "NO");

    enum { K = 10000000, ROUNDS = 5 };
    static volatile int key_v;           /* volatile: the compiler cannot hoist the search out of the loop */
    static volatile long long sink;
    double tot_h = 0, tot_b = 0, min_h = 1e30, max_h = 0, min_b = 1e30, max_b = 0;
    for (int r = 0; r < ROUNDS; r++) {
        long long acc = 0;
        key_v = target_id;
        double t0 = now_ms();
        for (int i = 0; i < K; i++) acc += table_find(&T, st, key_v, hash_division, NULL);
        double th = now_ms() - t0;
        sink = acc;
        acc = 0;
        t0 = now_ms();
        for (int i = 0; i < K; i++) acc += bin_find(sorted, n, key_v, NULL);
        double tb = now_ms() - t0;
        sink = acc;
        tot_h += th; tot_b += tb;
        if (th < min_h) min_h = th;
        if (th > max_h) max_h = th;
        if (tb < min_b) min_b = tb;
        if (tb > max_b) max_b = tb;
    }
    double th = tot_h / ROUNDS, tb = tot_b / ROUNDS;
    printf("Searches : %d (same ID, %d rounds averaged)\n\n", K, ROUNDS);
    printf("Method           Total Time        Average Time\n");
    printf("------------------------------------------------\n");
    printf("Hash Search      %-12.3f ms   %.2f ns\n", th, th * 1e6 / K);
    printf("Binary Search    %-12.3f ms   %.2f ns\n", tb, tb * 1e6 / K);
    printf("(round range: hash %.1f ~ %.1f ms, binary %.1f ~ %.1f ms)\n", min_h, max_h, min_b, max_b);
    printf("Binary / Hash time ratio: %.2f\n", tb / th);
    { long long keep = sink; (void)keep; }

    /* supplementary: all 100 IDs in turn (average behaviour instead of one fixed key) */
    {
        long long acc = 0;
        int ids[MAX_STUDENTS];
        for (int i = 0; i < n; i++) ids[i] = st[i].id;
        double t0 = now_ms();
        for (int i = 0; i < K; i++) acc += table_find(&T, st, ids[i % n], hash_division, NULL);
        double th2 = now_ms() - t0;
        sink = acc; acc = 0;
        t0 = now_ms();
        for (int i = 0; i < K; i++) acc += bin_find(sorted, n, ids[i % n], NULL);
        double tb2 = now_ms() - t0;
        sink = acc;
        long long hs = 0, bs = 0; int hmax = 0, bmax = 0;
        for (int i = 0; i < n; i++) {
            int p = 0, c = 0;
            table_find(&T, st, ids[i], hash_division, &p);
            bin_find(sorted, n, ids[i], &c);
            hs += p; bs += c;
            if (p > hmax) hmax = p;
            if (c > bmax) bmax = c;
        }
        printf("\nSupplementary: all %d IDs searched in turn (%d searches)\n", n, K);
        printf("Hash Search      %-12.3f ms   %.2f ns   avg slot probes %.3f (max %d)\n", th2, th2 * 1e6 / K, (double)hs / n, hmax);
        printf("Binary Search    %-12.3f ms   %.2f ns   avg comparisons %.3f (max %d)\n", tb2, tb2 * 1e6 / K, (double)bs / n, bmax);
        printf("Binary / Hash time ratio: %.2f\n", tb2 / th2);
        printf("Not-found check (ID 999999): hash %s, binary %s\n",
               table_find(&T, st, 999999, hash_division, NULL) < 0 ? "not found" : "FOUND?",
               bin_find(sorted, n, 999999, NULL) < 0 ? "not found" : "FOUND?");
    }

    /* ---------------- Supplementary A: Monte Carlo over random 100-student samples ---------------- */
    {
        printf("\n[Supplementary A] Is one sample representative? 10000 random samples of 100 distinct IDs from 100001..132033\n");
        printf("(all IDs in that range exist in the full data set; inserted in ascending order like the CSV)\n\n");
        enum { TRIALS = 10000 };
        static Student sample[MAX_STUDENTS];
        static char used[132100];
        int ms[2] = {101, 100};
        double sum_col[3][2], sum_max[3][2], sq_col[3][2];
        int worst[3][2];
        memset(sum_col, 0, sizeof sum_col); memset(sum_max, 0, sizeof sum_max); memset(sq_col, 0, sizeof sq_col); memset(worst, 0, sizeof worst);
        srand(777);
        for (int t = 0; t < TRIALS; t++) {
            memset(used, 0, sizeof used);
            int cnt = 0;
            while (cnt < 100) {
                int id = 100001 + ((((rand() & 0x7FFF) << 15) | (rand() & 0x7FFF)) % 32033);
                if (!used[id - 100000]) { used[id - 100000] = 1; cnt++; }
            }
            cnt = 0;
            for (int id = 100001; id <= 132033; id++)
                if (used[id - 100000]) { memset(&sample[cnt], 0, sizeof(Student)); sample[cnt].id = id; cnt++; }
            for (int f = 0; f < 3; f++)
                for (int q = 0; q < 2; q++) {
                    build(&T, sample, 100, ms[q], 2, fns[f]);
                    sum_col[f][q] += (double)T.collisions;
                    sq_col[f][q] += (double)T.collisions * (double)T.collisions;
                    sum_max[f][q] += T.max_probe;
                    if (T.max_probe > worst[f][q]) worst[f][q] = T.max_probe;
                }
        }
        printf("Method       m     avg collisions   std dev   avg max probe   worst max probe\n");
        printf("-----------------------------------------------------------------------------\n");
        for (int f = 0; f < 3; f++)
            for (int q = 0; q < 2; q++)
                { double mean = sum_col[f][q] / TRIALS; double sd = sqrt(sq_col[f][q] / TRIALS - mean * mean);
                  printf("%-12s %-5d %-16.2f %-9.2f %-15.2f %d\n", fname[f], ms[q], mean, sd, sum_max[f][q] / TRIALS, worst[f][q]); }
    }

    /* ---------------- Supplementary B: keys that share a factor with m ---------------- */
    {
        printf("\n[Supplementary B] Synthetic keys that are multiples of 10 (100 keys: 100010, 100020, ..., 101000), division method, s = 2\n\n");
        static Student syn[MAX_STUDENTS];
        for (int i = 0; i < 100; i++) { memset(&syn[i], 0, sizeof(Student)); syn[i].id = 100010 + 10 * i; }
        int mm[4] = {101, 100, 97, 98};
        printf("m     prime?   Collisions   Max probe   non-empty home buckets\n");
        for (int q = 0; q < 4; q++) {
            Density d;
            build(&T, syn, 100, mm[q], 2, hash_division);
            density(syn, 100, mm[q], 2, hash_division, &d);
            printf("%-5d %-8s %-12lld %-11d %d\n", mm[q], is_prime(mm[q]) ? "yes" : "no", T.collisions, T.max_probe, mm[q] - d.empty);
        }
    }
    return 0;
}