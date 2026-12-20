// wcs_compat.cxx — WCSTools libwcs API 兼容层，实现背靠 brew wcslib 8.x
// 见 wcs_compat.h 头部说明。转换极点常量取自 wcslib wcs.h 官方文档表
// （NED 提供；FK4≡B1950、FK5≡J2000 风味，ICRS≈FK5 轴对齐，<30mas 量级）。
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <wcs.h>          // 角括号→wcslib 的（image_lib 目录无同名头，wcs_compat.h 是我们的）
#include <wcshdr.h>

// wcslib 符号私有桥（wcs_compat_wcslib.cxx 内实现——那 TU 不含本头，无宏重命名干扰，
// 直呼 wcslib 的 wcsfree/wcsinit）
extern "C" int astro_wcslib_free(struct wcsprm * wcs);

extern "C" {
#include "wcs_compat.h"
}

// —— 常量表：step(from, to) 的三个极点参数 + 目标系 FITS 名 ——
// 每步 wcsccs(w, lng2p1, lat2p1, lng1p2, clng, clat, radesys, equinox, "")
// 语义：lng2p1/lat2p1 = 目标系极点在当前系的经纬度；lng1p2 = 当前系极点在目标系的经度
enum SysId { SYS_ICRS, SYS_J2000, SYS_B1950, SYS_GAL, SYS_ECL, SYS_NATIVE };

struct Step { SysId to; double lng2p1, lat2p1, lng1p2;
              const char * clng, * clat, * radesys; double equinox; };

// 表按"当前系@风味"取行（J2000 行含 ICRS 当前态；B1950 行 = FK4）
static const Step GAL_FROM_J2000 = { SYS_GAL, 192.8595, 27.1283, 122.9319, "GLON", "GLAT", "", 0.0 };
static const Step GAL_FROM_B1950 = { SYS_GAL, 192.25,   27.4,    123.0,    "GLON", "GLAT", "", 0.0 };
static const Step ECL_FROM_J2000 = { SYS_ECL, 270.0,   66.5607,  90.0,     "ELON", "ELAT", "", 0.0 };
static const Step ECL_FROM_B1950 = { SYS_ECL, 270.0,   66.5542,  90.0,     "ELON", "ELAT", "", 0.0 };
static const Step EQJ_FROM_GAL   = { SYS_J2000, 122.9319, 27.1283, 192.8595, "RA", "DEC", "FK5", 2000.0 };
static const Step EQB_FROM_GAL   = { SYS_B1950, 123.0,   27.4,    192.25,    "RA", "DEC", "FK4", 1950.0 };
static const Step EQJ_FROM_ECL   = { SYS_J2000, 90.0,    66.5607, 270.0,     "RA", "DEC", "FK5", 2000.0 };
static const Step EQB_FROM_ECL   = { SYS_B1950, 90.0,    66.5542, 270.0,     "RA", "DEC", "FK4", 1950.0 };
static const Step EQB_FROM_EQJ   = { SYS_B1950, 359.6774, 89.7217, 180.3162, "RA", "DEC", "FK4", 1950.0 };
static const Step EQJ_FROM_EQB   = { SYS_J2000, 180.3162, 89.7217, 359.6774, "RA", "DEC", "FK5", 2000.0 };
static const Step ICRS_FROM_EQJ  = { SYS_ICRS, 0.0, 90.0, 0.0, "RA", "DEC", "ICRS", 2000.0 }; // 轴对齐
static const Step EQJ_FROM_ICRS  = { SYS_J2000, 0.0, 90.0, 0.0, "RA", "DEC", "FK5", 2000.0 }; // 同上反向

struct WorldCoor {
   struct wcsprm * native;     // 头文件原生系（永远有效 if valid）
   struct wcsprm * in;         // wcs2pix 输入系（wcsininit 重建）
   struct wcsprm * out;        // pix2wcs 输出系（wcsoutinit 重建）
   char   sysin[24];
   char   sysout[24];
   char   nativeStr[24];       // "J2000"/"B1950"/"ICRS"/"GALACTIC"/"ECLIPTIC"/"LINEAR"
   SysId  nativeId;
   double nativeEquinox;       // 原生赤道系历元（1950/2000），非赤道=2000 兜底
   int    naxis1, naxis2;
   int    valid;               // wcspih 解析成功
   int    celestial;           // CTYPE 是 RA/GLON/ELON 类
};

static int wcs_ok(const struct WorldCoor * w) { return w && w->valid; }

