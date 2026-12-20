struct Tag;
struct [[maybe_unused]] Tag { int field; };
struct Tag *ptr;
int main(void) {
    struct Tag value = {42};
    typeof(value.field) copy = value.field;
    return copy;
}
