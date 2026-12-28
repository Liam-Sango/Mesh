/* Linux paired timing workloads and an independently pinned SMT load worker. */
#define _GNU_SOURCE

#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <sched.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

enum {
    MEMORY_BYTES = 8 * 1024 * 1024,
    COPY_BYTES = 256 * 1024,
    TERMS = 24,
    DIM = 32,
    MAX_BATCHES = 512,
    PERIOD_MS = 10
};

enum workload { ARITHMETIC, MEMORY, ALLOCATION, SYMBOLIC, NUMERICAL, WORKLOADS };

struct state {
    uint64_t checksum;
    unsigned char *source, *target;
    size_t offset;
    int32_t left[TERMS], right[TERMS];
    double matrix[DIM][DIM], vector[DIM];
};

struct intervention {
    uint64_t start, end;
    unsigned workload, duty;
};

struct load_result {
    uint64_t cpu, wall;
};

struct ticks {
    uint64_t busy, total;
};

static const uint64_t ns_per_ms = UINT64_C(1000000);
static const uint64_t period_ns = UINT64_C(10000000);
static void *(*volatile allocate_block)(size_t) = malloc;
static void (*volatile release_block)(void *) = free;

static void fail(const char *message)
{
    fputs(message, stderr);
    fputc('\n', stderr);
    exit(2);
}

static uint64_t clock_ns(clockid_t kind)
{
    struct timespec now;
    if (clock_gettime(kind, &now) != 0) fail("cannot read experiment clock");
    return (uint64_t)now.tv_sec * UINT64_C(1000000000) + (uint64_t)now.tv_nsec;
}

static void wait_until(uint64_t ns)
{
    const struct timespec deadline = {
        .tv_sec = (time_t)(ns / UINT64_C(1000000000)),
        .tv_nsec = (long)(ns % UINT64_C(1000000000))
    };
    int status;
    do {
        status = clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &deadline, NULL);
    } while (status == EINTR);
    if (status) fail("cannot sleep on experiment clock");
}

static void pin_cpu(unsigned cpu)
{
    const size_t size = CPU_ALLOC_SIZE(cpu + 1);
    cpu_set_t *allowed = CPU_ALLOC(cpu + 1);
    if (!allowed) fail("cannot allocate worker affinity mask");
    CPU_ZERO_S(size, allowed);
    CPU_SET_S(cpu, size, allowed);
    if (sched_setaffinity(0, size, allowed) != 0) fail("cannot pin experiment worker");
    CPU_FREE(allowed);
}

static void bind_lifetime(pid_t parent)
{
    if (prctl(PR_SET_PDEATHSIG, SIGKILL) != 0 || getppid() != parent)
        fail("experiment supervisor disappeared");
}

/* Warmup and preceding arms run for a fixed time, so their final input state
   depends on the intervention. Start measured work from the same inputs. */
static void reset_inputs(struct state *state)
{
    state->checksum = 1;
    state->offset = 0;
    for (size_t i = 0; i < TERMS; ++i)
        state->left[i] = (int32_t)(i * 3 % 17) - 8;
    for (size_t i = 0; i < DIM; ++i)
        state->vector[i] = (double)(i + 1) / DIM;
}

static void initialize(struct state *state)
{
    reset_inputs(state);
    state->source = malloc(MEMORY_BYTES);
    state->target = malloc(MEMORY_BYTES);
    if (!state->source || !state->target) fail("cannot allocate memory workload");
    for (size_t i = 0; i < MEMORY_BYTES; ++i)
        state->source[i] = (unsigned char)(i ^ (i >> 5) ^ (i >> 18));
    memset(state->target, 0, MEMORY_BYTES);
    for (size_t i = 0; i < TERMS; ++i)
        state->right[i] = (int32_t)(i * 5 % 19) - 9;
    for (size_t i = 0; i < DIM; ++i) {
        for (size_t j = 0; j < DIM; ++j)
            state->matrix[i][j] = (double)((i + 11 * j) % 29 + 1) / (16 * DIM);
    }
}

