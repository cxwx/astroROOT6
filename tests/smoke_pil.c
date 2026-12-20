/* M1 冒烟测试：程序只负责读参数并打印，断言由脚本做（CMake 注释/README）。
   三个用例：① 纯默认 ② 命令行覆盖 ③ SPR 5023 的 scale=0. */
#include <stdio.h>
#include "pil.h"

int main(int argc, char *argv[])
{
    char   infile[512] = "", outfile[512] = "";   /* 显式清零：老代码 EOF 时读栈 */
    int    clobber = -1, iters = -1, prompted = -1;
    double scale   = -1.0;
    int    st      = 0;

    if (PILInit(argc, argv)) { fprintf(stderr, "PILInit failed\n"); return 2; }

    int s;
    /* .par 类型字母 ↔ Get 函数必须配对：f→GetFname, b→GetBool, i→GetInt,
       r→GetReal, s→GetString；配错返回 PIL_BAD_ARG(-3001) */
    if ((s = PILGetFname("infile",  infile)))                           printf("  infile  -> %d\n", s), st |= s;
    if ((s = PILGetFname("outfile", outfile)))                          printf("  outfile -> %d\n", s), st |= s;
    if ((s = PILGetBool("clobber", &clobber)))                          printf("  clobber -> %d\n", s), st |= s;
    if ((s = PILGetInt("iters",    &iters)))                            printf("  iters   -> %d\n", s), st |= s;
    if ((s = PILGetReal("scale",   &scale)))                            printf("  scale   -> %d\n", s), st |= s;
    if ((s = PILGetInt("prompted", &prompted)))                         printf("  prompted-> %d\n", s), st |= s;

    if (st) { fprintf(stderr, "PILGet* nonzero status=%d\n", st); PILClose(st); return 3; }

    printf("infile=%s outfile=%s clobber=%d iters=%d scale=%g prompted=%d\n",
           infile, outfile, clobber, iters, scale, prompted);

    PILClose(st);
    return 0;
}
