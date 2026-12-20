// ///////////////////////////////////////////////////////////////////
//
//  File:      astro_image.cxx
//
//  Version:   1.0
//
//  Author:    Reiner Rohlfs
//
//  History:
//
// ///////////////////////////////////////////////////////////////////
#include <TROOT.h>
#include <TFile.h>
#include <TApplication.h>
#include <TCanvas.h>
#include <TEnv.h>

#include "pil.h"
#include "param_api.h"

#include "astroImage.h"


VoidFuncPtr_t initFuncs[] = {0};
TROOT root ("ISDC", "osm_hk_display", initFuncs);

//_____________________________________________________________________________
int GetParams(int argc, char ** argv, TApplication * app,
              char * fileName, UInt_t * extension, char * imageName)
//  reads all program parameters either from the command line , form a GUI 
//  or from the parameter file. PIL is used.
{

   int status = ISDC_OK;

   
   for (int par = 1; par < argc; par++)
      if (strcmp("--g",   argv[par]) == 0 ||
          strcmp("--gui", argv[par]) == 0    )
         {
         // use the GUI to ask for the parameters
         // ROOT6: CLI 路径 app=nullptr（见 main，TApplication 提前构造会吃掉 CLI 参数），
         // GUI 需要 TApplication 就在此自建
         TApplication guiApp("imageDisplay", &argc, argv);
         ParamGui gui(argc, argv, &guiApp);
         if (gui.Quit())        exit(0);
         if (gui.Error() != ISDC_OK)   return gui.Error();
      
         strcpy(fileName,       gui.GetString("filename"));
         strcpy(imageName,      gui.GetString("imagename"));
         *extension =  gui.GetInt("extension");

         return gui.Error();
         }

   do
      {
      status = PILInit(argc, argv);
      if (status != ISDC_OK) break;

      status = PILGetFname("filename", fileName);
      if (status != ISDC_OK) break;

      int readExtension;
      status = PILGetInt("extension", &readExtension);
      if (status != ISDC_OK) break;
      *extension = readExtension;

      status = PILGetString("imagename", imageName);
      if (status != ISDC_OK) break;

      } while (0);

   PILClose(ISDC_OK);

   return status;
}

//_____________________________________________________________________________
int main(int argc, char ** argv)
{
   char     fileName[512];
   UInt_t   extension;
   char     imageName[40];

   // ROOT6: 默认 web canvas（浏览器画布）不支持 TASImage 的 NDC 装饰线，实测刷 9 条
   // "Error in <DrawLineNDC>: Not supported correctly"。指回传统 canvas——只改本进程
   // gEnv，不写用户的 .rootrc（用户 2026-12-20 要求配在程序里）。须在第一个 TCanvas
   // 之前设置（TCanvas 构造时才读 Canvas.Name）。
   gEnv->SetValue("Canvas.Name", "TRootCanvas");

	// ROOT6: TApplication 构造时会把 CLI 上的 filename=xxx 当作要打开的文件吃掉，
	// 原先先构造后取参 → PIL 永远提示 filename（实测踩过）。改为取参之后构造：
	// TApplication theApp("imageDisplay", &argc, argv);

   // get the program parameters
   if (int status = GetParams(argc, argv, nullptr, fileName, &extension, imageName))
      {
      printf("Error during reading parameters: %d\n", status);
      return 0;
      }

   TApplication theApp("imageDisplay", &argc, argv);

   // open a window
   TCanvas * win = new TCanvas("name", "title", 20, 20, 800, 750);
   win->ToggleEventStatus();
   win->Draw();

   // read the image from a file
   AstroImage * img;
   img = new AstroImage(fileName, imageName, extension);

   // draw the image and set the title of the window to the image name
   img->Draw();
   win->SetTitle(img->GetName());

   // ROOT6: 进事件循环前强制重绘——Cocoa TRootCanvas 不主动 Expose，首次显示可能
   // 是空白窗口（canvas 内容在、窗口白板，点一下才出图；2026-12-20 实测）
   win->Update();

   TFError::PrintErrors();

   theApp.Run();
}
