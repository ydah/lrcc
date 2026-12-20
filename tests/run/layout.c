#include <stddef.h>
struct Data;
typedef struct Data Data;
typedef int (*Read)(const Data *);
struct Data { int count; Read read; max_align_t items[]; };
struct Bytes { short length; char text[]; };
static_assert(sizeof(long double) == 16 && alignof(long double) == 16);
static_assert(sizeof(max_align_t) == 32 && alignof(max_align_t) == 16);
static_assert(offsetof(Data, items) == 16 && sizeof(Data) == 16);
static_assert(sizeof(struct Bytes) == 2 && alignof(struct Bytes) == 2);
static_assert(sizeof(Read) == 8);
int use(Read read);
int use(int read(const Data *));
int main(void) {
    struct Bytes *b = nullptr;
    max_align_t storage;
    if ((unsigned long)&storage % 16) return 1;
    return sizeof(b->length) + sizeof(Data) + sizeof(Read) + alignof(Data);
}
