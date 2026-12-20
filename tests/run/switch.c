int main(void) {
    int x = 1;
    for (int i = 0; i < 8; i++) {
        switch (i) {
        case 0: continue;
        case 1: x += 1;
        case 2: x += 10; break;
        case 3: goto end;
        default: return 1;
        }
    }
    return 2;
end:
    int delta = 20;
    return x + delta;
}
