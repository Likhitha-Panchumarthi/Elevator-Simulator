/*
 * Multithreaded Elevator Scheduling Simulator (POSIX threads)
 *
 * Threads : 1 generator + 1 dispatcher + 3 elevators
 * Sync    : mutexes (shared data) + semaphores (wake-up signals, no busy waiting)
 * Policy  : nearest elevator; ties -> fewer pending requests -> lower ID
 */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <pthread.h>
#include <semaphore.h>
#include <time.h>

#define NUM_FLOORS     10
#define NUM_ELEVATORS  3
#define MAX_REQUESTS   30
#define FLOOR_MS       1000   /* time to move one floor */
#define DOOR_MS        500    /* pickup / drop-off time */
#define ARRIVAL_MS     800    /* gap between passenger arrivals */

/* ---------- data ---------- */
typedef struct {
    int id, src, dest;
    struct timespec arrival;
} Request;

/* Simple FIFO queue. The caller must hold the lock that protects it. */
typedef struct { Request items[MAX_REQUESTS]; int head, count; } Queue;

static void push(Queue *q, Request r) { q->items[(q->head + q->count++) % MAX_REQUESTS] = r; }
static int  pop(Queue *q, Request *r) {
    if (!q->count) return 0;
    *r = q->items[q->head];
    q->head = (q->head + 1) % MAX_REQUESTS;
    q->count--;
    return 1;
}

typedef struct {
    int id, floor, pending, completed, done;   /* done = no more work will arrive */
    double active_sec;
    Queue queue;
    pthread_mutex_t lock;                   // 118-120, 160-163, 179-187, 213-217, 233-236
    sem_t wake;
} Elevator;

static Elevator elevators[NUM_ELEVATORS];
static Queue main_queue;
static pthread_mutex_t main_lock  = PTHREAD_MUTEX_INITIALIZER;          // 136-138,153-155
static pthread_mutex_t print_lock = PTHREAD_MUTEX_INITIALIZER;          //65-70
static pthread_mutex_t stats_lock = PTHREAD_MUTEX_INITIALIZER;          //219-224
static sem_t request_sem;                      /* generator -> dispatcher */

static Request user_requests[MAX_REQUESTS];
static int total_requests, speed = 1;
static int completed;
static double total_wait, max_wait, total_travel;

/* ---------- helpers ---------- */
static void say(const char *fmt, ...) {        /* thread-safe printf */
    va_list ap;
    pthread_mutex_lock(&print_lock);
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    fflush(stdout);
    pthread_mutex_unlock(&print_lock);
}

static void sleep_ms(int ms) {
    ms /= speed;
    if (ms < 10) ms = 10;
    struct timespec ts = { ms / 1000, (long)(ms % 1000) * 1000000L };
    nanosleep(&ts, NULL);
}

static double secs_since(struct timespec t0) {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (now.tv_sec - t0.tv_sec) + (now.tv_nsec - t0.tv_nsec) / 1e9;
}

/* ---------- input ---------- */
/* Ask until the user enters a number in [lo, hi] that is not 'not_this'. */
static int ask(const char *prompt, int lo, int hi, int not_this) {
    char buf[64];
    int v;
    for (;;) {
        printf("%s", prompt);
        fflush(stdout);
        if (!fgets(buf, sizeof buf, stdin)) exit(1);            /* EOF */
        char extra;
        if (sscanf(buf, "%d %c", &v, &extra) == 1 && v >= lo && v <= hi && v != not_this)
            return v;
        printf("Invalid input (need %d-%d%s).\n", lo, hi,
               not_this ? ", different from source floor" : "");
    }
}

static void get_input(void) {
    total_requests = ask("Enter the number of passenger requests: ", 1, MAX_REQUESTS, 0);
    for (int i = 0; i < total_requests; i++) {
        printf("\nPassenger %d:\n", i + 1);
        int src  = ask("Enter source floor (1-10): ", 1, NUM_FLOORS, 0);
        int dest = ask("Enter destination floor (1-10): ", 1, NUM_FLOORS, src);
        user_requests[i] = (Request){ .id = i + 1, .src = src, .dest = dest };
    }
    printf("\n");
}

/* ---------- scheduling ---------- */
static int pick_elevator(int src) {
    int best = 0, best_dist = 1 << 30, best_pending = 1 << 30;
    for (int i = 0; i < NUM_ELEVATORS; i++) {
        pthread_mutex_lock(&elevators[i].lock);
        int dist = abs(elevators[i].floor - src), pending = elevators[i].pending;
        pthread_mutex_unlock(&elevators[i].lock);
        /* strict '<' keeps the lower ID on a full tie */
        if (dist < best_dist || (dist == best_dist && pending < best_pending)) {
            best = i; best_dist = dist; best_pending = pending;
        }
    }
    return best;
}

/* ---------- threads ---------- */
static void *generator(void *arg) {
    (void)arg;
    for (int i = 0; i < total_requests; i++) {
        Request r = user_requests[i];
        clock_gettime(CLOCK_MONOTONIC, &r.arrival);

        pthread_mutex_lock(&main_lock);
        push(&main_queue, r);
        pthread_mutex_unlock(&main_lock);

        say("Passenger %d: Floor %d -> Floor %d\n\n", r.id, r.src, r.dest);
        sem_post(&request_sem);                 /* wake dispatcher */
        sleep_ms(ARRIVAL_MS);
    }
    return NULL;
}

