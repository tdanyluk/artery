// Functions that the newest glibc has in a new version only. With our own the programs also start on older systems.
float sqrtf(float x) { return __builtin_sqrtf(x); }
