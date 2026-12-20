static double scale = 0x1.8p1;
constexpr float half = 0.5;
int main(void) {
    float x = 2.5f;
    double y = x * scale + half;
    if (y != 8.0 || (int)-x != -2) return 1;
    int a = 12;
    a += x;
    if (a != 14 || ++x != 3.5f) return 2;
    if (sizeof(x) != 4 || sizeof(y) != 8 || sizeof(x + 2) != 4) return 3;
    double zero = -0.0;
    if (zero || zero != 0 || (bool)zero || !(-1.0)) return 4;
    double inf = -1 / zero;
    if (inf <= 1e300 || +inf != -1 / zero) return 5;
    double nan = zero / zero;
    if (nan == nan || nan <= nan || nan >= nan || nan > 0 || nan < 0) return 6;
    if (!nan || !(nan != nan) || !((bool)nan && 0.5)) return 7;
    unsigned long high = 0x8000000000000800UL;
    if ((unsigned long)(double)high != high) return 8;
    return (int)((x < y ? x : y) * 12.0);
}
