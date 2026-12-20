// M2 冒烟：建表 → .root/.fits/.asro 三后端写出 → 逐格读回比对。
// 同时覆盖 PORT_EVAL §1.6 三个开放问题：FITS 0 字节、迭代器多周期、ASRO LZMA 端到端。
// 运行：./bin/smoke_tf <输出目录>   （退出码 = 失败用例数）
#include "TFTable.h"
#include "TFColumn.h"
#include "TFIOElement.h"
#include "TSystem.h"
#include <cstdio>

static int gFail = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s\n", msg); gFail++; } \
                              else printf("ok: %s\n", msg); } while (0)

static void FillTable(TFTable & t)
{
   TFStringCol  * name = new TFStringCol("name", 5);
   TFIntCol     * id   = new TFIntCol("id", 5);
   TFDoubleCol  * val  = new TFDoubleCol("value", 5);
   for (UInt_t r = 0; r < 5; r++)
      {
      (*name)[r] = TString::Format("row%d", r);
      (*id)[r]   = (Int_t)(100 + r);
      (*val)[r]  = 0.5 * r;
      }
   t.AddColumn(name);
   t.AddColumn(id);
   t.AddColumn(val);
}

static void Compare(TFTable & t, const char * tag)
{
   CHECK(t.GetNumColumns() == 3, TString::Format("%s: 3 columns", tag).Data());
   CHECK(t.GetColumn("name").GetNumRows() == 5, TString::Format("%s: 5 rows", tag).Data());
   TFStringCol & name = t.GetColumn("name");
   TFIntCol     & id  = t.GetColumn("id");
   TFDoubleCol  & val = t.GetColumn("value");
   int bad = 0;
   for (UInt_t r = 0; r < 5; r++)
      if (name[r] != TString::Format("row%d", r) ||
          id[r] != (Int_t)(100 + r) || val[r] != 0.5 * r)
         {
         if (bad < 5)
            printf("  %s row %u: name=%s id=%d val=%g\n",
                   tag, r, name[r].Data(), id[r], val[r]);
         bad++;
         }
   CHECK(bad == 0, TString::Format("%s: cell-by-cell match", tag).Data());
}

int main(int argc, char ** argv)
{
   /* pcm 注册必须经 TSystem::Load（dyld 直链不读 _rdict.pcm，读回即崩）；库名 astroROOT 防通用名撞车 */
   if (gSystem->Load("libastroROOT") < 0) { printf("FAIL: load libastroROOT\n"); return 99; }
   // 默认输出进 tmp/smoke_tf（缓存/测试产物统一 tmp/，源码树保持干净，.gitignore /tmp 全兜住）
   const char * dir = (argc > 1) ? argv[1] : "tmp/smoke_tf";
   gSystem->mkdir(dir, kTRUE);               // 自包含: 输出目录不存在则建
   TString rootF = TString::Format("%s/tf_smoke.root", dir);
   TString fitsF = TString::Format("%s/tf_smoke.fits", dir);
   TString asroF = TString::Format("%s/tf_smoke.asro", dir);

   /* —— 写出三后端（先删旧文件: SaveElement 对已存在文件会追加新 cycle, 影响下面 iter 计数）—— */
   gSystem->Unlink(rootF); gSystem->Unlink(fitsF); gSystem->Unlink(asroF);
   TFTable table("test_table", 5);
   FillTable(table);
   CHECK(table.SaveElement(rootF) == 0, "write .root");
   CHECK(table.SaveElement(fitsF) == 0, "write .fits");
   CHECK(table.SaveElement(asroF) == 0, "write .asro");

   Long_t szRoot = -1, szFits = -1, szAsro = -1;
   FileStat_t st;
   if (!gSystem->GetPathInfo(rootF, st)) szRoot = (Long_t)st.fSize;
   if (!gSystem->GetPathInfo(fitsF, st)) szFits = (Long_t)st.fSize;
   if (!gSystem->GetPathInfo(asroF, st)) szAsro = (Long_t)st.fSize;
   CHECK(szRoot > 0, TString::Format(".root nonzero (%ld B)", szRoot).Data());
   CHECK(szFits > 0, TString::Format(".fits nonzero (%ld B) ← 0字节问题", szFits).Data());
   CHECK(szAsro > 0, TString::Format(".asro nonzero (%ld B)", szAsro).Data());

   /* —— 读回比对 —— */
   TFIOElement * e;
   if ((e = TFRead(rootF, "test_table")) != NULL)
      { Compare(*(TFTable *)e, "root"); delete e; }
   else CHECK(kFALSE, "read .root");
   if ((e = TFRead(fitsF, "test_table")) != NULL)
      { Compare(*(TFTable *)e, "fits"); delete e; }
   else CHECK(kFALSE, "read .fits");
   if ((e = TFRead(asroF, "test_table")) != NULL)
      { Compare(*(TFTable *)e, "asro(LZMA)"); delete e; }
   else CHECK(kFALSE, "read .asro");

   /* —— 迭代器：同名两 cycle + 异名，应共 3 元素（§1.6 只出第一周期问题）—— */
   TFTable table2("test_table", 5);          // 同名 → cycle 2
   FillTable(table2);
   table2.SaveElement(rootF);
   TFTable other("test_other", 5);
   FillTable(other);
   other.SaveElement(rootF);

   { TFFileIter fl(rootF);
     CHECK(fl.IsFileConnected(), "iter connected");
     int n = 0; TString names;
     while (fl.Next()) { n++; names += fl->GetName(); names += " "; }
     printf("  iter got %d: %s\n", n, names.Data());
     CHECK(n == 3, "iter sees all 3 elements/cycles");
   }

   if (gFail == 0) printf("ALL PASS\n");
   else printf("%d FAILURES\n", gFail);
   return gFail;
}
