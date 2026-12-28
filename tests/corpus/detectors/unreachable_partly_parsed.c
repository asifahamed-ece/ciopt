// EXPECT O(1)
// EXPECT_DEAD 0
// An #if inside a condition cannot be parsed. The return then seems to stand
// alone, with code after it.
int f(int a, int b)
{
    if (a > 1
#if defined(X) && defined(Y)
        || b > 2
#endif /* defined(X) && defined(Y) */
#if defined(Z)
        || b > 3
#endif
       )
    {
        return 1;
    }
    if (b) a++;
#if defined(X)
    if (a) { b = 2; }
#endif
    else {
        goto out;
    }
    return a;
out:
    return b;
}
