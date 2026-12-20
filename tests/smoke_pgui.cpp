// M3 冒烟：param_gui_lib 弹参数 GUI 窗口。
// 自动模式（无参数）：TTimer 1.5s 后打断事件循环 → 验证
//   ① 构造成功（Error()==0：PILInit + .par 解析 + 建窗） ② 循环能安全退出 ③
//   未按 Run 按钮 → Quit()==true、Get* 返回 m_error=-2 的文档化行为。
// manual 模式（任意参数）：不设定时器，窗口停留——人工点 Run 按钮 →
//   打印取回的参数值（DoD 的"屏幕确认"用这个）。
// 运行：cd tmp/build && ./smoke_pgui [manual]     （pil 在 cwd 找 smoke_pgui.par）
#include <TApplication.h>
#include <TTimer.h>
#include <TSystem.h>
#include <cstdio>
#include <cstring>
#include "param_api.h"

// 单发定时器：打断 TApplication::Run(kTRUE)（Terminate → fReturnFromRun → ExitLoop）。
// 坑（实测）：覆写 Notify() 绕过了 TTimer::Notify() 里的单发关闭逻辑，若不显式
// TurnOff()，定时器零超时反复触发 → DispatchOneEvent 永不返回 → fDone 永不被
// 检查 → ExitLoop 永不生效（曾 5 秒触发 28 万次）。
class QuitTimer : public TTimer
{
public:
   QuitTimer(Long_t ms) : TTimer(ms, kTRUE) {}
   Bool_t Notify() override
      {
      TurnOff();
      gApplication->Terminate(0);
      return kTRUE;
      }
};

int main(int argc, char ** argv)
{
   bool manual = (argc > 1);
   TApplication app("smoke_pgui", &argc, argv);
   QuitTimer timer(1500);
   if (!manual) timer.Start(kTRUE);

   ParamGui gui(argc, argv, &app);

   int fail = 0;
   #define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s\n", msg); fail++; } \
                                 else printf("ok: %s\n", msg); } while (0)

   CHECK(gui.Error() == 0, "gui: PILInit + .par 解析 + 建窗");

   if (manual)
      {
      printf("%s: Quit()=%d\n", gui.Quit() ? "ok" : "FAIL", (int)gui.Quit());
      if (gui.Quit()) fail++;
      else
         printf("  iters=%d scale=%g clobber=%d name=%s infile=%s prompted=%d\n",
                gui.GetInt("iters"), gui.GetReal("scale"), gui.GetBool("clobber"),
                gui.GetString("name"), gui.GetString("infile"), gui.GetInt("prompted"));
      }
   else
      {
      CHECK(gui.Quit() == true, "auto: 未按 Run → Quit()==true");
      gui.GetString("iters");                     // m_result 为空
      CHECK(gui.Error() == -2, "auto: Get* 未按 Run 时 m_error==-2（文档化行为）");
      }

   if (fail == 0) printf("ALL PASS\n");
   else printf("%d FAILURES\n", fail);
   return fail;
}
