#include "modmenu_gamepad.h"
#include <cstdio>
#include <cstdlib>
void Check(bool ok,const char* label){printf("%s: %s\n",ok?"PASS":"FAIL",label);if(!ok)exit(1);}
int main(){ModMenuPadActions actions;XINPUT_GAMEPAD pad{};
 pad.wButtons=XINPUT_GAMEPAD_A;actions.Arm(pad);Check(!actions.Update(pad,1000).activate,"Holding A while opening Mods cannot activate a setting");
 pad={};actions.Update(pad,1010);pad.wButtons=XINPUT_GAMEPAD_A;Check(actions.Update(pad,1020).activate,"A activates the selected menu control");
 Check(!actions.Update(pad,1030).activate,"Holding A does not repeatedly toggle a setting");
 pad={};actions.Update(pad,1100);pad.wButtons=XINPUT_GAMEPAD_DPAD_DOWN;Check(actions.Update(pad,1110).vertical==1,"D-pad down navigates controls or mod rows");
 Check(actions.Update(pad,1200).vertical==0,"Direction repeat has an initial delay");
 Check(actions.Update(pad,1510).vertical==1,"Held direction repeats after the delay");
 Check(actions.Update(pad,1550).vertical==0,"Direction repeat is rate limited");
 pad={};actions.Update(pad,1600);pad.sThumbLX=-25000;Check(actions.Update(pad,1610).horizontal==-1,"Left stick can navigate controls");
 pad={};actions.Update(pad,1700);pad.wButtons=XINPUT_GAMEPAD_RIGHT_SHOULDER;Check(actions.Update(pad,1710).horizontal==1,"Bumpers can move between controls");
 pad={};actions.Update(pad,1800);pad.sThumbRY=25000;Check(actions.Update(pad,1810).scroll<0,"Right stick scrolls the report");
 pad={};actions.Update(pad,1900);pad.wButtons=XINPUT_GAMEPAD_B;Check(actions.Update(pad,1910).close,"B returns to the game");
 pad={};actions.Update(pad,2000);pad.wButtons=XINPUT_GAMEPAD_START;Check(actions.Update(pad,2010).close,"Start can close configuration");
}