// —— 头串归一化：\n 行补齐为 80 列 FITS 块（纯 80 块的串原样用）——
static char * normalize_header(const char * in, int * nkeyrec)
{
   size_t len = strlen(in);
   if (!strchr(in, '\n') && len % 80 == 0)
      { *nkeyrec = (int)(len / 80); return strdup(in); }

   // 逐行收集（行末 \r 剥掉），每行一段 80 列
   // cap 上界：每条记录在输入里至少占 1 字符 → 记录数 ≤ len+1（此前 len/72 严重
   // 低估，堆溢出引发过数值漂移/bus error，2026-12-20）
   size_t cap = (len + 1) * 80 + 80;
   char * out = (char *)calloc(cap, 1);
   int    n   = 0;
   const char * p = in;
   while (p && *p)
      {
      const char * e = strchr(p, '\n');
      size_t l = e ? (size_t)(e - p) : strlen(p);
      if (l && p[l - 1] == '\r') l--;
      if (l > 0)
         {
         if (l > 80) l = 80;
         memcpy(out + n * 80, p, l);
         memset(out + n * 80 + l, ' ', 80 - l);
         n++;
         }
      p = e ? e + 1 : NULL;
      if (l > 0 && strncmp(out + (n - 1) * 80, "END", 3) == 0) break;  // END 截断
      }
   *nkeyrec = n;
   return out;
}

// —— 从头串抠 NAXISn（wcslib 不存图像尺寸，offscl=2 要用）——
static int header_naxis(const char * hdr80, int nkeyrec, int dim, int * out)
{
   char key[8];
   snprintf(key, sizeof key, "NAXIS%d", dim);
   for (int i = 0; i < nkeyrec; i++)
      {
      const char * rec = hdr80 + (size_t)i * 80;
      if (strncmp(rec, key, strlen(key)) == 0 && rec[strlen(key)] == ' ')
         {
         const char * eq = strchr(rec, '=');
         if (eq) { *out = (int)atol(eq + 1); return 1; }
         }
      }
   return 0;
}

static SysId ctype_system(const struct wcsprm * w, double * equinox)
{
   const char * c = w->ctype[0];
   if (strncmp(c, "GLON", 4) == 0) { *equinox = 2000.0; return SYS_GAL; }
   if (strncmp(c, "ELON", 4) == 0) { *equinox = 2000.0; return SYS_ECL; }
   if (strncmp(c, "RA", 2) != 0 && strncmp(c, "DEC", 3) != 0)
      return SYS_NATIVE;              // 线性/未知 ctype（无 WCS 头不当天球系）
   // 赤道系：radesys 定风味（wcslib 已按 RA---/DEC-- 填好）
   const char * r = w->radesys;
   if (strcmp(r, "FK4") == 0)      { *equinox = (w->equinox == 2000.0) ? 2000.0 : 1950.0; return SYS_B1950; }
   if (strcmp(r, "ICRS") == 0)     { *equinox = 2000.0; return SYS_ICRS; }
   if (strcmp(r, "GALACTIC") == 0) { *equinox = 2000.0; return SYS_GAL; }
   if (strcmp(r, "ECLIPTIC") == 0) { *equinox = 2000.0; return SYS_ECL; }
   *equinox = 2000.0;              // 默认 FK5/J2000
   return SYS_J2000;
}

static const char * sys_name(SysId s)
{
   switch (s)
      {
      case SYS_ICRS: return "ICRS";
      case SYS_J2000: return "J2000";
      case SYS_B1950: return "B1950";
      case SYS_GAL:   return "GALACTIC";
      case SYS_ECL:   return "ECLIPTIC";
      default:        return "LINEAR";
      }
}

static SysId sys_id(const char * s)
{
   if (!s || !s[0]) return SYS_NATIVE;
   if (strcmp(s, "IMSYS") == 0 || strcmp(s, "PHYSICAL") == 0 ||
       strcmp(s, "LINEAR") == 0)                 return SYS_NATIVE;   // 必须在 'I' 分支前
   if (s[0] == 'I' || s[0] == 'i') return SYS_ICRS;
   if (strncmp(s, "FK5", 3) == 0 || strncmp(s, "fk5", 3) == 0) return SYS_J2000;
   if (s[0] == 'J' || s[0] == 'j') return SYS_J2000;
   if (strncmp(s, "FK4", 3) == 0 || strncmp(s, "fk4", 3) == 0) return SYS_B1950;
   if (s[0] == 'B' || s[0] == 'b') return SYS_B1950;
   if (s[0] == 'G' || s[0] == 'g') return SYS_GAL;
   if (s[0] == 'E' || s[0] == 'e') return SYS_ECL;
   return SYS_NATIVE;               // IMSYS/PHYSICAL/LINEAR → 原生系
}

// 把 src 克隆并转换到 target；返回 0=成功（*dst 可 wcsfree）
static int clone_convert(const struct wcsprm * src, SysId target, double targetEq,
                         struct wcsprm ** dst)
{
   struct wcsprm * w = (struct wcsprm *)calloc(1, sizeof(struct wcsprm));
   if (!w || wcscopy(1, src, w)) { free(w); return 1; }

