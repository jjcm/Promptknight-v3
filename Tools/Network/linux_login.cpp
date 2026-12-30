// Run only inside Tools/Network/linux_login.sh's disposable login environment.
#include "../../Source/PromptsNight/Linux/NightKeyring.h"

int main(int argc,char** argv)
{
    using namespace NightKeyring;
    if(argc!=3 || !Hex(argv[1],32))return 2;
    const char* Slot=argv[1];
    const char* Operation=argv[2];
    char Secret[65]={};
    char Control[65]={};
    for(int I=0;I<64;++I)Control[I]=Slot[I%32];
    if(Store("../test",Control)!=Result::Missing || Store(Slot,"invalid")!=Result::Missing)return 3;
    if(!strcmp(Operation,"write"))
    {
        const auto Saved=Store(Slot,Control);
        if(Saved==Result::DesktopKey)puts("saved desktop");
        if(Saved==Result::LoginKey)puts("saved login");
        if(Saved==Result::Missing)puts("session only");
        return 0;
    }
    if(!strcmp(Operation,"clear"))
    {
        Forget(Slot);
        return 0;
    }
    auto Kind=Read(Slot,Secret);
    if(!strcmp(Operation,"empty"))return Kind==Result::Missing && !*Secret?0:4;
    if(!strcmp(Operation,"read"))
        return Kind!=Result::Missing && !memcmp(Control,Secret,65)?0:5;
    return 6;
}
