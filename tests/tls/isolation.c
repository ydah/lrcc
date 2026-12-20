#ifdef __lrcc__
thread_local int value = 17;
static _Thread_local int zero[4];

int *update(void) {
    extern thread_local int other;
    extern thread_local int other;
    static thread_local int count = 1;
    value += other++ + zero[2]++ + count++;
    return &value;
}
#else
#include <pthread.h>

extern _Thread_local int value;
_Thread_local int other = 3;
extern int *update(void);

static void *check(void *arg) {
    if (value != 17 || update() != &value || value != 21) return arg;
    if (*update() != 28 || other != 5) return arg;
    return 0;
}

int main(void) {
    pthread_t t[4];
    for (int i = 0; i < 4; i++)
        if (pthread_create(&t[i], 0, check, t)) return 1;
    for (int i = 0; i < 4; i++) {
        void *result;
        if (pthread_join(t[i], &result) || result) return 2;
    }
    return check(t) != 0;
}
#endif