static void run_work(struct state *state, unsigned workload, unsigned units)
{
    uint64_t result = state->checksum;
    for (unsigned unit = 0; unit < units; ++unit) {
        switch (workload) {
        case ARITHMETIC:
            for (size_t i = 0; i < 4096; ++i)
                result = (result ^ (result >> 17)) * UINT64_C(6364136223846793005) + 1;
            break;
        case MEMORY: {
            unsigned char *target = state->target + state->offset;
            memcpy(target, state->source + state->offset, COPY_BYTES);
            result += target[result % COPY_BYTES];
            state->offset = (state->offset + COPY_BYTES) % MEMORY_BYTES;
            break;
        }
        case ALLOCATION: {
            unsigned char *blocks[64];
            for (size_t i = 0; i < sizeof blocks / sizeof *blocks; ++i) {
                const size_t size = 32 * (1 + (size_t)((i + result) % 64));
                blocks[i] = allocate_block(size);
                if (!blocks[i]) fail("allocation workload ran out of memory");
                volatile unsigned char *block = blocks[i];
                block[0] = (unsigned char)result;
                block[size - 1] = (unsigned char)i;
                result += block[0] ^ block[size - 1];
            }
            for (size_t i = 0; i < sizeof blocks / sizeof *blocks; ++i)
                release_block(blocks[i]);
            break;
        }
        case SYMBOLIC: {
            int32_t product[5 * TERMS] = {0};
            for (size_t i = 0; i < TERMS; ++i)
                for (size_t j = 0; j < TERMS; ++j)
                    product[2 * i + 3 * j] += state->left[i] * state->right[j];
            const size_t term = result % TERMS;
            result += (uint64_t)product[2 * term + 3];
            state->left[term] = (state->left[term] + 16) % 17 - 8;
            break;
        }
        case NUMERICAL: {
            double next[DIM];
            for (size_t iter = 0; iter < 4; ++iter) {
                for (size_t i = 0; i < DIM; ++i) {
                    double sum = 0;
                    for (size_t j = 0; j < DIM; ++j)
                        sum += state->matrix[i][j] * state->vector[j];
                    next[i] = (double)(i + 1) / (2 * DIM) + sum / 2;
                }
                memcpy(state->vector, next, sizeof next);
            }
            result += (uint64_t)(next[result % DIM] * 1000000);
            break;
        }
        }
    }
    state->checksum = result;
}

static unsigned calibrate(struct state *state, unsigned workload)
{
    enum { UNIT_INCREMENT = 10, MAX_UNITS = 20000 };
    const uint64_t target_ns = UINT64_C(1000000);
    unsigned units = 20;
    uint64_t elapsed;
    do {
        const uint64_t start = clock_ns(CLOCK_MONOTONIC);
        run_work(state, workload, units);
        elapsed = clock_ns(CLOCK_MONOTONIC) - start;
        if (elapsed >= target_ns / 2 || units > MAX_UNITS / 2) break;
        units *= 2;
    } while (1);
    if (!elapsed) fail("calibration clock did not advance");
    uint64_t calibrated = (units * target_ns / elapsed) / UNIT_INCREMENT * UNIT_INCREMENT;
    if (calibrated > MAX_UNITS) calibrated = MAX_UNITS;
    if (calibrated < UNIT_INCREMENT) calibrated = UNIT_INCREMENT;
    printf("{\"type\":\"calibration\",\"workload\":%u,\"units\":%" PRIu64
           ",\"trial_units\":%u,\"trial_ns\":%" PRIu64 "}\n",
           workload, calibrated, units, elapsed);
    return (unsigned)calibrated;
}

static struct ticks read_ticks(unsigned cpu)
{
    struct ticks ticks = {0};
    FILE *stream = fopen("/proc/stat", "r");
    if (!stream) return ticks;
    char line[512];
    while (fgets(line, sizeof line, stream)) {
        if (strncmp(line, "cpu", 3) != 0) break;
        if (line[3] < '0' || line[3] > '9') continue;
        unsigned lane;
        uint64_t user, nice, system, idle, iowait, irq, softirq, steal;
        if (sscanf(line, "cpu%u %" SCNu64 " %" SCNu64 " %" SCNu64 " %" SCNu64
                   " %" SCNu64 " %" SCNu64 " %" SCNu64 " %" SCNu64,
                   &lane, &user, &nice, &system, &idle, &iowait, &irq, &softirq, &steal) == 9
            && lane == cpu) {
            ticks.busy = user + nice + system + irq + softirq + steal;
            ticks.total = ticks.busy + idle + iowait;
            break;
        }
    }
    fclose(stream);
    return ticks;
}

