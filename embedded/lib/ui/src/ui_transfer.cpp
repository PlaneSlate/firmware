#include "planeslate/ui.hpp"
#include <algorithm>
#include <cstdio>
namespace planeslate::ui {
void render_transfer(Canvas& c,const TransferProgress& p,bool usb){
    const bool large=c.size==800;const auto center=c.size/2;
    c.clear(background);c.text(center,large?195:68,"Installing Files",large?2:1,white,large?620:290);
    const char* names[]={"Preparing","Transferring","Verifying files","Activating","Completed","Update failed","Cancelled"};
    const auto color=p.phase==TransferPhase::failed?rgb(255,106,88):accent;
    c.text(center,large?278:116,names[static_cast<unsigned>(p.phase)],large?1:0,color,large?600:280);
    const auto percent=p.total?static_cast<unsigned>(std::min<std::uint64_t>(100,std::uint64_t(p.received)*100/p.total)):0u;
    c.text(center,large?342:163,std::to_string(percent)+"%",large?3:2,white,large?500:230);
    const int width=large?520:250,y=large?430:222,height=large?18:12;
    c.rect(center-width/2,y,width,height,grid);c.rect(center-width/2,y,width*percent/100,height,color);
    char bytes[80];std::snprintf(bytes,sizeof(bytes),"%.1f / %.1f MB",p.received/1048576.0,p.total/1048576.0);
    c.text(center,large?482:250,bytes,large?1:0,muted,large?600:270);
    if(p.files)c.text(center,large?524:275,std::to_string(p.checked)+" / "+std::to_string(p.files)+" files",large?1:0,muted,large?580:255);
    c.text(center,large?650:310,p.phase==TransferPhase::complete?"Update installed":usb?"Keep USB connected":"Do not power off",large?1:0,color,large?560:230);
}
}
