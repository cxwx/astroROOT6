// wcs_compat.h — WCSTools libwcs API 兼容层（AstroRoot 源码零改动的接口面）
//
// AstroRoot 5.0 的 astroImage/readRegion 直接调 WCSTools libwcs（wcsinit/pix2wcs/
// wcsininit...）。WCSTools 无 brew 库可用 → 实现落在 wcs_compat.cxx，背靠 brew
// wcslib 8.x（wcsccs 提供坐标系转换，wcs.h 内含标准转换极点常量表）。
// 语义以 WCSTools 3.9.7 源码为基准：
//   pix2wcs/wcs2pix 吃 1 基 FITS 像素；wcs2pix 的 *offscl: 0=投影内 1=投影外 2=图外
//   wcsininit = wcs2pix 的输入天球系；wcsoutinit = pix2wcs 的输出天球系
//   getwcsin→wcsininit 设的串；getradecsys→头文件原生系
//   "IMSYS"/"LINEAR"/"PHYSICAL" = 不做天球转换（原生线性）
// 限制：非标准投影 DSS/PLT/TNX 不支持（wcslib 无对应），wcsinit 对这类头返回
//   valid=0 的 WorldCoor（iswcs=false → AstroImage 走纯像素路径，行为同无 WCS）。
#ifndef ASTRO_WCS_COMPAT_H
#define ASTRO_WCS_COMPAT_H

#ifdef __cplusplus
extern "C" {
#endif

struct WorldCoor;

// 实现/链接名一律 astro 前缀——wcslib 8.x 自己也有同名 wcsinit/wcsfree（签名不同），
// 同一二进制里两套 _wcsfree 会发生两层命名空间自绑定（桥 TU 被绑到我们的实现→
// wcsprm 被当 WorldCoor 拆→BUS）。宏映射保证上游源码零改动。
struct WorldCoor * astro_wcscompat_init(const char * header);   // 解析 FITS 头（80 列块或 \n 行）
void               astro_wcscompat_free(struct WorldCoor * wcs);
#define wcsinit astro_wcscompat_init
#define wcsfree astro_wcscompat_free

int                iswcs(struct WorldCoor * wcs);  // 1=有效天球 WCS（LINEAR 头为 0）
void               pix2wcs(struct WorldCoor * wcs, double xpix, double ypix,
                           double * xpos, double * ypos);
int                wcs2pix(struct WorldCoor * wcs, double xpos, double ypos,
                           double * xpix, double * ypix, int * offscl);
void               wcsininit(struct WorldCoor * wcs, const char * system);
void               wcsoutinit(struct WorldCoor * wcs, const char * system);
char *             getwcsin(struct WorldCoor * wcs);   // wcstools 语义：返回内部串，非 const
char *             getradecsys(struct WorldCoor * wcs);
double             wcsdist(double x1, double y1, double x2, double y2);
                   // 球面大圆距离（度），wcstools 同名函数等价

#ifdef __cplusplus
}
#endif
#endif
