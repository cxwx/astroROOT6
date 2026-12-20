// smoke_image — M4 image_lib 验收（ctest；退出码 0=全过）
//  1 携带 libwcs 直接调用：wcsinit/iswcs/pix2wcs(CRPIX→CRVAL 精确)/wcs2pix 往返/offscale
//  2 坐标系转换：wcsoutinit(GALACTIC) 边界 + in/out 双 GALACTIC 往返回像素 + getwcsin
//  3 AstroImage(fitsfile*)：batch TCanvas 下 GetObjectInfo 前缀 J2000
//  4 无 WCS FITS：iswcs=0 → GetObjectInfo 无坐标前缀
//  5 字典：TClass::GetClass 找得到 AstroImage/AstroRegion
// 像素基约定：wcstools pix2wcs 吃 1 基 FITS 像素（worldpos 按 CRPIX 1 基相减，
// pix2foc 无畸变时直通）——上游 GetObjectInfo 传 0 基属上游原有半像素偏差，保真不修
#include <fitsio.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <TCanvas.h>
#include <TSystem.h>
#include <TROOT.h>
#include <TClass.h>
#include "astroImage.h"
#include "wcs_compat.h"

static int g_fail = 0;
static int g_n    = 0;
#define CHECK(cond, name) do { g_n++; if (cond) printf("PASS %-40s\n", name); \
                               else { g_fail++; printf("FAIL %-40s\n", name);} } while (0)

static const char * WCSHDR =
   "SIMPLE  = T\nBITPIX  = -64\nNAXIS   = 2\nNAXIS1  = 100\nNAXIS2  = 100\n"
   "CTYPE1  = 'RA---TAN'\nCTYPE2  = 'DEC--TAN'\nCRPIX1  = 50.5\nCRPIX2  = 50.5\n"
   "CRVAL1  = 202.5\nCRVAL2  = 47.2\nCDELT1  = -0.001\nCDELT2  = 0.001\n"
   "EQUINOX = 2000\nEND\n";

// 造 100x100 DOUBLE FITS；withWcs=1 写 TAN WCS 键；返回 status
static int make_fits(const char * fname, int withWcs, fitsfile ** out)
{
   int    status = 0;
   long   naxes[2] = {100, 100};
   long   start[2] = {1, 1};
   double pix[100 * 100];

   fits_create_file(out, fname, &status);
   fits_create_img(*out, DOUBLE_IMG, 2, naxes, &status);
   if (withWcs)
      {
      fits_write_key_str(*out, "CTYPE1", "RA---TAN", NULL, &status);
      fits_write_key_str(*out, "CTYPE2", "DEC--TAN", NULL, &status);
      fits_write_key_dbl(*out, "CRPIX1", 50.5, 10, NULL, &status);
      fits_write_key_dbl(*out, "CRPIX2", 50.5, 10, NULL, &status);
      fits_write_key_dbl(*out, "CRVAL1", 202.5, 10, NULL, &status);
      fits_write_key_dbl(*out, "CRVAL2", 47.2, 10, NULL, &status);
      fits_write_key_dbl(*out, "CDELT1", -0.001, 10, NULL, &status);
      fits_write_key_dbl(*out, "CDELT2", 0.001, 10, NULL, &status);
      fits_write_key_dbl(*out, "EQUINOX", 2000.0, 6, NULL, &status);
      }
   for (int i = 0; i < 100 * 100; i++)   // 梯度图案，任何像素非零可辨
      pix[i] = (i % 100) * 0.1 + (i / 100) * 1.0;
   fits_write_pix(*out, TDOUBLE, start, 100 * 100, pix, &status);
   return status;
}

