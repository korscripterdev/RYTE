/* Functions tst_emulator runs in the emulator and natively, then compares. Compiled into
   tests/emulator_fixtures.h by scripts/emulator_fixtures.py (x86-64 and ARM64, -O0 and -O2). */
#ifdef __cplusplus
extern "C" {
#endif

unsigned long long fib(unsigned n)
{
	unsigned long long a = 0, b = 1;
	while (n--) {
		unsigned long long t = a + b;
		a = b;
		b = t;
	}
	return a;
}

long fact(long n)
{
	return n <= 1 ? 1 : n * fact(n - 1);
}

int collatz(long n)
{
	int steps = 0;
	while (n != 1) {
		n = (n & 1) ? 3 * n + 1 : n / 2;
		steps++;
	}
	return steps;
}

unsigned hash(const char *s)
{
	unsigned h = 5381;
	while (*s) {
		h = (h * 33) ^ (unsigned char)*s++;
	}
	return h;
}

int sortsum(int n)
{
	int a[16];
	for (int i = 0; i < n; i++) {
		a[i] = (i * 7919) % 101 - 50;
	}
	for (int i = 0; i < n; i++) {
		for (int j = 0; j + 1 < n - i; j++) {
			if (a[j] > a[j + 1]) {
				int t = a[j];
				a[j] = a[j + 1];
				a[j + 1] = t;
			}
		}
	}
	return a[0] * 1000 + a[n - 1] + a[n / 2] * 7;
}

long divmix(long a, long b)
{
	return a / b + a % b * 3 - (long)((unsigned long)a / (unsigned long)(b | 1)) + (a >> 3) + (long)((unsigned long)a >> 60);
}

int bits(unsigned long x, short y, signed char z)
{
	int c = 0;
	while (x) {
		c += x & 1;
		x >>= 1;
	}
	return c * 100 + y * 3 + z + (y < z ? 7 : -7) + (int)((unsigned)y > 40000u);
}

#ifdef __cplusplus
}
#endif