   SysId cur = ctype_system(w, &w->equinox);
   double cureq = (cur == SYS_B1950) ? 1950.0 : w->equinox;
   if (cureq != 1950.0 && cureq != 2000.0) cureq = 2000.0;
   double dummy;
   (void)dummy;

   // 链式：赤道化（如需）→ 目标化（如需）。步长常数表只含规范对。
   for (;;)
      {
      if (cur == target) break;
      const Step * st = NULL;
      if (cur == SYS_GAL)      st = (target == SYS_ECL) ? &EQJ_FROM_GAL
                                 : (target == SYS_B1950 ? &EQB_FROM_GAL : &EQJ_FROM_GAL);
      else if (cur == SYS_ECL) st = (target == SYS_GAL) ? &EQJ_FROM_ECL
                                 : (target == SYS_B1950 ? &EQB_FROM_ECL : &EQJ_FROM_ECL);
      else if (cur == SYS_ICRS)
         {
         if (target == SYS_J2000)      st = &EQJ_FROM_ICRS;
         else if (target == SYS_B1950) st = &EQB_FROM_EQJ;
         else if (target == SYS_GAL)   st = &GAL_FROM_J2000;
         else if (target == SYS_ECL)   st = &ECL_FROM_J2000;
         }
      else if (cur == SYS_J2000)
         {
         if (target == SYS_B1950)      st = &EQB_FROM_EQJ;
         else if (target == SYS_ICRS)  st = &ICRS_FROM_EQJ;
         else                          st = (target == SYS_ECL) ? &ECL_FROM_J2000 : &GAL_FROM_J2000;
         }
      else if (cur == SYS_B1950)
         {
         if (target == SYS_J2000 || target == SYS_ICRS) st = &EQJ_FROM_EQB;
         else st = (target == SYS_ECL) ? &ECL_FROM_B1950 : &GAL_FROM_B1950;
         }
      if (!st) break;                        // 已到位/未知对
      int cc = wcsccs(w, st->lng2p1, st->lat2p1, st->lng1p2, st->clng, st->clat,
                      st->radesys, st->equinox, "");
      if (cc)
         {                                   // 失败带码上 stderr（上层 slot 留 NULL 走 IMSYS）
         fprintf(stderr, "wcs_compat: wcsccs failed=%d cur=%d target=%d\n",
                 cc, (int)cur, (int)target);
         astro_wcslib_free(w); free(w); return 1;
         }
      // 推进 cur（非赤道目标一步到位；赤道中转的（GAL/ECL→赤道）下一轮继续走向目标）
      SysId stepTo = st->to;
      if (stepTo == target) break;
      if (stepTo == cur) break;              // 防死循环
      cur = stepTo;
      }
   (void)targetEq;
   *dst = w;
   return 0;
}

// 重建 in/out 之一；which 0=in 1=out
static void rebuild_side(struct WorldCoor * w, int which, const char * system)
{
   struct wcsprm ** slot = which ? &w->out : &w->in;
   if (*slot) { astro_wcslib_free(*slot); free(*slot); *slot = NULL; }
   SysId id = sys_id(system);
   if (id == SYS_NATIVE)                    // IMSYS/PHYSICAL/LINEAR：原生克隆
      {
      struct wcsprm * n = (struct wcsprm *)calloc(1, sizeof(struct wcsprm));
      if (n && !wcscopy(1, w->native, n)) *slot = n;
      id = w->nativeId;                     // getwcsin 串随 wcstools 存原生名（如 J2000）
      }
   else
      clone_convert(w->native, id, 0.0, slot);
   strncpy(which ? w->sysout : w->sysin, sys_name(id), sizeof(w->sysin) - 1);
}

extern "C" struct WorldCoor * wcsinit(const char * header)
{
   if (!header || !header[0]) return NULL;
   struct WorldCoor * w = (struct WorldCoor *)calloc(1, sizeof(struct WorldCoor));
   if (!w) return NULL;

   int    nkeyrec = 0, nreject = 0, nwcs = 0;
   char * hdr = normalize_header(header, &nkeyrec);
   struct wcsprm * parsed = NULL;
   int st = wcspih(hdr, nkeyrec, 2 /*relax: 接受非标准*/, 0,
                   &nreject, &nwcs, &parsed);
   w->naxis1 = 0; header_naxis(hdr, nkeyrec, 1, &w->naxis1);
   w->naxis2 = 0; header_naxis(hdr, nkeyrec, 2, &w->naxis2);
   free(hdr);

   if (st != 0 || nwcs < 1)
      {                                   // 无 WCS / 解析败：wcstools 语义=LINEAR 非天球
      w->valid = 0; w->celestial = 0;
      strcpy(w->nativeStr, "LINEAR");
      strcpy(w->sysin, "IMSYS"); strcpy(w->sysout, "IMSYS");
      return w;
      }

   w->native = parsed;                    // wcspih 的 wcsprm 数组， wcsfree(native) 即可
   w->valid = 1;
   w->nativeId = ctype_system(w->native, &w->nativeEquinox);
   w->celestial = (w->nativeId != SYS_NATIVE);
   strncpy(w->nativeStr, sys_name(w->nativeId), sizeof(w->nativeStr) - 1);
   rebuild_side(w, 0, "IMSYS");
   rebuild_side(w, 1, "IMSYS");
   return w;
}