static void *dispatcher(void *arg) {
    (void)arg;
    for (int n = 0; n < total_requests; n++) {
        sem_wait(&request_sem);

        Request r = {0};
        pthread_mutex_lock(&main_lock);
        pop(&main_queue, &r);
        pthread_mutex_unlock(&main_lock);

        int e = pick_elevator(r.src);
        say("Dispatcher:\nRequest %d assigned to Elevator %d.\n\n", r.id, e + 1);

        pthread_mutex_lock(&elevators[e].lock);
        push(&elevators[e].queue, r);
        elevators[e].pending++;
        pthread_mutex_unlock(&elevators[e].lock);
        sem_post(&elevators[e].wake);           /* wake that elevator */
    }

    /* No more requests: tell every elevator to finish and exit. */
    for (int i = 0; i < NUM_ELEVATORS; i++) {
        pthread_mutex_lock(&elevators[i].lock);
        elevators[i].done = 1;
        pthread_mutex_unlock(&elevators[i].lock);
        sem_post(&elevators[i].wake);
    }
    return NULL;
}

static void move_to(Elevator *ev, int target) {
    for (;;) {
        pthread_mutex_lock(&ev->lock);
        int cur = ev->floor;
        pthread_mutex_unlock(&ev->lock);
        if (cur == target) return;

        sleep_ms(FLOOR_MS);
        pthread_mutex_lock(&ev->lock);
        ev->floor += (target > cur) ? 1 : -1;
        pthread_mutex_unlock(&ev->lock);
    }
}

static void serve(Elevator *ev, Request r) {
    struct timespec start;
    clock_gettime(CLOCK_MONOTONIC, &start);
    int n = ev->id + 1;

    say("Elevator %d:\nStarting from Floor %d.\n\n", n, ev->floor);
    move_to(ev, r.src);

    double wait = secs_since(r.arrival);
    say("Elevator %d:\nPassenger %d picked up at Floor %d.\n\n", n, r.id, r.src);
    sleep_ms(DOOR_MS);

    struct timespec pickup;
    clock_gettime(CLOCK_MONOTONIC, &pickup);
    move_to(ev, r.dest);

    double travel = secs_since(pickup);
    say("Elevator %d:\nPassenger %d dropped at Floor %d.\n\nRequest %d completed.\n\n",
        n, r.id, r.dest, r.id);
    sleep_ms(DOOR_MS);

    double busy = secs_since(start);
    pthread_mutex_lock(&ev->lock);
    ev->pending--;
    ev->completed++;
    ev->active_sec += busy;
    pthread_mutex_unlock(&ev->lock);

    pthread_mutex_lock(&stats_lock);
    completed++;
    total_wait += wait;
    total_travel += travel;
    if (wait > max_wait) max_wait = wait;
    pthread_mutex_unlock(&stats_lock);
}

static void *elevator_thread(void *arg) {
    Elevator *ev = arg;
    for (;;) {
        sem_wait(&ev->wake);                    /* sleep until work or shutdown */

        Request r = {0};
        pthread_mutex_lock(&ev->lock);
        int got = pop(&ev->queue, &r);
        int done = ev->done;
        pthread_mutex_unlock(&ev->lock);

        if (got) serve(ev, r);
        else if (done) break;                   /* queue empty + shutdown */
    }
    return NULL;
}

/* ---------- main ---------- */
int main(int argc, char *argv[]) {
    if (argc > 1) {
        if (!strcmp(argv[1], "--fast") || !strcmp(argv[1], "-f")) speed = 10;
        else if (atoi(argv[1]) >= 1 && atoi(argv[1]) <= 100)     speed = atoi(argv[1]);
    }

    printf("MULTITHREADED INTELLIGENT ELEVATOR SIMULATOR\n\n");
    get_input();

    sem_init(&request_sem, 0, 0);
    for (int i = 0; i < NUM_ELEVATORS; i++) {
        elevators[i].id = i;
        elevators[i].floor = 1;
        pthread_mutex_init(&elevators[i].lock, NULL);
        sem_init(&elevators[i].wake, 0, 0);
    }

    struct timespec sim_start;
    clock_gettime(CLOCK_MONOTONIC, &sim_start);
    say("========== ELEVATOR SIMULATION ==========\n\n");

    pthread_t gen, disp, elev[NUM_ELEVATORS];
    for (int i = 0; i < NUM_ELEVATORS; i++) pthread_create(&elev[i], NULL, elevator_thread, &elevators[i]);
    pthread_create(&disp, NULL, dispatcher, NULL);
    pthread_create(&gen,  NULL, generator,  NULL);

    pthread_join(gen, NULL);
    pthread_join(disp, NULL);
    for (int i = 0; i < NUM_ELEVATORS; i++) pthread_join(elev[i], NULL);

    /* ----- report ----- */
    double total = secs_since(sim_start);
    printf("=========================================\n\n"
           "========== PERFORMANCE REPORT ==========\n\n"
           "Total Requests: %d\nCompleted Requests: %d\n"
           "Average Waiting Time: %.2f seconds\nMaximum Waiting Time: %.2f seconds\n"
           "Average Travel Time: %.2f seconds\nTotal Simulation Time: %.2f seconds\n\n"
           "Elevator Utilization:\n",
           total_requests, completed,
           completed ? total_wait / completed : 0.0, max_wait,
           completed ? total_travel / completed : 0.0, total);
    for (int i = 0; i < NUM_ELEVATORS; i++) {
        double util = 100.0 * elevators[i].active_sec / total;
        if (util > 100.0) util = 100.0;
        printf("  Elevator %d: %d requests handled | Active: %.2f s | Utilization: %.2f%%\n",
               i + 1, elevators[i].completed, elevators[i].active_sec, util);
    }
    printf("\n=========================================\n");

    for (int i = 0; i < NUM_ELEVATORS; i++) {
        pthread_mutex_destroy(&elevators[i].lock);
        sem_destroy(&elevators[i].wake);
    }
    sem_destroy(&request_sem);
    return 0;
}
