/***********************************************************************/
/*                                                                     */
/*                    GENEVA ASTRONOMICAL DATA CENTRE                  */
/*                                                                     */
/*                                                                     */
/*  File:      astroroot.cxx                                           */
/*  Version:   3.0                                                     */
/*  Component: astroroot                                               */
/*                                                                     */
/*  Authors:   Reiner Rohlfs (RR)                                      */
/*             GADC                                                    */
/*                                                                     */
/*  Purpose:   root interpreter with access to FITS files and all      */
/*             tf_containers of AstroRoot                              */
/*                                                                     */
/*  Revision History:                                                  */
/*                                                                     */
/*  version 1.0: 19/07/02 RR  First version                            */
/*          3.0: 22/09/03 RR  access to tf_containers                  */
/*                                                                     */
/***********************************************************************/
#include <TROOT.h>
#include <TRint.h>

TROOT root ("GADC", "astroroot");

int main(int argc, char ** argv)
{

   TRint theApp("astroroot", &argc, argv);

   theApp.Run();
}




