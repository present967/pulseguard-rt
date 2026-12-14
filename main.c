/*
 * PulseGuard RT - real-time vital-sign monitor demo for QNX 8.0
 *
 * A high-priority SCHED_FIFO thread samples a simulated heart-rate
 * signal every 10 ms and measures period jitter with clock_gettime()
 * (and ClockCycles() on QNX). A low-priority thread logs readings
 * and raises an alarm when the rate leaves the safe band.
 * At exit it prints max/avg jitter and missed-deadline count:
 * the numbers that show why a real-time OS matters.
 *
 * Build for QNX 8.0 (QEMU x86_64):
 *   source ~/qnx800/qnxsdp-env.sh
 *   qcc -Vgcc_ntox86_64 -O2 -Wall -o pulseguard src/main.c
 * Also builds on Linux for host-side smoke tests:
 *   gcc -O2 -Wall -o pulseguard src/main.c -lpthread
 */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <pthread.h>
#include <sched.h>
#include <unistd.h>

#ifdef __QNX__
#include <sys/neutrino.h>   /* ClockCycles() */
#include <sys/syspage.h>    /* SYSPAGE_ENTRY(qtime) */
#endif

#define PERIOD_NS   10000000L          /* 10 ms sampling period   */
#define SAMPLES     500                /* 5 seconds of sampling   */
#define HR_LOW      50.0               /* bpm safe band           */
#define HR_HIGH     120.0

static volatile int    g_alarm = 0;
static volatile double g_hr = 72.0;
static long  g_max_jitter_ns = 0;
static long  g_missed = 0;
static double g_jitter_sum_ns = 0.0;

static long ts_diff_ns(struct timespec a, struct timespec b)
{
    return (b.tv_sec - a.tv_sec) * 1000000000L + (b.tv_nsec - a.tv_nsec);
}

/* Simulated sensor: resting 72 bpm, brief tachycardia burst at t=3s. */
static double read_heart_rate(int i)
{
    double t = i * (PERIOD_NS / 1e9);
    double hr = 72.0 + 4.0 * sin(t * 1.7);
    if (t > 2.6 && t < 3.6) hr += 62.0;          /* alarm episode */
    return hr;
}

static void *sampler(void *arg)
{
    (void)arg;
    struct timespec next, now;
    clock_gettime(CLOCK_MONOTONIC, &next);

    for (int i = 0; i < SAMPLES; i++) {
        /* sleep until the absolute deadline: no drift accumulation */
        next.tv_nsec += PERIOD_NS;
        if (next.tv_nsec >= 1000000000L) { next.tv_nsec -= 1000000000L; next.tv_sec++; }
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
        clock_gettime(CLOCK_MONOTONIC, &now);

        long late = ts_diff_ns(next, now);
        if (late < 0) late = 0;
        if (late > g_max_jitter_ns) g_max_jitter_ns = late;
        if (late > PERIOD_NS) g_missed++;
        g_jitter_sum_ns += (double)late;

        g_hr = read_heart_rate(i);
        g_alarm = (g_hr < HR_LOW || g_hr > HR_HIGH);
    }
    return NULL;
}

static void *logger(void *arg)
{
    (void)arg;
    for (int s = 0; s < SAMPLES * PERIOD_NS / 1000000000L; s++) {
        printf("[t=%ds] heart rate %5.1f bpm  %s\n",
               s, g_hr, g_alarm ? "*** ALARM: out of safe band ***" : "ok");
        fflush(stdout);
        sleep(1);
    }
    return NULL;
}

int main(void)
{
    printf("PulseGuard RT on %s\n",
#ifdef __QNX__
           "QNX 8.0 (Neutrino RTOS)"
#else
           "host OS (smoke test build)"
#endif
    );
#ifdef __QNX__
    printf("ClockCycles freq: %llu Hz\n",
           (unsigned long long)SYSPAGE_ENTRY(qtime)->cycles_per_sec);
#endif
    printf("Sampling every 10 ms, %d samples, SCHED_FIFO sampler thread\n\n", SAMPLES);

    pthread_t th_sample, th_log;
    pthread_attr_t attr;
    struct sched_param sp;

    pthread_attr_init(&attr);
    pthread_attr_setschedpolicy(&attr, SCHED_FIFO);
    sp.sched_priority = 20;                    /* sampler preempts logger */
    pthread_attr_setschedparam(&attr, &sp);
    pthread_attr_setinheritsched(&attr, PTHREAD_EXPLICIT_SCHED);
    if (pthread_create(&th_sample, &attr, sampler, NULL) != 0) {
        /* Unprivileged host fallback: still run, jitter will show it. */
        fprintf(stderr, "note: SCHED_FIFO denied, running default policy\n");
        pthread_create(&th_sample, NULL, sampler, NULL);
    }
    pthread_create(&th_log, NULL, logger, NULL);

    pthread_join(th_sample, NULL);
    pthread_join(th_log, NULL);

    printf("\n--- results over %d periods of 10 ms ---\n", SAMPLES);
    printf("max jitter      : %ld ns (%.3f ms)\n",
           g_max_jitter_ns, g_max_jitter_ns / 1e6);
    printf("avg jitter      : %.0f ns\n", g_jitter_sum_ns / SAMPLES);
    printf("missed deadlines: %ld\n", g_missed);
    return 0;
}
