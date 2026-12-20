#define ADD(x,y) ((x) + (y))
#define ADD( x , y ) ((x)/**/+    (y))
#define VALUE 40
#define VALUE	40
#define OLD 12
#undef OLD
#define OLD 2
#line 42 "redefined.c"
int main(void) { return __LINE__ == ADD(VALUE, OLD) ? 42 : 1; }
