#include "pil.h"


struct Params
{
   char file[PIL_LINESIZE];
   int  header;
   char name[PIL_LINESIZE];
   int  cycle;
   char columns[PIL_LINESIZE];
   int  data;
};
