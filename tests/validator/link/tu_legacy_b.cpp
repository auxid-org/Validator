auto get(int i) -> const int & { const int *p = new int[1]; return *(p + 1000000 * i); }
