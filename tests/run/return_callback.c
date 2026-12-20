static int twice(int x) { return 2*x; }
static int (*get(int enabled))(int) { return enabled ? twice : 0; }
int main(void) { return get(1)(21); }