static int receive(int fd, void *data, size_t size)
{
    unsigned char *bytes = data;
    for (size_t done = 0; done < size;) {
        const ssize_t count = read(fd, bytes + done, size - done);
        if (count < 0 && errno == EINTR) continue;
        if (count == 0 && done == 0) return 0;
        if (count <= 0) fail("cannot receive worker command or observation");
        done += (size_t)count;
    }
    return 1;
}

static void send_all(int fd, const void *data, size_t size)
{
    const unsigned char *bytes = data;
    for (size_t done = 0; done < size;) {
        const ssize_t count = write(fd, bytes + done, size - done);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) fail("cannot send worker command or observation");
        done += (size_t)count;
    }
}

static void load_worker(int socket, unsigned cpu, pid_t parent)
{
    bind_lifetime(parent);
    pin_cpu(cpu);
    struct state state;
    initialize(&state);
    const char ready = '+';
    send_all(socket, &ready, sizeof ready);
    struct intervention arm;
    uint64_t checksum = 0;
    for (;;) {
        if (!receive(socket, &arm, sizeof arm)) fail("unexpected end of schedule");
        if (!arm.end) break;
        reset_inputs(&state);
        wait_until(arm.start);
        const uint64_t cpu_start = clock_ns(CLOCK_PROCESS_CPUTIME_ID);
        for (uint64_t tick = arm.start; tick < arm.end; tick += period_ns) {
            const uint64_t next = tick + period_ns;
            const uint64_t busy_until = tick + period_ns * arm.duty / 100;
            while (clock_ns(CLOCK_MONOTONIC) < busy_until)
                run_work(&state, arm.workload, 1);
            if (arm.duty < 100) wait_until(next);
        }
        const struct load_result result = {
            .cpu = clock_ns(CLOCK_PROCESS_CPUTIME_ID) - cpu_start,
            .wall = clock_ns(CLOCK_MONOTONIC) - arm.start
        };
        checksum += state.checksum;
        send_all(socket, &result, sizeof result);
    }
    /* Keep the load worker's results observable independently of the target. */
    send_all(socket, &checksum, sizeof checksum);
    free(state.source);
    free(state.target);
}

static void measure(int socket, struct state *state, unsigned sibling, unsigned duration,
                    unsigned id, unsigned workload, unsigned duty, unsigned units)
{
    reset_inputs(state);
    const struct ticks before = read_ticks(sibling);
    struct intervention arm = {
        .start = clock_ns(CLOCK_MONOTONIC) + 2 * ns_per_ms,
        .workload = workload,
        .duty = duty
    };
    const uint64_t warm_end = arm.start + period_ns;
    arm.end = warm_end + duration * ns_per_ms;
    send_all(socket, &arm, sizeof arm);
    wait_until(arm.start);
    do {
        run_work(state, workload, 1);
    } while (clock_ns(CLOCK_MONOTONIC) < warm_end);
    const uint64_t warmup_checksum = state->checksum;
    reset_inputs(state);

    uint64_t times[MAX_BATCHES];
    size_t count = 0;
    uint64_t now = clock_ns(CLOCK_MONOTONIC);
    const uint64_t measured_start = now;
    const uint64_t target_cpu_start = clock_ns(CLOCK_PROCESS_CPUTIME_ID);
    while (now < arm.end && count < MAX_BATCHES) {
        const uint64_t start = clock_ns(CLOCK_MONOTONIC);
        run_work(state, workload, units);
        now = clock_ns(CLOCK_MONOTONIC);
        if (now <= start) fail("workload clock did not advance");
        if (now <= arm.end) times[count++] = now - start;
    }
    const uint64_t target_cpu = clock_ns(CLOCK_PROCESS_CPUTIME_ID) - target_cpu_start;
    const uint64_t target_wall = clock_ns(CLOCK_MONOTONIC) - measured_start;
    struct load_result result;
    if (!receive(socket, &result, sizeof result)) fail("missing load worker observation");
    const struct ticks after = read_ticks(sibling);
    const int ticks_valid = before.total > 0 && after.total > before.total
                            && after.busy >= before.busy
                            && after.busy - before.busy <= after.total - before.total;

    printf("{\"type\":\"arm\",\"id\":%u,\"workload\":%u,\"duty_pct\":%u,\"units\":%u,"
           "\"scheduled_ns\":%" PRIu64 ",\"target_cpu_ns\":%" PRIu64
           ",\"target_wall_ns\":%" PRIu64 ",\"sibling_cpu_ns\":%" PRIu64
           ",\"sibling_wall_ns\":%" PRIu64 ",\"sibling_busy_ticks\":",
           id, workload, duty, units, arm.end - arm.start, target_cpu, target_wall, result.cpu, result.wall);
    if (ticks_valid)
        printf("%" PRIu64 ",\"sibling_total_ticks\":%" PRIu64, after.busy - before.busy,
               after.total - before.total);
    else
        fputs("null,\"sibling_total_ticks\":null", stdout);
    printf(",\"warmup_checksum\":\"%016" PRIx64 "\",\"checksum\":\"%016" PRIx64
           "\",\"elapsed_ns\":[", warmup_checksum, state->checksum);
    for (size_t i = 0; i < count; ++i) printf("%s%" PRIu64, i ? "," : "", times[i]);
    puts("]}");
}

