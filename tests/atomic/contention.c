#ifdef __lrcc__
#include <stdatomic.h>

static atomic_long count;
static _Atomic unsigned mask;
static _Atomic double sum;

void *update(void *arg) {
    unsigned bit = *(unsigned *)arg;
    for (int i = 0; i < 10000; ++i) {
        atomic_fetch_add_explicit(&count, 1, memory_order_relaxed);
        mask |= bit;
        sum += 0.5;
    }
    return 0;
}

int correct(void) {
    return count == 40000 && mask == 15 && sum == 20000;
}
#else
#include <pthread.h>

extern void *update(void *);
extern int correct(void);

int main(void) {
    pthread_t threads[4];
    unsigned bits[4] = {1, 2, 4, 8};
    for (int i = 0; i < 4; ++i)
        if (pthread_create(&threads[i], 0, update, &bits[i])) return 1;
    for (int i = 0; i < 4; ++i)
        if (pthread_join(threads[i], 0)) return 2;
    return !correct();
}
#endif
