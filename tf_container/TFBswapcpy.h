/* TFBswapcpy.h — ROOT6lite 移植自建（PORT_EVAL §1.2-③）
 * 原因：5.0 include 的 Bswapcpy.h（ROOT5 安装，x86 汇编实现）在 ROOT6/macOS 已不存在。
 * 接口与语义照旧：bswapcpy32(dst, src, n) 拷贝并字节交换 n 个 32/16 位元素（n=元素个数，
 * 不是字节数；n==0 行为未定义——沿袭原版）。
 * 用途：ASRO 文件是大端格式，小端机读入时经此交换。 */
#ifndef ROOT_TFBswapcpy_H
#define ROOT_TFBswapcpy_H

#include <stdint.h>

inline void bswapcpy32(void * dst, const void * src, unsigned int n)
{
   uint32_t * d = (uint32_t *) dst;
   const uint32_t * s = (const uint32_t *) src;
   for (unsigned int i = 0; i < n; i++)
      d[i] = __builtin_bswap32(s[i]);
}

inline void bswapcpy16(void * dst, const void * src, unsigned int n)
{
   uint16_t * d = (uint16_t *) dst;
   const uint16_t * s = (const uint16_t *) src;
   for (unsigned int i = 0; i < n; i++)
      d[i] = __builtin_bswap16(s[i]);
}

#endif