int main()
{
   // —— 1 携带 libwcs 数学 ——
   struct WorldCoor * wcs = wcsinit(WCSHDR);
   CHECK(wcs != NULL, "libwcs wcsinit");
   CHECK(wcs && iswcs(wcs), "iswcs true for TAN header");

   double ra = 0, dec = 0;
   pix2wcs(wcs, 50.5, 50.5, &ra, &dec);
   CHECK(fabs(ra - 202.5) < 1e-7 && fabs(dec - 47.2) < 1e-7, "pix2wcs CRPIX→CRVAL");

   double xp = -9, yp = -9;
   int    offscl = -1;
   wcs2pix(wcs, 202.5, 47.2, &xp, &yp, &offscl);
   CHECK(offscl == 0 && fabs(xp - 50.5) < 1e-7 && fabs(yp - 50.5) < 1e-7,
         "wcs2pix roundtrip offscl=0");

   pix2wcs(wcs, -30.0, -30.0, &ra, &dec);
   CHECK(ra == 0.0 && dec == 0.0, "pix2wcs offscale → 0/0 (wcstools 语义)");

   // —— 2 坐标系转换 ——
   wcsoutinit(wcs, "GALACTIC");
   double l = 0, b = 0;
   pix2wcs(wcs, 50.5, 50.5, &l, &b);
   CHECK(l >= 0 && l < 360 && b >= -90 && b <= 90, "pix2wcs GALACTIC bounds");
   wcsininit(wcs, "GALACTIC");
   CHECK(strcmp(getwcsin(wcs), "GALACTIC") == 0, "getwcsin reflects wcsininit");
   wcs2pix(wcs, l, b, &xp, &yp, &offscl);
   CHECK(offscl == 0 && fabs(xp - 50.5) < 1e-7 && fabs(yp - 50.5) < 1e-7,
         "GAL in/out 双侧转换往返");
   CHECK(strcmp(getradecsys(wcs), "J2000") == 0, "getradecsys native system");
   wcsfree(wcs);

   // —— 3/4 FITS + AstroImage ——
   // ROOT6 TASImage::GetObjectInfo 内部用 gPad 做像素映射 → batch TCanvas 提供坐标
   gROOT->SetBatch(kTRUE);
   TCanvas c("smoke_c", "smoke_c", 800, 600);
   // TASImage::GetObjectInfo 的事件坐标是上原点向下（GUI 惯例）：基点用 pad 顶边
   Int_t   px = c.XtoAbsPixel(0) + 40;
   Int_t   py = c.YtoAbsPixel(1) + 40;

   gSystem->mkdir("tmp/smoke_image", kTRUE);
   fitsfile * f = NULL;
   int st = make_fits("!tmp/smoke_image/wcs_smoke.fits", 1, &f);
   CHECK(st == 0, "cfitsio build WCS image");
   if (st == 0)
      {
      AstroImage img(f);
      CHECK(img.IsValid(), "AstroImage(fitsfile) loads");
      char * info = img.GetObjectInfo(px, py);
      printf("  info: %s\n", info);
      CHECK(info && strncmp(info, "J2000", 5) == 0, "GetObjectInfo J2000 prefix");
      CHECK(info && strstr(info, "x:") != NULL, "GetObjectInfo pixel part");
      fits_close_file(f, &st);
      }

   fitsfile * f2 = NULL;
   st = make_fits("!tmp/smoke_image/nowcs_smoke.fits", 0, &f2);
   if (st == 0)
      {
      AstroImage img2(f2);
      CHECK(img2.IsValid(), "AstroImage no-WCS loads");
      char * info2 = img2.GetObjectInfo(px, py);
      CHECK(info2 && strstr(info2, "J2000") == NULL, "no-WCS → no coord prefix");
      fits_close_file(f2, &st);
      }

   // —— 5 字典 ——
   CHECK(TClass::GetClass("AstroImage") != nullptr, "dict AstroImage");
   CHECK(TClass::GetClass("AstroRegion") != nullptr, "dict AstroRegion");
   CHECK(TClass::GetClass("AstroPoint") != nullptr, "dict AstroPoint");

   printf("%d/%d passed, %d failed\n", g_n - g_fail, g_n, g_fail);
   return g_fail ? 1 : 0;
}