static unsigned number(const char *argument, unsigned maximum)
{
    if (!*argument || strspn(argument, "0123456789") != strlen(argument))
        fail("invalid experiment argument");
    errno = 0;
    const unsigned long value = strtoul(argument, NULL, 10);
    if (errno || value > maximum) fail("experiment argument out of range");
    return (unsigned)value;
}

int main(int argc, char **argv)
{
    if (argc != 5) fail("usage: mesh_benchmark_interference PARENT_PID CPU SIBLING_CPU DURATION_MS");
    const unsigned cpu = number(argv[2], INT_MAX - 1);
    const unsigned sibling = number(argv[3], INT_MAX - 1);
    const unsigned duration = number(argv[4], 1000);
    if (cpu == sibling || duration < 20 || duration % PERIOD_MS != 0)
        fail("invalid experiment CPU or duration");
    bind_lifetime((pid_t)number(argv[1], INT_MAX));
    signal(SIGPIPE, SIG_IGN);
    setvbuf(stdout, NULL, _IOLBF, 0);

    int sockets[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) != 0) fail("cannot open worker socket");
    const pid_t parent = getpid();
    const pid_t child = fork();
    if (child < 0) fail("cannot fork load worker");
    if (child == 0) {
        close(sockets[0]);
        load_worker(sockets[1], sibling, parent);
        close(sockets[1]);
        return 0;
    }
    close(sockets[1]);
    const int socket = sockets[0];
    pin_cpu(cpu);
    struct state state;
    initialize(&state);
    char ready;
    if (!receive(socket, &ready, sizeof ready) || ready != '+')
        fail("load worker failed to start");

    unsigned calibrated[WORKLOADS];
    for (unsigned work = 0; work < WORKLOADS; ++work)
        calibrated[work] = calibrate(&state, work);

    unsigned id, workload, duty, factor;
    unsigned expected_id = 0;
    int fields;
    while ((fields = scanf("%u %u %u %u", &id, &workload, &duty, &factor)) == 4) {
        if (id != ++expected_id || workload >= WORKLOADS || duty > 100
            || (factor != 100 && factor != 130))
            fail("invalid experiment arm");
        measure(socket, &state, sibling, duration, id, workload, duty,
                calibrated[workload] * factor / 100);
    }
    if (fields != EOF || ferror(stdin) || expected_id == 0) fail("invalid experiment schedule");
    /* A zero end time terminates the schedule. Keep the channel open until
     * the final checksum has arrived and the worker can be reaped. */
    const struct intervention finish = {0};
    send_all(socket, &finish, sizeof finish);
    uint64_t checksum;
    if (!receive(socket, &checksum, sizeof checksum)) fail("missing load worker checksum");
    close(socket);
    int status;
    if (waitpid(child, &status, 0) != child || !WIFEXITED(status) || WEXITSTATUS(status) != 0)
        fail("load worker failed");
    printf("{\"type\":\"complete\",\"arms\":%u,\"sibling_checksum\":\"%016" PRIx64 "\"}\n",
           expected_id, checksum);
    free(state.source);
    free(state.target);
    return 0;
}
