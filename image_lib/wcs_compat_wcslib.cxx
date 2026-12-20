// wcs_compat_wcslib.cxx — wcslib 符号私有桥
// wcs_compat.cxx 里 wcsinit/wcsfree 是 wcstools 语义的导出符号，不能再绑 wcslib
// 的同名函数；本 TU 不定义这两个名字，可直接干净地 include wcslib 头并包装。
extern "C" {
#include <wcs.h>
#include <wcshdr.h>
}

extern "C" int astro_wcslib_free(struct wcsprm * wcs)
{
   return wcsfree(wcs);
}