extern "C" void wcsfree(struct WorldCoor * w)
{
   if (!w) return;
   if (w->native) { astro_wcslib_free(w->native); free(w->native); }
   if (w->in)     { astro_wcslib_free(w->in);     free(w->in); }
   if (w->out)    { astro_wcslib_free(w->out);    free(w->out); }
   free(w);
}

extern "C" int iswcs(struct WorldCoor * w)
{
   return wcs_ok(w) && w->celestial;
}

extern "C" void pix2wcs(struct WorldCoor * w, double xpix, double ypix,
                        double * xpos, double * ypos)
{
   if (!wcs_ok(w) || !w->out || w->native->naxis != 2) return;   // 兼容层只做 2D 天球
   const int NA = 2;                       // wcslib nelem 必须 >= naxis
   // 图外（1 基边界，wcstools 同式）→ 0/0；wcstools pix2wcs 的 offscl=2 路径
   if (xpix < 0.5 || ypix < 0.5 ||
       (w->naxis1 > 0 && xpix > w->naxis1 + 0.5) ||
       (w->naxis2 > 0 && ypix > w->naxis2 + 0.5))
      {
      *xpos = 0.0;
      *ypos = 0.0;
      return;
      }
   double pix[2] = { xpix, ypix };   // wcslib pixcrd 是 1 基（Paper II，CRPIX 同域）
   double img[2], phi[1], theta[1], world[2];
   int    stat[1] = {0};
   if (wcsp2s(w->out, 1, NA, pix, img, phi, theta, world, stat) || stat[0])
      {                                    // 投影外：wcstools 语义置 0
      *xpos = 0.0;
      *ypos = 0.0;
      return;
      }
   *xpos = world[0];
   *ypos = world[1];
}

extern "C" int wcs2pix(struct WorldCoor * w, double xpos, double ypos,
                       double * xpix, double * ypix, int * offscl)
{
   if (!wcs_ok(w) || !w->in || w->native->naxis != 2) { if (offscl) *offscl = 1; return 1; }
   const int NA = 2;
   double world[2] = { xpos, ypos };
   double phi[1], theta[1], img[2], pix[2];
   int    stat[1] = {0};
   int    rc = wcss2p(w->in, 1, NA, world, phi, theta, img, pix, stat);
   int    off = (rc != 0 || stat[0]) ? 1 : 0;
   if (!off)
      {                                    // 投影内但落到图外（1 基边界，wcstools 同式）
      double x = pix[0], y = pix[1];   // wcslib 返回同域 1 基像素，无需换算
      if (x < 0.5 || y < 0.5 ||
          (w->naxis1 > 0 && x > w->naxis1 + 0.5) ||
          (w->naxis2 > 0 && y > w->naxis2 + 0.5)) off = 2;
      *xpix = x;
      *ypix = y;
      }
   if (offscl) *offscl = off;
   return off;
}

extern "C" void wcsininit(struct WorldCoor * w, const char * system)
{
   if (wcs_ok(w)) rebuild_side(w, 0, system);
}

extern "C" void wcsoutinit(struct WorldCoor * w, const char * system)
{
   if (wcs_ok(w)) rebuild_side(w, 1, system);
}

extern "C" char * getwcsin(struct WorldCoor * w)
{
   return w ? w->sysin : const_cast<char *>("");
}

extern "C" char * getradecsys(struct WorldCoor * w)
{
   return w ? w->nativeStr : const_cast<char *>("");
}

extern "C" double wcsdist(double x1, double y1, double x2, double y2)
{
   // 大圆距离（度）；wcstools 同名等价（haversine）
   const double d2r = M_PI / 180.0;
   double dlat = (y2 - y1) * d2r / 2.0;
   double dlon = (x2 - x1) * d2r / 2.0;
   double a = sin(dlat) * sin(dlat) + cos(y1 * d2r) * cos(y2 * d2r) * sin(dlon) * sin(dlon);
   if (a > 1.0) a = 1.0;
   return 2.0 * asin(sqrt(a)) / d2r;
}
