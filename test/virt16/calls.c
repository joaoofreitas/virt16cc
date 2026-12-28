struct pair { int x; long y; };

static struct pair adjust(struct pair p, int a, int b, long c, int d, int e) {
    p.x += a - b;
    p.y += c + d - e;
    return p;
}

static int factorial(int n) {
    return n < 2 ? 1 : n * factorial(n - 1);
}

static int negate(int n) { return -n; }
static int (*operations[])(int) = {factorial, negate};

int main(void) {
    struct pair p = {10, 65535L};
    struct pair q = adjust(p, 5, 2, 70000L, 6, 1);
    if (q.x != 13 || q.y != 135540L || p.x != 10 || p.y != 65535L)
        return __LINE__;
    if (operations[1](operations[0](6)) != -720)
        return __LINE__;
    return 0;
}
